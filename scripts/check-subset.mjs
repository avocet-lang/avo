#!/usr/bin/env node
// Finds the language features and library functions that the sources of Avo use, from the typed HIR of Avo itself.
// Fails if a feature is outside the self-build subset of RFC-0001 or missing in docs/design/self-build-features.md.
// --write writes that document.
import { readFileSync, writeFileSync } from "node:fs";
import path from "node:path";
import { collectAvoFiles, createContext, normLf, parseCommonArgs, repoRoot, runBatch } from "./lib.mjs";

const doc = path.join(repoRoot, "docs", "design", "self-build-features.md");
const write = process.argv.includes("--write");

// Items of the syntax dump; the HIR has no node for a trait or an `impl` that nothing uses.
const ITEMS = { Fn: "함수", Struct: "구조체", Enum: "열거형", Const: "모듈 상수", Test: "시험", Use: "`use`", Trait: "트레잇", Impl: "`impl`", ExternFn: "`extern fn`" };
// Nodes of the HIR dump.
const NODES = {
  문장: {
    Let: "`let`", LetConst: "지역 상수", Assign: "대입", While: "`while`", ForRange: "정수 범위의 `for`", ForList: "리스트의 `for`", ForMap: "맵의 `for`", ForStr: "문자열의 `for`",
    Return: "`return`", Assert: "`assert`", Defer: "`defer`", Requires: "계약 절", Ensures: "계약 절",
  },
  식: {
    Int: "정수", Float: "실수", Str: "문자열", StringInterp: "문자열 보간", Bool: "`bool`", None: "`none`", Unit: "`()`", ConstRef: "상수 참조", FnRef: "함수 값", List: "리스트 리터럴", Map: "맵 리터럴",
    Tuple: "튜플", StructLit: "구조체 생성", EnumUnit: "열거형 생성", EnumTuple: "값이 있는 열거형 생성", EnumStruct: "필드가 있는 열거형 생성", Some: "`Some`", Ok: "`Ok`", Err: "`Err`", CoerceSome: "값에서 `T?`로의 변환",
    CallFn: "함수 호출", CallTrait: "트레잇 호출", CallIndirect: "함수 값의 호출", CallPrint: "`print`·`println`", Field: "필드", TupleIndex: "튜플의 원소", Len: "`len`", If: "`if`", Match: "`match`", Block: "블록", Lambda: "클로저", ReturnExpr: "식 자리의 `return`",
  },
  패턴: {
    PatWildcard: "`_`", PatBind: "이름", PatInt: "정수", PatFloat: "실수", PatStr: "문자열", PatBool: "`bool`", PatNone: "`none`", PatSome: "`Some`", PatOk: "`Ok`", PatErr: "`Err`", PatTuple: "튜플",
    PatEnumUnit: "열거형", PatEnumTuple: "값이 있는 열거형", PatEnumStruct: "필드가 있는 열거형",
  },
};
const PARTS = new Set(["HIR", "Module", "Variant", "Field", "FieldPat", "Param", "Init", "Entry", "Arm", "Guard", "Else", "Tail", "ExprStmt", "PartLit", "PartExpr", "Local", "Block", "HirProgram", "MonoInstances", ...Object.keys(ITEMS)]);
// The only modules that start other programs, with `async fn` and `await`.
const ASYNC = new Set(["src/build.avo", "src/main.avo"]);
const FORBIDDEN = new Set(["트레잇", "`impl`", "`defer`", "계약 절", "클로저", "트레잇 호출", "제네릭", "함수 값의 호출", "사용자 메서드", "실수 연산", "실수", "`extern fn`"]);
const SECTIONS = ["선언", "문장", "식", "연산", "패턴", "타입", "내장 메서드", "표준 라이브러리"];

const kindOf = (type) => (type.endsWith("?") ? "T?" : type.startsWith("[") ? "[T]" : type.startsWith("{") ? "{K: V}" : type.startsWith("Result<") ? "Result" : type.startsWith("(") ? "튜플" : /^[a-z]+\d*$/.test(type) ? type : "");
const typeOf = (line) => (/^(?:.*?) : (.*?)(?: \[\d+:\d+-\d+:\d+\])?$/.exec(line) || [])[1] || "";

function read(dump, syntax) {
  const found = new Set();
  const outside = new Set();
  const errors = [];
  let module = "";
  let inText = null;
  const lines = normLf(dump).split("\n");
  const add = (section, name) => {
    if (!name) return;
    found.add(`${section}\t${name}`);
    if (FORBIDDEN.has(name)) outside.add(`${module}: ${name}`);
  };
  for (const { file, text } of syntax) {
    module = file;
    for (const [, item, rest] of text.matchAll(/^  ([A-Z]\w*)(.*)$/gm)) {
      if (!ITEMS[item]) errors.push(`${file}: unknown item '${item}'`);
      add("선언", ITEMS[item]);
      if (item === "Fn" && /^(?: pub)? async\b/.test(rest)) {
        add("선언", "`async fn`과 `await`");
        if (!ASYNC.has(file)) outside.add(`${file}: \`async fn\` elsewhere than in build and main`);
      }
      if (/^(Fn|Struct|Enum)$/.test(item) && /^[\w ]*</.test(rest)) add("선언", "제네릭");
      if (item === "Use" && / c "/.test(rest)) outside.add(`${file}: a C import`);
    }
  }
  for (let i = 0; i < lines.length; i++) {
    const line = lines[i].trim();
    // A text literal may contain line ends.
    if (inText) { inText = !inText.test(line) && inText; continue; }
    const node = /^([A-Z][A-Za-z]*)\b(.*)$/.exec(line);
    if (!node) continue;
    const [, name, rest] = node;
    const depth = lines[i].length - lines[i].trimStart().length;
    if (name === "Module") { module = rest.trim().split("#")[0]; continue; }
    if (name === "Str" && !/" : str \[[\d:-]+\]$/.test(line)) inText = /" : str \[[\d:-]+\]$/;
    if (name === "PartLit" && !/^PartLit ".*"$/.test(line)) inText = /"$/;
    if (name.startsWith("Mono")) { if (name !== "MonoInstances") add("선언", "제네릭"); continue; }
    const type = typeOf(line);
    if (!["Str", "PartLit", "PatStr", "Test"].includes(name)) {
      for (const [t] of type.matchAll(/\b(?:[iuf]\d+|bool|str)\b/g)) add("타입", `\`${t}\``);
      if (kindOf(type).length > 1 && /[^a-z0-9]/.test(kindOf(type))) add("타입", kindOf(type) === "튜플" ? "튜플" : `\`${kindOf(type)}\``);
      if (/\bfn\(/.test(type)) add("타입", "함수 타입");
    }
    if (name === "Fn" && /: mut /.test(rest)) add("선언", "`mut` 매개변수");
    if (name === "Binary" || name === "Unary") {
      const op = rest.trim().split(" ")[0];
      const operand = name === "Unary" ? type : typeOf(lines[i + 1]);
      const what = /^f\d+$/.test(operand) ? " (실수)" : operand === "str" ? " (문자열)" : "";
      add("연산", what === " (실수)" ? "실수 연산" : `\`${op}\`${what}`);
    } else if (name === "Cast") add("연산", "수의 변환");
    else if (name === "Coalesce") add("연산", "`??`");
    else if (name === "Try") add("연산", "`?`");
    else if (name === "Index") add("식", `인덱스 (${rest.includes("Map") ? "맵" : rest.includes("String") ? "문자열" : "리스트"})`);
    else if (name === "Assign") add("문장", rest.trim() === "=" ? "대입" : "복합 대입");
    else if (name === "CallStd") add("표준 라이브러리", `\`${rest.trim().split(/[ <]/)[0]}\``);
    else if (name === "CallMethod" && /^ \.\w+#F/.test(rest)) add("식", "사용자 메서드");
    else if (name === "CallMethod") {
      const receiver = kindOf(typeOf(lines[i + 1])) || "std 타입";
      add("내장 메서드", `\`${receiver}${rest.trim().split(/[ #<]/)[0]}\``);
    } else {
      const section = Object.keys(NODES).find((s) => name in NODES[s] && depth > 4);
      if (section) add(section, NODES[section][name]);
      else if (!PARTS.has(name)) errors.push(`${module}: unknown node '${line.slice(0, 60)}'`);
    }
  }
  return { found, outside, errors };
}

const render = (found) => {
  const rows = SECTIONS.map((section) => {
    const names = [...found].filter((key) => key.startsWith(`${section}\t`)).map((key) => key.split("\t")[1]).sort();
    return `| ${section} | ${names.join(", ").replace(/\|/g, "\\|")} |`;
  });
  return [
    "# Avo의 소스가 사용하는 기능", "",
    "> 이 문서는 `node scripts/check-subset.mjs --write`가 만든다. 손으로 고치지 않는다. 옵션 없이 실행하면 문서가 소스와 같은지, 소스가 [자기 빌드 부분집합](../rfcs/0001-compiler-architecture.md#자기-빌드-부분집합) 안에 있는지 확인한다.", "",
    "Avo가 자기 소스를 검사해 만든 타입 있는 HIR에서 뽑았다. 범위와 빈자리는 [자기 빌드 범위](bootstrap-scope.md)에서 다룬다.", "",
    "| 구분 | 요소 |", "| --- | --- |", ...rows, "",
  ].join("\n");
};

async function main() {
  const start = Date.now();
  const ctx = await createContext(parseCommonArgs(process.argv.filter((a) => a !== "--write")));
  const avo = (...args) => ({ bin: ctx.targetAvo, args, cwd: ctx.targetRepoRoot, timeoutMs: 120000 });
  // The features of a program with these files, whose first one is its entry.
  const inspect = async (files) => {
    const [dump, ...parsed] = await runBatch(ctx, [avo("hir", files[0]), ...files.map((f) => avo("parse", f))]);
    const failed = [dump, ...parsed].filter((p) => p.code !== 0);
    if (failed.length) return { found: new Set(), outside: new Set(), errors: failed.map((p) => `avo failed: ${p.stderr.slice(0, 500)}`) };
    return read(dump.stdout, files.map((file, i) => ({ file, text: normLf(parsed[i].stdout) })));
  };
  const modules = collectAvoFiles(path.join(repoRoot, "src")).map((f) => path.relative(repoRoot, f).replace(/\\/g, "/")).filter((f) => f !== "src/main.avo");
  const [{ found, outside, errors }, sample] = await Promise.all([inspect(["src/main.avo", ...modules]), inspect(["tests/subset/outside.avo"])]);
  const isComplete = !errors.length;
  for (const what of outside) errors.push(`outside the self-build subset: ${what}`);
  // A check that no longer finds anything would pass as well.
  errors.push(...sample.errors);
  for (const name of [...FORBIDDEN, "`async fn` elsewhere than in build and main"]) {
    if (name !== "`extern fn`" && ![...sample.outside].some((o) => o.endsWith(`: ${name}`))) errors.push(`tests/subset/outside.avo: '${name}' was not found`);
  }
  const text = render(found);
  if (write && isComplete) writeFileSync(doc, text);
  else {
    let old = "";
    try { old = normLf(readFileSync(doc, "utf8")); } catch { /* reported below */ }
    const before = old.split("\n");
    if (old !== text) errors.push(`docs/design/self-build-features.md is not up to date; run with --write\n${text.split("\n").filter((l) => !before.includes(l)).join("\n")}`);
  }
  for (const e of new Set(errors)) console.log(`FAIL ${e}`);
  console.log(`SUMMARY: ${errors.length ? "FAIL" : "PASS"} check-subset (${found.size} features and functions, failures=${errors.length}, ${Date.now() - start} ms)`);
  process.exitCode = errors.length ? 1 : 0;
}

main().catch((err) => { console.error(err.message); process.exitCode = 1; });
