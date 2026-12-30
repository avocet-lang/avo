#!/usr/bin/env node
// Checks the interface between translated programs and the runtime. See docs/rfcs/0007-runtime-abi.md.
// The source is runtime/avo_rt.h with its ownership marks. The list in docs/design/runtime-symbols.md is written from it.
// usage: check-runtime-abi.mjs [--no-build] [--linux] [--jobs n] [--write]
import { createHash } from "node:crypto";
import { copyFileSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import path from "node:path";
import { collectAvoFiles, collectFfiPrograms, createContext, normLf, parseCommonArgs, repoRoot, runBatch, toTargetPath } from "./lib.mjs";

const MARKS = ["AVO_MOVES", "AVO_CHANGES", "AVO_SHARES", "AVO_WITHIN"];
const FLAGS = ["-std=c11", "-Wall", "-Wextra", "-Werror", "-Wstrict-prototypes", "-Wmissing-prototypes"];
const DOCUMENT = path.join(repoRoot, "docs", "design", "runtime-symbols.md");
const OBJECTS = /^avo_(obj|str|list|map|pool|closure|tagged)$/;
// Parameters of the type `void *` that name plain memory and not a value of the program.
const PLAIN_MEMORY = /^(bytes|frame|old|p|pointer|sum|text)$/;

// --- Reading the headers ---

// Splits preprocessed C code into declarations at the top level.
function topLevel(text) {
  const out = [];
  let depth = 0;
  let from = 0;
  for (let i = 0; i < text.length; i++) {
    const c = text[i];
    if (c === "{") depth++;
    else if (c === "}") {
      depth--;
      // A function body ends a declaration without a semicolon.
      if (depth === 0 && /\)\s*\{/.test(text.slice(from, i)) && !/^\s*typedef/.test(text.slice(from, i))) { out.push(text.slice(from, i + 1)); from = i + 1; }
    } else if (c === ";" && depth === 0) { out.push(text.slice(from, i + 1)); from = i + 1; }
  }
  return out.map((d) => d.replace(/\s+/g, " ").trim());
}

function parameter(text) {
  const marks = MARKS.filter((m) => new RegExp(`\\b${m}\\b`).test(text));
  const plain = text.replace(/\bAVO_(MOVES|CHANGES|SHARES|WITHIN)\b/g, "").replace(/\s+/g, " ").trim();
  const callback = /^(.*)\(\*(\w+)\)(\(.*\))$/.exec(plain);
  if (callback) return { name: callback[2], type: `${callback[1]}(*)${callback[3]}`, marks };
  const m = /^(.*?[\s*])(\w+)$/.exec(plain);
  return m ? { name: m[2], type: m[1].trim(), marks } : { name: "", type: plain, marks };
}

function splitParameters(text) {
  const out = [""];
  let depth = 0;
  for (const c of text) {
    if (c === "(") depth++;
    if (c === ")") depth--;
    if (c === "," && depth === 0) out.push(""); else out[out.length - 1] += c;
  }
  return out;
}

function readDeclarations(text) {
  const functions = new Map();
  const variables = new Set();
  const types = [];
  for (const d of topLevel(text)) {
    if (!/\bavo_/.test(d)) continue;
    const head = d.replace(/\s*\{[^]*$/, "").replace(/;$/, "");
    if (/^(typedef|struct|enum|union)\b/.test(d)) { types.push(d); continue; }
    const m = /^(.*?[\s*])(avo_\w+)\s*\((.*)\)$/.exec(head);
    if (m) {
      const inline = /\bstatic\b/.test(m[1]);
      const result = parameter(`${m[1].replace(/\b(static|inline|_Noreturn|extern)\b/g, "")} result`);
      const params = m[3] === "void" ? [] : splitParameters(m[3]).map(parameter);
      functions.set(m[2], { name: m[2], inline, noreturn: /_Noreturn/.test(m[1]), result, params });
    } else {
      const v = /^extern .*?\b(avo_\w+)(\[\])?$/.exec(head);
      if (v) variables.add(v[1]);
    }
  }
  return { functions, variables, types };
}

const isObject = (p) => {
  const m = /^(const )?(\w+) \*$/.exec(p.type);
  if (!m) return false;
  return OBJECTS.test(m[2]) || (m[2] === "void" && !PLAIN_MEMORY.test(p.name));
};

// Every object needs one meaning: const without a mark is borrowed, everything else must say what happens to it.
function ownershipProblems(functions) {
  const out = [];
  for (const f of functions.values()) {
    if (/^avo_mem_/.test(f.name)) continue;
    for (const p of f.params) {
      if (!isObject(p)) { if (p.marks.length) out.push(`${f.name}: '${p.name}' has a mark but is no object`); continue; }
      if (p.marks.length > 1 || p.marks.includes("AVO_WITHIN")) out.push(`${f.name}: wrong marks at '${p.name}'`);
      if (!p.marks.length && !p.type.startsWith("const ")) out.push(`${f.name}: '${p.name}' can be changed but has no ownership mark`);
      if (p.type.startsWith("const ") && p.marks.length && p.marks[0] !== "AVO_MOVES") out.push(`${f.name}: '${p.name}' is const but marked ${p.marks[0]}`);
    }
    const pointsInside = f.result.marks.includes("AVO_WITHIN");
    if (f.result.type.startsWith("const ") && !f.result.type.includes("char") && !pointsInside) out.push(`${f.name}: a const result needs AVO_WITHIN`);
  }
  return out;
}

// What separately compiled code depends on. Names of parameters and the bodies of inline functions do not matter.
function fingerprint(declarations, macros) {
  const signature = (f) => `${f.inline ? "inline " : ""}${f.noreturn ? "noreturn " : ""}${f.result.marks.join()} ${f.result.type} ${f.name}(${f.params.map((p) => `${p.marks.join()} ${p.type}`).join(", ")})`;
  const lines = [...declarations.types, ...[...declarations.functions.values()].map(signature), ...[...declarations.variables].map((v) => `extern ${v}`), ...macros];
  return createHash("sha256").update(lines.sort().join("\n")).digest("hex").slice(0, 16);
}

// --- The document ---

const MEANING = { AVO_MOVES: "옮김", AVO_CHANGES: "변경", AVO_SHARES: "공유" };

function resultText(f) {
  if (f.noreturn) return "돌아오지 않음";
  if (f.result.type === "void") return "";
  if (f.result.marks.includes("AVO_WITHIN")) return "인자의 내부";
  return isObject({ ...f.result, name: "result" }) && !/^avo_mem_/.test(f.name) ? "소유" : `\`${f.result.type}\``;
}

function document(version, print, functions, defined, header) {
  const sections = new Map();
  const starts = [...header.matchAll(/^\/\* --- (.*?) -+ \*\/$/gm)].map((m) => ({ at: m.index, title: m[1] }));
  for (const f of functions.values()) {
    const at = header.search(new RegExp(`\\b${f.name}\\(`));
    if (at < 0) continue;
    const title = starts.filter((s) => s.at < at).pop().title;
    if (!sections.has(title)) sections.set(title, []);
    sections.get(title).push({ at, f });
  }
  const out = [
    "# 런타임 기호 목록", "",
    "> 이 문서는 `node scripts/check-runtime-abi.mjs --write`가 `runtime/avo_rt.h`에서 만든다. 손으로 고치지 않는다. 표시의 뜻과 버전 규칙은 [RFC-0007](../rfcs/0007-runtime-abi.md)이 정한다.", "",
    `- **버전**: ${version}`, `- **지문**: \`${print}\``, "",
    "인자 열에는 객체와 값의 자리만 적는다. 정수, 문자열 상수, 기술자 번호는 값으로 넘긴다.",
  ];
  for (const [title, list] of sections) {
    out.push("", `## ${title}`, "", "| 함수 | 객체 인자 | 결과 | 정의 |", "| --- | --- | --- | --- |");
    for (const { f } of list.sort((a, b) => a.at - b.at)) {
      const args = /^avo_mem_/.test(f.name) ? [] : f.params.filter(isObject).map((p) => `\`${p.name}\` ${MEANING[p.marks[0]] || "빌림"}`);
      out.push(`| \`${f.name}\` | ${args.join(", ")} | ${resultText(f)} | ${f.inline ? "헤더" : `\`${defined.get(f.name) || "?"}\``} |`);
    }
  }
  return `${out.join("\n")}\n`;
}

// --- The names in the C backend ---

// Names of the runtime in the source of the compiler. A part in braces is computed and matches any name.
function backendNames() {
  const names = new Map();
  for (const file of collectAvoFiles(path.join(repoRoot, "src")).filter((f) => /^(emit_c.*|release|build)\.avo$/.test(path.basename(f)))) {
    const text = readFileSync(file, "utf8").replace(/^\s*\/\/.*$/gm, "");
    for (const [name] of text.matchAll(/\bavo_(?:[a-z0-9_]|\{[^{}]*\})+/g)) names.set(name, file);
  }
  return names;
}

// `name(` in C code, also in the bodies of macros.
const namesIn = (text) => new Set([...text.replace(/^#(include|define F\d).*$/gm, "").replace(/"(\\.|[^"\\])*"/g, '""').matchAll(/\bavo_\w+/g)].map((m) => m[0]));

async function main() {
  const start = Date.now();
  const write = process.argv.includes("--write");
  const ctx = await createContext(parseCommonArgs(process.argv.filter((a) => a !== "--write")));
  const base = path.join(repoRoot, ".avocet", "tmp");
  mkdirSync(base, { recursive: true });
  const dir = mkdtempSync(path.join(base, "runtime-abi-"));
  const at = (...p) => toTargetPath(ctx, path.join(dir, ...p));
  const failures = [];
  const runtime = path.join(repoRoot, "runtime");
  const sources = readdirSync(runtime).filter((f) => f.endsWith(".c"));
  let counted = "";
  try {
    // A copy whose marks are left in place by the preprocessor.
    const read = (f) => normLf(readFileSync(path.join(runtime, f), "utf8"));
    const header = read("avo_rt.h");
    mkdirSync(path.join(dir, "marked"));
    for (const f of readdirSync(runtime).filter((f) => f.endsWith(".h"))) {
      writeFileSync(path.join(dir, "marked", f), read(f).replace(new RegExp(`^#define (${MARKS.join("|")})\\b.*$`, "gm"), ""));
    }
    const version = Number((/^#define AVO_ABI_VERSION (\d+)$/m.exec(header) || [])[1]);
    const written = Number((/^pub const RUNTIME_ABI: i64 = (\d+)$/m.exec(readFileSync(path.join(repoRoot, "src", "codegen", "emit_c_core.avo"), "utf8")) || [])[1]);
    if (!version || version !== written) failures.push(`avo_rt.h has version ${version}, the compiler writes ${written}`);

    writeFileSync(path.join(dir, "public.c"), '#include "avo_ops.h"\n');
    writeFileSync(path.join(dir, "private.c"), '#include "avo_internal.h"\n#include "avo_os.h"\n');
    const preprocess = (file, ...more) => ({ bin: "gcc", args: ["-std=c11", "-E", ...more, `-I${at("marked")}`, at(file)] });
    const programs = [...collectAvoFiles(path.join(repoRoot, "tests", "run")).map((f) => ({ f, mode: [] })), ...collectAvoFiles(path.join(ctx.testsRoot, "pass")).map((f) => ({ f, mode: ["--test"] })), ...collectFfiPrograms().map((p) => ({ f: p.file, mode: p.isTest ? ["--test"] : [] }))];
    const [publicText, macroText, privateText, ...rest] = await runBatch(ctx, [
      preprocess("public.c", "-P"), preprocess("public.c", "-dM"), preprocess("private.c", "-P"),
      ...sources.map((f) => ({ bin: "gcc", args: [...FLAGS, "-O1", "-c", toTargetPath(ctx, path.join(runtime, f)), "-o", at(`${f}.o`)], timeoutMs: 60000 })),
      ...programs.map((p, i) => ({ bin: ctx.targetAvo, args: ["build", ...p.mode, toTargetPath(ctx, p.f), "--emit-c", at(`p${i}.c`)], timeoutMs: 60000 })),
    ]);
    for (const r of [publicText, macroText, privateText, ...rest.slice(0, sources.length)]) if (r.code !== 0) failures.push(`gcc: ${r.stderr.slice(0, 800)}`);
    if (failures.length) throw new Error("the headers cannot be read");
    const declared = readDeclarations(publicText.stdout);
    const hidden = readDeclarations(privateText.stdout);
    const macros = macroText.stdout.split("\n").filter((l) => /^#define AVO_/.test(l) && !/AVO_ABI_VERSION|_H\b/.test(l)).sort();
    if (declared.functions.size < 150) failures.push(`only ${declared.functions.size} functions were read from the headers`);
    failures.push(...ownershipProblems(declared.functions));

    // Definitions: one for each declaration, and nothing that no header declares.
    const defined = new Map();
    const symbols = await runBatch(ctx, sources.map((f) => ({ bin: "nm", args: ["-g", at(`${f}.o`)] })));
    symbols.forEach((r, i) => {
      if (r.code !== 0) failures.push(`nm: ${r.stderr.slice(0, 300)}`);
      for (const [, name] of r.stdout.matchAll(/^[0-9a-f]+ [TDBRC] (\S+)\s*$/gm)) {
        if (defined.has(name)) failures.push(`${name} is defined in ${defined.get(name)} and ${sources[i]}`);
        defined.set(name, sources[i]);
      }
    });
    const external = [...[...declared.functions.values()].filter((f) => !f.inline).map((f) => f.name), ...declared.variables];
    for (const name of external) if (!defined.has(name)) failures.push(`${name} is declared in avo_rt.h but not defined`);
    for (const name of defined.keys()) {
      if (!/^avo_/.test(name)) failures.push(`${name} does not start with 'avo_'`);
      if (!hidden.functions.has(name) && !hidden.variables.has(name) && !declared.functions.has(name) && !declared.variables.has(name)) failures.push(`${name} is defined but not declared in a header`);
    }

    // The compiler uses only names that exist, and every function of the interface has a user.
    const types = namesIn(declared.types.join("\n"));
    const provided = new Set([...declared.functions.keys(), ...declared.variables, ...types, "avo_descs", "avo_desc_count"]);
    for (const [name, file] of backendNames()) {
      if (/^avo_(ops|rt)$/.test(name)) continue; // names of headers
      const pattern = new RegExp(`^${name.replace(/\{[^{}]*\}/g, "[a-z0-9_]+")}$`);
      if (![...provided].some((n) => pattern.test(n))) failures.push(`${file} writes '${name}', which the runtime does not have`);
    }
    const used = new Set();
    let translated = 0;
    programs.forEach((_, i) => {
      if (rest[sources.length + i].code !== 0) return;
      translated++;
      for (const name of namesIn(readFileSync(path.join(dir, `p${i}.c`), "utf8"))) {
        // The compiler names its wrappers of C functions avo_c<n>.
        if (!/^avo_c\d/.test(name)) used.add(name);
      }
    });
    if (translated < 200) failures.push(`only ${translated} programs were translated`);
    for (const name of used) if (!provided.has(name)) failures.push(`a translated program uses '${name}', which the runtime does not have`);
    const inHeader = topLevel(publicText.stdout).filter((d) => d.includes("{") && !/^typedef/.test(d)).join("\n") + macros.join("\n");
    for (const f of readdirSync(path.join(runtime, "tests")).filter((f) => f.endsWith(".c"))) for (const name of namesIn(readFileSync(path.join(runtime, "tests", f), "utf8"))) used.add(name);
    for (const f of declared.functions.values()) {
      const uses = [...inHeader.matchAll(new RegExp(`\\b${f.name}\\(`, "g"))].length - (f.inline ? 1 : 0);
      if (!used.has(f.name) && uses === 0) failures.push(`${f.name} is in the interface, but no program and no test uses it`);
    }

    // The version changes with the interface.
    const print = fingerprint(declared, macros);
    const text = document(version, print, declared.functions, defined, header);
    let old = "";
    try { old = normLf(readFileSync(DOCUMENT, "utf8")); } catch { /* written below */ }
    const [, oldVersion, oldPrint] = /\*\*버전\*\*: (\d+)\n- \*\*지문\*\*: `(\w+)`/.exec(old) || [];
    if (oldPrint && oldPrint !== print && Number(oldVersion) === version) failures.push(`the interface changed (${oldPrint} -> ${print}) but AVO_ABI_VERSION is still ${version}`);
    else if (write) writeFileSync(DOCUMENT, text);
    else if (old !== text) failures.push("docs/design/runtime-symbols.md is out of date; run with --write");

    await versionFailures({ ctx, dir, at, sources, runtime, version, failures });
    counted = `functions=${external.length - declared.variables.size}, inline=${[...declared.functions.values()].filter((f) => f.inline).length}, programs=${translated}, version=${version}, fingerprint=${print}`;
  } catch (err) {
    failures.push(err.stack || String(err));
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
  for (const f of failures) console.log(`FAIL ${f}`);
  console.log(`SUMMARY: ${failures.length ? "FAIL" : "PASS"} check-runtime-abi (${counted}, failures=${failures.length}, ${Date.now() - start} ms)`);
  process.exitCode = failures.length ? 1 : 0;
}

// A program and a runtime that do not fit must fail early and say why: in `avo build`, in the C compiler, at the start
// of a program that was linked with another library, and in the linker.
async function versionFailures({ ctx, dir, at, sources, runtime, version, failures }) {
  writeFileSync(path.join(dir, "hello.avo"), 'fn main() { println("hello") }\n');
  mkdirSync(path.join(dir, "other", "runtime"), { recursive: true });
  for (const f of readdirSync(runtime).filter((f) => /\.[ch]$/.test(f))) copyFileSync(path.join(runtime, f), path.join(dir, "other", "runtime", f));
  const header = path.join(dir, "other", "runtime", "avo_rt.h");
  const next = version + 1;
  writeFileSync(header, readFileSync(header, "utf8").replace(`#define AVO_ABI_VERSION ${version}`, `#define AVO_ABI_VERSION ${next}`));
  const emitted = (await runBatch(ctx, [{ bin: ctx.targetAvo, args: ["build", at("hello.avo"), "--emit-c", at("hello.c")] }]))[0];
  if (emitted.code !== 0) { failures.push(`hello.avo: ${emitted.stderr}`); return; }
  const c = readFileSync(path.join(dir, "hello.c"), "utf8");
  writeFileSync(path.join(dir, "old.c"), c.replace(`#if AVO_ABI_VERSION != ${version}`, "#if 0"));
  const exe = ctx.targetLinux ? "" : ".exe";
  const objects = (list) => list.map((f) => at(`${f}.o`));
  const without = sources.filter((f) => f !== "avo_str.c" && f !== "avo_num.c");
  // `avo build` finds the runtime through AVO_HOME.
  const home = at("other");
  const inOther = ctx.useWsl || ctx.targetLinux ? { bin: "env", args: [`AVO_HOME=${home}`, ctx.targetAvo, "build", at("hello.avo"), "-o", at(`x${exe}`)] } : null;
  const env = { ...ctx, env: { ...ctx.env, AVO_HOME: home } };
  const [build] = inOther ? await runBatch(ctx, [inOther]) : await runBatch(env, [{ bin: ctx.targetAvo, args: ["build", at("hello.avo"), "-o", at(`x${exe}`)] }]);
  const [compile, link, missing] = await runBatch(ctx, [
    { bin: "gcc", args: ["-std=c11", `-I${at("other", "runtime")}`, "-c", at("hello.c"), "-o", at("hello.o")], timeoutMs: 60000 },
    { bin: "gcc", args: ["-std=c11", `-I${at("other", "runtime")}`, at("old.c"), ...sources.map((f) => at("other", "runtime", f)), "-lm", "-o", at(`old${exe}`)], timeoutMs: 60000 },
    { bin: "gcc", args: ["-std=c11", `-I${toTargetPath(ctx, runtime)}`, at("hello.c"), ...objects(without), "-lm", "-o", at(`missing${exe}`)], timeoutMs: 60000 },
  ]);
  const expect = (name, r, code, pattern) => {
    if ((code === null ? r.code === 0 : r.code !== code) || !pattern.test(r.stderr) || r.stdout) failures.push(`${name}: exit ${r.code}, ${r.stdout}${r.stderr.slice(0, 500)}`);
  };
  expect("avo build with another runtime", build, 1, new RegExp(`the Avo runtime in '.*' does not fit this compiler: it has version '${next}' of the runtime ABI, not '${version}'`));
  expect("C code with another runtime", compile, null, new RegExp(`#error "This program needs version ${version} of the Avo runtime\\."`));
  if (link.code !== 0) failures.push(`old.c: ${link.stderr.slice(0, 500)}`);
  else expect("a program linked with another library", (await runBatch(ctx, [{ bin: at(`old${exe}`), args: [] }]))[0], 101, new RegExp(`^error: the program needs version ${version} of the Avo runtime, but this is version ${next}\\n$`));
  expect("a library without some of its objects", missing, null, /undefined reference to .?avo_str/);
}

main();
