#!/usr/bin/env node
// Programs that call C (docs/rfcs/0008-ffi.md): tests/ffi with its own library, and the ones of the pinned source.
// - every program: the same output, exit code and traps as pinned avocet, through `avo run` or `avo test` with `-L`, and
//   translated and compiled together with the library in several compiler configurations
// - tests/ffi/errors: the same diagnostics as pinned avocet, or those that the file expects
// - `avo header`: what Avo reads in a header is what the C compiler sees
import { existsSync, mkdirSync, mkdtempSync, readdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import path from "node:path";
import { collectAvoFiles, collectFfiPrograms, createContext, differenceFromPinned, parseCommonArgs, repoRoot, runBatch, toTargetPath } from "./lib.mjs";

const WARNINGS = ["-Wall", "-Wextra", "-Werror", "-Wno-array-bounds"];
const FLAGS = ["-std=c11", "-ffp-contract=off", "-fno-strict-aliasing"];
const CONFIGS = [
  { name: "gcc-O2-check", cc: "gcc", flags: ["-O2", "-DAVO_RT_CHECK"] },
  { name: "gcc-asan", cc: "gcc", flags: ["-O1", "-DAVO_RT_CHECK", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"], linux: true },
  { name: "gcc-O0", cc: "gcc", flags: ["-O0"] },
  { name: "clang-O2", cc: "clang", flags: ["-O2"], linux: true },
];

// It needs `std.par`, which Avo does not support.
const SKIPPED = new Set(["pinned_lists.avo"]);
// Callbacks that C keeps need the scheduler: Avo rejects them.
const REJECTED = new Set(["retained.avo", "released.avo"]);

// Pinned avocet accepts the callback that C keeps, and only warns that nothing releases it.
const OWN_DIAGNOSTICS = {
  [path.join("ffi_callbacks", "diagnostics.avo")]: "18:28 E4001, 19:27 E4001, 20:27 E4001, 21:22 E4001, 22:14 E4001, 23:18 E4017, 25:22 E4001, 26:22 E4001, 27:17 E4003",
};

const HEADERS = [
  "stdint.h", "string.h", "stdlib.h", "stdio.h", "math.h", "time.h", "errno.h", "signal.h", "locale.h", "unistd.h", "fcntl.h", "dirent.h",
  "netdb.h", "pthread.h", "sys/stat.h", "sys/socket.h", "zlib.h", "curses.h", "expat.h",
];

// `avo header` writes the declarations and constants that it read as C, which the compiler compares with the header itself.
async function checkHeaders(ctx, dir, own) {
  if (!ctx.targetLinux || ctx.useWsl) return { failures: [], count: 0 };
  const [builtin, multiarch] = (await runBatch(ctx, ["-print-file-name=include", "-print-multiarch"].map((a) => ({ bin: "gcc", args: [a] })))).map((r) => r.stdout.trim());
  const folders = ["/usr/include", path.join("/usr/include", multiarch)];
  const files = HEADERS.map((h) => folders.map((f) => path.join(f, h)).find((f) => existsSync(f))).filter(Boolean).concat(own);
  const shown = await runBatch(ctx, files.map((f) => ({ bin: ctx.targetAvo, args: ["header", f, ...[...folders, builtin].flatMap((i) => ["-I", i])], timeoutMs: 60000 })));
  // The reserved names are the switches of the C library, which depend on macros that only its own compiler has.
  files.forEach((f, i) => writeFileSync(path.join(dir, `h${i}.c`), shown[i].stdout.replace(/^_Static_assert\(\(_.*$/gm, "")));
  const checked = await runBatch(ctx, files.map((f, i) => ({ bin: "gcc", args: ["-std=c11", "-D_DEFAULT_SOURCE", "-fsyntax-only", path.join(dir, `h${i}.c`)] })));
  const failures = files.flatMap((f, i) => (shown[i].code === 0 && shown[i].stdout.length > 100 && checked[i].code === 0 ? [] : [`${f}: ${(shown[i].stderr + checked[i].stderr).slice(0, 600)}`]));
  return { failures, count: files.length - failures.length };
}

const diagnosticsOf = (text) => [...text.matchAll(/^(?:error|warning)\[([EW]\d+)\][^\n]*\n\s*--> .*?:(\d+:\d+)/gm)].map((m) => `${m[2]} ${m[1]}`).sort().join(", ");

async function main() {
  const start = Date.now();
  const ctx = await createContext(parseCommonArgs(process.argv));
  const base = path.join(repoRoot, ".avocet", "tmp");
  mkdirSync(base, { recursive: true });
  const dir = mkdtempSync(path.join(base, "ffi-"));
  const failures = [];
  const counts = { driver: 0, native: 0, diagnostics: 0, headers: 0 };
  const at = (...p) => toTargetPath(ctx, path.join(dir, ...p));
  const expectOk = (results, what) => results.forEach((r, i) => { if (r.code !== 0) failures.push(`${what(i)}: ${(r.stderr || r.stdout).slice(0, 600)}`); });
  try {
    const own = path.join(repoRoot, "tests", "ffi");
    const pinnedTests = path.resolve(ctx.testsRoot, "..");
    const libraries = [
      { name: "shelf", dir: own },
      { name: "ffi_data", dir: path.join(pinnedTests, "ffi_data") },
      { name: "ffi_callbacks", dir: path.join(pinnedTests, "ffi_callbacks") },
    ];
    const cases = [];
    const errors = [];
    const include = ["-I", toTargetPath(ctx, path.join(ctx.testsRoot, "include"))];
    const diagnosed = (file, label, args = []) => errors.push({
      file, label, args, isRejected: REJECTED.has(path.basename(file)), expect: OWN_DIAGNOSTICS[label] ?? /^\/\/ expect: (.*)$/m.exec(readFileSync(file, "utf8"))?.[1],
    });
    for (const lib of libraries) lib.source = toTargetPath(ctx, path.join(lib.dir, `${lib.name}.c`));
    // names.h defines its functions, so the program needs no library of that name.
    for (const p of collectFfiPrograms()) cases.push({ ...p, label: path.relative(repoRoot, p.file), lib: libraries[0], args: path.basename(p.file) === "names.avo" ? ["-l", "m"] : [] });
    for (const file of collectAvoFiles(path.join(own, "errors"))) diagnosed(file, path.relative(repoRoot, file));
    for (const lib of libraries.slice(1)) {
      for (const file of collectAvoFiles(lib.dir)) {
        const name = path.basename(file);
        const text = readFileSync(file, "utf8");
        const label = path.relative(pinnedTests, file);
        if (name === "diagnostics.avo" || REJECTED.has(name)) diagnosed(file, label);
        else if (!SKIPPED.has(name)) {
          if (/^\s*test\s+"/m.test(text)) cases.push({ file, label: `${label} [tests]`, lib, isTest: true, args: [] });
          if (/^fn\s+main\b/m.test(text)) cases.push({ file, label, lib, isTest: false, args: [] });
        }
      }
    }
    for (const file of [...collectAvoFiles(path.join(ctx.testsRoot, "fail_ffi")), path.join(ctx.testsRoot, "pass", "ffi_sqlite_pinning.avo")]) diagnosed(file, path.relative(pinnedTests, file), include);
    cases.push({ file: path.join(ctx.testsRoot, "pass", "jit_ffi_libc.avo"), label: "ui/pass/jit_ffi_libc.avo [tests]", lib: libraries[0], isTest: true, args: include });
    mkdirSync(path.join(dir, "lib"));
    const shared = (name) => at("lib", ctx.targetLinux ? `lib${name}.so` : `${name}.dll`);
    expectOk(await runBatch(ctx, libraries.map((l) => ({
      bin: "gcc", args: ["-std=c11", "-O1", "-shared", ...(ctx.targetLinux ? ["-fPIC"] : []), l.source, "-o", shared(l.name)],
    }))), (i) => `${libraries[i].name} does not compile`);

    const configs = CONFIGS.filter((c) => !c.linux || (ctx.targetLinux && !ctx.useWsl));
    const runtime = path.join(repoRoot, "runtime");
    const sources = readdirSync(runtime).filter((f) => f.endsWith(".c"));
    const objects = configs.flatMap((config) => [
      ...sources.map((f) => ({ config, name: f, source: toTargetPath(ctx, path.join(runtime, f)), flags: WARNINGS })),
      ...libraries.map((l) => ({ config, name: `${l.name}.lib`, source: l.source, flags: [] })),
    ]);
    const object = (config, name) => at(`${name}-${config.name}.o`);
    cases.forEach((c, i) => { c.c = `p${i}.c`; });
    const command = (c, bin) => ({
      bin, args: [c.isTest ? "test" : "run", toTargetPath(ctx, c.file), "-L", at("lib"), ...c.args], timeoutMs: 120000,
    });
    const [built, pinned, driver, emitted, pinnedErrors, ownErrors, headers] = await Promise.all([
      runBatch(ctx, objects.map((o) => ({ bin: o.config.cc, args: [...FLAGS, ...o.flags, ...o.config.flags, "-c", o.source, "-o", object(o.config, o.name)], timeoutMs: 120000 }))),
      runBatch(ctx, cases.map((c) => (c.output === undefined ? command(c, ctx.targetAvocet) : { bin: "true", args: [] }))),
      runBatch(ctx, cases.map((c) => command(c, ctx.targetAvo))),
      runBatch(ctx, cases.map((c) => ({ bin: ctx.targetAvo, args: ["build", ...(c.isTest ? ["--test"] : []), toTargetPath(ctx, c.file), "--emit-c", at(c.c), ...c.args], timeoutMs: 60000 }))),
      runBatch(ctx, errors.map((e) => ({ bin: ctx.targetAvocet, args: ["check", toTargetPath(ctx, e.file), ...e.args], timeoutMs: 60000 }))),
      runBatch(ctx, errors.map((e) => ({ bin: ctx.targetAvo, args: ["check", toTargetPath(ctx, e.file), ...e.args], timeoutMs: 60000 }))),
      checkHeaders(ctx, dir, [path.join(own, "shelf.h")]),
    ]);
    expectOk(built, (i) => `${objects[i].name} [${objects[i].config.name}] does not compile`);
    expectOk(emitted, (i) => `${cases[i].label}: not translated`);
    failures.push(...headers.failures);
    counts.headers = headers.count;

    const difference = (c, i, r) => {
      if (c.output === undefined) return differenceFromPinned(r, pinned[i], c.isTest);
      return r.code === 0 && r.stdout.replace(/\r/g, "") === c.output ? "" : `exit ${r.code}, output ${JSON.stringify(r.stdout)}: ${r.stderr.slice(0, 300)}`;
    };
    cases.forEach((c, i) => {
      const d = difference(c, i, driver[i]);
      if (d) failures.push(`${c.label}: ${d}`);
      else counts.driver++;
    });
    errors.forEach((e, i) => {
      const actual = diagnosticsOf(ownErrors[i].stderr + ownErrors[i].stdout);
      const expected = e.expect ? e.expect.split(", ").sort().join(", ") : diagnosticsOf(pinnedErrors[i].stderr + pinnedErrors[i].stdout);
      if (e.isRejected ? /E4017/.test(actual) && ownErrors[i].code === 1 : actual === expected && (e.expect !== undefined || ownErrors[i].code === pinnedErrors[i].code)) counts.diagnostics++;
      else failures.push(`${e.label}: diagnostics\n  avo      ${actual}\n  expected ${e.isRejected ? "E4017" : expected}`);
    });

    const jobs = cases.flatMap((c, i) => configs.map((config) => ({ c, i, config, exe: at(`p${i}-${config.name}${ctx.targetLinux ? "" : ".exe"}`) })));
    const compiled = await runBatch(ctx, jobs.map((j) => ({
      bin: j.config.cc,
      args: [
        ...FLAGS, ...WARNINGS, ...j.config.flags, `-I${toTargetPath(ctx, runtime)}`, at(j.c.c), ...sources.map((f) => object(j.config, f)),
        object(j.config, `${j.c.lib.name}.lib`), "-lm", "-o", j.exe,
      ],
      timeoutMs: 120000,
    })));
    expectOk(compiled, (n) => `${jobs[n].c.label} [${jobs[n].config.name}] does not compile`);
    const ready = jobs.filter((j, n) => compiled[n].code === 0);
    const results = await runBatch(ctx, ready.map((j) => ({ bin: j.exe, args: [], timeoutMs: 60000 })));
    ready.forEach((j, n) => {
      const d = difference(j.c, j.i, results[n]);
      if (d) failures.push(`${j.c.label} [${j.config.name}]: ${d}`);
      else counts.native++;
    });
  } catch (err) {
    failures.push(err.stack || String(err));
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
  for (const f of failures) console.log(`FAIL ${f}`);
  console.log(`SUMMARY: ${failures.length ? "FAIL" : "PASS"} test-ffi (driver=${counts.driver}, compiled=${counts.native}, diagnostics=${counts.diagnostics}, headers=${counts.headers}, failures=${failures.length}, ${Date.now() - start} ms)`);
  process.exitCode = failures.length ? 1 : 0;
}

main();
