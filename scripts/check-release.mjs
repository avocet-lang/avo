#!/usr/bin/env node
// Checks value descriptors: the table of every program that reaches the RC stage is compiled together with the runtime
// and runtime/tests/generated/descriptors.c, which builds and releases values of all described types.
import { mkdtempSync, mkdirSync, readdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import path from "node:path";
import { collectAvoFiles, createContext, parseCommonArgs, repoRoot, runBatch, toTargetPath } from "./lib.mjs";

const REJECTED = [
  { file: "tests/release/growing_type.avo", text: "error[E4017]: Generic type 'Grow' contains ever larger instances of itself" },
];

// Changes to the table of value_shapes.avo that the generic test must notice.
const SHAPES = "tests/release/value_shapes.avo";
const row = (text, name, edit) => text.replace(new RegExp(`(/\\* \\d+ \\*/ \\{"${name}", desc_fields \\+ )(\\d+)(, [^,]+, )(\\d+), (\\d+), (\\d+), (\\d+), (\\d+), (\\d+)`), (_, a, start, b, ...v) => {
  const d = { start: +start, fields: +v[0], variants: +v[1], size: +v[2], slot: +v[3], cls: +v[4], counted: +v[5] };
  edit(d);
  return `${a}${d.start}${b}${d.fields}, ${d.variants}, ${d.size}, ${d.slot}, ${d.cls}, ${d.counted}`;
});
const CORRUPTIONS = {
  "uncounted record": (t) => row(t, "Node", (d) => { d.counted = 0; }),
  "forgotten last field": (t) => row(t, "Node", (d) => { d.fields -= 1; }),
  "fields of another type": (t) => row(t, "Node", (d) => { d.start += 1; }),
  "short object": (t) => row(t, "Node", (d) => { d.size -= 8; }),
  "wrong storage class": (t) => row(t, "\\[Node\\]", (d) => { d.cls = 1; }),
  "missing variant": (t) => row(t, "Shape", (d) => { d.variants -= 1; }),
};

async function main() {
  const ctx = await createContext(parseCommonArgs(process.argv));
  const base = path.join(repoRoot, ".avocet", "tmp");
  mkdirSync(base, { recursive: true });
  const dir = mkdtempSync(path.join(base, "release-"));
  const runtime = path.join(repoRoot, "runtime");
  const flags = ["-std=c11", "-Wall", "-Wextra", "-Werror", "-g", "-O1", "-DAVO_RT_TEST", ...(ctx.targetLinux ? ["-fsanitize=address,undefined", "-fno-sanitize-recover=all"] : ["-DAVO_RT_CHECK"])];
  const target = (f) => toTargetPath(ctx, f);
  const failures = [];
  const totals = { programs: 0, objects: 0, injected: 0 };
  try {
    const rejected = new Set(REJECTED.map((r) => path.join(repoRoot, r.file)));
    const programs = ["tests/run", "tests/release"].flatMap((d) => collectAvoFiles(path.join(repoRoot, d))).filter((f) => !rejected.has(f));
    const dumps = await runBatch(ctx, [
      ...REJECTED.map((r) => ({ bin: ctx.targetAvo, args: ["release-plan", target(path.join(repoRoot, r.file))] })),
      ...programs.map((f) => ({ bin: ctx.targetAvo, args: ["release-plan", target(f), "--emit-c"] })),
    ]);
    REJECTED.forEach((r, i) => { if (dumps[i].code !== 1 || !dumps[i].stderr.includes(r.text)) failures.push(`${r.file}: not rejected as expected: ${dumps[i].stderr}`); });
    // The runtime and the test are the same for all tables and are compiled once.
    const shared = [...readdirSync(runtime).filter((f) => f.endsWith(".c")).map((f) => path.join(runtime, f)), path.join(runtime, "tests", "generated", "descriptors.c")]
      .map((source, i) => ({ source, object: path.join(dir, `shared-${i}.o`) }));
    for (const r of await runBatch(ctx, shared.map((s) => ({ bin: "gcc", args: [...flags, "-c", target(s.source), "-o", target(s.object)] })))) if (r.code !== 0) failures.push(r.stderr);
    const units = [];
    programs.forEach((file, i) => {
      const r = dumps[REJECTED.length + i];
      if (r.code !== 0) { failures.push(`${file}: ${r.stderr}`); return; }
      const source = path.join(dir, `table-${i}.c`);
      writeFileSync(source, `#include "avo_rt.h"\nextern const avo_desc avo_descs[];\nextern const uint32_t avo_desc_count;\n${r.stdout}`);
      units.push({ file: path.relative(repoRoot, file), source, exe: path.join(dir, `table-${i}${ctx.targetLinux ? "" : ".exe"}`) });
    });
    const shapes = units.find((u) => u.file === SHAPES);
    const originals = shapes ? readFileSync(shapes.source, "utf8") : "";
    for (const [name, change] of Object.entries(CORRUPTIONS)) {
      const text = change(originals);
      if (text === originals) { failures.push(`corruption '${name}' did not change the table`); continue; }
      const stem = path.join(dir, `corrupt-${units.length}`);
      writeFileSync(`${stem}.c`, text);
      units.push({ file: `corruption '${name}'`, corrupt: true, source: `${stem}.c`, exe: `${stem}${ctx.targetLinux ? "" : ".exe"}` });
    }
    if (!failures.length) {
      const built = await runBatch(ctx, units.map((u) => ({ bin: "gcc", args: [...flags, "-I", target(runtime), target(u.source), ...shared.map((s) => target(s.object)), "-o", target(u.exe)] })));
      built.forEach((r, i) => { if (r.code !== 0) failures.push(`${units[i].file}: table does not compile\n${r.stderr.slice(0, 1500)}`); });
    }
    if (!failures.length) {
      const runs = await runBatch(ctx, units.map((u) => ({ bin: target(u.exe), args: [] })));
      runs.forEach((r, i) => {
        if (units[i].corrupt) {
          if (r.code === 0) failures.push(`${units[i].file} was not detected`);
          return;
        }
        const m = /^objects=(\d+) injected=(\d+)$/m.exec(r.stdout);
        if (r.code !== 0 || !m) { failures.push(`${units[i].file}: exit ${r.code}\n${(r.stdout + r.stderr).slice(0, 2000)}`); return; }
        totals.programs++;
        totals.objects += +m[1];
        totals.injected += +m[2];
      });
    }
  } catch (err) { failures.push(err.stack); }
  finally { rmSync(dir, { recursive: true, force: true }); }
  for (const f of failures.slice(0, 10)) process.stderr.write(`${f}\n`);
  console.log(`SUMMARY: ${failures.length ? "FAIL" : "PASS"} check-release (programs=${totals.programs}, described_objects=${totals.objects}, injected_failures=${totals.injected}, rejected=${REJECTED.length}, corruptions=${Object.keys(CORRUPTIONS).length}, failed=${failures.length})`);
  if (failures.length) process.exitCode = 1;
}
main().catch((err) => { process.stderr.write(`${err.stack}\n`); console.log("SUMMARY: FAIL check-release (fatal)"); process.exitCode = 1; });
