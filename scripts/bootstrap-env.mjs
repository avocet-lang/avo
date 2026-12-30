#!/usr/bin/env node
// Checks that the inputs of the bootstrap are the pinned ones and prints them with the versions of the tools.
// --write records them in the section of this system in docs/reports/bootstrap-environment.md. The record holds no names
// of the machine, of its user, or of folders.
import { existsSync, readFileSync, writeFileSync } from "node:fs";
import path from "node:path";
import { createContext, firstLine, hashOfFolder, normLf, parseCommonArgs, repoRoot, runBatch, sha256 } from "./lib.mjs";

const COMMIT = "40cfdffa1e694b59bf4f99f11788d460498d6a71";
const VERSION = "avocet 0.1.7";
// Of the 1,645 files of the commit, computed from the objects of git and from the snapshot with the same result.
const SNAPSHOT = { hash: "50c6794730422962bf716ac3c50ad02fbee01af7aa66c10685cffea63be3948c", count: 1645 };
const TOOLS = [
  ["운영체제", { linux: ["uname", "-srm"], windows: ["cmd", "/c", "ver"] }],
  ["Node.js", ["node", "--version"]],
  ["C 컴파일러", ["gcc", "--version"]],
  ["C 컴파일러의 대상", ["gcc", "-dumpmachine"]],
  ["clang", ["clang", "--version"]],
  ["링커", ["ld", "--version"]],
  ["C 라이브러리", { linux: ["ldd", "--version"], windows: null }],
  ["rustc", ["rustc", "--version"]],
  ["cargo", ["cargo", "--version"]],
];
const doc = path.join(repoRoot, "docs", "reports", "bootstrap-environment.md");

async function main() {
  const write = process.argv.includes("--write");
  const ctx = await createContext(parseCommonArgs(process.argv.filter((a) => a !== "--write")), { referenceOnly: true });
  const system = ctx.targetLinux ? "linux" : "windows";
  const failures = [];
  const tools = TOOLS.map(([name, command]) => [name, Array.isArray(command) ? command : command[system]]).filter(([, command]) => command);
  const versions = (await runBatch(ctx, tools.map(([, [bin, ...args]]) => ({ bin, args })))).map((r) => firstLine({ ...r, stdout: normLf(r.stdout) }));
  const [own] = await runBatch(ctx, [{ bin: ctx.targetAvocet, args: ["--version"] }]);
  if (firstLine(own) !== VERSION) failures.push(`the reference compiler is '${firstLine(own)}', not '${VERSION}'`);
  if (["gcc", "clang"].every((c) => versions[tools.findIndex(([, [bin]]) => bin === c)] === "없음")) failures.push("no C compiler was found");

  // Building in the snapshot leaves caches in folders named `target`; the commit has none.
  const source = path.join(repoRoot, ".avocet", "week03-pinned-40cfdff", "source");
  let snapshot = "없음";
  if (existsSync(source)) {
    const found = hashOfFolder(source, (f) => !/(^|\/)target\//.test(f));
    const isSame = found.hash === SNAPSHOT.hash && found.count === SNAPSHOT.count;
    snapshot = `${found.hash} (파일 ${found.count}개, ${isSame ? "커밋과 같음" : "커밋과 다름"})`;
    if (!isSame) failures.push(`the snapshot of the reference sources differs from commit ${COMMIT}`);
  } else failures.push(`no snapshot of the reference sources in ${path.relative(repoRoot, source)}`);

  const hashOfFile = (file) => (existsSync(file) ? sha256(readFileSync(file)) : "없음");
  const filesOf = (dir, pattern) => { const { hash, count } = hashOfFolder(path.join(repoRoot, dir), (f) => pattern.test(f)); return `${hash} (파일 ${count}개)`; };
  const beside = path.dirname(ctx.avocetHost);
  const rows = [
    ...tools.map(([name], i) => [name, versions[i]]),
    ["기준 커밋", COMMIT],
    ["기준 소스의 SHA-256", snapshot],
    ["기준 컴파일러", firstLine(own)],
    ["기준 컴파일러의 SHA-256", hashOfFile(ctx.avocetHost)],
    ["기준 런타임의 SHA-256", hashOfFile(path.join(beside, ctx.targetLinux ? "libavocet_rt.a" : "libavocet_rt.rlib"))],
    ["Avo의 `src/`", filesOf("src", /\.avo$/)],
    ["Avo의 `runtime/`", filesOf("runtime", /^[^/]*\.[ch]$/)],
  ];
  const table = [`- **기록일**: ${new Date().toISOString().slice(0, 10)}`, "", "| 항목 | 값 |", "| --- | --- |", ...rows.map(([a, b]) => `| ${a} | ${b.replace(/\|/g, "\\|")} |`)].join("\n");
  console.log(table);
  if (write && !failures.length) {
    const text = normLf(readFileSync(doc, "utf8"));
    const section = new RegExp(`(<!-- ${system} -->\\n)[^]*?(\\n?<!-- /${system} -->)`);
    if (section.test(text)) writeFileSync(doc, text.replace(section, (_, a, b) => `${a}${table}\n<!-- /${system} -->`));
    else failures.push(`${path.relative(repoRoot, doc)} has no section for ${system}`);
  }
  for (const f of failures) console.log(`FAIL ${f}`);
  console.log(`SUMMARY: ${failures.length ? "FAIL" : "PASS"} bootstrap-env (${system}, failures=${failures.length})`);
  process.exitCode = failures.length ? 1 : 0;
}

main().catch((err) => { console.error(err.message); process.exitCode = 1; });
