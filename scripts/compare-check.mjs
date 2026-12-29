#!/usr/bin/env node
// Compares `avo check` against the pinned `avocet check` across tests/check (including modules/
// entry files), src/main.avo, and tests/ui/{pass, fail_hir, fail_mir, fail_syntax, modules}.
// Enforces tests/check/expected-differences.json: fails on any unlisted mismatch or stale entry.

import { mkdirSync, readFileSync, writeFileSync } from "node:fs";
import path from "node:path";
import {
  collectAvoFiles,
  createContext,
  diagFileLineColKey,
  fmtDiag,
  parseAvoDiagnostics,
  parseCommonArgs,
  parsePinnedDiagnostics,
  repoRoot,
  runBatch,
  toTargetPath,
} from "./lib.mjs";

function parseRefDiagnosticsSafe(res) {
  if (res.code === 124 || res.code >= 128) return { valid: false, diagnostics: [] };
  const raw = (res.stdout || res.stderr || "").trim();
  if (!raw) return { valid: false, diagnostics: [] };
  try {
    const parsed = JSON.parse(raw);
    if (!Array.isArray(parsed.diagnostics)) return { valid: false, diagnostics: [] };
    const diags = parsePinnedDiagnostics(raw);
    const hasError = diags.some((item) => item.severity === "error");
    return { valid: (res.code === 0) === !hasError, diagnostics: diags };
  } catch {
    return { valid: false, diagnostics: [] };
  }
}

// Collects tests/check/*.avo and entry files under subdirectories (e.g. tests/check/modules/).
// A file in a subdirectory is treated as a library module (not an entry file) if any sibling
// .avo file in the same directory imports it via `use <stem>`.
function collectCheckEntries(checkDir) {
  const all = collectAvoFiles(checkDir);
  const byDir = new Map();
  for (const f of all) {
    const dir = path.dirname(f);
    if (!byDir.has(dir)) {
      byDir.set(dir, []);
    }
    byDir.get(dir).push(f);
  }

  const out = [];
  for (const [dir, files] of byDir.entries()) {
    const isTop = path.resolve(dir) === path.resolve(checkDir);
    const importedStems = new Set();
    if (!isTop) {
      for (const f of files) {
        const text = readFileSync(f, "utf8");
        const re = /^\s*use\s+([A-Za-z_][A-Za-z0-9_]*)\b/gm;
        let m;
        while ((m = re.exec(text)) !== null) {
          if (m[1] !== "std" && m[1] !== "c" && m[1] !== "py") {
            importedStems.add(m[1]);
          }
        }
      }
    }
    for (const f of files) {
      const stem = path.basename(f, ".avo");
      if (!isTop && importedStems.has(stem)) {
        continue;
      }
      out.push({
        suite: "check",
        file: f,
        label: `check/${path.relative(checkDir, f).replace(/\\/g, "/")}`,
      });
    }
  }
  out.sort((a, b) => (a.label < b.label ? -1 : a.label > b.label ? 1 : 0));
  return out;
}

function compareCheckWithIntentionalDiffs(avoRes, avoDiags, refDiags, diffSpec) {
  const avoKeys = avoDiags.map(diagFileLineColKey);
  const refKeys = refDiags.map(diagFileLineColKey);

  const staleEntries = [];
  const filteredAvo = [...avoKeys];
  const filteredRef = [...refKeys];

  for (const item of diffSpec.extra_avo || []) {
    const idx = filteredAvo.indexOf(item.diag);
    const inRef = filteredRef.includes(item.diag);
    if (idx < 0 || inRef) {
      staleEntries.push(`extra_avo ${item.diag} (${inRef ? "now also in ref" : "no longer emitted by avo"})`);
    } else {
      filteredAvo.splice(idx, 1);
    }
  }

  for (const item of diffSpec.missing_avo || []) {
    const idx = filteredRef.indexOf(item.diag);
    const inAvo = filteredAvo.includes(item.diag);
    if (idx < 0 || inAvo) {
      staleEntries.push(`missing_avo ${item.diag} (${inAvo ? "now emitted by avo" : "no longer in ref"})`);
    } else {
      filteredRef.splice(idx, 1);
    }
  }

  const avoHasError = avoDiags.some((d) => d.severity === "error");
  // The pinned result's exit code is checked separately. An explicitly recorded
  // missing error can make the two compilers' exits differ legitimately.
  const exitOk = avoHasError ? avoRes.code !== 0 : avoRes.code === 0;

  const exactAfterFilter =
    filteredAvo.length === filteredRef.length &&
    filteredAvo.every((k, j) => k === filteredRef[j]) &&
    exitOk;

  return {
    matched: exactAfterFilter && staleEntries.length === 0,
    staleEntries,
    avoKeys,
    refKeys,
    filteredAvo,
    filteredRef,
  };
}

function classifyUiCase(avoRes, avoDiags, refDiags) {
  const avoKeys = avoDiags.map(diagFileLineColKey);
  const refKeys = refDiags.map(diagFileLineColKey);
  const exactMatch =
    avoKeys.length === refKeys.length &&
    avoKeys.every((k, j) => k === refKeys[j]) &&
    (refDiags.some((d) => d.severity === "error") ? avoRes.code !== 0 : avoRes.code === 0);

  if (exactMatch) {
    return "match";
  }

  const onlyE4017 = avoDiags.length > 0 && avoDiags.every((d) => d.code === "E4017");
  if (onlyE4017) {
    return "unsupported";
  }
  return "mismatch";
}

async function main() {
  const opts = parseCommonArgs(process.argv);
  const ctx = await createContext(opts);

  const checkDir = path.join(repoRoot, "tests", "check");
  const expectedPath = path.join(checkDir, "expected-differences.json");
  const expectedData = JSON.parse(readFileSync(expectedPath, "utf8"));
  const checkIntentional = expectedData.check_intentional_diffs || {};
  const uiKnownMismatches = expectedData.ui_known_mismatches || {};

  const checkEntries = collectCheckEntries(checkDir);
  const uiSuites = [
    { name: "pass", dir: path.join(ctx.testsRoot, "pass") },
    { name: "fail_hir", dir: path.join(ctx.testsRoot, "fail_hir") },
    { name: "fail_mir", dir: path.join(ctx.testsRoot, "fail_mir") },
    { name: "fail_syntax", dir: path.join(ctx.testsRoot, "fail_syntax") },
    { name: "modules", dir: path.join(ctx.testsRoot, "modules") },
  ];

  const uiEntries = [];
  for (const s of uiSuites) {
    for (const f of collectAvoFiles(s.dir)) {
      uiEntries.push({
        suite: s.name,
        file: f,
        label: `${s.name}/${path.relative(s.dir, f).replace(/\\/g, "/")}`,
      });
    }
  }

  const entries = [...checkEntries, ...uiEntries];
  const selfEntry = path.join(repoRoot, "src", "main.avo");
  const t0 = Date.now();

  const avoSpecs = entries.map((e) => ({
    bin: ctx.targetAvo,
    args: ["check", toTargetPath(ctx, e.file)],
    captureStdout: true,
  }));
  const refSpecs = entries.map((e) => ({
    bin: ctx.targetAvocet,
    args: ["check", "--error-format", "ai-json", toTargetPath(ctx, e.file)],
    captureStdout: true,
  }));
  const selfSpec = {
    bin: ctx.targetAvo,
    args: ["check", toTargetPath(ctx, selfEntry)],
    captureStdout: true,
  };

  const allRaw = await runBatch(ctx, [...avoSpecs, ...refSpecs, selfSpec]);
  const avoRaw = allRaw.slice(0, avoSpecs.length);
  const refRaw = allRaw.slice(avoSpecs.length, avoSpecs.length + refSpecs.length);
  const selfRes = allRaw[allRaw.length - 1];

  const selfDiags = parseAvoDiagnostics(selfRes.stderr);
  const selfOk = selfRes.code === 0 && selfDiags.length === 0 && !selfRes.stderr.includes("hir-verify error");

  const staleReasons = [];

  // Check for check_intentional_diffs keys that no longer correspond to any test file
  const checkLabelSet = new Set(checkEntries.map((e) => e.label));
  for (const key of Object.keys(checkIntentional)) {
    if (!checkLabelSet.has(key)) {
      staleReasons.push(`check_intentional_diffs key '${key}' does not match any tests/check entry`);
    }
  }

  const results = entries.map((e, i) => {
    const avoRes = avoRaw[i];
    const refRes = refRaw[i];
    const avoDiags = parseAvoDiagnostics(avoRes.stderr);
    const refParsed = parseRefDiagnosticsSafe(refRes);
    const refDiags = refParsed.diagnostics;
    const verifyFailed = avoRes.stderr.includes("hir-verify error");

    if (e.suite === "check") {
      const diffSpec = checkIntentional[e.label] || { extra_avo: [], missing_avo: [] };
      const cmp = compareCheckWithIntentionalDiffs(avoRes, avoDiags, refDiags, diffSpec);
      for (const s of cmp.staleEntries) {
        staleReasons.push(`${e.label}: ${s}`);
      }
      const status = verifyFailed || !refParsed.valid ? "mismatch" : cmp.matched ? "match" : "mismatch";
      return {
        ...e,
        status,
        refFailed: !refParsed.valid,
        verifyFailed,
        hasE4017: avoDiags.some((d) => d.code === "E4017"),
        falseErrorOnSupportedPass: false,
        intentionalCount: (diffSpec.extra_avo || []).length + (diffSpec.missing_avo || []).length,
        avoCode: avoRes.code,
        avoDiags,
        refDiags,
        avoKeys: cmp.avoKeys,
        refKeys: cmp.refKeys,
        avoStderr: avoRes.stderr,
      };
    }

    const status = verifyFailed || !refParsed.valid ? "mismatch" : classifyUiCase(avoRes, avoDiags, refDiags);
    const hasE4017 = avoDiags.some((d) => d.code === "E4017");
    const refHasError = refDiags.some((d) => d.severity === "error");
    const falseErrorOnSupportedPass =
      e.suite === "pass" && !refHasError && status === "mismatch" && !hasE4017;
    return {
      ...e,
      status,
      refFailed: !refParsed.valid,
      verifyFailed,
      hasE4017,
      falseErrorOnSupportedPass,
      intentionalCount: 0,
      avoCode: avoRes.code,
      avoDiags,
      refDiags,
      avoKeys: avoDiags.map(diagFileLineColKey),
      refKeys: refDiags.map(diagFileLineColKey),
      avoStderr: avoRes.stderr,
    };
  });

  // Validate ui_known_mismatches: every UI mismatch must be listed, and no listed entry may be stale.
  const uiResultMap = new Map(results.filter((r) => r.suite !== "check").map((r) => [r.label, r]));
  const unlistedUiMismatches = [];
  for (const r of results) {
    if (r.suite !== "check" && r.status === "mismatch" && !uiKnownMismatches[r.label]) {
      unlistedUiMismatches.push(r);
    }
  }
  for (const [label, info] of Object.entries(uiKnownMismatches)) {
    const r = uiResultMap.get(label);
    if (!r) {
      staleReasons.push(`ui_known_mismatches key '${label}' does not match any tests/ui file`);
    } else if (r.status !== "mismatch") {
      staleReasons.push(`ui_known_mismatches '${label}' is now '${r.status}' (cause was: ${info.cause})`);
    } else if ((info.expected_avo && JSON.stringify(r.avoKeys) !== JSON.stringify(info.expected_avo)) ||
               (info.expected_ref && JSON.stringify(r.refKeys) !== JSON.stringify(info.expected_ref))) {
      staleReasons.push(`ui_known_mismatches '${label}' diagnostics changed (cause was: ${info.cause})`);
    }
  }

  const elapsedMs = Date.now() - t0;

  // Write detailed classification report to .avocet/tmp/compare-check.txt
  const tmpDir = path.join(repoRoot, ".avocet", "tmp");
  mkdirSync(tmpDir, { recursive: true });
  const reportLines = [];
  reportLines.push(`mode: ${ctx.useWsl ? "wsl-linux" : ctx.targetLinux ? "native-linux" : "windows"}`);
  reportLines.push(`self-check src/main.avo: ${selfOk ? "PASS" : "FAIL"} (exit=${selfRes.code}, diags=${selfDiags.length})`);
  reportLines.push("");
  for (const r of results) {
    const avoStr = r.avoDiags.map(fmtDiag).join(", ");
    const refStr = r.refDiags.map(fmtDiag).join(", ");
    const known = uiKnownMismatches[r.label];
    const tag = r.verifyFailed
      ? " [HIR-VERIFY-FAIL]"
      : r.intentionalCount > 0
        ? ` [intentional_diffs=${r.intentionalCount}]`
        : known
          ? ` [known: ${known.cause}]`
          : "";
    reportLines.push(`${r.status.padEnd(11)} ${r.label}${tag}`);
    if (r.status !== "match" || r.intentionalCount > 0) {
      reportLines.push(`  avo (exit=${r.avoCode}): [${avoStr}]`);
      reportLines.push(`  ref: [${refStr}]`);
    }
  }
  const reportPath = path.join(tmpDir, "compare-check.txt");
  writeFileSync(reportPath, reportLines.join("\n") + "\n", "utf8");

  console.log(`mode:   ${ctx.useWsl ? "wsl-linux" : ctx.targetLinux ? "native-linux" : "windows"}`);
  console.log(`avo:    ${ctx.avoHost}`);
  console.log(`avocet: ${ctx.avocetHost}`);
  console.log(`jobs:   ${ctx.jobs}, elapsed: ${elapsedMs} ms`);
  console.log(`report: ${reportPath}`);
  console.log("");
  console.log(`self-check src/main.avo: ${selfOk ? "PASS" : "FAIL"} (exit=${selfRes.code}, diags=${selfDiags.length})`);
  if (!selfOk && selfRes.stderr.trim()) {
    console.log(selfRes.stderr.trim());
  }

  for (const sName of ["check", "pass", "fail_hir", "fail_mir", "fail_syntax", "modules"]) {
    const group = results.filter((r) => r.suite === sName);
    const m = group.filter((r) => r.status === "match").length;
    const u = group.filter((r) => r.status === "unsupported").length;
    const x = group.filter((r) => r.status === "mismatch").length;
    console.log(
      `${(sName + " suite:").padEnd(18)} match=${m}/${group.length}  unsupported(E4017)=${u}  mismatch=${x}`,
    );
  }

  const checkFailures = results.filter((r) => r.suite === "check" && r.status !== "match");
  const refFailures = results.filter((r) => r.refFailed);
  const verifyFailures = results.filter((r) => r.verifyFailed);
  const falsePassErrors = results.filter((r) => r.falseErrorOnSupportedPass);

  if (checkFailures.length > 0) {
    console.log("\nTESTS/CHECK MISMATCHES:");
    for (const r of checkFailures) {
      console.log(`  ${r.label}:`);
      console.log(`    avo: [${r.avoKeys.join(", ")}]`);
      console.log(`    ref: [${r.refKeys.join(", ")}]`);
    }
  }
  if (unlistedUiMismatches.length > 0) {
    console.log("\nUNLISTED TESTS/UI MISMATCHES (must fix or document in tests/check/expected-differences.json):");
    for (const r of unlistedUiMismatches) {
      console.log(`  ${r.label}:`);
      console.log(`    avo: [${r.avoKeys.join(", ")}]`);
      console.log(`    ref: [${r.refKeys.join(", ")}]`);
    }
  }
  if (staleReasons.length > 0) {
    console.log("\nSTALE ENTRIES IN tests/check/expected-differences.json:");
    for (const s of staleReasons) {
      console.log(`  ${s}`);
    }
  }
  if (refFailures.length > 0) {
    console.log("\nPINNED COMPILER FAILURES OR MALFORMED OUTPUT:");
    for (const r of refFailures) console.log(`  ${r.label}`);
  }
  if (verifyFailures.length > 0) {
    console.log("\nHIR VERIFIER FAILURES:");
    for (const r of verifyFailures) {
      console.log(`  ${r.label}: ${r.avoStderr.trim().split(/\r?\n/)[0]}`);
    }
  }
  if (falsePassErrors.length > 0) {
    console.log("\nFALSE ERRORS ON SUPPORTED PASS FILES:");
    for (const r of falsePassErrors) {
      console.log(`  ${r.label}: [${r.avoDiags.map(fmtDiag).join(", ")}]`);
    }
  }

  const totalMatch = results.filter((r) => r.status === "match").length;
  const totalUnsup = results.filter((r) => r.status === "unsupported").length;
  const totalMismatch = results.filter((r) => r.status === "mismatch").length;
  const knownMismatchCount = totalMismatch - unlistedUiMismatches.length - checkFailures.length;

  const ok =
    selfOk &&
    checkFailures.length === 0 &&
    unlistedUiMismatches.length === 0 &&
    staleReasons.length === 0 &&
    verifyFailures.length === 0 &&
    refFailures.length === 0 &&
    falsePassErrors.length === 0;

  console.log(
    `\nSUMMARY: ${ok ? "PASS" : "FAIL"} compare-check (self=${selfOk ? "ok" : "fail"}, match=${totalMatch}/${results.length}, unsupported=${totalUnsup}, known_mismatch=${knownMismatchCount}, unlisted_mismatch=${unlistedUiMismatches.length + checkFailures.length}, stale=${staleReasons.length}, ${elapsedMs} ms)`,
  );
  if (!ok) {
    process.exit(1);
  }
}

main().catch((err) => {
  console.error(err.message || err);
  console.log("SUMMARY: FAIL compare-check (setup error)");
  process.exit(2);
});
