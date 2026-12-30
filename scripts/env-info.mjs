#!/usr/bin/env node
// Prints the versions of the tools and the hashes of the inputs that the ABI checks depend on. With --write, records
// them in docs/reports/. The record holds no names of the machine, of its user, or of folders.
import { mkdirSync, readFileSync, writeFileSync } from "node:fs";
import path from "node:path";
import { createContext, firstLine, hashOfFolder, parseCommonArgs, repoRoot, runBatch, sha256 } from "./lib.mjs";

const write = process.argv.includes("--write");
const TOOLS = [
  ["Node.js", "node", ["--version"]],
  ["GCC", "gcc", ["--version"]],
  ["GCC의 대상", "gcc", ["-dumpmachine"]],
  ["clang", "clang", ["--version"]],
  ["어셈블러", "as", ["--version"]],
  ["링커", "ld", ["--version"]],
  ["C 라이브러리", "ldd", ["--version"]],
  ["커널", "uname", ["-srm"]],
];
const CHECKS = ["test-abi", "check-layout", "check-runtime-abi", "test-windows-target", "test-runtime", "compare-native"];

const listed = (dir, pattern) => { const { hash, count } = hashOfFolder(dir, (f) => pattern.test(f)); return `${hash} (파일 ${count}개)`; };

async function main() {
  const ctx = await createContext(parseCommonArgs(process.argv.filter((a) => a !== "--write")));
  const versions = await runBatch(ctx, TOOLS.map(([, bin, args]) => ({ bin, args })));
  const own = await runBatch(ctx, [{ bin: ctx.targetAvocet, args: ["--version"] }]);
  const symbols = readFileSync(path.join(repoRoot, "docs", "design", "runtime-symbols.md"), "utf8");
  const [, version, print] = /\*\*버전\*\*: (\d+)\r?\n- \*\*지문\*\*: `(\w+)`/.exec(symbols);
  const rows = [
    ...TOOLS.map(([name], i) => [name, firstLine(versions[i])]),
    ["기준 컴파일러", firstLine(own[0])],
    ["기준 컴파일러의 SHA-256", sha256(readFileSync(ctx.avocetHost))],
    ["런타임 ABI", `버전 ${version}, 지문 ${print}`],
    ["`runtime/`의 SHA-256", listed(path.join(repoRoot, "runtime"), /^[^/]*\.[ch]$/)],
    ["`src/`의 SHA-256", listed(path.join(repoRoot, "src"), /\.avo$/)],
  ];
  const system = ctx.targetLinux ? "linux" : "windows";
  const text = [
    `# ABI 검증 환경: ${ctx.targetLinux ? "Linux" : "Windows"} x86-64`, "",
    "> 이 문서는 `node scripts/env-info.mjs --write`가 만든다. 손으로 고치지 않는다. 검증을 마친 시점의 기록이며 소스가 바뀔 때마다 고치지는 않는다.", "",
    `- **기록일**: ${new Date().toISOString().slice(0, 10)}`, "",
    "| 항목 | 값 |", "| --- | --- |", ...rows.map(([a, b]) => `| ${a} | ${b.replace(/\|/g, "\\|")} |`), "",
    "SHA-256은 파일 이름과 내용의 해시를 이름순으로 모아 다시 구한 값이다. 줄 끝의 차이는 무시한다.", "",
    "## 다시 확인하기", "",
    "기준 컴파일러를 `--avocet`으로 지정하거나 기본 위치에 두고 다음을 실행한다. `SUMMARY: PASS`가 나와야 한다.", "",
    "```sh", ...CHECKS.map((c) => `node scripts/${c}.mjs`), "```", "",
  ].join("\n");
  if (write) {
    const dir = path.join(repoRoot, "docs", "reports");
    mkdirSync(dir, { recursive: true });
    writeFileSync(path.join(dir, `environment-${system}.md`), text);
    console.log(`docs/reports/environment-${system}.md`);
  } else console.log(text);
}

main().catch((err) => { console.error(err.message); process.exitCode = 1; });
