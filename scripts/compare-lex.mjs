#!/usr/bin/env node
// Compares `avo lex` against the pinned `avocet` compiler over tests/ui/pass and tests/ui/fail_syntax.

import { execFile } from "node:child_process";
import { existsSync, readdirSync } from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const repoRoot = path.resolve(__dirname, "..");

function parseArgs(argv) {
  const opts = {
    avo: process.env.AVO_BIN || "",
    avocet: process.env.AVOCET_BIN || "",
    testsRoot: "",
    jobs: Math.max(2, Math.min(8, os.cpus().length || 4)),
  };
  for (let i = 2; i < argv.length; i++) {
    const a = argv[i];
    if (a === "--avo" && i + 1 < argv.length) {
      opts.avo = argv[++i];
    } else if (a === "--avocet" && i + 1 < argv.length) {
      opts.avocet = argv[++i];
    } else if (a === "--tests-root" && i + 1 < argv.length) {
      opts.testsRoot = argv[++i];
    } else if (a === "--jobs" && i + 1 < argv.length) {
      opts.jobs = Math.max(1, Number.parseInt(argv[++i], 10) || 4);
    }
  }
  return opts;
}

function resolveFirstExisting(candidates) {
  for (const p of candidates) {
    if (p && existsSync(p)) {
      return p;
    }
  }
  return "";
}

function runExec(bin, args, env) {
  return new Promise((resolve) => {
    execFile(
      bin,
      args,
      { env, encoding: "utf8", maxBuffer: 16 * 1024 * 1024 },
      (err, stdout, stderr) => {
        const code = err ? (typeof err.code === "number" ? err.code : 1) : 0;
        resolve({ code, stdout: stdout || "", stderr: stderr || "", err });
      },
    );
  });
}

async function runPool(items, concurrency, fn) {
  const results = new Array(items.length);
  let next = 0;
  async function worker() {
    while (true) {
      const idx = next++;
      if (idx >= items.length) {
        return;
      }
      results[idx] = await fn(items[idx], idx);
    }
  }
  const workers = [];
  for (let i = 0; i < Math.min(concurrency, items.length); i++) {
    workers.push(worker());
  }
  await Promise.all(workers);
  return results;
}

function parseAvoDiagnostics(stderr) {
  const diags = [];
  const re =
    /^(error|warning)\[(E\d+|W\d+)\]:[^\r\n]*\r?\n\s*-->\s*.*?:(\d+):(\d+)-(\d+)/gm;
  let m;
  while ((m = re.exec(stderr)) !== null) {
    diags.push({
      severity: m[1],
      code: m[2],
      line: Number.parseInt(m[3], 10),
      col_start: Number.parseInt(m[4], 10),
      col_end: Number.parseInt(m[5], 10),
    });
  }
  return diags;
}

function isPinnedLexerDiagnostic(d) {
  // Exact lexer-owned diagnostic set in the pinned compiler:
  // E1001..E1005, E1010, E1011, E1016, and E1012 for '&&' / '!' (not binary '||').
  if (
    d.code === "E1001" ||
    d.code === "E1002" ||
    d.code === "E1003" ||
    d.code === "E1004" ||
    d.code === "E1005" ||
    d.code === "E1010" ||
    d.code === "E1011" ||
    d.code === "E1016"
  ) {
    return true;
  }
  if (d.code === "E1012") {
    return !String(d.message || "").includes("'||'");
  }
  return false;
}

function parsePinnedDiagnostics(raw) {
  const trimmed = raw.trim();
  if (!trimmed) {
    return [];
  }
  const json = JSON.parse(trimmed);
  return (json.diagnostics || []).map((d) => {
    const sp = (d.spans && d.spans[0]) || { line: 0, col_start: 0, col_end: 0 };
    return {
      severity: d.severity,
      code: d.code,
      category: d.category,
      message: d.message,
      line: sp.line,
      col_start: sp.col_start,
      col_end: sp.col_end,
    };
  });
}

function fmtDiag(d) {
  return `${d.code}@${d.line}:${d.col_start}-${d.col_end}`;
}

function diagKey(d) {
  return `${d.code}@${d.line}:${d.col_start}-${d.col_end}`;
}

async function main() {
  const opts = parseArgs(process.argv);
  const isWin = process.platform === "win32";
  const exe = isWin ? ".exe" : "";

  const avoBin =
    opts.avo ||
    resolveFirstExisting([
      path.join(repoRoot, "target", "debug", `avo${exe}`),
      path.join(repoRoot, "target", "release", `avo${exe}`),
      path.join(repoRoot, `avo${exe}`),
    ]);
  if (!avoBin || !existsSync(avoBin)) {
    console.error("error: could not find built `avo` binary. Run `avocet build` first or pass --avo.");
    process.exit(2);
  }

  const avocetBin =
    opts.avocet ||
    resolveFirstExisting([
      path.join(
        repoRoot,
        ".avocet",
        "week03-pinned-40cfdff",
        isWin ? "target-windows" : "target-linux",
        "debug",
        `avocet${exe}`,
      ),
    ]);
  if (!avocetBin || !existsSync(avocetBin)) {
    console.error("error: could not find pinned `avocet` binary. Pass --avocet <path>.");
    process.exit(2);
  }

  const testsRoot =
    opts.testsRoot ||
    path.join(repoRoot, ".avocet", "week03-pinned-40cfdff", "source", "tests", "ui");
  const passDir = path.join(testsRoot, "pass");
  const failDir = path.join(testsRoot, "fail_syntax");

  const avocetEnv = {
    ...process.env,
    AVOCET_RT_DIR: process.env.AVOCET_RT_DIR || path.dirname(avocetBin),
  };

  const passFiles = readdirSync(passDir)
    .filter((f) => f.endsWith(".avo"))
    .sort()
    .map((f) => path.join(passDir, f));
  const failFiles = readdirSync(failDir)
    .filter((f) => f.endsWith(".avo"))
    .sort()
    .map((f) => path.join(failDir, f));

  const t0 = Date.now();

  // 1. Lex every pass file: must succeed with exit code 0 and zero diagnostics.
  const passResults = await runPool(passFiles, opts.jobs, async (file) => {
    const res = await runExec(avoBin, ["lex", file], process.env);
    const diags = parseAvoDiagnostics(res.stderr);
    const ok = res.code === 0 && diags.length === 0 && res.stderr.trim() === "";
    return { file: path.basename(file), ok, code: res.code, diags, stderr: res.stderr };
  });
  const passFailures = passResults.filter((r) => !r.ok);

  // 2. Compare lexical diagnostics on every fail_syntax file.
  const failResults = await runPool(failFiles, opts.jobs, async (file) => {
    const [avoRes, refRes] = await Promise.all([
      runExec(avoBin, ["lex", file], process.env),
      runExec(avocetBin, ["check", "--error-format", "ai-json", file], avocetEnv),
    ]);
    const avoDiags = parseAvoDiagnostics(avoRes.stderr);
    const allRefDiags = parsePinnedDiagnostics(refRes.stdout || refRes.stderr);
    const refLexDiags = allRefDiags.filter(isPinnedLexerDiagnostic);
    const refParserDiags = allRefDiags.filter((d) => !isPinnedLexerDiagnostic(d));

    const avoKeys = avoDiags.map(diagKey);
    const refKeys = refLexDiags.map(diagKey);
    const matched =
      avoKeys.length === refKeys.length &&
      avoKeys.every((k, i) => k === refKeys[i]) &&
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

  console.log(`avo:    ${avoBin}`);
  console.log(`avocet: ${avocetBin}`);
  console.log(`jobs:   ${opts.jobs}, elapsed: ${elapsedMs} ms`);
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

  if (passFailures.length > 0 || failMismatches.length > 0) {
    process.exit(1);
  }
}

main().catch((err) => {
  console.error(err);
  process.exit(2);
});
