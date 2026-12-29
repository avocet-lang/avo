#!/usr/bin/env node
// Compares `avo parse` against the pinned `avocet` compiler over valid suites, repo src/, and fail_syntax.

import path from "node:path";
import {
  collectAvoFiles,
  createContext,
  diagLineColKey,
  fmtDiag,
  isPinnedSyntaxDiagnostic,
  parseAvoDiagnostics,
  parseCommonArgs,
  parsePinnedDiagnostics,
  repoRoot,
  runBatch,
  toTargetPath,
} from "./lib.mjs";

async function main() {
  const opts = parseCommonArgs(process.argv);
  const ctx = await createContext(opts);

  const validSuites = [
    { name: "pass", dir: path.join(ctx.testsRoot, "pass") },
    { name: "fail_hir", dir: path.join(ctx.testsRoot, "fail_hir") },
    { name: "fail_mir", dir: path.join(ctx.testsRoot, "fail_mir") },
    { name: "parity", dir: path.join(ctx.testsRoot, "parity") },
    { name: "modules", dir: path.join(ctx.testsRoot, "modules") },
    { name: "src", dir: path.join(repoRoot, "src") },
  ];

  const validEntries = [];
  for (const s of validSuites) {
    const files = collectAvoFiles(s.dir);
    for (const f of files) {
      validEntries.push({
        suite: s.name,
        file: f,
        label: `${s.name}/${path.relative(s.dir, f).replace(/\\/g, "/")}`,
      });
    }
  }

  const failDir = path.join(ctx.testsRoot, "fail_syntax");
  const failFiles = collectAvoFiles(failDir);

  const t0 = Date.now();

  const validSpecs = validEntries.map((e) => ({
    bin: ctx.targetAvo,
    args: ["parse", toTargetPath(ctx, e.file)],
    captureStdout: false,
  }));
  const failAvoSpecs = failFiles.map((file) => ({
    bin: ctx.targetAvo,
    args: ["parse", toTargetPath(ctx, file)],
    captureStdout: false,
  }));
  const failRefSpecs = failFiles.map((file) => ({
    bin: ctx.targetAvocet,
    args: ["check", "--error-format", "ai-json", toTargetPath(ctx, file)],
    captureStdout: true,
  }));

  const allSpecs = [...validSpecs, ...failAvoSpecs, ...failRefSpecs];
  const allRaw = await runBatch(ctx, allSpecs);
  const validRaw = allRaw.slice(0, validSpecs.length);
  const failAvoRaw = allRaw.slice(validSpecs.length, validSpecs.length + failAvoSpecs.length);
  const failRefRaw = allRaw.slice(validSpecs.length + failAvoSpecs.length);

  const validResults = validEntries.map((e, i) => {
    const res = validRaw[i];
    const diags = parseAvoDiagnostics(res.stderr);
    const ok = res.code === 0 && diags.length === 0 && res.stderr.trim() === "";
    return { ...e, ok, code: res.code, diags, stderr: res.stderr };
  });
  const validFailures = validResults.filter((r) => !r.ok);

  const failResults = failFiles.map((file, i) => {
    const avoRes = failAvoRaw[i];
    const refRes = failRefRaw[i];
    const avoDiags = parseAvoDiagnostics(avoRes.stderr);
    const allRefDiags = parsePinnedDiagnostics(refRes.stdout || refRes.stderr);
    const refSyntaxDiags = allRefDiags.filter(isPinnedSyntaxDiagnostic);

    const avoKeys = avoDiags.map(diagLineColKey);
    const refKeys = refSyntaxDiags.map(diagLineColKey);
    const matched =
      avoKeys.length === refKeys.length &&
      avoKeys.every((k, j) => k === refKeys[j]) &&
      (refSyntaxDiags.length > 0 ? avoRes.code !== 0 : avoRes.code === 0);

    return {
      file: path.basename(file),
      matched,
      avoCode: avoRes.code,
      avoDiags,
      refSyntaxDiags,
    };
  });

  const elapsedMs = Date.now() - t0;
  const failMismatches = failResults.filter((r) => !r.matched);
  const totalRefSyntaxDiags = failResults.reduce((s, r) => s + r.refSyntaxDiags.length, 0);

  console.log(`mode:   ${ctx.useWsl ? "wsl-linux" : ctx.targetLinux ? "native-linux" : "windows"}`);
  console.log(`avo:    ${ctx.avoHost}`);
  console.log(`avocet: ${ctx.avocetHost}`);
  console.log(`jobs:   ${ctx.jobs}, elapsed: ${elapsedMs} ms`);
  console.log("");

  for (const s of validSuites) {
    const suiteRes = validResults.filter((r) => r.suite === s.name);
    const suiteFail = suiteRes.filter((r) => !r.ok);
    console.log(
      `${(s.name + " suite:").padEnd(18)} ${suiteRes.length - suiteFail.length}/${suiteRes.length} parsed cleanly`,
    );
  }
  console.log(
    `fail_syntax suite: ${failFiles.length - failMismatches.length}/${failFiles.length} matched (${totalRefSyntaxDiags} syntax diagnostics)`,
  );

  if (validFailures.length > 0) {
    console.log("\nVALID SUITE PARSE FAILURES:");
    for (const r of validFailures) {
      console.log(`  ${r.label}: exit=${r.code} diags=[${r.diags.map(fmtDiag).join(", ")}]`);
      if (r.stderr.trim()) {
        console.log(`    stderr: ${r.stderr.trim().split(/\r?\n/)[0]}`);
      }
    }
  }

  if (failMismatches.length > 0) {
    console.log("\nFAIL_SYNTAX MISMATCHES:");
    for (const r of failMismatches) {
      console.log(`  ${r.file}:`);
      console.log(`    avo (exit=${r.avoCode}): [${r.avoDiags.map(fmtDiag).join(", ")}]`);
      console.log(`    ref (syntax): [${r.refSyntaxDiags.map(fmtDiag).join(", ")}]`);
    }
  }

  const ok = validFailures.length === 0 && failMismatches.length === 0;
  const validPassed = validResults.length - validFailures.length;
  const failPassed = failFiles.length - failMismatches.length;
  console.log(
    `\nSUMMARY: ${ok ? "PASS" : "FAIL"} compare-parse (valid=${validPassed}/${validResults.length}, fail_syntax=${failPassed}/${failFiles.length}, ${elapsedMs} ms)`,
  );
  if (!ok) {
    process.exit(1);
  }
}

main().catch((err) => {
  console.error(err.message || err);
  console.log("SUMMARY: FAIL compare-parse (setup error)");
  process.exit(2);
});
