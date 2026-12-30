#!/usr/bin/env node
// Runs translated programs and the runtime as code for Windows x64 on a Linux host (scripts/windows-target.mjs), and
// compares the programs with `avo interp --rc`. The layer below avo_os.h is that of the host.
import { mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import path from "node:path";
import { collectAvoFiles, createContext, differenceFromInterpreter, normLf, parseCommonArgs, repoRoot, runBatch, toTargetPath } from "./lib.mjs";
import { createWindowsTarget, hostBridge } from "./windows-target.mjs";

const FLAGS = ["-std=c11", "-ffp-contract=off", "-fno-strict-aliasing", "-Wall", "-Wextra", "-Werror", "-Wno-array-bounds"];
// Paths follow the rules of the host, whose file system the programs use.
const TARGET = [...FLAGS, "-O2", "-U_WIN32", "-Dmain=target_main"];
const PORTABLE = ["avo_list.c", "avo_map.c", "avo_mem.c", "avo_num.c", "avo_pool.c", "avo_str.c", "avo_sys.c", "avo_value.c"];
// system.c tests the operating system layer with functions of POSIX.
const SUITES = ["collections", "memory", "numbers", "pool", "strings", "value"];

async function main() {
  const start = Date.now();
  const ctx = await createContext(parseCommonArgs(process.argv));
  const base = path.join(repoRoot, ".avocet", "tmp");
  mkdirSync(base, { recursive: true });
  const dir = mkdtempSync(path.join(base, "windows-"));
  const at = (name) => path.join(dir, name);
  const failures = [];
  let equal = 0;
  let suites = 0;
  let skipped = "";
  try {
    const clang = ctx.targetLinux && !ctx.useWsl ? (await runBatch(ctx, [{ bin: "clang", args: ["--version"] }]))[0].code === 0 : false;
    if (!clang) { skipped = ctx.targetLinux && !ctx.useWsl ? "no clang" : "not a Linux host"; return; }
    const runtime = path.join(repoRoot, "runtime");
    const found = readdirSync(runtime).filter((f) => f.endsWith(".c") && !/^avo_os_/.test(f));
    if (found.join() !== PORTABLE.join()) throw new Error(`the portable sources are now ${found.join()}`);

    const system = readFileSync(path.join(runtime, "avo_os.h"), "utf8");
    const own = system.split("\n").filter((l) => /^[\w ]+\*?avo_bytes_\w+\(/.test(l)).join("\n");
    const bridge = hostBridge([system.split("\n").filter((l) => !/^[\w ]+\*?avo_bytes_\w+\(/.test(l)).join("\n")], own);
    const hidden = [...own.matchAll(/(avo_bytes_\w+)\(/g)].map((m) => m[1]);
    writeFileSync(at("bridge.c"), `${hidden.map((n) => `#define ${n} unused_${n}`).join("\n")}\n#include "avo_os.h"\n${hidden.map((n) => `#undef ${n}`).join("\n")}\n${bridge.code}`);
    writeFileSync(at("start.c"), "__attribute__((ms_abi)) int target_main(int count, char **args);\nint main(int count, char **args) { return target_main(count, args); }\n");
    const include = `-I${runtime}`;

    const programs = [
      ...collectAvoFiles(path.join(repoRoot, "tests", "run")).map((file) => ({ file, mode: [] })),
      ...[path.join(repoRoot, "tests", "traps"), path.join(ctx.testsRoot, "fail_runtime")].flatMap((d) => collectAvoFiles(d)).map((file) => ({ file, mode: ["--test"] })),
    ].map((p, i) => ({ ...p, name: `p${i}`, label: path.relative(repoRoot, p.file) }));
    const target = createWindowsTarget(dir, at);
    const [ran, problem] = await Promise.all([
      runBatch(ctx, [
        ...programs.map((p) => ({ bin: ctx.targetAvo, args: ["interp", "--rc", ...p.mode, p.file], timeoutMs: 120000 })),
        { bin: "gcc", args: ["-std=c11", "-O1", "-w", include, "-c", at("bridge.c"), "-o", at("bridge.o")] },
        { bin: "gcc", args: ["-std=c11", "-O1", "-c", at("start.c"), "-o", at("start.o")] },
        { bin: "gcc", args: ["-std=c11", "-O1", "-w", include, ...hidden.map((n) => `-D${n}=host_${n}`), "-c", path.join(runtime, "avo_os_posix.c"), "-o", at("system.o")] },
      ]),
      target.compile(ctx, [
        ...PORTABLE.map((f) => ({ source: path.join(runtime, f), object: `run-${f}`, flags: [...TARGET, include, "-DAVO_RT_CHECK"] })),
        ...PORTABLE.map((f) => ({ source: path.join(runtime, f), object: `suite-${f}`, flags: [...TARGET, include, "-DAVO_RT_TEST"] })),
        ...SUITES.map((f) => ({ source: path.join(runtime, "tests", `${f}.c`), object: f, flags: [...TARGET, include, "-DAVO_RT_TEST"] })),
      ], bridge.names),
    ]);
    const native = ran.splice(programs.length);
    for (const r of native) if (r.code !== 0) failures.push(`the host side does not compile: ${r.stderr.slice(0, 1500)}`);
    if (problem) failures.push(`the runtime does not compile for Windows: ${problem.slice(0, 1500)}`);
    if (failures.length) return;

    const short = programs.filter((p, i) => { p.interp = ran[i]; return !/MIR interpreter does not support/.test(ran[i].stderr); });
    const emitted = await runBatch(ctx, short.map((p) => ({ bin: ctx.targetAvo, args: ["build", ...p.mode, p.file, "--emit-c", at(`${p.name}.c`)], timeoutMs: 60000 })));
    emitted.forEach((r, i) => { if (r.code !== 0) failures.push(`${short[i].label}: not translated: ${r.stderr.slice(0, 300)}`); });
    if (failures.length) return;
    const bad = await target.compile(ctx, short.map((p) => ({ source: `${p.name}.c`, object: p.name, flags: [...TARGET, include, "-DAVO_RT_CHECK"] })), bridge.names);
    if (bad) { failures.push(`a program does not compile for Windows: ${bad.slice(0, 1500)}`); return; }

    const host = [at("start.o"), at("bridge.o"), at("system.o"), "-lm", "-no-pie", "-z", "noexecstack"];
    const link = (name, variant) => ({ bin: "gcc", args: [at(`${name}.o`), ...PORTABLE.map((f) => at(`${variant}-${f}.o`)), ...host, "-o", at(name)], timeoutMs: 60000 });
    const linked = await runBatch(ctx, [...short.map((p) => link(p.name, "run")), ...SUITES.map((f) => link(f, "suite"))]);
    linked.forEach((r, i) => { if (r.code !== 0) failures.push(`${i < short.length ? short[i].label : SUITES[i - short.length]}: does not link: ${r.stderr.slice(0, 600)}`); });
    if (failures.length) return;
    mkdirSync(at("temp"));
    const results = await runBatch(ctx, [...short.map((p) => p.name), ...SUITES].map((name) => ({ bin: "env", args: [`TMPDIR=${at("temp")}`, at(name)], timeoutMs: 60000 })));
    results.forEach((r, i) => {
      if (i < short.length) {
        const difference = differenceFromInterpreter(r, short[i].interp);
        if (difference) failures.push(`${short[i].label}: ${difference}`); else equal++;
      } else if (r.code !== 0) failures.push(`runtime/tests/${SUITES[i - short.length]}.c: exit ${r.code} ${normLf(r.stdout + r.stderr).slice(0, 600)}`);
      else suites++;
    });
  } catch (err) {
    failures.push(err.stack || String(err));
  } finally {
    rmSync(dir, { recursive: true, force: true });
    for (const f of failures) console.log(`FAIL ${f}`);
    console.log(`SUMMARY: ${failures.length ? "FAIL" : skipped ? "SKIPPED" : "PASS"} test-windows-target (${skipped || `equal to interpreter=${equal}, runtime suites=${suites}/${SUITES.length}`}, failures=${failures.length}, ${Date.now() - start} ms)`);
    process.exitCode = failures.length ? 1 : 0;
  }
}

main();
