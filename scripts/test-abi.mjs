#!/usr/bin/env node
// Calls between translated functions and C code that another compiler built. See docs/rfcs/0006-target-abi.md.
// Every program is built for both calling conventions of x86-64: the one of the host, and the other one through the
// function attribute of GCC and clang. On Linux, clang also compiles the program for Windows itself, where `long` has 32
// bits, and the assembler code runs on the host. So a Linux host checks the calls of Windows x64 as well.
// usage: test-abi.mjs [--no-build] [--linux] [--jobs n] [--seed n] [--keep]
import { mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import path from "node:path";
import { createContext, parseCommonArgs, repoRoot, runBatch, toTargetPath } from "./lib.mjs";

const FLAGS = ["-std=c11", "-ffp-contract=off", "-fno-strict-aliasing", "-Wall", "-Wextra", "-Werror", "-Wno-array-bounds"];

// name: C type and pairs of the same value in Avocet and in C. The values are the limits, negative ones first.
const SCALARS = {
  i8: ["int8_t", ["-128", "INT8_MIN"], ["-1", "-1"], ["127", "INT8_MAX"]],
  i16: ["int16_t", ["-32768", "INT16_MIN"], ["-2", "-2"], ["32767", "INT16_MAX"]],
  i32: ["int32_t", ["-2147483648", "INT32_MIN"], ["-3", "-3"], ["2147483647", "INT32_MAX"]],
  i64: ["int64_t", ["-9223372036854775807", "-INT64_MAX"], ["-4", "-4"], ["9223372036854775807", "INT64_MAX"]],
  u8: ["uint8_t", ["255", "UINT8_MAX"], ["128", "128"], ["0", "0"]],
  u16: ["uint16_t", ["65535", "UINT16_MAX"], ["32768", "32768"], ["1", "1"]],
  u32: ["uint32_t", ["4294967295", "UINT32_MAX"], ["2147483648", "UINT32_C(2147483648)"], ["2", "2"]],
  u64: ["uint64_t", ["18446744073709551615", "UINT64_MAX"], ["9223372036854775808", "UINT64_C(9223372036854775808)"], ["3", "3"]],
  f32: ["float", ["-1.5", "-1.5f"], ["0.25", "0.25f"], ["16777216.0", "16777216.0f"]],
  f64: ["double", ["-2.5", "-2.5"], ["0.1", "0.1"], ["1e300", "1e300"]],
  bool: ["bool", ["true", "true"], ["false", "false"]],
  "()": ["avo_unit", ["()", "0"]],
  str: ["void *", ['"first"', '"first"'], ['"second one"', '"second one"'], ['""', '""']],
  id: ["avo_id"], // the values are arguments, because a program cannot write an Id
};
const AVO_TYPE = (t) => (t === "id" ? "Id<i64>" : t);
const ALL = Object.keys(SCALARS);

function random(seed) {
  let a = seed >>> 0;
  return (n) => {
    a = (a + 0x6d2b79f5) >>> 0;
    let t = Math.imul(a ^ (a >>> 15), 1 | a);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) % n;
  };
}

const times = (n, t) => Array(n).fill(t);
// Where a convention changes: the last register, the first stack slot, and an Id that does not fit the registers left.
const DIRECTED = [
  ...ALL.map((t) => ({ params: [t], result: t })),
  ...[2, 3, 4, 5, 6, 7].map((n) => ({ params: [...times(n, "i64"), "id", "i64"], result: "id" })),
  ...[3, 4, 7, 8, 9].map((n) => ({ params: [...times(n, "f64"), "id", "f32"], result: "f32" })),
  { params: times(14, "i8"), result: "i8" },
  { params: times(14, "u16"), result: "u16" },
  { params: times(14, "bool"), result: "bool" },
  { params: times(14, "f32"), result: "f64" },
  { params: times(14, "()"), result: "()" },
  { params: times(5, "id"), result: "id" },
  { params: times(8, ["i8", "f64"]).flat(), result: "i16" },
  { params: ["str", ...times(4, ["f32", "u8", "id"]).flat(), "str"], result: "str" },
  { params: [], result: "u8" },
];

function cases(next) {
  const pick = () => ALL[next(ALL.length)];
  const made = [...DIRECTED];
  for (let i = 0; i < 60; i++) made.push({ params: Array.from({ length: 1 + next(15) }, pick), result: pick() });
  return made.map(({ params, result }, i) => {
    const value = (t) => (t === "id" ? { id: next(1000) } : SCALARS[t][1 + next(SCALARS[t].length - 1)]);
    return { i, params: params.map((t) => ({ t, v: value(t) })), result: { t: result, v: value(result) } };
  });
}

// --- The Avocet side ---

const same = (name, { t, v }) => (t === "id" ? `${name}.index == ${v.id} and ${name}.generation == ${v.id + 1}` : `${name} == ${v[0]}`);
const shape = (c) => `fn(${c.params.map((p) => AVO_TYPE(p.t)).join(", ")}) -> ${AVO_TYPE(c.result.t)}`;

// An Id result is the parameter `id`, which every function gets first.
function avoFunctions(c) {
  const names = c.params.map((p, k) => `a${k}: ${AVO_TYPE(p.t)}`);
  const checks = c.params.map((p, k) => `    assert ${same(`a${k}`, p)}, "g${c.i} parameter ${k}"\n`).join("");
  const value = c.result.t === "id" ? "id" : c.result.v[0];
  // Every Id argument that the program passes is its own parameter, so that C decides the bits.
  const ids = c.params.filter((p) => p.t === "id").length;
  const idNames = Array.from({ length: ids }, (_, k) => `i${k}: Id<i64>`);
  let used = 0;
  const args = c.params.map((p) => (p.t === "id" ? `i${used++}` : p.v[0]));
  const resultIs = c.result.t === "id" ? `r.index == ${c.result.v.id} and r.generation == ${c.result.v.id + 1}` : `r == ${value}`;
  return `fn g${c.i}(${[`id: Id<i64>`, ...names].join(", ")}) -> ${AVO_TYPE(c.result.t)} {\n${checks}    return ${value}\n}\n` +
    `fn c${c.i}(${[`f: ${shape(c)}`, ...idNames].join(", ")}) -> ${AVO_TYPE(c.result.t)} {\n    let r = f(${args.join(", ")})\n    assert ${resultIs}, "result of c${c.i}"\n    return r\n}\n`;
}

const isId = (t) => t === "id";
function avoValue(p, id) { return isId(p.t) ? id : p.v[0]; }

function records(next) {
  const field = () => { const t = ALL[next(ALL.length)]; return { t, v: isId(t) ? { id: 7 } : SCALARS[t][1 + next(SCALARS[t].length - 1)] }; };
  const fixed = ["i8", "i64", "bool", "f32", "id", "()", "u16", "f64", "u8", "str", "i16", "u32"].map((t) => ({ t, v: isId(t) ? { id: 7 } : SCALARS[t][1] }));
  return [fixed, ...Array.from({ length: 12 }, () => Array.from({ length: 1 + next(12) }, field))].map((fields, i) => ({ i, fields }));
}

function avoRecord({ i, fields }) {
  const list = fields.map((f, k) => `f${k}: ${AVO_TYPE(f.t)}`).join(", ");
  const types = fields.map((f) => AVO_TYPE(f.t)).join(", ");
  const values = fields.map((f) => avoValue(f, "id")).join(", ");
  const checks = fields.map((f, k) => `    assert ${same(`r.f${k}`, f)}, "record ${i} field ${k}"\n`).join("");
  return `struct R${i} { ${list} }\nenum E${i} { None One(bool, ${types}) Two(${types}) }\n` +
    `fn r${i}(id: Id<i64>) -> R${i} { return R${i} { ${fields.map((f, k) => `f${k}: ${avoValue(f, "id")}`).join(", ")} } }\n` +
    `fn q${i}(r: R${i}) {\n${checks}}\n` +
    `fn e${i}(id: Id<i64>) -> E${i} { return E${i}.One(true, ${values}) }\n`;
}

const POINTERS = ALL.filter((t) => t !== "str" && t !== "()");
function avoProgram(calls, recs) {
  const out = ["use std.arena", ""];
  for (const c of calls) out.push(avoFunctions(c));
  for (const r of recs) out.push(avoRecord(r));
  // Writes through pointers must not touch the bytes around the value.
  out.push(`fn update(id: Id<i64>, ${POINTERS.map((t, k) => `p${k}: mut ${AVO_TYPE(t)}`).join(", ")}) {`);
  POINTERS.forEach((t, k) => out.push(`    assert ${same(`p${k}`, { t, v: isId(t) ? { id: 5 } : SCALARS[t][1] })}, "mut ${t}"`, `    p${k} = ${isId(t) ? "id" : SCALARS[t][2][0]}`));
  out.push("}");
  for (const t of ALL) out.push(`fn list_${ALL.indexOf(t)}(id: Id<i64>) -> [${AVO_TYPE(t)}] { return [${isId(t) ? "id, id" : SCALARS[t].slice(1).map((v) => v[0]).join(", ")}] }`);
  // Only code that \`main\` reaches is translated. None of these calls runs.
  out.push("fn main() {", "    let mut pool: Pool<i64> = Pool.new()", "    let id = pool.insert(1)", "    if id.index == 0 { return }");
  for (const c of calls) {
    const args = c.params.map((p) => avoValue(p, "id"));
    out.push(`    let _ = g${c.i}(${["id", ...args].join(", ")})`);
    out.push(`    let _ = c${c.i}(${[`|${c.params.map((p, k) => `_a${k}: ${AVO_TYPE(p.t)}`).join(", ")}| ${avoValue(c.result, "id")}`, ...c.params.filter((p) => isId(p.t)).map(() => "id")].join(", ")})`);
  }
  for (const r of recs) out.push(`    q${r.i}(r${r.i}(id))`, `    let _ = e${r.i}(id)`);
  POINTERS.forEach((t, k) => out.push(`    let mut p${k}: ${AVO_TYPE(t)} = ${isId(t) ? "id" : SCALARS[t][1][0]}`));
  out.push(`    update(id, ${POINTERS.map((_, k) => `p${k}`).join(", ")})`);
  for (const t of ALL) out.push(`    let _ = list_${ALL.indexOf(t)}(id)`);
  out.push("}");
  return out.join("\n") + "\n";
}

// --- The C side ---

const cType = (t) => SCALARS[t][0];
const idOf = (n) => `(avo_id){UINT64_C(0xfedcba9876543210) + ${n}, ${n}, ${n + 1}}`;

function strings() {
  const names = new Map();
  return {
    ref: (text) => {
      if (!names.has(text)) names.set(text, `text${names.size}`);
      return `&${names.get(text)}`;
    },
    lines: () => [...names].map(([text, name]) => `AVO_STATIC_STR(${name}, ${JSON.parse(text).length}, ${text});`),
  };
}

function harness(calls, recs, names) {
  const texts = strings();
  const value = ({ t, v }) => (isId(t) ? idOf(v.id) : t === "str" ? texts.ref(v[1]) : v[1]);
  const equal = (name, p) => (isId(p.t) ? `same_id(${name}, ${idOf(p.v.id)})` : p.t === "str" ? `avo_str_equal(${name}, (const avo_str *)${texts.ref(p.v[1])})` : `${name} == ${p.v[1]}`);
  const types = (c) => c.params.map((p) => cType(p.t));
  const body = [];
  const run = [];
  for (const c of calls) {
    const params = [...c.params.map((p, k) => `${cType(p.t)} a${k}`), "void *env"];
    body.push(`static ${cType(c.result.t)} ABI cb${c.i}(${params.join(", ")}) {`);
    c.params.forEach((p, k) => body.push(`    CHECK(${equal(`a${k}`, p)}, "c${c.i} parameter ${k}");`));
    body.push(`    CHECK(env == &captured, "c${c.i} captures");`, "    seen++;", `    return ${value(c.result)};`, "}");
    const g = `((${cType(c.result.t)} (ABI *)(${["avo_id", ...types(c)].join(", ")}))abi_table[${names.get(`g${c.i}`)}])`;
    const f = `((${cType(c.result.t)} (ABI *)(${["void *", ...c.params.filter((p) => isId(p.t)).map(() => "avo_id")].join(", ")}))abi_table[${names.get(`c${c.i}`)}])`;
    const resultId = isId(c.result.t) ? value(c.result) : idOf(0);
    run.push("    {", `        ${cType(c.result.t)} r = ${g}(${[resultId, ...c.params.map(value)].join(", ")});`, `        CHECK(${equal("r", c.result)}, "result of g${c.i}");`);
    run.push(`        avo_closure code = {{1, 0, (uint32_t)AVO_C_CLOSURE | AVO_F_IMMORTAL}, (avo_code)cb${c.i}, 0, &captured};`);
    run.push(`        r = ${f}(${["&code", ...c.params.filter((p) => isId(p.t)).map(value)].join(", ")});`, `        CHECK(${equal("r", c.result)}, "result through c${c.i}");`, "        expected++;", "    }");
  }
  for (const { i, fields } of recs) {
    const members = fields.map((f, k) => `${cType(f.t)} f${k};`).join(" ");
    body.push(`struct r${i} { avo_obj h; ${members} };`);
    body.push(`struct e${i} { avo_obj h; uint32_t tag; union { struct { bool first; ${members} } one; struct { ${members} } two; } v; };`);
    const wide = fields.map((f) => (isId(f.t) ? { t: "id", v: { id: 7 } } : f));
    run.push("    {", `        struct r${i} *r = ((void *(ABI *)(avo_id))abi_table[${names.get(`r${i}`)}])(${idOf(7)});`);
    wide.forEach((f, k) => run.push(`        CHECK(${equal(`r->f${k}`, f)}, "record ${i} field ${k}");`));
    run.push(`        ((avo_unit (ABI *)(void *))abi_table[${names.get(`q${i}`)}])(r);`, "        avo_drop(r);");
    run.push(`        struct e${i} *e = ((void *(ABI *)(avo_id))abi_table[${names.get(`e${i}`)}])(${idOf(7)});`, `        CHECK(e->tag == 1 && e->v.one.first, "variant ${i}");`);
    wide.forEach((f, k) => run.push(`        CHECK(${equal(`e->v.one.f${k}`, f)}, "variant ${i} field ${k}");`));
    run.push("        avo_drop(e);", "    }");
  }
  run.push("    {");
  POINTERS.forEach((t, k) => run.push(`        struct { ${cType(t)} before, at, after; } p${k};`, `        memset(&p${k}, 0xa5, sizeof p${k});`, `        p${k}.at = ${value({ t, v: isId(t) ? { id: 5 } : SCALARS[t][1] })};`));
  run.push(`        ((avo_unit (ABI *)(avo_id, ${POINTERS.map((t) => `${cType(t)} *`).join(", ")}))abi_table[${names.get("update")}])(${idOf(6)}, ${POINTERS.map((_, k) => `&p${k}.at`).join(", ")});`);
  POINTERS.forEach((t, k) => run.push(`        CHECK(${equal(`p${k}.at`, { t, v: isId(t) ? { id: 6 } : SCALARS[t][2] })} && untouched(&p${k}.before, sizeof p${k}.before) && untouched(&p${k}.after, sizeof p${k}.after), "write to mut ${t}");`));
  run.push("    }");
  for (const t of ALL) {
    const values = isId(t) ? [{ id: 8 }, { id: 8 }] : SCALARS[t].slice(1);
    run.push("    {", `        avo_list *l = ((void *(ABI *)(avo_id))abi_table[${names.get(`list_${ALL.indexOf(t)}`)}])(${idOf(8)});`, `        ${cType(t)} *data = l->data;`, `        CHECK(l->length == ${values.length}, "length of [${t}]");`);
    values.forEach((v, k) => run.push(`        CHECK(${equal(`data[${k}]`, { t, v })}, "element ${k} of [${t}]");`));
    run.push("        avo_drop(l);", "    }");
  }
  return `#include "avo_ops.h"
#include <string.h>
extern void *const abi_table[];
extern const avo_desc avo_descs[];
extern const uint32_t avo_desc_count;
void test_note(const char *text, int a, int b);
static int failures, seen, expected;
static char captured;
#define CHECK(condition, what) do { if (!(condition)) { failures++; test_note("FAIL " what, seen, failures); } } while (0)
static inline bool same_id(avo_id a, avo_id b) { return a.pool_id == b.pool_id && a.index == b.index && a.generation == b.generation; }
static inline bool untouched(const void *at, size_t size) { const uint8_t *b = at; for (size_t i = 0; i < size; i++) if (b[i] != 0xa5) return false; return true; }
${texts.lines().join("\n")}
${body.join("\n")}
int main(void) {
    avo_rt_start(avo_descs, avo_desc_count);
${run.join("\n")}
    CHECK(seen == expected, "number of calls from Avo to C");
    test_note("done", seen, failures);
    avo_finish(failures != 0);
}
`;
}

// Marks the functions of the translated program and its calls through function values with \`ABI\`, and exports the
// functions of the test. The compiler rejects a function that is marked in one of its two places only.
function exported(source, names) {
  let marked = 0;
  let text = source.replace(/^static (?=.*\b[fk]\d+_\w*\(.*\)( \{|;)$)/gm, () => { marked++; return "static ABI "; });
  text = text.replace(/ \(\*\)\((?=[^;]*\)\)\(\(avo_closure \*\))/g, () => { marked++; return " (ABI *)("; });
  const functions = [];
  for (const [, symbol, name] of source.matchAll(/^static .*\b(f\d+_(\w+))\(.*\);$/gm)) {
    if (/^([gcrqe]\d+|update|list_\d+)$/.test(name)) { names.set(name, functions.length); functions.push(symbol); }
  }
  return { marked, text: `${text}\nvoid *const abi_table[] = {${functions.map((f) => `(void *)${f}`).join(", ")}};\n` };
}

const NOTE = "void test_note(const char *text, int a, int b) { printf(\"%s: %d calls, %d failures\\n\", text, a, b); }\n";

// --- Code for Windows on a Linux host ---

// The program calls the runtime and the C library of the host through functions that translate the convention.
function bridge(header) {
  const library = ["void *memcpy(void *to, const void *from, size_t n);", "void *memset(void *to, int c, size_t n);", "int memcmp(const void *a, const void *b, size_t n);", "void test_note(const char *text, int a, int b);"];
  const prototypes = [...header.replace(/\/\*[^]*?\*\//g, "").split("\n").map((l) => l.trim()), ...library]
    .map((l) => /^(_Noreturn )?((?:const )?\w+ \*?)(\w+)\((.*)\);$/.exec(l)).filter((m) => m && !m[4].includes("(*") && !m[3].startsWith("avo_test_"));
  const names = prototypes.map((m) => m[3]);
  const code = prototypes.map(([, noreturn = "", type, name, params]) => {
    const args = params === "void" ? "" : params.split(",").map((p) => /(\w+)$/.exec(p.trim())[1]).join(", ");
    const call = `${name}(${args});`;
    return `${noreturn}__attribute__((ms_abi)) ${type}win_${name}(${params}) { ${type === "void " ? call : `return ${call}`} }`;
  });
  // Clang calls the probe for large frames with the size in rax and all registers preserved. The host needs no probe.
  const probe = '__asm__(".globl ___chkstk_ms\\n___chkstk_ms: ret\\n");';
  return { names, code: `#include "avo_rt.h"\n#include <stdio.h>\n#include <string.h>\n${NOTE}#pragma GCC diagnostic ignored "-Wmissing-prototypes"\n${code.join("\n")}\n${probe}\n` };
}

// The instructions are the same in both object formats; only directives differ.
function windowsAssembly(text, names) {
  const known = new Set(names);
  return text.split("\n")
    .filter((l) => !/^\s*\.(def|scl|type|endef|seh_|addrsig|file|globl\s+\.refptr)/.test(l))
    .map((l) => l.replace(/^\s*\.lcomm\s+([^,]+),(\d+),(\d+).*$/, "\t.local $1\n\t.comm $1,$2,$3"))
    .map((l) => l.replace(/^\s*\.section\s+\.rdata\S*,"dr".*$/, "\t.section .rodata").replace(/^\s*\.section\s+(\.text\S*),"xr".*$/, '\t.section $1,"ax"'))
    .map((l) => (/^\s*\.(ascii|asciz|string)/.test(l) ? l : l.replace(/(?<![\w.$])(\w+)/g, (w) => (known.has(w) ? `win_${w}` : w)))).join("\n");
}

// Declarations that a freestanding compiler does not have.
const WINDOWS_HEADERS = {
  "string.h": "#include <stddef.h>\nvoid *memcpy(void *, const void *, size_t);\nvoid *memset(void *, int, size_t);\nint memcmp(const void *, const void *, size_t);\nsize_t strlen(const char *);\n",
  "math.h": "\n",
};

async function windowsObjects(ctx, dir, at, include) {
  const { names, code } = bridge(readFileSync(path.join(repoRoot, "runtime", "avo_rt.h"), "utf8"));
  mkdirSync(path.join(dir, "windows"));
  for (const [name, text] of Object.entries(WINDOWS_HEADERS)) writeFileSync(path.join(dir, "windows", name), text);
  writeFileSync(path.join(dir, "bridge.c"), code);
  const units = ["avo", "host"].flatMap((file) => ["-O0", "-O2"].map((level) => ({ file, level, name: `${file}-windows-target${level}` })));
  const compiled = await runBatch(ctx, units.map((u) => ({
    bin: "clang",
    args: ["--target=x86_64-pc-windows-gnu", ...FLAGS, u.level, "-ffreestanding", "-fno-asynchronous-unwind-tables", "-DABI=", ...(u.file === "avo" ? ["-Dmain=avo_program_main"] : ["-Dmain=test_main"]), `-I${at("windows")}`, include, "-S", at(`${u.file}.c`), "-o", at(`${u.name}.win.s`)],
    timeoutMs: 120000,
  })));
  const bad = compiled.find((r) => r.code !== 0);
  if (bad) return bad.stderr;
  for (const u of units) writeFileSync(path.join(dir, `${u.name}.s`), windowsAssembly(readFileSync(path.join(dir, `${u.name}.win.s`), "utf8"), names));
  writeFileSync(path.join(dir, "start.c"), "__attribute__((ms_abi)) int test_main(void);\nint main(void) { return test_main(); }\n");
  const built = await runBatch(ctx, [
    ...units.map((u) => ({ bin: "clang", args: ["-c", at(`${u.name}.s`), "-o", at(`${u.name}.o`)], timeoutMs: 60000 })),
    { bin: "gcc", args: [...FLAGS, "-O1", include, "-c", at("bridge.c"), "-o", at("bridge.o")], timeoutMs: 60000 },
    { bin: "gcc", args: [...FLAGS, "-O1", "-c", at("start.c"), "-o", at("start.o")], timeoutMs: 60000 },
  ]);
  return (built.find((r) => r.code !== 0) || { stderr: "" }).stderr;
}

async function main() {
  const start = Date.now();
  const own = process.argv.slice(2);
  const take = (name) => { const i = own.indexOf(name); return i < 0 ? "" : own.splice(i, 2)[1]; };
  const seed = Number(take("--seed") || 25);
  const keep = own.includes("--keep");
  const ctx = await createContext(parseCommonArgs([...process.argv.slice(0, 2), ...own.filter((a) => a !== "--keep")]));
  const base = path.join(repoRoot, ".avocet", "tmp");
  mkdirSync(base, { recursive: true });
  const dir = mkdtempSync(path.join(base, "abi-"));
  const at = (name) => toTargetPath(ctx, path.join(dir, name));
  const failures = [];
  let programs = 0;
  let calls = [];
  let recs = [];
  const conventions = [];
  try {
    const next = random(seed);
    calls = cases(next);
    recs = records(next);
    writeFileSync(path.join(dir, "abi.avo"), avoProgram(calls, recs));
    const [emitted, clang] = await runBatch(ctx, [
      { bin: ctx.targetAvo, args: ["build", at("abi.avo"), "--emit-c", at("abi.c")], timeoutMs: 60000 },
      { bin: "clang", args: ["--version"] },
    ]);
    if (emitted.code !== 0) throw new Error(`the test program is not translated: ${emitted.stderr.slice(0, 2000)}`);
    const names = new Map();
    const { marked, text } = exported(readFileSync(path.join(dir, "abi.c"), "utf8"), names);
    const wanted = calls.length * 2 + recs.length * 3 + 1 + ALL.length;
    if (names.size !== wanted) throw new Error(`${names.size} of ${wanted} functions found in the C code`);
    if (marked < wanted * 2 + calls.length) throw new Error(`only ${marked} places marked`);
    writeFileSync(path.join(dir, "avo.c"), text);
    writeFileSync(path.join(dir, "host.c"), harness(calls, recs, names));

    const compilers = clang.code === 0 ? ["gcc", "clang"] : ["gcc"];
    const native = ctx.targetLinux ? "sysv" : "windows";
    conventions.push(native, native === "sysv" ? "windows" : "sysv");
    const mark = { sysv: "__attribute__((sysv_abi))", windows: "__attribute__((ms_abi))" };
    const runtime = path.join(repoRoot, "runtime");
    const sources = readdirSync(runtime).filter((f) => f.endsWith(".c"));
    const include = `-I${toTargetPath(ctx, runtime)}`;
    writeFileSync(path.join(dir, "note.c"), `#include <stdio.h>\nvoid test_note(const char *text, int a, int b);\n${NOTE}`);
    const units = [{ bin: "gcc", args: [...FLAGS, "-O1", "-c", at("note.c"), "-o", at("note.o")] }];
    for (const convention of conventions) for (const cc of compilers) for (const level of ["-O0", "-O2"]) for (const file of ["avo", "host"]) {
      units.push({ bin: cc, args: [...FLAGS, level, include, `-DABI=${mark[convention]}`, ...(file === "avo" ? ["-Dmain=avo_program_main"] : []), "-c", at(`${file}.c`), "-o", at(`${file}-${convention}-${cc}${level}.o`)], timeoutMs: 120000 });
    }
    const compiled = await runBatch(ctx, [...units, ...sources.map((f) => ({ bin: "gcc", args: [...FLAGS, "-O1", "-c", toTargetPath(ctx, path.join(runtime, f)), "-o", at(`${f}.o`)], timeoutMs: 120000 }))]);
    compiled.forEach((r) => { if (r.code !== 0) failures.push(`does not compile: ${r.stderr.slice(0, 1500)}`); });
    // Clang writes the code for Windows only on hosts where the result can be linked again.
    const windowsTarget = ctx.targetLinux && !ctx.useWsl && clang.code === 0;
    if (windowsTarget) {
      const problem = await windowsObjects(ctx, dir, at, include);
      if (problem) failures.push(`code for Windows: ${problem.slice(0, 1500)}`);
    }
    if (failures.length) throw new Error("the test program does not compile");

    // Both sides vary in compiler and optimization level.
    const sides = compilers.flatMap((cc) => ["-O0", "-O2"].map((level) => cc + level));
    const pairs = conventions.flatMap((c) => sides.flatMap((a) => sides.map((b) => ({ name: `${c}: avo ${a}, C ${b}`, avo: [`avo-${c}-${a}.o`], host: [`host-${c}-${b}.o`, "note.o"] }))));
    if (windowsTarget) for (const level of ["-O0", "-O2"]) {
      const target = { avo: [`avo-windows-target${level}.o`, "bridge.o"], host: [`host-windows-target${level}.o`, "start.o", "bridge.o"] };
      for (const side of sides) {
        pairs.push({ name: `windows: avo target${level}, C ${side}`, avo: target.avo, host: [`host-windows-${side}.o`] });
        pairs.push({ name: `windows: avo ${side}, C target${level}`, avo: [`avo-windows-${side}.o`], host: target.host });
      }
      pairs.push({ name: `windows: both target${level}`, avo: target.avo.slice(0, 1), host: target.host });
    }
    // A test that cannot fail proves nothing: two sides with different conventions must not work.
    pairs.push({ name: "mixed conventions", avo: [`avo-${conventions[0]}-gcc-O2.o`], host: [`host-${conventions[1]}-gcc-O2.o`, "note.o"], broken: true });
    const exe = (i) => at(`t${i}${ctx.targetLinux ? "" : ".exe"}`);
    const linked = await runBatch(ctx, pairs.map((p, i) => ({ bin: "gcc", args: [...[...p.avo, ...p.host].map(at), ...sources.map((f) => at(`${f}.o`)), "-lm", "-o", exe(i)], timeoutMs: 60000 })));
    linked.forEach((r, i) => { if (r.code !== 0) failures.push(`${pairs[i].name}: does not link: ${r.stderr.slice(0, 800)}`); });
    if (failures.length) throw new Error("the test program does not link");
    const results = await runBatch(ctx, pairs.map((_, i) => ({ bin: exe(i), args: [], timeoutMs: 30000 })));
    results.forEach((r, i) => {
      programs++;
      if ((r.code === 0) === Boolean(pairs[i].broken)) failures.push(`${pairs[i].name}: exit ${r.code} ${r.stdout.slice(0, 600)} ${r.stderr.slice(0, 300)}`);
      else if (!pairs[i].broken && !r.stdout.includes(`done: ${calls.length} calls, 0 failures`)) failures.push(`${pairs[i].name}: ${r.stdout.slice(0, 300)}`);
    });
  } catch (err) {
    failures.push(err.stack || String(err));
  } finally {
    if (keep) console.log(`kept ${dir}`);
    else rmSync(dir, { recursive: true, force: true });
  }
  for (const f of failures) console.log(`FAIL ${f}`);
  console.log(`SUMMARY: ${failures.length ? "FAIL" : "PASS"} test-abi (conventions=${conventions.join("+")}, signatures=${calls.length}, records=${recs.length}, programs=${programs}, seed=${seed}, failures=${failures.length}, ${Date.now() - start} ms)`);
  process.exitCode = failures.length ? 1 : 0;
}

main();
