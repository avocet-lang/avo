#!/usr/bin/env node
// Builds Avo with the pinned reference compiler, compares it with the recorded Week 03 baseline and runs the suites.
// --self-build builds and checks stage 2. --reproducible compares stage 2 with the stage 3 build it produces.
//
// usage: bootstrap.mjs [--self-build | --reproducible] [--jobs n] [--no-suites]
import { copyFileSync, cpSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, renameSync, rmSync, statSync, writeFileSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { createContext, firstLine, hashOfFolder, normLf, parseAvoDiagnostics, parseCommonArgs, parseTestOutput, repoRoot, runBatch, runNativeExec, runPool, sha256 } from "./lib.mjs";

// The suites use several processors each, so only some of them run at the same time.
const SUITES_AT_ONCE = Math.max(1, Math.floor(os.cpus().length / 4));
const cases = path.join(repoRoot, "docs", "research", "baseline", "cases");
const EXISTING = path.join(repoRoot, ".avocet", "week03-pinned-40cfdff", "source", "tests", "ui", "pass", "alpha3_col_06_while_sum.avo");
const REFERENCE_SUITE = "인라인 테스트(기준 컴파일러)";
// Release builds of the reference compiler, which Avo does not have.
const NOT_COMPARED = { version: "버전 출력", "release-missing-llvm": "LLVM을 쓰는 Release 빌드", "release-fallback": "LLVM을 쓰는 Release 빌드" };

const seconds = (since) => Math.round((Date.now() - since) / 100) / 10;
const referenceSymbol = /avocet|llvm/i;
const referenceLibrary = /avocet|cranelift|^(?:lib)?llvm/i;

// What an executable needs from the system, and whether it contains code of the reference implementation.
async function describe(ctx, file, cwd = repoRoot) {
  const [libraries, symbols] = await Promise.all([
    ctx.targetLinux ? runNativeExec("ldd", [file], ctx.env, cwd) : runNativeExec("objdump", ["-p", file], ctx.env, cwd),
    runNativeExec("nm", [file], ctx.env, cwd),
  ]);
  const pattern = ctx.targetLinux ? /^\s*(\S+)/gm : /DLL Name: (\S+)/g;
  return {
    bytes: statSync(file).size,
    sha256: sha256(readFileSync(file)),
    libraries: libraries.code === 0 && !libraries.stdout.includes("=> not found")
      ? [...normLf(libraries.stdout).matchAll(pattern)].map((m) => path.posix.basename(m[1])).sort() : null,
    referenceSymbols: symbols.code === 0 ? normLf(symbols.stdout).split("\n").filter((l) => referenceSymbol.test(l)).length : null,
    avoRuntime: symbols.code === 0 && /\bT\s+_?avo_finish$/m.test(normLf(symbols.stdout)),
  };
}

function within(dir, root) {
  const relative = path.relative(root, dir);
  return relative === "" || (!path.isAbsolute(relative) && relative.split(path.sep)[0] !== "..");
}

function publishExecutable(file, output) {
  mkdirSync(path.dirname(output), { recursive: true });
  const pending = `${output}.${process.pid}.tmp`;
  try {
    copyFileSync(file, pending);
    renameSync(pending, output);
  } finally {
    rmSync(pending, { force: true });
  }
}

function compareFiles(stage2, stage3) {
  const first = readFileSync(stage2);
  const next = readFileSync(stage3);
  const equal = first.equals(next);
  let firstDifference = 0;
  if (!equal) {
    const common = Math.min(first.length, next.length);
    while (firstDifference < common && first[firstDifference] === next[firstDifference]) firstDifference++;
  }
  const describeBytes = (file) => ({ bytes: file.length, sha256: sha256(file) });
  return { equal, stage2: describeBytes(first), stage3: describeBytes(next), ...(!equal ? { firstDifference } : {}) };
}

async function reproducibleToolchain(ctx, env, dir) {
  const settings = { LC_ALL: "C", TZ: "UTC", SOURCE_DATE_EPOCH: "0" };
  Object.assign(env, settings, { AVO_CC: "gcc" });
  const probes = [["--version"], ["-dumpmachine"], ["-Wl,--version"]];
  const [gcc, target, linker] = (await Promise.all(probes.map((args) => runNativeExec("gcc", args, env, dir)))).map(firstLine);
  const native = ctx.targetLinux ? /^x86_64-.*linux/ : /^x86_64-.*mingw32$/;
  if (gcc === "없음" || !native.test(target) || !linker.startsWith("GNU ld ")) {
    throw new Error(`reproducibility checks need native x86-64 GCC and GNU ld (target: ${target}, linker: ${linker})`);
  }
  const linkerFlags = ctx.targetLinux ? [] : ["-Wl,--no-insert-timestamp"];
  return { gcc, target, linker, kernel: os.release(), node: process.version, settings, linkerFlags };
}

async function selfBuild(ctx, output, lastOutput) {
  const dir = mkdtempSync(path.join(os.tmpdir(), "avo-self-"));
  try {
    const temp = path.join(dir, "tmp");
    mkdirSync(temp);
    const referenceDirs = [repoRoot, path.resolve(ctx.rtDirHost), path.resolve(ctx.env.AVOCET_RT_DIR)];
    const toolPath = (ctx.env.PATH || "").split(path.delimiter)
      .filter((p) => path.isAbsolute(p) && !referenceDirs.some((root) => within(p, root))).join(path.delimiter);
    const env = {
      ...Object.fromEntries(Object.entries(process.env).filter(([name]) => /^(SystemRoot|SystemDrive|WinDir|ComSpec|PATHEXT)$/i.test(name))),
      PATH: toolPath, TMPDIR: temp, TEMP: temp, TMP: temp, AVO_HOME: dir,
    };
    if (!toolPath) throw new Error("no system tool directories on PATH for the self-build");
    const exe = ctx.targetLinux ? "" : ".exe";
    const first = path.join(dir, "avo1" + exe);
    const next = path.join(dir, "avo2" + exe);
    copyFileSync(ctx.avoHost, first);
    cpSync(path.join(repoRoot, "src"), path.join(dir, "src"), { recursive: true });
    const runtime = path.join(dir, "runtime");
    mkdirSync(runtime);
    for (const entry of readdirSync(path.join(repoRoot, "runtime"), { withFileTypes: true })) {
      if (entry.isFile() && /\.[ch]$/.test(entry.name)) {
        copyFileSync(path.join(repoRoot, "runtime", entry.name), path.join(runtime, entry.name));
      }
    }
    copyFileSync(path.join(cases, "good.avo"), path.join(dir, "good.avo"));

    const toolchain = lastOutput ? await reproducibleToolchain(ctx, env, dir) : null;
    const inputs = toolchain && {
      src: hashOfFolder(path.join(dir, "src"), (file) => file.endsWith(".avo"), { normalizeLineEndings: false }),
      runtime: hashOfFolder(runtime, (file) => /\.[ch]$/.test(file), { normalizeLineEndings: false }),
    };
    const build = async (compiler, source, file, emit) => {
      const map = path.basename(file) + ".map";
      const flags = ["-Wl,-Map," + map, ...(toolchain?.linkerFlags ?? [])];
      const args = ["build", source, "-o", file];
      if (emit) args.push("--emit-c", emit);
      const start = Date.now();
      const r = await runNativeExec(compiler, args, { ...env, AVO_CFLAGS: flags.join(" ") }, dir, 600000);
      if (r.code !== 0) throw new Error(`${path.basename(compiler)} could not build ${source} (exit ${r.code}):\n${r.stdout}${r.stderr}`);
      const elapsed = seconds(start);
      const linked = normLf(readFileSync(path.join(dir, map), "utf8"));
      const inputs = [...linked.matchAll(/^LOAD[ \t]+(.+)$/gm)].map((m) => m[1].trim());
      if (!inputs.length) throw new Error(`no link inputs found in ${map}`);
      const referenceInput = inputs.find((p) => referenceLibrary.test(path.basename(p)) ||
        (path.isAbsolute(p) && !within(p, dir) && referenceDirs.some((root) => within(p, root))));
      if (referenceInput) throw new Error(`${map} links a reference input: ${referenceInput}`);
      const binary = await describe({ ...ctx, env }, file, dir);
      if (!binary.libraries?.length || binary.libraries.some((name) => referenceLibrary.test(name)) ||
          binary.referenceSymbols !== 0 || !binary.avoRuntime) {
        throw new Error(`the binary inspection did not confirm independence for ${path.basename(file)}: ${JSON.stringify(binary)}`);
      }
      return {
        builtBy: path.basename(compiler), seconds: elapsed, ...binary,
        linkInputs: inputs.length,
        archives: [...new Set(inputs.map((p) => path.basename(p)).filter((name) => /\.(a|rlib|lib)$/i.test(name)))].sort(),
      };
    };

    // Both links use the same output name and working directory. The published names identify the generations.
    const buildOutput = toolchain ? path.join(dir, "compiler" + exe) : next;
    const c2 = toolchain ? path.join(dir, "stage2.c") : null;
    const stage2 = await build(first, ".", buildOutput, c2);
    console.log(`stage 2: ${stage2.bytes} bytes, ${stage2.sha256}, built in ${stage2.seconds} s`);
    const compilers = [first, next];
    let reproducibility;
    if (toolchain) {
      renameSync(buildOutput, next);
      const c3 = path.join(dir, "stage3.c");
      const stage3 = await build(next, ".", buildOutput, c3);
      console.log(`stage 3: ${stage3.bytes} bytes, ${stage3.sha256}, built in ${stage3.seconds} s`);
      const comparison = { c: compareFiles(c2, c3), executable: compareFiles(next, buildOutput) };
      const last = path.join(dir, "avo3" + exe);
      renameSync(buildOutput, last);
      compilers.push(last);
      reproducibility = { toolchain, inputs, stage3, comparison };
    }
    const programs = [];
    for (const [i, compiler] of compilers.entries()) {
      const file = path.join(dir, `good-${i + 1}${exe}`);
      const binary = await build(compiler, "good.avo", file);
      const r = await runNativeExec(file, [], env, dir);
      const stdout = normLf(r.stdout);
      if (r.code !== 0 || stdout !== "10\n" || r.stderr) {
        throw new Error(`${path.basename(file)} did not run as expected (exit ${r.code}):\n${r.stdout}${r.stderr}`);
      }
      programs.push({ ...binary, exit: r.code, stdout });
    }
    publishExecutable(next, output);
    if (lastOutput) publishExecutable(compilers.at(-1), lastOutput);
    console.log(`independence: ${compilers.length - 1} self-built compilers and ${programs.length} generated programs passed linker and executable inspection`);
    return { stage2, programs, ...(reproducibility ? { reproducibility } : {}) };
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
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
  const observations = Object.fromEntries(Object.entries(results).map(([name, r]) => [
    name, { exit: r.code, stdout: normLf(r.stdout), stderr: normLf(r.stderr) },
  ]));
  return { rows, observations };
}

function differences(first, next, stages) {
  return [...new Set([...Object.keys(first), ...Object.keys(next)])].map((name) => {
    const left = first[name] ?? null;
    const right = next[name] ?? null;
    const equal = JSON.stringify(left) === JSON.stringify(right);
    return { case: name, equal, ...(equal ? {} : { [stages[0]]: left, [stages[1]]: right }) };
  });
}

async function runSuites(ctx, jobs, includeReference = true) {
  const env = { ...ctx.env, AVO_BIN: ctx.avoHost, AVOCET_BIN: ctx.avocetHost };
  for (const name of ["AVO_HOME", "AVO_CC", "AVO_CFLAGS", "AVOCET_C_INCLUDE_PATH"]) delete env[name];
  const script = (name) => ({ name, bin: process.execPath, args: [path.join("scripts", `${name}.mjs`), "--no-build", "--jobs", String(jobs)], env });
  const scripts = readdirSync(path.join(repoRoot, "scripts")).map((f) => /^((?:check|compare|test)-.*)\.mjs$/.exec(f)?.[1]).filter(Boolean).sort();
  const suites = [
    ...(includeReference ? [{ name: REFERENCE_SUITE, bin: ctx.avocetHost, args: ["test"], env }] : []),
    { name: "인라인 테스트(Avo)", bin: ctx.avoHost, args: ["test"], env: { ...env, AVO_CFLAGS: "-O0" } },
    ...scripts.filter((n) => n !== "check-scale").map(script),
  ];
  const run = async (s) => {
    const start = Date.now();
    const r = await runNativeExec(s.bin, s.args, s.env, repoRoot, 1200000);
    const stdout = normLf(r.stdout).split("\n");
    const lines = stdout.filter((l) => /^(SUMMARY|test result):/.test(l));
    const summary = (lines.pop() || "").replace(/^SUMMARY: /, "").replace(/,? ?(?:jit compile )?[\d.]+ ms(?:, total [\d.]+ ms)?/g, "").replace(" ()", "");
    const tests = s.bin === ctx.avoHost ? stdout.filter((l) => /^test ".+" \.\.\. (ok|FAILED)$/.test(l)) : null;
    const incomplete = tests && tests.length !== parseTestOutput(r.stdout).summary?.passed;
    const result = r.code !== 0 || !summary || incomplete ? "fail" : summary.startsWith("SKIPPED") ? "skipped" : "pass";
    if (result === "fail") console.log(`FAIL ${s.name} (exit ${r.code})\n${(r.stdout + r.stderr).split("\n").slice(-30).join("\n")}`);
    return {
      name: s.name, result, seconds: seconds(start),
      summary: summary.replace(/^(?:PASS|SKIPPED) [\w-]+ \((.*)\)$/, "$1"),
      ...(tests ? { tests: { count: tests.length, sha256: sha256(tests.join("\n")) } } : {}),
    };
  };
  const results = await runPool(suites, SUITES_AT_ONCE, run);
  // This one measures time, so it runs alone.
  return [...results, await run(script("check-scale"))];
}

async function main() {
  const start = Date.now();
  const opts = parseCommonArgs(process.argv);
  const reproducible = process.argv.includes("--reproducible");
  const self = reproducible || process.argv.includes("--self-build");
  const noSuites = process.argv.includes("--no-suites");
  if (opts.useWsl || !["linux", "win32"].includes(process.platform) || process.arch !== "x64") {
    throw new Error("run this script on Linux x86-64 or Windows x64");
  }
  const failures = [];
  const probe = await createContext(opts, { referenceOnly: true });
  const inputs = await runNativeExec(process.execPath, ["scripts/bootstrap-env.mjs", "--no-build", "--avocet", path.resolve(probe.avocetHost)],
    probe.env, repoRoot, 120000);
  if (inputs.code !== 0) throw new Error(`the inputs are not the pinned ones:\n${inputs.stdout}${inputs.stderr}`);

  // Built in every run, whatever the times of the files say.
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

  const exe = ctx.targetLinux ? "" : ".exe";
  const buildDir = path.join(path.dirname(path.dirname(avo)), "bootstrap");
  const next = path.join(buildDir, "avo2" + exe);
  const last = reproducible ? path.join(buildDir, "avo3" + exe) : null;
  const independence = self ? await selfBuild(ctx, next, last) : null;
  const stages = reproducible ? [[2, next], [3, last]] : self ? [[1, avo], [2, next]] : [[1, avo]];
  const checks = stages.map(([number, file]) => ({
    number, ctx: { ...ctx, avoHost: file, targetAvo: file }, baseline: null, suites: [],
  }));
  const base = path.join(repoRoot, ".avocet", "tmp");
  mkdirSync(base, { recursive: true });
  const dir = mkdtempSync(path.join(base, "bootstrap-"));
  try {
    for (const check of checks) {
      // Reusing the output paths makes diagnostic text directly comparable.
      for (const name of ["good", "trap", "precedence"]) rmSync(path.join(dir, name + exe), { force: true });
      check.baseline = await compareWithBaseline(check.ctx, dir);
    }
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
  for (const check of checks) {
    const label = `stage ${check.number}`;
    const rows = check.baseline.rows;
    for (const b of rows) if (!b.equal) failures.push(`${label}: ${b.case} differs from the baseline of ${b.recordedOn}: expected ${JSON.stringify(b.expected)}, got ${JSON.stringify(b.actual)}`);
    console.log(`${label} baseline: ${rows.filter((b) => b.equal).length} of ${rows.length} results equal`);
    if (noSuites) continue;
    check.suites = await runSuites(check.ctx, opts.jobs, check.number === 1);
    for (const s of check.suites) {
      console.log(`${label} ${s.result.padEnd(8)}${s.seconds.toFixed(1).padStart(6)} s  ${s.name}: ${s.summary}`);
      if (s.result === "fail") failures.push(`${label}: ${s.name} failed`);
    }
  }

  const [left, right] = checks;
  const comparedStages = checks.map(({ number }) => `stage${number}`);
  const commands = right ? differences(left.baseline.observations, right.baseline.observations, comparedStages) : [];
  const sharedSuites = (rows) => Object.fromEntries(rows
    .filter((s) => s.name !== REFERENCE_SUITE)
    .map(({ name, seconds, ...result }) => [name, result]));
  const suiteComparison = right ? differences(sharedSuites(left.suites), sharedSuites(right.suites), comparedStages) : [];
  for (const row of [...commands, ...suiteComparison]) {
    if (!row.equal) failures.push(`${row.case} differs between stages: ${JSON.stringify(row[comparedStages[0]])} != ${JSON.stringify(row[comparedStages[1]])}`);
  }
  if (right) console.log(`stage comparison: ${commands.filter((row) => row.equal).length}/${commands.length} commands, ${suiteComparison.filter((row) => row.equal).length}/${suiteComparison.length} suites equal`);
  if (reproducible) {
    for (const [artifact, result] of Object.entries(independence.reproducibility.comparison)) {
      if (!result.equal) failures.push(`${artifact} differs at byte ${result.firstDifference}: ${result.stage2.sha256} != ${result.stage3.sha256}`);
      else console.log(`reproducible ${artifact}: ${result.stage2.bytes} bytes, ${result.stage2.sha256}`);
    }
  }

  if (!noSuites) {
    const folder = (name, pattern) => hashOfFolder(path.join(repoRoot, name), (f) => pattern.test(f)).hash;
    const record = {
      system: `${system} x86-64`, date: new Date().toISOString().slice(0, 10),
      sources: { src: folder("src", /\.avo$/), runtime: folder("runtime", /^[^/]*\.[ch]$/) },
      stage1, notCompared: NOT_COMPARED,
    };
    if (reproducible) {
      Object.assign(record, independence, {
        stage2Baseline: left.baseline.rows, stage2Suites: left.suites, stage3Baseline: right.baseline.rows, stage3Suites: right.suites,
        comparison: { commands, suites: suiteComparison },
      });
    } else {
      Object.assign(record, { baseline: left.baseline.rows, suites: left.suites });
      if (right) Object.assign(record, independence, {
        stage2Baseline: right.baseline.rows, stage2Suites: right.suites, comparison: { commands, suites: suiteComparison },
      });
    }
    const results = path.join(repoRoot, "docs", "reports", "results");
    mkdirSync(results, { recursive: true });
    const mode = reproducible ? "repro-" : self ? "self-" : "";
    writeFileSync(path.join(results, `bootstrap-${mode}${system}.json`), `${JSON.stringify(record, null, 2)}\n`);
  }
  for (const f of failures) console.log(`FAIL ${f}`);
  const suites = checks.flatMap((check) => check.suites);
  const counts = ["pass", "skipped", "fail"].map((r) => `${r}=${suites.filter((s) => s.result === r).length}`).join(", ");
  console.log(`SUMMARY: ${failures.length ? "FAIL" : "PASS"} bootstrap (${system}, suites ${counts}, failures=${failures.length}, ${seconds(start)} s)`);
  process.exitCode = failures.length ? 1 : 0;
}

main().catch((err) => { console.error(err.message); console.log("SUMMARY: FAIL bootstrap"); process.exitCode = 1; });
