#!/usr/bin/env node
// Builds the C runtime tests in several configurations and runs them. See docs/rfcs/0003-runtime-memory.md.
import { mkdtempSync, mkdirSync, readdirSync, rmSync } from "node:fs";
import path from "node:path";
import { createContext, parseCommonArgs, repoRoot, runBatch, toTargetPath } from "./lib.mjs";

const FLAGS = ["-std=c11", "-Wall", "-Wextra", "-Werror", "-Wconversion", "-Wno-sign-conversion", "-Wstrict-prototypes", "-Wshadow"];

// Whole-process behaviour that a test inside the process cannot observe.
const PROCESS_CASES = [
  { arg: "exit", code: 7, stderr: "" },
  { arg: "trap", code: 101, stderr: "error[E3099]: assertion failed\n --> main.avo:3:5\n" },
  { arg: "memory", code: 101, stderr: "error: out of memory: cannot allocate 4611686018427387904 x 16 bytes\n" },
];

function configurations(ctx, hasClang) {
  const all = [
    { name: "gcc-O2", cc: "gcc", flags: ["-O2"] },
    { name: "gcc-check", cc: "gcc", flags: ["-O0", "-DAVO_RT_CHECK"] },
  ];
  // MinGW has no sanitizer runtime.
  if (ctx.targetLinux) all.push({ name: "gcc-asan", cc: "gcc", flags: ["-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"], leaks: true });
  if (hasClang) all.push({ name: "clang-O2", cc: "clang", flags: ["-O2"] });
  return all;
}

async function main() {
  const ctx = await createContext(parseCommonArgs(process.argv));
  const base = path.join(repoRoot, ".avocet", "tmp");
  mkdirSync(base, { recursive: true });
  const dir = mkdtempSync(path.join(base, "runtime-"));
  const runtime = path.join(repoRoot, "runtime");
  const files = (d, ext) => readdirSync(d).filter((f) => f.endsWith(ext)).sort().map((f) => path.join(d, f));
  const target = (list) => list.map((f) => toTargetPath(ctx, f));
  const sources = target(files(runtime, ".c"));
  const tests = files(path.join(runtime, "tests"), ".c");
  const failures = [];
  let runs = 0;
  let configs = [];
  try {
    const hasClang = (await runBatch(ctx, [{ bin: "clang", args: ["--version"] }]))[0].code === 0;
    configs = configurations(ctx, hasClang);
    const builds = configs.flatMap((c) => tests.map((test) => {
      const name = path.basename(test, ".c");
      const exe = path.join(dir, `${name}-${c.name}${ctx.targetLinux ? "" : ".exe"}`);
      return { label: `${name} [${c.name}]`, name, config: c, exe, spec: { bin: c.cc, args: [...FLAGS, ...c.flags, "-DAVO_RT_TEST", ...sources, toTargetPath(ctx, test), "-lm", "-o", toTargetPath(ctx, exe)] } };
    }));
    // The library as programs use it: no test hooks, and no test symbol may remain.
    const plain = sources.map((source, i) => ({ source, object: toTargetPath(ctx, path.join(dir, `plain-${i}.o`)) }));
    const compiled = await runBatch(ctx, [
      ...builds.map((b) => b.spec),
      ...plain.map((p) => ({ bin: "gcc", args: [...FLAGS, "-O2", "-c", p.source, "-o", p.object] })),
    ]);
    compiled.forEach((r, i) => {
      if (r.code !== 0) failures.push(`${i < builds.length ? builds[i].label : plain[i - builds.length].source}: does not compile\n${r.stderr.split("\n").slice(0, 12).join("\n")}`);
    });
    if (!failures.length) {
      const symbols = (await runBatch(ctx, [{ bin: "nm", args: plain.map((p) => p.object) }]))[0];
      if (symbols.code !== 0) failures.push(`nm failed: ${symbols.stderr}`);
      if (/avo_test_/.test(symbols.stdout)) failures.push("the normal runtime contains test hooks");
      const jobs = builds.flatMap((b) => {
        const start = (args) => (b.config.leaks
          ? { bin: "env", args: ["ASAN_OPTIONS=detect_leaks=1:allocator_may_return_null=1", "UBSAN_OPTIONS=print_stacktrace=1", toTargetPath(ctx, b.exe), ...args], timeoutMs: 60000 }
          : { bin: toTargetPath(ctx, b.exe), args, timeoutMs: 60000 });
        const list = [{ label: b.label, spec: start([]) }];
        if (b.name === "memory") for (const c of PROCESS_CASES) list.push({ label: `${b.label} ${c.arg}`, expected: c, spec: start([c.arg]) });
        return list;
      });
      const results = await runBatch(ctx, jobs.map((j) => j.spec));
      runs = results.length;
      results.forEach((r, i) => {
        const { label, expected } = jobs[i];
        if (!expected) {
          if (r.code !== 0) failures.push(`${label}: exit ${r.code}\n${(r.stdout + r.stderr).split("\n").slice(0, 25).join("\n")}`);
        } else if (r.code !== expected.code || r.stdout !== "before\n" || r.stderr !== expected.stderr) {
          failures.push(`${label}: exit ${r.code}, stdout ${JSON.stringify(r.stdout)}, stderr ${JSON.stringify(r.stderr)}`);
        }
      });
    }
  } catch (err) { failures.push(err.stack); }
  finally { rmSync(dir, { recursive: true, force: true }); }
  for (const f of failures) process.stderr.write(`${f}\n`);
  console.log(`SUMMARY: ${failures.length ? "FAIL" : "PASS"} test-runtime (suites=${tests.length}, configs=${configs.map((c) => c.name).join("+")}, runs=${runs}, failed=${failures.length})`);
  if (failures.length) process.exitCode = 1;
}
main().catch((err) => { process.stderr.write(`${err.stack}\n`); console.log("SUMMARY: FAIL test-runtime (fatal)"); process.exitCode = 1; });
