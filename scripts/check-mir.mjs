#!/usr/bin/env node
// Golden MIR, diagnostics, determinism, and the complete pinned pass/module sweep.
import { existsSync, readFileSync, readdirSync } from "node:fs";
import path from "node:path";
import {
  collectAvoFiles, createContext, parseAvoDiagnostics, parsePinnedDiagnostics, diagFileLineColKey, parseCommonArgs,
  repoRoot, runBatch, toTargetPath,
} from "./lib.mjs";

function collectGolden(dir) {
  if (!existsSync(dir)) return [];
  return readdirSync(dir, { withFileTypes: true }).flatMap((entry) => {
    const file = path.join(dir, entry.name);
    return entry.isDirectory() ? collectGolden(file) : entry.isFile() && entry.name.endsWith(".mir") ? [file] : [];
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

function diagnostics(res) {
  const parsed = parseAvoDiagnostics(res.stderr);
  const headers = [...res.stderr.matchAll(/^(?:error|warning)\[[EW]\d+\]:/gm)].length;
  return { parsed, complete: headers === parsed.length };
}

function sweepClassification(res) {
  const d = diagnostics(res);
  if (res.code === 0 && !res.stderr && (res.stdout === "\n" || res.stdout.startsWith("body #"))) return "lowered";
  if (res.code === 1 && !res.stdout && d.complete && d.parsed.length > 0 &&
      d.parsed.every((item) => item.severity === "error" && item.code === "E4017") &&
      !/^internal compiler error:/m.test(res.stderr)) return "unsupported";
  return "failure";
}

async function main() {
  const ctx = await createContext(parseCommonArgs(process.argv));
  const fixtureDir = path.join(repoRoot, "tests", "mir");
  const expected = JSON.parse(readFileSync(path.join(fixtureDir, "expected-errors.json"), "utf8"));
  const fixtures = moduleEntries(fixtureDir);
  const errors = [];
  const golden = [];
  const rejected = [];
  for (const file of fixtures) {
    const name = path.relative(fixtureDir, file).replace(/\\/g, "/");
    const goldenFile = file.slice(0, -4) + ".mir";
    const hasGolden = existsSync(goldenFile);
    const hasError = Object.hasOwn(expected, name);
    if (hasGolden === hasError) errors.push(`${name}: requires exactly one golden or diagnostic expectation`);
    else if (hasGolden) golden.push({ file, name, goldenFile });
    else rejected.push({ file, name, expected: expected[name] });
  }
  const names = new Set(fixtures.map((f) => path.relative(fixtureDir, f).replace(/\\/g, "/")));
  for (const [name, items] of Object.entries(expected)) {
    if (!names.has(name)) errors.push(`${name}: stale diagnostic expectation`);
    if (!Array.isArray(items) || !items.length || items.some((item) => item.code !== "E4017" || !Number.isInteger(item.line) || !Number.isInteger(item.column) || !item.message)) {
      errors.push(`${name}: expected diagnostics must specify E4017, line, column and construct`);
    }
  }
  for (const file of collectGolden(fixtureDir)) {
    const source = file.slice(0, -4) + ".avo";
    if (!names.has(path.relative(fixtureDir, source).replace(/\\/g, "/"))) errors.push(`${path.relative(fixtureDir, file)}: stale golden`);
  }
  if (!golden.length || !rejected.length) errors.push("golden and diagnostic suites must both be nonempty");

  const passDir = path.join(ctx.testsRoot, "pass");
  const modulesDir = path.join(ctx.testsRoot, "modules");
  const pass = collectAvoFiles(passDir);
  const modules = moduleEntries(modulesDir);
  if (!pass.length || !modules.length) errors.push("pinned pass or module entry suite is empty");
  const sweep = [
    ...pass.map((file) => ({ file, label: `pass/${path.relative(passDir, file).replace(/\\/g, "/")}` })),
    ...modules.map((file) => ({ file, label: `modules/${path.relative(modulesDir, file).replace(/\\/g, "/")}` })),
    { file: path.join(repoRoot, "src", "main.avo"), label: "src/main.avo" },
  ];
  const spec = (file) => ({ bin: ctx.targetAvo, args: ["mir", toTargetPath(ctx, file)], captureStdout: true, timeoutMs: 30000 });
  const specs = [...golden.flatMap(({ file }) => [spec(file), spec(file)]), ...rejected.map(({ file }) => spec(file)), ...sweep.flatMap(({ file }) => [spec(file), spec(file)])];
  const start = Date.now();
  const results = await runBatch(ctx, specs);
  let at = 0;
  for (const item of golden) {
    const first = results[at++];
    const second = results[at++];
    const want = readFileSync(item.goldenFile, "utf8");
    if (first.code !== 0 || second.code !== 0 || first.stderr || second.stderr) errors.push(`${item.name}: failed to lower or verify: ${first.stderr.slice(0, 1000)}`);
    else if (first.stdout !== second.stdout) errors.push(`${item.name}: repeated dumps differ`);
    else if (first.stdout !== want) errors.push(`${item.name}: dump differs from ${path.basename(item.goldenFile)}`);
  }
  for (const item of rejected) {
    const res = results[at++];
    const d = diagnostics(res);
    const lines = res.stderr.split(/\r?\n/).filter((line) => /^(?:error|warning)\[[EW]\d+\]:/.test(line));
    const matches = res.code === 1 && !res.stdout && d.complete && d.parsed.length === item.expected.length &&
      d.parsed.every((actual, i) => {
        const want = item.expected[i];
        return actual.severity === "error" && actual.code === want.code && actual.line === want.line && actual.col_start === want.column && lines[i].includes(want.message);
      });
    if (!matches) errors.push(`${item.name}: unexpected diagnostic or exit: ${res.stderr.slice(0, 1000)}`);
  }
  const counts = { lowered: 0, unsupported: 0, rejected: 0, failure: 0 };
  const candidates = [];
  for (const item of sweep) {
    const res = results[at++];
    const repeated = results[at++];
    const firstStatus = sweepClassification(res);
    const repeatedStatus = sweepClassification(repeated);
    const stable = res.code === repeated.code && res.stdout === repeated.stdout && res.stderr === repeated.stderr;
    if (firstStatus === repeatedStatus && stable && firstStatus !== "failure") { counts[firstStatus]++; continue; }
    const parsed = diagnostics(res);
    if (stable && res.code === 1 && !res.stdout && parsed.complete && parsed.parsed.length > 0 &&
        parsed.parsed.every((d) => d.severity === "error") && !/^internal compiler error:/m.test(res.stderr)) {
      candidates.push({ item, res, diags: parsed.parsed });
    } else {
      counts.failure++;
      errors.push(`${item.label}: exit=${res.code}, repeated_exit=${repeated.code}, stable=${stable}, stdout=${res.stdout.length}, ${res.stderr.slice(0, 1000).replace(/\s+/g, " ")}`);
    }
  }
  const differences = JSON.parse(readFileSync(path.join(repoRoot, "tests", "check", "expected-differences.json"), "utf8")).ui_known_mismatches || {};
  const refs = await runBatch(ctx, candidates.map(({ item }) => ({ bin: ctx.targetAvocet, args: ["check", "--error-format", "ai-json", toTargetPath(ctx, item.file)], captureStdout: true, timeoutMs: 30000 })));
  for (let i = 0; i < candidates.length; i++) {
    const { item, res, diags } = candidates[i];
    const ref = refs[i];
    let refDiags = [];
    let valid = ref.code === 1;
    try {
      const raw = (ref.stdout || ref.stderr).trim();
      const data = JSON.parse(raw);
      if (!Array.isArray(data.diagnostics)) valid = false;
      else refDiags = parsePinnedDiagnostics(raw);
    } catch { valid = false; }
    const actual = diags.map(diagFileLineColKey);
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
    if (valid && actual.length === reference.length && actual.every((key, j) => key === reference[j])) counts.rejected++;
    else { counts.failure++; errors.push(`${item.label}: diagnostics differ from pinned: avo=[${actual.join(", ")}] pinned=[${reference.join(", ")}] exit=${ref.code}; ${res.stderr.slice(0, 500).replace(/\s+/g, " ")}`); }
  }
  console.log(`mode: ${ctx.useWsl ? "wsl-linux" : ctx.targetLinux ? "native-linux" : "windows"}; jobs=${ctx.jobs}`);
  console.log(`fixtures: golden=${golden.length}, expected-errors=${rejected.length}`);
  console.log(`sweep: pass=${pass.length}, module-entries=${modules.length}, self=1; lowered=${counts.lowered}, unsupported=${counts.unsupported}, rejected-as-pinned=${counts.rejected}, failed=${counts.failure}`);
  for (const error of errors) console.log(`FAIL ${error}`);
  const ok = errors.length === 0;
  console.log(`SUMMARY: ${ok ? "PASS" : "FAIL"} check-mir (golden=${golden.length}, diagnostics=${rejected.length}, lowered=${counts.lowered}, unsupported=${counts.unsupported}, rejected-as-pinned=${counts.rejected}, failed=${counts.failure}, errors=${errors.length}, ${Date.now() - start} ms)`);
  if (!ok) process.exitCode = 1;
}

main().catch((error) => {
  console.error(error.message || error);
  console.log("SUMMARY: FAIL check-mir (setup error)");
  process.exitCode = 2;
});
