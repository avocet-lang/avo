#!/usr/bin/env node
// Translates every program of the pinned repository outside tests/ui, which compare-native.mjs covers, and the ones with a C
// library, which test-ffi.mjs covers, and compares output,
// exit code and test results with pinned avocet. Every program is translated twice, because the same input must give the
// same C text. The flags are those of `avo build`, but the runtime is compiled only once.
// usage: compare-programs.mjs [--no-build] [--linux] [--jobs n] [--list]
import { existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync } from "node:fs";
import path from "node:path";
import { collectAvoFiles, compareTestCase, createContext, isPureE4017, normLf, parseCommonArgs, repoRoot, runBatch, toTargetPath } from "./lib.mjs";

const FLAGS = ["-std=c11", "-O2", "-ffp-contract=off", "-fno-strict-aliasing"];

// A benchmark prints how long it took.
const output = (r) => normLf(r.stdout).replace(/\belapsed=\S+/g, "elapsed=");

async function main() {
  const start = Date.now();
  const ctx = await createContext(parseCommonArgs(process.argv));
  const root = path.dirname(path.dirname(ctx.testsRoot));
  const base = path.join(repoRoot, ".avocet", "tmp");
  mkdirSync(base, { recursive: true });
  const dir = mkdtempSync(path.join(base, "programs-"));
  const failures = [];
  const unsupported = [];
  const count = { files: 0, rejected: 0, tests: 0, mains: 0 };
  try {
    const cases = [];
    for (const file of [...collectAvoFiles(path.join(root, "tests")), ...collectAvoFiles(path.join(root, "examples"))]) {
      if (file.startsWith(ctx.testsRoot + path.sep) || /^ffi_(data|callbacks)$/.test(path.basename(path.dirname(file)))) continue;
      const text = readFileSync(file, "utf8");
      const label = path.relative(root, file);
      count.files++;
      if (/^\s*test\s+"/m.test(text)) cases.push({ file, label: `${label} [tests]`, isTest: true });
      // A file without tests and without `main` is a module of another program; its translation is still compared.
      if (/^\s*(pub\s+)?(async\s+)?fn\s+main\b/m.test(text)) cases.push({ file, label, isTest: false });
    }
    cases.forEach((c, i) => { c.name = `p${i}`; });
    const at = (name) => toTargetPath(ctx, path.join(dir, name));
    const exe = ctx.targetLinux ? "" : ".exe";
    const mode = (c) => (c.isTest ? ["--test"] : []);
    const [first, second] = await Promise.all(["a", "b"].map((n) => runBatch(ctx, cases.map((c) => ({
      bin: ctx.targetAvo, args: ["build", ...mode(c), toTargetPath(ctx, c.file), "--emit-c", at(`${c.name}-${n}.c`)], timeoutMs: 60000,
    })))));
    cases.forEach((c, i) => {
      c.emitted = first[i];
      if (first[i].code !== second[i].code || first[i].stderr !== second[i].stderr) failures.push(`${c.label}: two translations report differently`);
      else if (first[i].code === 0 && readFileSync(path.join(dir, `${c.name}-a.c`), "utf8") !== readFileSync(path.join(dir, `${c.name}-b.c`), "utf8")) failures.push(`${c.label}: two translations differ`);
    });

    const rejected = cases.filter((c) => c.emitted.code !== 0);
    const verdicts = await runBatch(ctx, rejected.map((c) => ({ bin: ctx.targetAvocet, args: ["check", toTargetPath(ctx, c.file)], timeoutMs: 60000 })));
    rejected.forEach((c, i) => {
      if (existsSync(path.join(dir, `${c.name}-a.c`))) failures.push(`${c.label}: a rejected program left an output file`);
      if (isPureE4017(c.emitted)) {
        const reason = /^error\[E4017\]: (.*)$/m.exec(c.emitted.stderr)[1];
        unsupported.push(`${c.label}: ${reason}`);
      } else if (verdicts[i].code === 1 && !/^internal compiler error/m.test(c.emitted.stderr)) count.rejected++;
      else failures.push(`${c.label}: not translated, but pinned accepts it: ${c.emitted.stderr.slice(0, 400)}`);
    });

    const programs = cases.filter((c) => c.emitted.code === 0);
    const runtime = path.join(repoRoot, "runtime");
    const include = `-I${toTargetPath(ctx, runtime)}`;
    const sources = readdirSync(runtime).filter((f) => f.endsWith(".c"));
    for (const r of await runBatch(ctx, sources.map((f) => ({ bin: "gcc", args: [...FLAGS, include, "-c", toTargetPath(ctx, path.join(runtime, f)), "-o", at(`${f}.o`)], timeoutMs: 120000 })))) {
      if (r.code !== 0) throw new Error(`the runtime does not compile: ${r.stderr.slice(0, 800)}`);
    }
    const [built, pinned] = await Promise.all([
      runBatch(ctx, programs.map((c) => ({ bin: "gcc", args: [...FLAGS, include, at(`${c.name}-a.c`), ...sources.map((f) => at(`${f}.o`)), "-lm", "-o", at(`${c.name}${exe}`)], timeoutMs: 120000 }))),
      runBatch(ctx, programs.map((c) => ({ bin: ctx.targetAvocet, args: [c.isTest ? "test" : "run", toTargetPath(ctx, c.file)], timeoutMs: 120000 }))),
    ]);
    const ran = await runBatch(ctx, programs.map((c) => ({ bin: at(`${c.name}${exe}`), args: [], timeoutMs: 120000 })));
    programs.forEach((c, i) => {
      if (built[i].code !== 0) { failures.push(`${c.label}: does not build: ${built[i].stderr.slice(0, 400)}`); return; }
      const [ours, theirs] = [ran[i], pinned[i]];
      if (c.isTest) {
        const difference = compareTestCase(ours, theirs);
        if (difference) failures.push(`${c.label}: ${difference}`); else count.tests++;
      } else if (ours.code !== theirs.code) failures.push(`${c.label}: exit ${ours.code}, pinned ${theirs.code}: ${ours.stderr.slice(0, 300)} | ${theirs.stderr.slice(0, 300)}`);
      else if (output(ours) !== output(theirs)) {
        const [a, b] = [ours, theirs].map((r) => output(r).split("\n"));
        const line = a.findIndex((l, k) => l !== b[k]);
        failures.push(`${c.label}: line ${line + 1} is ${JSON.stringify((a[line] ?? "").slice(0, 150))}, pinned ${JSON.stringify((b[line] ?? "").slice(0, 150))}`);
      } else count.mains++;
    });
  } catch (err) {
    failures.push(err.stack || String(err));
  } finally {
    rmSync(dir, { recursive: true, force: true });
    if (process.argv.includes("--list")) for (const u of unsupported) console.log(`E4017 ${u}`);
    for (const f of failures) console.log(`FAIL ${f}`);
    console.log(`SUMMARY: ${failures.length ? "FAIL" : "PASS"} compare-programs (files=${count.files}, equal test files=${count.tests}, equal programs=${count.mains}, unsupported(E4017)=${unsupported.length}, rejected as pinned=${count.rejected}, failures=${failures.length}, ${Date.now() - start} ms)`);
    process.exitCode = failures.length ? 1 : 0;
  }
}

main();
