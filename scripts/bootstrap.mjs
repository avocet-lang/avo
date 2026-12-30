#!/usr/bin/env node
// Builds Avo with the pinned reference compiler, compares it with the recorded baseline of Week 03 and runs every suite
// with it. The result goes to docs/reports/results/bootstrap-<system>.json, which holds no names of the machine, of its
// user, or of folders. See docs/reports/bootstrap-stage1.md.
//
// usage: bootstrap.mjs [--jobs n] [--no-suites]
import { mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, statSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { createContext, firstLine, hashOfFolder, normLf, parseAvoDiagnostics, parseCommonArgs, parseTestOutput, repoRoot, runBatch, runNativeExec, runPool, sha256 } from "./lib.mjs";

// The suites use several processors each, so only some of them run at the same time.
const SUITES_AT_ONCE = Math.max(1, Math.floor(os.cpus().length / 4));
const cases = path.join(repoRoot, "docs", "research", "baseline", "cases");
const EXISTING = path.join(repoRoot, ".avocet", "week03-pinned-40cfdff", "source", "tests", "ui", "pass", "alpha3_col_06_while_sum.avo");
// Release builds of the reference compiler, which Avo does not have.
const NOT_COMPARED = { version: "버전 출력", "release-missing-llvm": "LLVM을 쓰는 Release 빌드", "release-fallback": "LLVM을 쓰는 Release 빌드" };

const seconds = (since) => Math.round((Date.now() - since) / 100) / 10;

// What an executable needs from the system, and whether it contains code of the reference implementation.
async function describe(ctx, file) {
  const [libraries, symbols] = await runBatch(ctx, [
    ctx.targetLinux ? { bin: "ldd", args: [file] } : { bin: "objdump", args: ["-p", file] },
    { bin: "nm", args: [file] },
  ]);
  const pattern = ctx.targetLinux ? /^\s*(\S+)/gm : /DLL Name: (\S+)/g;
  return {
    bytes: statSync(file).size,
    sha256: sha256(readFileSync(file)),
    libraries: libraries.code === 0 ? [...normLf(libraries.stdout).matchAll(pattern)].map((m) => path.posix.basename(m[1])).sort() : null,
    referenceSymbols: symbols.code === 0 ? normLf(symbols.stdout).split("\n").filter((l) => /avocet/.test(l)).length : null,
  };
}

// What both implementations must agree on, taken from a recorded result of the reference compiler.
function expectation(recorded) {
  const { name, exit, stdout, stderr } = recorded;
  if (name.startsWith("build-")) return { exit };
  if (name.includes("test")) return { exit, tests: parseTestOutput(stdout || "") };
  if (name.endsWith("-error")) {
    const diagnostics = JSON.parse(stdout).diagnostics.map((d) => {
      const at = d.spans.find((s) => s.role === "primary") || d.spans[0];
      return `${d.code} ${at.line}:${at.col_start}`;
    });
    return { exit, diagnostics };
  }
  return { exit, stdout: normLf(stdout), trap: (/\bE3\d{3}\b/.exec(stderr || "") || [""])[0] };
}

async function compareWithBaseline(ctx, dir) {
  const exe = ctx.targetLinux ? "" : ".exe";
  const avo = (...args) => ({ bin: ctx.targetAvo, args, timeoutMs: 120000 });
  const source = (name) => path.join(cases, `${name}.avo`);
  const built = (name) => path.join(dir, name + exe);
  const names = ["good", "trap", "precedence"];
  const first = {
    "check-good": avo("check", source("good")),
    "test-good": avo("test", source("good")),
    "test-existing": avo("test", EXISTING),
    ...Object.fromEntries(["type", "alias", "syntax", "scoped"].map((n) => [`check-${n}-error`, avo("check", source(`${n}-error`))])),
    ...Object.fromEntries(names.map((n) => [`build-${n}`, avo("build", source(n), "-o", built(n))])),
  };
  const results = {};
  const run = async (specs) => (await runBatch(ctx, Object.values(specs))).forEach((r, i) => { results[Object.keys(specs)[i]] = r; });
  await run(first);
  await run(Object.fromEntries(names.map((n) => [`run-${n}`, { bin: built(n), args: [], timeoutMs: 60000 }])));

  const observe = (name, r) => {
    if (name.startsWith("build-")) return { exit: r.code };
    if (name.includes("test")) return { exit: r.code, tests: parseTestOutput(r.stdout) };
    if (name.endsWith("-error")) return { exit: r.code, diagnostics: parseAvoDiagnostics(r.stderr).map((d) => `${d.code} ${d.line}:${d.col_start}`) };
    return { exit: r.code, stdout: normLf(r.stdout), trap: (/\bE3\d{3}\b/.exec(r.stderr) || [""])[0] };
  };
  const rows = [];
  for (const system of ["linux", "windows"]) {
    const recorded = JSON.parse(readFileSync(path.join(repoRoot, "docs", "research", "baseline", "results", `pinned-40cfdff-${system}.json`), "utf8"));
    for (const entry of recorded) {
      if (NOT_COMPARED[entry.name]) continue;
      if (!results[entry.name]) throw new Error(`no command for the recorded case '${entry.name}'`);
      const expected = expectation(entry);
      const actual = observe(entry.name, results[entry.name]);
      // The module path before the name of a test differs; parseTestOutput has removed it.
      const equal = JSON.stringify(expected) === JSON.stringify(actual);
      rows.push({ case: entry.name, recordedOn: system, equal, ...(equal ? {} : { expected, actual }) });
    }
  }
  return rows;
}

async function runSuites(ctx, jobs) {
  const env = { ...ctx.env, AVO_BIN: ctx.avoHost, AVOCET_BIN: ctx.avocetHost };
  for (const name of ["AVO_HOME", "AVO_CC", "AVO_CFLAGS", "AVOCET_C_INCLUDE_PATH"]) delete env[name];
  const script = (name) => ({ name, bin: process.execPath, args: [path.join("scripts", `${name}.mjs`), "--no-build", "--jobs", String(jobs)], env });
  const scripts = readdirSync(path.join(repoRoot, "scripts")).map((f) => /^((?:check|compare|test)-.*)\.mjs$/.exec(f)?.[1]).filter(Boolean).sort();
  const suites = [
    { name: "인라인 테스트(기준 컴파일러)", bin: ctx.avocetHost, args: ["test"], env },
    { name: "인라인 테스트(Avo)", bin: ctx.avoHost, args: ["test"], env: { ...env, AVO_CFLAGS: "-O0" } },
    ...scripts.filter((n) => n !== "check-scale").map(script),
  ];
  const run = async (s) => {
    const start = Date.now();
    const r = await runNativeExec(s.bin, s.args, s.env, repoRoot, 1200000);
    const lines = normLf(r.stdout).split("\n").filter((l) => /^(SUMMARY|test result):/.test(l));
    const summary = (lines.pop() || "").replace(/^SUMMARY: /, "").replace(/,? ?(?:jit compile )?[\d.]+ ms(?:, total [\d.]+ ms)?/g, "").replace(" ()", "");
    const result = r.code !== 0 || !summary ? "fail" : summary.startsWith("SKIPPED") ? "skipped" : "pass";
    if (result === "fail") console.log(`FAIL ${s.name} (exit ${r.code})\n${(r.stdout + r.stderr).split("\n").slice(-30).join("\n")}`);
    return { name: s.name, result, seconds: seconds(start), summary: summary.replace(/^(?:PASS|SKIPPED) [\w-]+ \((.*)\)$/, "$1") };
  };
  const results = await runPool(suites, SUITES_AT_ONCE, run);
  // This one measures time, so it runs alone.
  return [...results, await run(script("check-scale"))];
}

async function main() {
  const start = Date.now();
  const opts = parseCommonArgs(process.argv);
  if (opts.useWsl) throw new Error("run this script on the system itself, not through WSL");
  const failures = [];
  const inputs = await runNativeExec(process.execPath, ["scripts/bootstrap-env.mjs", "--no-build"], process.env, repoRoot, 120000);
  if (inputs.code !== 0) throw new Error(`the inputs are not the pinned ones:\n${inputs.stdout}${inputs.stderr}`);

  // Built in every run, whatever the times of the files say.
  const probe = await createContext({ ...opts, avo: process.execPath });
  const system = probe.targetLinux ? "linux" : "windows";
  const avo = path.join(repoRoot, probe.targetLinux ? "target-linux" : "target", "debug", probe.targetLinux ? "avo" : "avo.exe");
  mkdirSync(path.dirname(avo), { recursive: true });
  const buildStart = Date.now();
  const build = await runNativeExec(probe.avocetHost, ["build", "-o", avo], probe.env, repoRoot, 600000);
  if (build.code !== 0) throw new Error(`the reference compiler does not build Avo:\n${build.stdout}${build.stderr}`);
  const buildSeconds = seconds(buildStart);
  const ctx = await createContext({ ...opts, avo });
  const version = firstLine((await runBatch(ctx, [{ bin: ctx.targetAvocet, args: ["--version"] }]))[0]);
  const stage1 = { builtBy: version, seconds: buildSeconds, ...await describe(ctx, avo) };
  console.log(`stage 1: ${stage1.bytes} bytes, ${stage1.sha256}, built in ${stage1.seconds} s`);

  const base = path.join(repoRoot, ".avocet", "tmp");
  mkdirSync(base, { recursive: true });
  const dir = mkdtempSync(path.join(base, "bootstrap-"));
  let baseline;
  try { baseline = await compareWithBaseline(ctx, dir); } finally { rmSync(dir, { recursive: true, force: true }); }
  for (const b of baseline) if (!b.equal) failures.push(`${b.case} differs from the baseline of ${b.recordedOn}: expected ${JSON.stringify(b.expected)}, got ${JSON.stringify(b.actual)}`);
  console.log(`baseline: ${baseline.filter((b) => b.equal).length} of ${baseline.length} results equal`);

  const suites = process.argv.includes("--no-suites") ? [] : await runSuites(ctx, opts.jobs);
  for (const s of suites) {
    console.log(`${s.result.padEnd(8)}${s.seconds.toFixed(1).padStart(6)} s  ${s.name}: ${s.summary}`);
    if (s.result === "fail") failures.push(`${s.name} failed`);
  }

  if (suites.length) {
    const folder = (name, pattern) => hashOfFolder(path.join(repoRoot, name), (f) => pattern.test(f)).hash;
    const record = {
      system: `${system} x86-64`, date: new Date().toISOString().slice(0, 10),
      sources: { src: folder("src", /\.avo$/), runtime: folder("runtime", /^[^/]*\.[ch]$/) },
      stage1, baseline, notCompared: NOT_COMPARED, suites,
    };
    const results = path.join(repoRoot, "docs", "reports", "results");
    mkdirSync(results, { recursive: true });
    writeFileSync(path.join(results, `bootstrap-${system}.json`), `${JSON.stringify(record, null, 2)}\n`);
  }
  for (const f of failures) console.log(`FAIL ${f}`);
  const counts = ["pass", "skipped", "fail"].map((r) => `${r}=${suites.filter((s) => s.result === r).length}`).join(", ");
  console.log(`SUMMARY: ${failures.length ? "FAIL" : "PASS"} bootstrap (${system}, suites ${counts}, failures=${failures.length}, ${seconds(start)} s)`);
  process.exitCode = failures.length ? 1 : 0;
}

main().catch((err) => { console.error(err.message); console.log("SUMMARY: FAIL bootstrap"); process.exitCode = 1; });
