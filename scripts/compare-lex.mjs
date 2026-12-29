#!/usr/bin/env node
// Compares `avo lex` against the pinned `avocet` compiler over tests/ui/pass and tests/ui/fail_syntax.

import path from "node:path";
import {
  collectAvoFiles,
  createContext,
  diagKey,
  fmtDiag,
  isPinnedLexerDiagnostic,
  parseAvoDiagnostics,
  parseCommonArgs,
  parsePinnedDiagnostics,
  runBatch,
  toTargetPath,
} from "./lib.mjs";

async function main() {
  const opts = parseCommonArgs(process.argv);
  const ctx = await createContext(opts);

  const passDir = path.join(ctx.testsRoot, "pass");
  const failDir = path.join(ctx.testsRoot, "fail_syntax");
  const passFiles = collectAvoFiles(passDir);
  const failFiles = collectAvoFiles(failDir);

  const t0 = Date.now();

  const passSpecs = passFiles.map((file) => ({
    bin: ctx.targetAvo,
    args: ["lex", toTargetPath(ctx, file)],
    captureStdout: false,
  }));
  const failAvoSpecs = failFiles.map((file) => ({
    bin: ctx.targetAvo,
    args: ["lex", toTargetPath(ctx, file)],
    captureStdout: false,
  }));
  const failRefSpecs = failFiles.map((file) => ({
    bin: ctx.targetAvocet,
    args: ["check", "--error-format", "ai-json", toTargetPath(ctx, file)],
    captureStdout: true,
  }));

  const allSpecs = [...passSpecs, ...failAvoSpecs, ...failRefSpecs];
  const allRaw = await runBatch(ctx, allSpecs);
  const passRaw = allRaw.slice(0, passSpecs.length);
  const failAvoRaw = allRaw.slice(passSpecs.length, passSpecs.length + failAvoSpecs.length);
  const failRefRaw = allRaw.slice(passSpecs.length + failAvoSpecs.length);

  const passResults = passFiles.map((file, i) => {
    const res = passRaw[i];
    const diags = parseAvoDiagnostics(res.stderr);
    const ok = res.code === 0 && diags.length === 0 && res.stderr.trim() === "";
    return { file: path.basename(file), ok, code: res.code, diags, stderr: res.stderr };
  });
  const passFailures = passResults.filter((r) => !r.ok);

  const failResults = failFiles.map((file, i) => {
    const avoRes = failAvoRaw[i];
    const refRes = failRefRaw[i];
    const avoDiags = parseAvoDiagnostics(avoRes.stderr);
    const allRefDiags = parsePinnedDiagnostics(refRes.stdout || refRes.stderr);
    const refLexDiags = allRefDiags.filter(isPinnedLexerDiagnostic);
    const refParserDiags = allRefDiags.filter((d) => !isPinnedLexerDiagnostic(d));

    const avoKeys = avoDiags.map(diagKey);
    const refKeys = refLexDiags.map(diagKey);
    const matched =
      avoKeys.length === refKeys.length &&
      avoKeys.every((k, j) => k === refKeys[j]) &&
      (refLexDiags.length > 0 ? avoRes.code !== 0 : avoRes.code === 0);

    return {
      file: path.basename(file),
      matched,
      avoCode: avoRes.code,
      avoDiags,
      refLexDiags,
      refParserDiags,
    };
  });

  const elapsedMs = Date.now() - t0;
  const failMismatches = failResults.filter((r) => !r.matched);
  const filesWithLexErrors = failResults.filter((r) => r.refLexDiags.length > 0);
  const totalRefLexDiags = failResults.reduce((s, r) => s + r.refLexDiags.length, 0);
  const totalRefParserDiags = failResults.reduce((s, r) => s + r.refParserDiags.length, 0);

  console.log(`mode:   ${ctx.useWsl ? "wsl-linux" : ctx.targetLinux ? "native-linux" : "windows"}`);
  console.log(`avo:    ${ctx.avoHost}`);
  console.log(`avocet: ${ctx.avocetHost}`);
  console.log(`jobs:   ${ctx.jobs}, elapsed: ${elapsedMs} ms`);
  console.log("");
  console.log(`pass suite:        ${passFiles.length - passFailures.length}/${passFiles.length} lexed cleanly`);
  console.log(
    `fail_syntax suite: ${failFiles.length - failMismatches.length}/${failFiles.length} matched on lexer diagnostics (${filesWithLexErrors.length} files, ${totalRefLexDiags} lexer diagnostics; ${totalRefParserDiags} parser-stage diagnostics skipped)`,
  );

  if (passFailures.length > 0) {
    console.log("\nPASS FAILURES:");
    for (const r of passFailures) {
      console.log(`  ${r.file}: exit=${r.code} diags=[${r.diags.map(fmtDiag).join(", ")}]`);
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
      console.log(`    ref (lexer): [${r.refLexDiags.map(fmtDiag).join(", ")}]`);
    }
  }

  const ok = passFailures.length === 0 && failMismatches.length === 0;
  console.log(
    `\nSUMMARY: ${ok ? "PASS" : "FAIL"} compare-lex (pass=${passFiles.length - passFailures.length}/${passFiles.length}, fail_syntax=${failFiles.length - failMismatches.length}/${failFiles.length}, ${elapsedMs} ms)`,
  );
  if (!ok) {
    process.exit(1);
  }
}

main().catch((err) => {
  console.error(err.message || err);
  console.log("SUMMARY: FAIL compare-lex (setup error)");
  process.exit(2);
});
