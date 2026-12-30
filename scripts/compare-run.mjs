#!/usr/bin/env node
// Compares `avo interp` against pinned `avocet run` on tests/run/*.avo, and compares
// `avo interp --test` against pinned `avocet test` on inline test files under tests/ui/pass and tests/ui/fail_runtime.
// Enforces tests/run/expected-differences.json: fails on any unlisted mismatch or stale entry.

import { existsSync, readFileSync } from "node:fs";
import path from "node:path";
import {
  collectAvoFiles,
  compareTestCase,
  createContext,
  isPureE4017,
  normLf,
  parseAvoDiagnostics,
  parseCommonArgs,
  repoRoot,
  runBatch,
  toTargetPath,
} from "./lib.mjs";

function parseAvoTrap(stderr) {
  const diags = parseAvoDiagnostics(stderr);
  if (diags.length === 0) return null;
  const d = diags[0];
  return { code: d.code, line: d.line, col: d.col_start };
}

function parsePinnedTrap(stderr) {
  const text = normLf(stderr);
  // Dynamic E3023 format: `E3023 index_out_of_bounds at 1:45 (index=5, len=2)`
  const mOob = /\b(E30\d\d)\s+[^\r\n]*?\bat\s+(\d+):(\d+)/.exec(text);
  if (mOob) {
    return { code: mOob[1], line: Number.parseInt(mOob[2], 10), col: Number.parseInt(mOob[3], 10) };
  }
  // Structured diagnostic format (e.g. from `avocet test` or static trap):
  const mDiag = /^error\[(E30\d\d)\]:[^\r\n]*\n\s*-->\s*.*?:(\d+):(\d+)/m.exec(text);
  if (mDiag) {
    return { code: mDiag[1], line: Number.parseInt(mDiag[2], 10), col: Number.parseInt(mDiag[3], 10) };
  }
  // Runtime error line with explicit code: `avocet runtime error: E3020: ...` or `E3023 index_out_of_bounds (index=5, len=2)`
  const mCode = /(?:avocet runtime error:\s*|^)(E30\d\d)\b/m.exec(text);
  if (mCode) {
    return { code: mCode[1], line: null, col: null };
  }
  // Assertion / zero-step runtime error without explicit code maps to E3099.
  if (/avocet runtime error:\s*contract or assertion failed\b/.test(text)) {
    return { code: "E3099", line: null, col: null };
  }
  return null;
}

function compareRunCase(avoRes, refRes) {
  if (/^internal compiler error:/m.test(avoRes.stderr)) {
    return `avo internal compiler error: ${avoRes.stderr.trim().slice(0, 200)}`;
  }
  if (avoRes.code === 1 && /^error\[E[1246]\d\d\d\]:/m.test(avoRes.stderr)) {
    return `avo failed to compile/lower tests/run case: ${avoRes.stderr.trim().slice(0, 200).replace(/\s+/g, " ")}`;
  }
  if (refRes.code === 124 || refRes.code >= 128) {
    return `pinned did not finish normally (exit=${refRes.code})`;
  }
  if (avoRes.code !== refRes.code) {
    return `exit code mismatch: avo=${avoRes.code} pinned=${refRes.code} (avo_err=${avoRes.stderr.trim().slice(0, 160).replace(/\s+/g, " ")} | pinned_err=${refRes.stderr.trim().slice(0, 160).replace(/\s+/g, " ")})`;
  }
  const avoOut = normLf(avoRes.stdout);
  const refOut = normLf(refRes.stdout);
  if (avoOut !== refOut) {
    return `stdout mismatch: avo=${JSON.stringify(avoOut.slice(0, 160))} pinned=${JSON.stringify(refOut.slice(0, 160))}`;
  }
  if (avoRes.code === 101) {
    const avoTrap = parseAvoTrap(avoRes.stderr);
    const refTrap = parsePinnedTrap(refRes.stderr);
    if (!avoTrap) {
      return `avo trap missing code/span: ${avoRes.stderr.trim().slice(0, 200)}`;
    }
    if (!refTrap) {
      return `could not parse pinned trap: ${refRes.stderr.trim().slice(0, 200)}`;
    }
    if (avoTrap.code !== refTrap.code) {
      return `trap code mismatch: avo=${avoTrap.code} pinned=${refTrap.code}`;
    }
    if (refTrap.line !== null && (avoTrap.line !== refTrap.line || (refTrap.col !== null && avoTrap.col !== refTrap.col))) {
      return `trap location mismatch: avo=${avoTrap.code}@${avoTrap.line}:${avoTrap.col} pinned=${refTrap.code}@${refTrap.line}:${refTrap.col}`;
    }
  }
  return "";
}

async function main() {
  const ctx = await createContext(parseCommonArgs(process.argv));
  const start = Date.now();

  const runDir = path.join(repoRoot, "tests", "run");
  const expectedPath = path.join(runDir, "expected-differences.json");
  const expectedData = existsSync(expectedPath)
    ? JSON.parse(readFileSync(expectedPath, "utf8"))
    : { run_known_mismatches: {}, pass_test_known_mismatches: {} };
  const runKnown = expectedData.run_known_mismatches || {};
  const passKnown = expectedData.pass_test_known_mismatches || {};

  const runFiles = collectAvoFiles(runDir);
  const passDir = path.join(ctx.testsRoot, "pass");
  const passTestFiles = collectAvoFiles(passDir).filter((f) =>
    /^\s*test\s+"/m.test(readFileSync(f, "utf8")),
  );

  // Every test of these suites ends in a trap; both compilers must report the same codes in the same order.
  const trapFiles = [...collectAvoFiles(path.join(ctx.testsRoot, "fail_runtime")), ...collectAvoFiles(path.join(repoRoot, "tests", "traps"))];

  const errors = [];
  if (trapFiles.length === 0) errors.push("pinned tests/ui/fail_runtime suite is empty");
  if (runFiles.length === 0) errors.push("tests/run suite is empty");
  if (passTestFiles.length === 0) errors.push("pinned tests/ui/pass inline test suite is empty");

  // Batch 1: run tests/run/*.avo on BOTH avo interp --rc (RC-checked mode) and pinned avocet run,
  // AND run tests/ui/pass inline test files on avo interp --rc --test.
  const runAvoSpecs = runFiles.map((file) => ({
    bin: ctx.targetAvo,
    args: ["interp", "--rc", toTargetPath(ctx, file)],
    captureStdout: true,
    timeoutMs: 120000,
  }));
  const runRefSpecs = runFiles.map((file) => ({
    bin: ctx.targetAvocet,
    args: ["run", toTargetPath(ctx, file)],
    captureStdout: true,
    timeoutMs: 120000,
  }));
  const passAvoSpecs = passTestFiles.map((file) => ({
    bin: ctx.targetAvo,
    args: ["interp", "--rc", "--test", toTargetPath(ctx, file)],
    captureStdout: true,
    timeoutMs: 120000,
  }));

  const trapSpecs = trapFiles.flatMap((file) => [
    { bin: ctx.targetAvo, args: ["interp", "--rc", "--test", toTargetPath(ctx, file)], captureStdout: true, timeoutMs: 120000 },
    { bin: ctx.targetAvocet, args: ["test", toTargetPath(ctx, file)], captureStdout: true, timeoutMs: 30000 },
  ]);

  const batch1 = await runBatch(ctx, [...runAvoSpecs, ...runRefSpecs, ...passAvoSpecs, ...trapSpecs]);
  const runAvoRes = batch1.slice(0, runFiles.length);
  const runRefRes = batch1.slice(runFiles.length, runFiles.length * 2);
  const passAvoRes = batch1.slice(runFiles.length * 2, runFiles.length * 2 + passTestFiles.length);
  const trapRes = batch1.slice(runFiles.length * 2 + passTestFiles.length);
  const trapCodes = (r) => (normLf(r.stderr + r.stdout).match(/^error\[E\d+\]/gm) || []).join();
  let trapMatches = 0;
  trapFiles.forEach((file, i) => {
    const [avoRes, refRes] = [trapRes[i * 2], trapRes[i * 2 + 1]];
    const diff = compareTestCase(avoRes, refRes) || (trapCodes(avoRes) === trapCodes(refRes) && trapCodes(refRes) ? "" : `avo=${trapCodes(avoRes)} pinned=${trapCodes(refRes)}`);
    if (diff) errors.push(`FAIL traps/${path.basename(file)}: ${diff}`);
    else trapMatches++;
  });

  // Judge tests/run/*.avo
  const runCounts = { match: 0, knownMismatch: 0, mismatch: 0, nativeOnly: 0 };
  const seenRunKnown = new Set();
  for (let i = 0; i < runFiles.length; i++) {
    const label = `run/${path.relative(runDir, runFiles[i]).replace(/\\/g, "/")}`;
    const diff = compareRunCase(runAvoRes[i], runRefRes[i]);
    if (isPureE4017(runAvoRes[i]) && /MIR interpreter does not support/.test(runAvoRes[i].stderr)) {
      // compare-native.mjs compares the translated program with pinned.
      runCounts.nativeOnly++;
    } else if (!diff) {
      runCounts.match++;
      if (Object.hasOwn(runKnown, label)) {
        errors.push(`STALE ${label}: recorded in run_known_mismatches but now matches pinned`);
      }
    } else if (Object.hasOwn(runKnown, label)) {
      seenRunKnown.add(label);
      runCounts.knownMismatch++;
      // A program that differs on purpose still has one correct output.
      const { avo_stdout: expected, avo_exit: exit = 0, avo_trap: trap = "" } = runKnown[label];
      if (runAvoRes[i].code !== exit || normLf(runAvoRes[i].stdout) !== expected || !runAvoRes[i].stderr.startsWith(trap)) {
        errors.push(`FAIL ${label}: known mismatch, but avo printed ${JSON.stringify(normLf(runAvoRes[i].stdout).slice(0, 300))}`);
      }
    } else {
      runCounts.mismatch++;
      errors.push(`FAIL ${label}: ${diff}`);
    }
  }
  for (const key of Object.keys(runKnown)) {
    if (!seenRunKnown.has(key) && !runFiles.some((f) => `run/${path.relative(runDir, f).replace(/\\/g, "/")}` === key)) {
      errors.push(`STALE ${key}: does not match any tests/run file`);
    }
  }

  // Classify tests/ui/pass inline test files; run pinned `avocet test` on all non-E4017 files.
  const passCounts = { match: 0, unsupported: 0, knownMismatch: 0, mismatch: 0 };
  const runnablePass = [];
  for (let i = 0; i < passTestFiles.length; i++) {
    const file = passTestFiles[i];
    const label = `pass/${path.relative(passDir, file).replace(/\\/g, "/")}`;
    const avoRes = passAvoRes[i];
    if (isPureE4017(avoRes)) {
      passCounts.unsupported++;
      if (Object.hasOwn(passKnown, label)) {
        errors.push(`STALE ${label}: recorded in pass_test_known_mismatches but is now E4017 unsupported`);
      }
    } else {
      runnablePass.push({ file, label, avoRes });
    }
  }

  const passRefRes = await runBatch(
    ctx,
    runnablePass.map(({ file }) => ({
      bin: ctx.targetAvocet,
      args: ["test", toTargetPath(ctx, file)],
      captureStdout: true,
      timeoutMs: 30000,
    })),
  );

  const seenPassKnown = new Set();
  for (let i = 0; i < runnablePass.length; i++) {
    const { label, avoRes } = runnablePass[i];
    const refRes = passRefRes[i];
    const diff = compareTestCase(avoRes, refRes);
    if (!diff) {
      passCounts.match++;
      if (Object.hasOwn(passKnown, label)) {
        errors.push(`STALE ${label}: recorded in pass_test_known_mismatches but now matches pinned`);
      }
    } else if (Object.hasOwn(passKnown, label)) {
      seenPassKnown.add(label);
      passCounts.knownMismatch++;
    } else {
      passCounts.mismatch++;
      errors.push(`FAIL ${label}: ${diff}`);
    }
  }
  for (const key of Object.keys(passKnown)) {
    if (!seenPassKnown.has(key) && !passTestFiles.some((f) => `pass/${path.relative(passDir, f).replace(/\\/g, "/")}` === key)) {
      errors.push(`STALE ${key}: does not match any tests/ui/pass test file`);
    }
  }

  const elapsed = Date.now() - start;
  console.log(`mode: ${ctx.useWsl ? "wsl-linux" : ctx.targetLinux ? "native-linux" : "windows"}; jobs=${ctx.jobs}`);
  console.log(`tests/run: match=${runCounts.match}/${runFiles.length}, known_mismatch=${runCounts.knownMismatch}, mismatch=${runCounts.mismatch}`);
  console.log(`tests/ui/pass inline tests: match=${passCounts.match}/${passTestFiles.length}, unsupported(E4017)=${passCounts.unsupported}, known_mismatch=${passCounts.knownMismatch}, mismatch=${passCounts.mismatch}`);
  console.log(`trap suites: match=${trapMatches}/${trapFiles.length}`);
  for (const err of errors) console.log(err);
  const ok = errors.length === 0;
  console.log(
    `SUMMARY: ${ok ? "PASS" : "FAIL"} compare-run (run=${runCounts.match}/${runFiles.length}, native_only=${runCounts.nativeOnly}, pass_match=${passCounts.match}, pass_unsupported=${passCounts.unsupported}, trap_match=${trapMatches}/${trapFiles.length}, known_mismatch=${runCounts.knownMismatch + passCounts.knownMismatch}, mismatch=${runCounts.mismatch + passCounts.mismatch}, errors=${errors.length}, ${elapsed} ms)`,
  );
  if (!ok) process.exitCode = 1;
}

main().catch((e) => {
  console.error(e.stack || String(e));
  console.log("SUMMARY: FAIL compare-run (setup error)");
  process.exitCode = 2;
});
