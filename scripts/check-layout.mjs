#!/usr/bin/env node
// Validate emitted layout metadata against the host C compiler.
import { mkdtempSync, mkdirSync, rmSync, writeFileSync } from "node:fs";
import path from "node:path";
import { createContext, parseCommonArgs, repoRoot, runBatch, toTargetPath } from "./lib.mjs";

function parseDump(output) {
  const entries = new Map();
  entries.closures = new Map();
  for (const line of output.split(/\r?\n/)) {
    if (!line || /^target x86_64-(linux|windows) pointer_size=8 pointer_align=8$/.test(line)) continue;
    const t = /^type (\d+) (.+) size=(\d+) align=(\d+) object_size=(-?\d+) object_align=(\d+) stride=(-?\d+) element=(-?\d+) entry_size=(\d+) entry_align=(\d+) tag=(-?\d+) payload=(-?\d+)$/.exec(line);
    if (t) {
      if (entries.has(+t[1])) throw new Error(`duplicate type: ${line}`);
      entries.set(Number(t[1]), { id: Number(t[1]), name: t[2], size: +t[3], align: +t[4], objectSize: +t[5], objectAlign: +t[6], stride: +t[7], element: +t[8], entrySize: +t[9], entryAlign: +t[10], tag: +t[11], payload: +t[12], fields: [] });
      continue;
    }
    const f = /^field (\d+) (-?\d+) (\S+) offset=(\d+) size=(\d+) align=(\d+) type=(-?\d+)$/.exec(line);
    if (f) {
      const entry = entries.get(+f[1]);
      if (!entry) throw new Error(`field without type: ${line}`);
      entry.fields.push({ variant: +f[2], name: f[3], offset: +f[4], size: +f[5], align: +f[6], ty: +f[7] });
      continue;
    }
    const c = /^closure (\d+) (-?\d+) size=(-?\d+) align=(\d+) captures=(\d+)$/.exec(line);
    if (c) {
      const key = `${c[1]}:${c[2]}`;
      if (entries.closures.has(key)) throw new Error(`duplicate closure: ${line}`);
      entries.closures.set(key, { size: +c[3], align: +c[4], count: +c[5], captures: [] });
      continue;
    }
    const cap = /^capture (\d+) (-?\d+) (\d+) (\S+) offset=(\d+) size=(\d+) align=(\d+) type=(-?\d+)$/.exec(line);
    if (cap) {
      const closure = entries.closures.get(`${cap[1]}:${cap[2]}`);
      if (!closure || +cap[3] !== closure.captures.length) throw new Error(`invalid capture: ${line}`);
      closure.captures.push({ name: cap[4], offset: +cap[5], size: +cap[6], align: +cap[7], ty: +cap[8] });
      continue;
    }
    throw new Error(`unrecognized layout line: ${line}`);
  }
  return entries;
}

function ctype(entry) {
  const primitives = { "()": "uint8_t", bool: "_Bool", i8: "int8_t", u8: "uint8_t", i16: "int16_t", u16: "uint16_t", i32: "int32_t", u32: "uint32_t", i64: "int64_t", u64: "uint64_t", f32: "float", f64: "double" };
  if (primitives[entry.name]) return primitives[entry.name];
  if (entry.size === 16 && entry.name.startsWith("std.arena.Id<")) return "struct avo_id";
  return "void *";
}

function generate(entries) {
  const out = ["#include <stdint.h>", "#include <stddef.h>", "struct avo_id { uint64_t pool_id; uint32_t index; uint32_t generation; };", "_Static_assert(sizeof(void *) == 8, \"pointer width\");"];
  out.push('_Static_assert(sizeof(struct avo_id) == 16 && _Alignof(struct avo_id) == 8, "id layout");');
  out.push('_Static_assert(offsetof(struct avo_id, pool_id) == 0 && offsetof(struct avo_id, index) == 8 && offsetof(struct avo_id, generation) == 12, "id fields");');
  for (const e of entries.values()) out.push(`typedef ${ctype(e)} slot_${e.id};`);
  for (const e of entries.values()) {
    out.push(`_Static_assert(sizeof(slot_${e.id}) == ${e.size}, "slot ${e.id} size");`);
    out.push(`_Static_assert(_Alignof(slot_${e.id}) == ${e.align}, "slot ${e.id} align");`);
    if (e.element >= 0) out.push(`_Static_assert(sizeof(slot_${e.element}) == ${e.stride}, "list ${e.id} stride");`);
    if (e.objectSize <= 0) {
      if (e.name.startsWith("std.arena.Id<") && e.size === 16) for (const f of e.fields) {
        out.push(`_Static_assert(offsetof(struct avo_id, ${f.name}) == ${f.offset}, "id ${f.name} offset");`);
        out.push(`_Static_assert(sizeof(((struct avo_id *)0)->${f.name}) == ${f.size}, "id ${f.name} size");`);
      }
      continue;
    }
    const mapFields = e.fields.filter((f) => f.variant === -2);
    if (e.entrySize) {
      if (mapFields.length !== 3) throw new Error(`invalid map entry fields for ${e.name}`);
      out.push(`struct entry_${e.id} {`);
      mapFields.forEach((f, i) => out.push(`  slot_${f.ty} f${i};`));
      out.push("};");
      out.push(`_Static_assert(sizeof(struct entry_${e.id}) == ${e.entrySize}, "entry ${e.id} size");`);
      out.push(`_Static_assert(_Alignof(struct entry_${e.id}) == ${e.entryAlign}, "entry ${e.id} align");`);
      mapFields.forEach((f, i) => {
        out.push(`_Static_assert(offsetof(struct entry_${e.id}, f${i}) == ${f.offset}, "entry ${e.id} field ${i} offset");`);
        out.push(`_Static_assert(sizeof(((struct entry_${e.id} *)0)->f${i}) == ${f.size}, "entry ${e.id} field ${i} size");`);
        out.push(`_Static_assert(_Alignof(slot_${f.ty}) == ${f.align}, "entry ${e.id} field ${i} align");`);
      });
    } else if (mapFields.length) throw new Error(`map fields without entry layout: ${e.name}`);
    const regular = e.fields.filter((f) => f.variant === -1);
    const variants = new Map();
    for (const f of e.fields.filter((f) => f.variant >= 0)) {
      if (!variants.has(f.variant)) variants.set(f.variant, []);
      variants.get(f.variant).push(f);
    }
    out.push(`struct obj_${e.id} {`);
    regular.forEach((f, i) => out.push(f.name === "code" && f.ty < 0 ? `  void (*f${i})(void);` : `  ${f.ty < 0 ? "void *" : `slot_${f.ty}`} f${i};`));
    if (variants.size) {
      out.push("  union {");
      for (const [v, fields] of variants) {
        out.push("    struct {");
        fields.forEach((f, i) => out.push(`      ${f.ty < 0 ? "void *" : `slot_${f.ty}`} f${i};`));
        out.push(`    } v${v};`);
      }
      out.push("  } payload;");
    }
    out.push("};");
    out.push(`_Static_assert(sizeof(struct obj_${e.id}) == ${e.objectSize}, "object ${e.id} size");`);
    out.push(`_Static_assert(_Alignof(struct obj_${e.id}) == ${e.objectAlign}, "object ${e.id} align");`);
    regular.forEach((f, i) => {
      out.push(`_Static_assert(offsetof(struct obj_${e.id}, f${i}) == ${f.offset}, "object ${e.id} field ${i} offset");`);
      out.push(`_Static_assert(sizeof(((struct obj_${e.id} *)0)->f${i}) == ${f.size}, "object ${e.id} field ${i} size");`);
      out.push(`_Static_assert(_Alignof(${f.name === "code" && f.ty < 0 ? "void (*)(void)" : f.ty < 0 ? "void *" : `slot_${f.ty}`}) == ${f.align}, "object ${e.id} field ${i} align");`);
    });
    for (const [v, fields] of variants) fields.forEach((f, i) => {
      out.push(`_Static_assert(offsetof(struct obj_${e.id}, payload.v${v}.f${i}) == ${f.offset}, "object ${e.id} variant ${v} field ${i} offset");`);
      out.push(`_Static_assert(sizeof(((struct obj_${e.id} *)0)->payload.v${v}.f${i}) == ${f.size}, "object ${e.id} variant ${v} field ${i} size");`);
      out.push(`_Static_assert(_Alignof(${f.ty < 0 ? "void *" : `slot_${f.ty}`}) == ${f.align}, "object ${e.id} variant ${v} field ${i} align");`);
    });
  }
  let envIndex = 0;
  for (const closure of entries.closures.values()) {
    if (closure.captures.length !== closure.count) throw new Error("closure capture count mismatch");
    if (!closure.count) {
      if (closure.size !== 0 || closure.align !== 1) throw new Error("invalid empty capture environment");
      continue;
    }
    const env = `env_${envIndex++}`;
    out.push(`struct ${env} {`);
    closure.captures.forEach((f, i) => out.push(`  slot_${f.ty} f${i};`));
    out.push("};");
    out.push(`_Static_assert(sizeof(struct ${env}) == ${closure.size}, "${env} size");`);
    out.push(`_Static_assert(_Alignof(struct ${env}) == ${closure.align}, "${env} align");`);
    closure.captures.forEach((f, i) => {
      out.push(`_Static_assert(offsetof(struct ${env}, f${i}) == ${f.offset}, "${env} capture ${i} offset");`);
      out.push(`_Static_assert(sizeof(((struct ${env} *)0)->f${i}) == ${f.size}, "${env} capture ${i} size");`);
      out.push(`_Static_assert(_Alignof(slot_${f.ty}) == ${f.align}, "${env} capture ${i} align");`);
    });
  }
  out.push("int main(void) { return 0; }");
  return out.join("\n") + "\n";
}

const TARGETS = ["x86_64-linux", "x86_64-windows"];
// clang knows the Windows x64 data layout, so the assertions also run against it on a Linux host.
const CLANG_TRIPLE = { "x86_64-linux": "x86_64-unknown-linux-gnu", "x86_64-windows": "x86_64-pc-windows-msvc" };

// Fixtures whose complete dump is compiled. `check` sees the parsed layouts of one target.
const FIXTURES = [
  { file: "tests/layout/composites.avo", required: ["Small", "Node", "Choice", "Typed<u64>", "u8?", "Result<u8, i64>", "std.arena.Id<i64>", "std.arena.Pool<i64>", "[std.arena.Id<i64>]", "{bool: u8}", "{i64: std.arena.Id<i64>}"] },
  { file: "tests/layout/boundary.avo", required: ["Packed", "Packet", "std.arena.Id<i64>", "(u8?, i64)?", "{bool: (u8, i64)}"] },
  { file: "tests/layout/scalars-and-library.avo", required: ["Units", "Empty", "Wide", "Box<(u8, bool)>", "i64??", "[()]", "Result<(), str>", "std.io.IoError", "ffi.Ptr<u8>?", "{bool: i32}?"] },
  { file: "tests/layout/closure-env.avo", required: [], check: (layouts) => {
    const envs = [...layouts.closures.values()];
    const has = (size, offsets) => envs.some((e) => e.size === size && e.captures.map((f) => f.offset).join() === offsets.join());
    if (!has(16, [0, 8]) || !has(1, [0]) || !has(8, [0])) throw new Error("missing concrete closure environments");
  } },
  // The compiler's own source: the largest real program, needed for self-hosting.
  { file: "src/main.avo", required: ["std.json.JsonError", "sema.hir.HirProgram"] },
];

function expect(condition, message) {
  if (!condition) throw new Error(message);
}

async function checkRejections(ctx, layout) {
  const file = (name) => path.join(repoRoot, "tests", "layout", name);
  const [opaque, target, generic, badId, unknownId] = await runBatch(ctx, [
    layout(file("unsupported.avo"), "x86_64-linux"),
    layout(file("composites.avo"), "unknown-target"),
    layout(file("generic-params.avo"), "x86_64-linux"),
    layout(file("composites.avo"), "x86_64-linux", ["not-a-number"]),
    layout(file("composites.avo"), "x86_64-linux", ["999999"]),
  ]);
  expect(opaque.code === 1 && opaque.stderr.includes("error[E4017]: Layout of type 'TaskScope'"), "unsupported type was not rejected with E4017");
  expect(target.code === 2, "unknown target was not rejected");
  expect(generic.code === 0, `generic parameter layout failed: ${generic.stderr}`);
  expect(badId.code === 2, "invalid type ID was not rejected");
  expect(unknownId.code === 1 && unknownId.stderr.includes("error[E4017]"), "unknown type ID was not rejected with E4017");
}

// Requests the objects of a growing generic type one step at a time.
async function growingGeneric(ctx, layout) {
  const file = path.join(repoRoot, "tests", "layout", "recursive.avo");
  const ids = [];
  let dump = "";
  for (const name of ["Grow<[i64]>", "Grow<[[i64]]>", null]) {
    const run = (await runBatch(ctx, [layout(file, "x86_64-linux", ids.map(String))]))[0];
    expect(run.code === 0, `recursive layout failed: ${run.stderr}`);
    dump = run.stdout;
    const types = [...parseDump(dump).values()];
    expect(ids.every((id) => types.find((t) => t.id === id)?.objectSize === 24), "requested recursive type has no object");
    if (!name) break;
    const next = types.find((t) => t.name === name);
    expect(next && next.objectSize === -1, `missing unrequested recursive type ${name}`);
    ids.push(next.id);
  }
  return dump;
}

// A check that cannot fail proves nothing: every one of these changed dumps must be rejected by the compiler.
function corruptions(dump) {
  const change = (pattern, replace) => {
    const changed = dump.replace(pattern, replace);
    expect(changed !== dump, `corruption pattern not found: ${pattern}`);
    return changed;
  };
  return {
    "field offset": change(/^(field \d+ -1 b offset=)24/m, "$132"),
    "object size": change(/^(type \d+ Small .* object_size=)40/m, "$148"),
    "list stride": change(/^(type \d+ \[std\.arena\.Id<i64>\] .* stride=)16/m, "$18"),
    "map entry size": change(/^(type \d+ \{bool: u8\} .* entry_size=)16/m, "$124"),
    "payload offset": change(/^(field \d+ 2 b offset=)32/m, "$124"),
  };
}

async function main() {
  const ctx = await createContext(parseCommonArgs(process.argv));
  const base = path.join(repoRoot, ".avocet", "tmp");
  mkdirSync(base, { recursive: true });
  const dir = mkdtempSync(path.join(base, "layout-"));
  const sanitize = ctx.targetLinux && process.argv.includes("--sanitize");
  const layout = (file, target, ids = []) => ({ bin: ctx.targetAvo, args: ["layout", toTargetPath(ctx, file), "--target", target, ...ids.flatMap((id) => ["--type", id])] });
  let failed = 0, sources = 0, rejected = 0, windowsAbi = "checked";
  try {
    await checkRejections(ctx, layout);
    const units = []; // { label, target, source, exe }
    const add = (label, target, dump) => {
      const name = `${units.length}-${label.replace(/[^\w]+/g, "-")}-${target}`;
      const source = path.join(dir, `${name}.c`);
      const layouts = parseDump(dump);
      writeFileSync(source, generate(layouts));
      units.push({ label, target, source, exe: path.join(dir, name + (ctx.targetLinux ? "" : ".exe")) });
      return layouts;
    };
    const dumps = await runBatch(ctx, FIXTURES.flatMap((f) => TARGETS.map((target) => layout(path.join(repoRoot, f.file), target))));
    FIXTURES.forEach((fixture, i) => {
      const pair = dumps.slice(2 * i, 2 * i + 2);
      pair.forEach((run, t) => {
        expect(run.code === 0, `${fixture.file} ${TARGETS[t]} layout failed: ${run.stderr}`);
        const layouts = add(fixture.file, TARGETS[t], run.stdout);
        const names = new Set([...layouts.values()].map((e) => e.name));
        for (const name of fixture.required) expect(names.has(name), `${fixture.file}: missing layout ${name}`);
        fixture.check?.(layouts);
      });
      const body = pair.map((run) => run.stdout.replace(/^target [^\n]*\n/, ""));
      expect(body[0] === body[1], `${fixture.file}: x86-64 target layouts differ`);
    });
    add("recursive", "x86_64-linux", await growingGeneric(ctx, layout));
    sources = units.length;

    const flags = ["-std=c11", "-Wall", "-Wextra", "-Werror"];
    const clang = (target, source) => ({ bin: "clang", args: [`--target=${CLANG_TRIPLE[target]}`, ...flags, "-ffreestanding", "-fsyntax-only", toTargetPath(ctx, source)] });
    const report = (stage, items, runs) => runs.forEach((run, i) => {
      if (run.code !== 0) { failed++; process.stderr.write(`${stage} ${items[i].label} ${items[i].target}: ${run.stderr.split("\n").slice(0, 8).join("\n")}\n`); }
    });
    const probe = path.join(dir, "probe.c");
    writeFileSync(probe, "int probe;\n");
    const hasClang = (await runBatch(ctx, [clang("x86_64-windows", probe)]))[0].code === 0;
    if (hasClang) report("clang", units, await runBatch(ctx, units.map((u) => clang(u.target, u.source))));
    else windowsAbi = "skipped, no clang";
    report("gcc", units, await runBatch(ctx, units.map((u) => ({ bin: "gcc", args: [...flags, ...(sanitize ? ["-fsanitize=address,undefined"] : []), toTargetPath(ctx, u.source), "-o", toTargetPath(ctx, u.exe)] }))));
    if (!failed) report("run", units, await runBatch(ctx, units.map((u) => sanitize
      ? { bin: "env", args: ["ASAN_OPTIONS=detect_leaks=0", toTargetPath(ctx, u.exe)] } : { bin: toTargetPath(ctx, u.exe), args: [] })));

    const broken = Object.entries(corruptions(dumps[0].stdout)).map(([label, dump], i) => {
      const source = path.join(dir, `broken-${i}.c`);
      writeFileSync(source, generate(parseDump(dump)));
      return { label, source };
    });
    const runs = await runBatch(ctx, broken.map((b) => ({ bin: "gcc", args: [...flags, "-fsyntax-only", toTargetPath(ctx, b.source)] })));
    runs.forEach((run, i) => {
      if (run.code !== 0 && /static assertion failed/.test(run.stderr)) rejected++;
      else { failed++; process.stderr.write(`changed ${broken[i].label} was not detected\n`); }
    });
  } catch (err) { failed++; process.stderr.write(`${err.message}\n`); }
  finally {
    if (process.argv.includes("--keep")) console.log(`layout artifacts: ${dir}`);
    else rmSync(dir, { recursive: true, force: true });
  }
  console.log(`SUMMARY: ${failed ? "FAIL" : "PASS"} check-layout (targets=${TARGETS.length}, sources=${sources}, corruptions_rejected=${rejected}, windows_abi=${windowsAbi}, failed=${failed})`);
  if (failed) process.exitCode = 1;
}
main().catch((err) => { process.stderr.write(`${err.message}\n`); console.log("SUMMARY: FAIL check-layout (fatal)"); process.exitCode = 1; });
