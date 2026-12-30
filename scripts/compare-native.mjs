#!/usr/bin/env node
// Runs programs translated by the C backend in several compiler configurations.
// tests/run and the tests of tests/ui/pass and tests/ui/fail_runtime: the same output, exit code, trap and trap position as `avo interp --rc`,
// which `compare-run.mjs` compares with pinned avocet. The `main` programs of tests/ui/pass run for many steps, so they
// and programs that the interpreter cannot run to the end are compared with pinned avocet directly.
import { mkdirSync, mkdtempSync, readdirSync, readFileSync, rmSync } from "node:fs";
import path from "node:path";
import {
  collectAvoFiles, compareTestCase, createContext, normLf, parseCommonArgs, repoRoot, runBatch, toTargetPath,
} from "./lib.mjs";

// The flags of `avo build` (src/build.avo), but with warnings as errors: a warning in translated code is a defect.
// gcc reports array bounds on paths that only the meaning of the program excludes, such as a tag that no variant has.
const FLAGS = ["-std=c11", "-ffp-contract=off", "-fno-strict-aliasing", "-Wall", "-Wextra", "-Werror", "-Wno-array-bounds"];

function configurations(ctx, hasClang) {
  const all = [{ name: "gcc-O2-check", cc: "gcc", flags: ["-O2", "-DAVO_RT_CHECK"] }];
  // MinGW has no sanitizer runtime, and the batches of WSL limit the address space that ASan needs.
  if (ctx.targetLinux && !ctx.useWsl) {
    all.push({ name: "gcc-asan", cc: "gcc", flags: ["-O1", "-DAVO_RT_CHECK", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"] });
  }
  // Undefined behavior that the optimizer happens to hide, or to expose, makes this one differ from the others.
  all.push({ name: "gcc-O0", cc: "gcc", flags: ["-O0"] });
  if (hasClang) all.push({ name: "clang-O2", cc: "clang", flags: ["-O2"] });
  return all;
}

// The interpreter shows the source line below a trap; a translated program knows only the position.
function trapOf(stderr) {
  const lines = normLf(stderr).split("\n");
  const at = lines.findIndex((l) => l.startsWith("error"));
  if (at < 0) return "";
  return `${lines[at]}\n${(lines[at + 1] || "").trim().replace(/^(--> .*:\d+:\d+)-[\d:]+$/, "$1")}`;
}

function differenceFromInterpreter(native, interp) {
  if (native.code !== interp.code) return `exit ${native.code}, interpreter ${interp.code}: ${native.stderr.slice(0, 300)}`;
  const a = normLf(native.stdout);
  const b = normLf(interp.stdout);
  if (a !== b) return `stdout ${JSON.stringify(a.slice(0, 200))}, interpreter ${JSON.stringify(b.slice(0, 200))}`;
  if (trapOf(native.stderr) !== trapOf(interp.stderr)) return `trap ${JSON.stringify(trapOf(native.stderr))}, interpreter ${JSON.stringify(trapOf(interp.stderr))}`;
  return "";
}

function differenceFromPinned(native, pinned, isTest) {
  if (isTest) return compareTestCase(native, pinned);
  if (native.code !== pinned.code) return `exit ${native.code}, pinned ${pinned.code}: ${native.stderr.slice(0, 300)}`;
  return normLf(native.stdout) === normLf(pinned.stdout) ? "" : "stdout differs from pinned";
}

async function main() {
  const start = Date.now();
  const ctx = await createContext(parseCommonArgs(process.argv));
  const base = path.join(repoRoot, ".avocet", "tmp");
  mkdirSync(base, { recursive: true });
  const dir = mkdtempSync(path.join(base, "native-"));
  const failures = [];
  const counts = { interpreter: 0, pinned: 0, unsupported: 0, rejected: 0 };
  let configs = [];
  let programs = [];
  try {
    const hasClang = (await runBatch(ctx, [{ bin: "clang", args: ["--version"] }]))[0].code === 0;
    configs = configurations(ctx, hasClang);
    const cases = collectAvoFiles(path.join(repoRoot, "tests", "run")).map((file) => ({ file, isTest: false }));
    for (const file of collectAvoFiles(path.join(ctx.testsRoot, "pass"))) {
      const text = readFileSync(file, "utf8");
      if (/^\s*test\s+"/m.test(text)) cases.push({ file, isTest: true });
      if (/^\s*(pub\s+)?(async\s+)?fn\s+main\b/m.test(text)) cases.push({ file, isTest: false, long: true });
    }
    for (const file of collectAvoFiles(path.join(ctx.testsRoot, "fail_runtime"))) cases.push({ file, isTest: true });
    cases.forEach((c, i) => {
      c.label = `${path.relative(repoRoot, c.file).replace(/^.*[\\/]ui[\\/]/, "")}${c.isTest ? " [tests]" : ""}`;
      c.c = path.join(dir, `p${i}.c`);
      c.exe = (config) => path.join(dir, `p${i}-${config.name}${ctx.targetLinux ? "" : ".exe"}`);
    });
    const mode = (c) => (c.isTest ? ["--test"] : []);
    const runtime = path.join(repoRoot, "runtime");
    const sources = readdirSync(runtime).filter((f) => f.endsWith(".c"));
    const object = (config, f) => toTargetPath(ctx, path.join(dir, `${f}-${config.name}.o`));
    const include = `-I${toTargetPath(ctx, runtime)}`;

    const short = cases.filter((c) => !c.long);
    const [emitted, interpreted, objects] = await Promise.all([
      runBatch(ctx, cases.map((c) => ({ bin: ctx.targetAvo, args: ["build", ...mode(c), toTargetPath(ctx, c.file), "--emit-c", toTargetPath(ctx, c.c)], timeoutMs: 60000 }))),
      runBatch(ctx, short.map((c) => ({ bin: ctx.targetAvo, args: ["interp", "--rc", ...mode(c), toTargetPath(ctx, c.file)], timeoutMs: 120000 }))),
      runBatch(ctx, configs.flatMap((config) => sources.map((f) => ({ bin: config.cc, args: [...FLAGS, ...config.flags, "-c", toTargetPath(ctx, path.join(runtime, f)), "-o", object(config, f)], timeoutMs: 120000 })))),
    ]);
    for (const r of objects) if (r.code !== 0) failures.push(`runtime does not compile: ${r.stderr.slice(0, 500)}`);
    if (failures.length) throw new Error("the runtime does not compile");
    short.forEach((c, i) => {
      c.interp = interpreted[i];
      c.long = /Step limit \(\d+\) exceeded|error\[E4017\]: MIR interpreter does not support/.test(c.interp.stderr);
    });
    const ours = path.join(repoRoot, "tests", "run") + path.sep;
    // The suite holds a program that pinned rejects as well; compare-check.mjs compares the diagnostics.
    const invalid = cases.filter((c, i) => emitted[i].code === 1 && !c.file.startsWith(ours));
    const verdicts = await runBatch(ctx, invalid.map((c) => ({ bin: ctx.targetAvocet, args: ["check", toTargetPath(ctx, c.file)], timeoutMs: 60000 })));
    const rejected = new Set(invalid.filter((c, i) => verdicts[i].code === 1));
    cases.forEach((c, i) => {
      const r = emitted[i];
      if (rejected.has(c)) { counts.rejected++; return; }
      const known = r.code === 1 && /^error\[E4017\]/m.test(r.stderr) && !/^internal compiler error/m.test(r.stderr);
      if (r.code === 0) programs.push(c);
      else if (known && !c.file.startsWith(ours)) counts.unsupported++;
      else failures.push(`${c.label}: not translated: ${r.stderr.slice(0, 300)}`);
    });

    const jobs = programs.flatMap((c) => configs.map((config) => ({ c, config, exe: toTargetPath(ctx, c.exe(config)) })));
    const long = programs.filter((c) => c.long);
    const [compiled, pinned] = await Promise.all([
      runBatch(ctx, jobs.map((j) => ({
        bin: j.config.cc,
        args: [...FLAGS, ...j.config.flags, include, toTargetPath(ctx, j.c.c), ...sources.map((f) => object(j.config, f)), "-lm", "-o", j.exe],
        timeoutMs: 120000,
      }))),
      runBatch(ctx, long.map((c) => ({ bin: ctx.targetAvocet, args: [c.isTest ? "test" : "run", toTargetPath(ctx, c.file)], timeoutMs: 120000 }))),
    ]);
    long.forEach((c, i) => { c.pinned = pinned[i]; });
    const ready = jobs.filter((j, i) => {
      if (compiled[i].code !== 0) failures.push(`${j.c.label} [${j.config.name}]: does not compile: ${compiled[i].stderr.slice(0, 400)}`);
      return compiled[i].code === 0;
    });
    // Programs that use files in the temporary folder run once per configuration at the same time.
    for (const config of configs) mkdirSync(path.join(dir, config.name));
    const command = (j) => {
      const temp = toTargetPath(ctx, path.join(dir, j.config.name));
      return ctx.targetLinux ? { bin: "env", args: [`TMPDIR=${temp}`, j.exe] } : { bin: j.exe, args: [] };
    };
    const results = await runBatch(ctx, ready.map((j) => ({ ...command(j), timeoutMs: 60000 })));
    ready.forEach((j, i) => {
      const { c } = j;
      const difference = c.pinned ? differenceFromPinned(results[i], c.pinned, c.isTest) : differenceFromInterpreter(results[i], c.interp);
      if (difference) failures.push(`${c.label} [${j.config.name}]: ${difference}`);
      else if (c.pinned) counts.pinned++;
      else counts.interpreter++;
    });
  } catch (err) {
    failures.push(err.stack || String(err));
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
  for (const f of failures) console.log(`FAIL ${f}`);
  console.log(`SUMMARY: ${failures.length ? "FAIL" : "PASS"} compare-native (${programs.length} programs x ${configs.map((c) => c.name).join("/")}, equal to interpreter=${counts.interpreter}, equal to pinned=${counts.pinned}, unsupported(E4017)=${counts.unsupported}, rejected as pinned=${counts.rejected}, failures=${failures.length}, ${Date.now() - start} ms)`);
  process.exitCode = failures.length ? 1 : 0;
}

main();
