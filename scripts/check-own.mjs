#!/usr/bin/env node
// Week 11 Ownership (L6) verification suite:
// 1. Golden `avo own` MIR fixtures in tests/own/*.avo (determinism + exact `.own.mir` match).
// 2. Full `avo own` sweep over tests/run, tests/ui/pass, tests/ui/modules, and src/main.avo
//    (determinism, zero ICEs, nonzero move/borrow/copy marking).
// 3. Exact before/after interpreter equivalence (`avo interp` vs `avo interp --own`) across
//    every tests/run/*.avo and every lowered tests/ui/pass/*.avo inline test suite.
//
// usage: check-own.mjs [--no-build] [--linux] [--jobs n]

import { existsSync, readFileSync, readdirSync } from "node:fs";
import path from "node:path";
import {
  collectAvoFiles,
  createContext,
  diagFileLineColKey,
  parseAvoDiagnostics,
  parsePinnedDiagnostics,
  parseCommonArgs,
  repoRoot,
  runBatch,
  toTargetPath,
} from "./lib.mjs";

function normLf(s) {
  return String(s || "").replace(/\r\n/g, "\n");
}

// A program that compiles may still print warnings; anything else on stderr is a failure.
function onlyWarnings(stderr) {
  const headers = normLf(stderr).split("\n").filter((line) => /^(?:error|warning|internal)\b/.test(line));
  return !normLf(stderr).trim() || (headers.length > 0 && headers.every((line) => /^warning\[W\d+\]:/.test(line)));
}

function collectGolden(dir) {
  if (!existsSync(dir)) return [];
  return readdirSync(dir, { withFileTypes: true }).flatMap((entry) => {
    const file = path.join(dir, entry.name);
    return entry.isDirectory()
      ? collectGolden(file)
      : entry.isFile() && entry.name.endsWith(".own.mir")
        ? [file]
        : [];
  });
}

function moduleEntries(dir) {
  const files = collectAvoFiles(dir);
  const imported = new Set();
  for (const file of files) {
    const text = readFileSync(file, "utf8");
    const re = /^\s*use\s+([A-Za-z_]\w*(?:\.[A-Za-z_]\w*)*)/gm;
    for (const match of text.matchAll(re)) {
      const parts = match[1].split(".");
      if (["std", "c", "py"].includes(parts[0])) continue;
      imported.add(path.resolve(dir, ...parts) + ".avo");
    }
  }
  return files.filter((file) => !imported.has(path.resolve(file)));
}

function isPureE4017(res) {
  if (res.code !== 1 || res.stdout) return false;
  if (/^internal compiler error:/m.test(res.stderr)) return false;
  const diags = parseAvoDiagnostics(res.stderr);
  const headers = [...res.stderr.matchAll(/^(?:error|warning)\[[EW]\d+\]:/gm)].length;
  return diags.length > 0 && headers === diags.length && diags.every((d) => d.severity === "error" && d.code === "E4017");
}

async function main() {
  const ctx = await createContext(parseCommonArgs(process.argv));
  const start = Date.now();
  const errors = [];

  // 1. Golden fixtures under tests/own/
  const ownDir = path.join(repoRoot, "tests", "own");
  const ownFixtures = collectAvoFiles(ownDir);
  const golden = [];
  for (const file of ownFixtures) {
    const name = path.relative(ownDir, file).replace(/\\/g, "/");
    const goldenFile = file.slice(0, -4) + ".own.mir";
    if (!existsSync(goldenFile)) {
      errors.push(`${name}: missing golden file ${path.basename(goldenFile)}`);
    } else {
      golden.push({ file, name, goldenFile });
    }
  }
  const ownNames = new Set(ownFixtures.map((f) => path.relative(ownDir, f).replace(/\\/g, "/")));
  for (const gf of collectGolden(ownDir)) {
    const src = gf.slice(0, -8) + ".avo";
    if (!ownNames.has(path.relative(ownDir, src).replace(/\\/g, "/"))) {
      errors.push(`${path.relative(ownDir, gf)}: stale golden`);
    }
  }
  if (!golden.length) errors.push("tests/own golden suite is empty");

  // 2. Collect tests/run, tests/ui/pass, tests/ui/modules, src/main.avo
  const runDir = path.join(repoRoot, "tests", "run");
  const runFiles = collectAvoFiles(runDir);
  const passDir = path.join(ctx.testsRoot, "pass");
  const modulesDir = path.join(ctx.testsRoot, "modules");
  const passFiles = collectAvoFiles(passDir);
  const moduleFiles = moduleEntries(modulesDir);
  const selfMain = path.join(repoRoot, "src", "main.avo");

  const ownSpec = (file) => ({
    bin: ctx.targetAvo,
    args: ["own", toTargetPath(ctx, file)],
    captureStdout: true,
    timeoutMs: 30000,
  });
  const rcSpec = (file) => ({
    bin: ctx.targetAvo,
    args: ["rc", toTargetPath(ctx, file)],
    captureStdout: true,
    timeoutMs: 30000,
  });
  const interpSpec = (file, extra) => ({
    bin: ctx.targetAvo,
    args: ["interp", ...extra, toTargetPath(ctx, file)],
    captureStdout: true,
    timeoutMs: 120000, // some programs run a million iterations
  });

  // Batch 1: golden (2x each) + tests/run (2x own + 2x rc + before/after/rc interp) + pass/modules/self (1x own)
  const sweepOwn = [
    ...passFiles.map((file) => ({ file, label: `pass/${path.relative(passDir, file).replace(/\\/g, "/")}`, isPass: true })),
    ...moduleFiles.map((file) => ({ file, label: `modules/${path.relative(modulesDir, file).replace(/\\/g, "/")}`, isPass: false })),
    { file: selfMain, label: "src/main.avo", isPass: false },
  ];

  const batch1Specs = [
    ...golden.flatMap(({ file }) => [ownSpec(file), ownSpec(file)]),
    ...runFiles.flatMap((file) => [
      ownSpec(file),
      ownSpec(file),
      rcSpec(file),
      rcSpec(file),
      interpSpec(file, []),
      interpSpec(file, ["--own"]),
      interpSpec(file, ["--rc"]),
    ]),
    ...sweepOwn.map(({ file }) => ownSpec(file)),
  ];
  const batch1 = await runBatch(ctx, batch1Specs);

  let at = 0;
  let totalMoves = 0;
  let totalBorrows = 0;
  let totalCopies = 0;
  let totalSkipCow = 0;
  let totalCheckCow = 0;
  let totalDups = 0;
  let totalDrops = 0;
  let totalMakeUniques = 0;

  for (const item of golden) {
    const first = batch1[at++];
    const second = batch1[at++];
    const want = normLf(readFileSync(item.goldenFile, "utf8"));
    const out1 = normLf(first.stdout);
    const out2 = normLf(second.stdout);
    if (first.code !== 0 || second.code !== 0 || first.stderr || second.stderr) {
      errors.push(`golden ${item.name}: failed to run avo own: ${first.stderr.slice(0, 400)}`);
    } else if (out1 !== out2) {
      errors.push(`golden ${item.name}: repeated avo own dumps differ`);
    } else if (out1 !== want) {
      errors.push(`golden ${item.name}: dump differs from ${path.basename(item.goldenFile)}`);
    }
  }

  let runMatched = 0;
  for (const file of runFiles) {
    const rel = path.relative(repoRoot, file).replace(/\\/g, "/");
    const own1 = batch1[at++];
    const own2 = batch1[at++];
    const rc1 = batch1[at++];
    const rc2 = batch1[at++];
    const rb = batch1[at++];
    const ra = batch1[at++];
    const rr = batch1[at++];
    const out1 = normLf(own1.stdout);
    const out2 = normLf(own2.stdout);
    const rcOut1 = normLf(rc1.stdout);
    const rcOut2 = normLf(rc2.stdout);
    if (own1.code !== 0 || own2.code !== 0 || !onlyWarnings(own1.stderr) || !onlyWarnings(own2.stderr)) {
      errors.push(`${rel}: avo own failed (code=${own1.code}): ${own1.stderr.slice(0, 400)}`);
      continue;
    }
    if (out1 !== out2) {
      errors.push(`${rel}: avo own dump is non-deterministic`);
      continue;
    }
    if (rc1.code !== 0 || rc2.code !== 0 || !onlyWarnings(rc1.stderr) || !onlyWarnings(rc2.stderr)) {
      errors.push(`${rel}: avo rc failed (code=${rc1.code}): ${rc1.stderr.slice(0, 400)}`);
      continue;
    }
    if (rcOut1 !== rcOut2) {
      errors.push(`${rel}: avo rc dump is non-deterministic`);
      continue;
    }
    totalMoves += (out1.match(/move\(/g) || []).length;
    totalBorrows += (out1.match(/borrow\(/g) || []).length;
    totalCopies += (out1.match(/copy\(/g) || []).length;
    totalSkipCow += (out1.match(/cow=skip-root-cow/g) || []).length;
    totalCheckCow += (out1.match(/cow=check-cow-path/g) || []).length;
    totalDups += (rcOut1.match(/^\s+dup /gm) || []).length;
    totalDrops += (rcOut1.match(/^\s+drop /gm) || []).length;
    totalMakeUniques += (rcOut1.match(/^\s+make_unique /gm) || []).length;
    if ([null, 124, 137].includes(rb.code) || [null, 124, 137].includes(ra.code) || rb.code !== ra.code || normLf(rb.stdout) !== normLf(ra.stdout) || normLf(rb.stderr) !== normLf(ra.stderr)) {
      errors.push(
        `${rel}: interp before/after --own mismatch (code=${rb.code} vs ${ra.code}, stdout=${JSON.stringify(normLf(rb.stdout).slice(0, 120))} vs ${JSON.stringify(normLf(ra.stdout).slice(0, 120))})`
      );
      continue;
    }
    if ([null, 124, 137].includes(rr.code) || rb.code !== rr.code || normLf(rb.stdout) !== normLf(rr.stdout) || normLf(rb.stderr) !== normLf(rr.stderr)) {
      errors.push(
        `${rel}: interp before/after --rc mismatch (code=${rb.code} vs ${rr.code}, err=${rr.stderr.slice(0, 200)})`
      );
      continue;
    }
    runMatched++;
  }

  const loweredSweep = [];
  let sweepUnsupported = 0;
  let sweepRejected = 0;
  const rejected = [];
  for (const item of sweepOwn) {
    const res = batch1[at++];
    if (/^internal compiler error:/m.test(res.stderr)) {
      errors.push(`${item.label}: internal compiler error: ${res.stderr.slice(0, 400)}`);
    } else if (res.code === 0 && onlyWarnings(res.stderr) && (normLf(res.stdout) === "\n" || res.stdout.startsWith("body #"))) {
      loweredSweep.push({ item, firstOut: normLf(res.stdout) });
    } else if (isPureE4017(res)) {
      sweepUnsupported++;
    } else if (res.code === 1 && !res.stdout && parseAvoDiagnostics(res.stderr).length > 0 &&
               parseAvoDiagnostics(res.stderr).length === [...res.stderr.matchAll(/^(?:error|warning)\[[EW]\d+\]:/gm)].length) {
      rejected.push({ item, res });
    } else {
      errors.push(`${item.label}: unexpected avo own result (exit=${res.code}): ${res.stderr.slice(0, 400)}`);
    }
  }

  // Batch 2: determinism check for lowered sweep (`own` + `rc`) + before/after/rc `interp --test` on lowered pass files
  const passInterpCandidates = loweredSweep.filter(({ item }) => item.isPass);
  const batch2Specs = [
    ...rejected.map(({ item }) => ({ bin: ctx.targetAvocet, args: ["check", "--error-format", "ai-json", toTargetPath(ctx, item.file)], captureStdout: true, timeoutMs: 30000 })),
    ...loweredSweep.flatMap(({ item }) => [ownSpec(item.file), rcSpec(item.file), rcSpec(item.file)]),
    ...passInterpCandidates.flatMap(({ item }) => [
      interpSpec(item.file, ["--test"]),
      interpSpec(item.file, ["--own", "--test"]),
      interpSpec(item.file, ["--rc", "--test"]),
    ]),
  ];
  const batch2 = await runBatch(ctx, batch2Specs);
  let at2 = 0;
  const differences = JSON.parse(readFileSync(path.join(repoRoot, "tests", "check", "expected-differences.json"), "utf8")).ui_known_mismatches || {};
  for (const { item, res } of rejected) {
    const ref = batch2[at2++];
    let refDiags = [];
    let valid = ref.code === 1;
    try {
      const raw = (ref.stdout || ref.stderr).trim();
      if (!Array.isArray(JSON.parse(raw).diagnostics)) valid = false;
      else refDiags = parsePinnedDiagnostics(raw);
    } catch { valid = false; }
    const actual = parseAvoDiagnostics(res.stderr).map(diagFileLineColKey);
    const reference = refDiags.map(diagFileLineColKey);
    const spec = differences[item.label] || {};
    for (const key of spec.extra_avo || []) {
      const index = actual.indexOf(key);
      if (index < 0 || reference.includes(key)) valid = false; else actual.splice(index, 1);
    }
    for (const key of spec.missing_avo || []) {
      const index = reference.indexOf(key);
      if (index < 0 || actual.includes(key)) valid = false; else reference.splice(index, 1);
    }
    if (!refDiags.some((d) => d.severity === "error")) valid = false;
    if (valid && actual.length === reference.length && actual.every((key, i) => key === reference[i])) sweepRejected++;
    else errors.push(`${item.label}: diagnostics differ from pinned: avo=[${actual.join(", ")}] pinned=[${reference.join(", ")}] exit=${ref.code}`);
  }
  for (const entry of loweredSweep) {
    const rep = batch2[at2++];
    const rc1 = batch2[at2++];
    const rc2 = batch2[at2++];
    if (rep.code !== 0 || rep.stderr || normLf(rep.stdout) !== entry.firstOut) {
      errors.push(`${entry.item.label}: avo own dump differed on second run`);
    }
    if (rc1.code !== 0 || rc2.code !== 0 || rc1.stderr || rc2.stderr) {
      errors.push(`${entry.item.label}: avo rc failed (code=${rc1.code}): ${rc1.stderr.slice(0, 400)}`);
    } else if (normLf(rc1.stdout) !== normLf(rc2.stdout)) {
      errors.push(`${entry.item.label}: avo rc dump differed on second run`);
    }
  }
  let passInterpMatched = 0;
  for (const entry of passInterpCandidates) {
    const rb = batch2[at2++];
    const ra = batch2[at2++];
    const rr = batch2[at2++];
    const bothStepLimit = (a, b) =>
      a.code === 1 && b.code === 1 &&
      normLf(a.stdout) === normLf(b.stdout) &&
      a.stderr.includes("Step limit (") && b.stderr.includes("Step limit (");
    if ([null, 124, 137].includes(rb.code) || [null, 124, 137].includes(ra.code) || rb.code !== ra.code || normLf(rb.stdout) !== normLf(ra.stdout) || (!bothStepLimit(rb, ra) && normLf(rb.stderr) !== normLf(ra.stderr))) {
      errors.push(`${entry.item.label}: interp --test before/after --own mismatch (code=${rb.code} vs ${ra.code})`);
    } else if ([null, 124, 137].includes(rr.code) || rb.code !== rr.code || normLf(rb.stdout) !== normLf(rr.stdout) || (!bothStepLimit(rb, rr) && normLf(rb.stderr) !== normLf(rr.stderr))) {
      errors.push(`${entry.item.label}: interp --test before/after --rc mismatch (code=${rb.code} vs ${rr.code}, err=${rr.stderr.slice(0, 200)})`);
    } else {
      passInterpMatched++;
    }
  }

  if (totalMoves === 0 || totalBorrows === 0 || totalCopies === 0) {
    errors.push(`expected nonzero move/borrow/copy marks across tests/run (moves=${totalMoves}, borrows=${totalBorrows}, copies=${totalCopies})`);
  }
  if (totalSkipCow === 0 || totalCheckCow === 0) {
    errors.push(`expected nonzero skip-root-cow and check-cow-path mutation sites across tests/run (skip=${totalSkipCow}, check=${totalCheckCow})`);
  }
  if (totalDups === 0 || totalDrops === 0 || totalMakeUniques === 0) {
    errors.push(`expected nonzero dup/drop/make_unique across tests/run (dup=${totalDups}, drop=${totalDrops}, make_unique=${totalMakeUniques})`);
  }

  console.log(`mode: ${ctx.useWsl ? "wsl-linux" : ctx.targetLinux ? "native-linux" : "windows"}; jobs=${ctx.jobs}`);
  console.log(`golden: ${golden.length}/${golden.length}; tests/run before/after/rc: ${runMatched}/${runFiles.length} (move=${totalMoves}, borrow=${totalBorrows}, copy=${totalCopies}, skip_cow=${totalSkipCow}, check_cow=${totalCheckCow}, dup=${totalDups}, drop=${totalDrops}, make_unique=${totalMakeUniques})`);
  console.log(`sweep: lowered=${loweredSweep.length}, unsupported=${sweepUnsupported}, rejected=${sweepRejected}, pass_interp_equiv=${passInterpMatched}/${passInterpCandidates.length}`);
  for (const e of errors) console.log(`FAIL ${e}`);
  const ok = errors.length === 0;
  console.log(
    `SUMMARY: ${ok ? "PASS" : "FAIL"} check-own (golden=${golden.length}, run_equiv=${runMatched}/${runFiles.length}, sweep_lowered=${loweredSweep.length}, pass_equiv=${passInterpMatched}/${passInterpCandidates.length}, moves=${totalMoves}, borrows=${totalBorrows}, skip_cow=${totalSkipCow}, check_cow=${totalCheckCow}, dup=${totalDups}, drop=${totalDrops}, make_unique=${totalMakeUniques}, errors=${errors.length}, ${Date.now() - start} ms)`
  );
  if (!ok) process.exitCode = 1;
}

main().catch((err) => {
  console.error(err.stack || String(err));
  console.log("SUMMARY: FAIL check-own (setup error)");
  process.exitCode = 2;
});
