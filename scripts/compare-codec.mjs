#!/usr/bin/env node
// Compares std.json, std.url and std.mime of the runtime with pinned avocet on generated inputs, valid and damaged ones.
// The translated programs run with the checks of the runtime and with ASan/UBSan where the host has them.
// usage: compare-codec.mjs [--no-build] [--linux] [--jobs n] [--seed n] [--rounds n]
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import path from "node:path";
import { createContext, normLf, parseCommonArgs, repoRoot, runBatch, toTargetPath } from "./lib.mjs";

const SEPARATOR = "\x01";

function option(name, value) {
  const i = process.argv.indexOf(name);
  return i < 0 ? value : Number(process.argv[i + 1]);
}

function randomSource(seed) {
  let state = (seed * 2654435761 + 1) >>> 0;
  const next = () => {
    state = (state + 0x6d2b79f5) >>> 0;
    let t = state;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
  const below = (n) => Math.floor(next() * n);
  return { chance: (p) => next() < p, below, pick: (list) => list[below(list.length)], times: (max, f) => Array.from({ length: below(max + 1) }, f) };
}

// --- JSON ---

const JSON_TYPES = [
  "()", "bool", "str", "i8", "i16", "i32", "i64", "u8", "u16", "u32", "f32", "f64", "[bool]", "[str]", "[i8]", "[u16]", "[u32]", "[f32]", "[i64]",
  "(i8, str)", "([str], f64, u8)", "(bool, [i64])", "{str: ()}", "{str: str}", "{str: [f64]}", "{str: {str: i64}}", "{str: {str: [str]}}",
  "Point", "Shape", "Outer",
];

function jsonProgram() {
  const functions = JSON_TYPES.map((t, i) => `fn f${i}(s: str) {
    match json.decode<${t}>(s) {
        Ok(v) => println(json.encode(v))
        Err(e) => println("${i} {e.line}:{e.column} {e.msg}")
    }
}
`);
  return `use std.json
use std.fs
use std.env
struct Point { x: i64, y: f64, s: str }
struct Shape { p: Point, name: str, l: [f32], u: (), b: bool, ls: [str] }
struct Outer { only: Shape, z: f32 }
${functions.join("")}fn main() {
    let args = env.args()
    match fs.read_text(args[args.len - 1]) {
        Ok(text) => {
            for s in text.split("\\x01") {
${JSON_TYPES.map((t, i) => `                f${i}(s)\n`).join("")}                println("\\x01")
            }
        }
        Err(e) => println(e)
    }
}
`;
}

const INTEGERS = [
  "0", "1", "-1", "127", "128", "-128", "-129", "255", "256", "32767", "65535", "65536", "-32769", "2147483648", "4294967295", "4294967296",
  "9223372036854775807", "9223372036854775808", "18446744073709551615", "18446744073709551616", "-9223372036854775808", "-9223372036854775809",
  "-18446744073709551616", "20000000000000000000", "10000000000000000000000000",
];
const REALS = [
  "-0", "0.0", "-0.0", "1.5", "0.1", "1e5", "1E+5", "1e-7", "123456789012345678", "1e16", "1e15", "123456789012345680.5", "3.4028235e38", "3.5e38",
  "1e308", "1.8e308", "1e309", "5e-324", "1e-400", "0e99999999999", "1e99999999999", "1e-99999999999", "1.17549435e-38", "1e-45", "0.000001", "1e13",
  "1e14", "12345678.9", "16777217", "0.30000000000000004", "1.0000001", "2.5e-10", "33554432.0", "9007199254740993", "100000000000000000000.5e-3",
];
const PIECES = [
  "a", "b", "é", "€", "😀", "\\n", "\\\"", "\\\\", "\\/", "\\u0041", "\\u00e9", "\\uD83D\\uDE00", "\\ud83d", "\\ude00", "\\uD83Dx", "\\ud83d\\n",
  "\\uZZZZ", "\\u12", "\\x", "\t", "\x7f", "\\b\\f\\t\\r", "\\u0000", "\\u001f", "'", "/", "\\u20AC", "\\ud83d\\u0041",
];
const WORDS = [
  "true", "false", "null", "null", "tru", "nul", "falsy", "+1", "01", "1.", ".5", "1e", "-", "-a", "--1", "1.e3", "1e+", "NaN", "abc", "",
];
const KEYS = ["x", "y", "s", "p", "name", "l", "u", "b", "ls", "only", "z", "q"];

function jsonInput(r) {
  const number = () => {
    if (r.chance(0.35)) return r.pick(INTEGERS);
    if (r.chance(0.5)) return r.pick(REALS);
    return `${r.chance(0.5) ? "-" : ""}${r.below(10)}.${r.below(1e9)}${r.below(1e8)}e${r.below(630) - 320}`;
  };
  const string = () => `"${r.times(5, () => (r.chance(0.35) ? r.pick(PIECES) : r.pick([..."abcxyz  "]))).join("")}"`;
  const value = (depth) => {
    if (depth > 3 || r.chance(0.6)) return r.pick([number, number, string, string, () => r.pick(WORDS)])();
    if (r.chance(0.5)) return `[${r.times(4, () => value(depth + 1)).join(r.pick([",", ", ", " ,\n"]))}]`;
    return `{${r.times(5, () => `"${r.pick(KEYS)}":${value(depth + 1)}`).join(",")}}`;
  };
  const point = () => `{"x":${r.pick(["1", "-5", number()])},"y":${r.pick(["1", "2.5", number()])},"s":${r.pick(['"q"', string()])}}`;
  const shape = () => `{"p":${point()}, "name":${string()},\n"l":[1, 2.5,1e-7],"u":null,"b":true,"ls":["a",${string()}]}`;
  const typed = [
    point, shape,
    () => `{"only":${shape()},"z":${number()}}`,
    () => `[${r.times(4, number).join(",")}]`,
    () => `[${r.times(4, string).join(",")}]`,
    () => `[${number()},${string()}]`,
    () => `[${number()},${string()},${value(0)}]`,
    () => `[["a",${string()}],${number()},${number()}]`,
    () => `{${r.times(5, () => `${string()}:${r.pick([string, number, () => "null"])()}`).join(",")}}`,
    () => `{${r.times(4, () => `${string()}:{${string()}:${r.pick([number(), '["a"]', "[]"])}}`).join(",")}}`,
    () => value(0),
  ];
  let s = r.pick(["", "", " ", "\n"]) + (r.chance(0.8) ? r.pick(typed)() : value(0)) + r.pick(["", "", "", " ", "\n", " x"]);
  if (r.chance(0.45)) return s;
  for (let n = 1 + r.below(2); n > 0 && s; n--) {
    const at = r.below(s.length);
    // Half of a character outside the first plane would not survive the way through the file.
    if (/[\ud800-\udfff]/.test(s[at])) continue;
    const c = r.pick(["{", "}", "[", "]", ",", ":", '"', " ", "\n", "\\", "1", "e", ".", "-", "t", "0"]);
    s = r.pick([() => s.slice(0, at) + s.slice(at + 1), () => s.slice(0, at) + c + s.slice(at), () => s.slice(0, at), () => s.slice(0, at) + c + s.slice(at + 1)])();
  }
  return s;
}

// --- URL and MIME ---

const URL_PROGRAM = `use std.url
use std.env
use std.fs
use std.mime
fn main() {
    let args = env.args()
    match fs.read_text(args[args.len - 1]) {
        Ok(text) => {
            for s in text.split("\\x01") {
                match url.parse(s) {
                    Ok(u) => {
                        let host = u.host ?? "<none>"
                        let port = u.port ?? -1
                        let query = u.query ?? "<none>"
                        let fragment = u.fragment ?? "<none>"
                        println("{u.scheme}|{host}|{port}|{u.path}|{query}|{fragment}")
                    }
                    Err(e) => println("ERR {e}")
                }
                println(mime.from_extension(s) ?? "-")
                println("\\x01")
            }
        }
        Err(e) => println(e)
    }
}
`;

const SCHEMES = ["http:", "https:", "ws:", "wss:", "ftp:", "file:", "foo:", "mailto:", "HTTP:", "fi+le-1.x:", "1a:", "", "data:", "blob:"];
const SLASHES = ["//", "//", "//", "//", "/", "", "///", "\\\\", "/\\", "////"];
const HOSTS = [
  "example.com", "EXAMPLE.com", "a", "", "localhost", "LOCALHOST", "1.2.3.4", "127.1", "0x7f.1", "0x7f000001", "2130706433", "256.1.1.1", "1.2.3.4.5",
  "1.2.3.4.", "1..2", "09", "0x", "08.1", "4294967295", "4294967296", "1.2.3", "a.1", "a.0x1", "a.0xg", "1.a", "[::1]", "[1::]", "[::]",
  "[1:2:3:4:5:6:7:8]", "[::ffff:1.2.3.4]", "[1:2:3:4:5:6:1.2.3.4]", "[1::2::3]", "[g::]", "[1:2:3]", "[::1.2.3]", "[::01.2.3.4]", "[0:0:1:0:0:0:1:0]",
  "[1:0:0:2:0:0:3:4]", "[1:0:2:3:4:5:6:7]", "[ABCD::EF]", "[::1", "::1]", "[12345::]", "a b", "a%20b", "%41b", "a%2eb", "a^b", "a|b", "a<b", "a_b",
  "a-b", "-a", "a..b", ".", "..", "a.", "xn--nxasmq6b", "%", "%zz", "a%00b", "a'b", "a!b", 'a"b', "a`b", "a{b}", "a*b", "a,b", "C:", "c|", "C|x",
  "user@h", "u:p@h", "u@v@h", "@h", "@", "u:p@", "a\\b",
];
const PORTS = ["", "", "", ":", ":80", ":443", ":0", ":65535", ":65536", ":8080", ":080", ":x", ":8x", ":21", ":-1", ":+1", ": 1"];
const PATHS = [
  "", "/", "/a", "/a/b/", "/./a", "/../a", "/a/..", "/a/.", "/a/b/../c", "/%2e/x", "/a/%2E%2e/b", "/.%2e", "//a", "/a//b", "/a//..", "/C:/x", "/C|/x",
  "/C:/..", "/C:/../..", "/c|", "/C:", "\\a\\b", "/a\\..\\b", "/a b\"#<>?`{}^|'[]~%zz%41é", "/a;b=c", "/...", "/a/.../b", "/ ", "x", "x/y", "../x",
  "C|/x", "C:/a", "c:\\a\\..\\..", "/a/ /..", "/\x7f\x1f", "|", "/a|b",
];
const QUERIES = ["", "", "?", "?a=b", "? \"<>'`#{}|^\\é", "?a?b", "?\x7f"];
const FRAGMENTS = ["", "", "#", "#a", "# \"<>'`{}|^#?é\\"];
const EXTENSIONS = ["png", ".png", ".PNG", "jpg", ".x", ".tiff", "json", "..png", "mjs", "", ".", "wasm", "HTML", ".ico"];

function urlInput(r) {
  if (r.chance(0.1)) return r.pick(EXTENSIONS);
  let s = [SCHEMES, SLASHES, HOSTS, PORTS, PATHS, QUERIES, FRAGMENTS].map((list) => r.pick(list)).join("");
  if (r.chance(0.15)) {
    const at = r.below(s.length + 1);
    s = s.slice(0, at) + r.pick(["\t", "\n", "\r", " ", "\0", "/", ".", "%", "?", "#", ":", "@", "[", "]", "\\", "\x1f"]) + s.slice(at);
  }
  return r.chance(0.05) ? r.pick([" ", "\n", "\0", "\x1f"]) + s + r.pick([" ", "\t", "\0"]) : s;
}

// The known differences of docs/design/json-and-url.md: characters in messages that Unicode does not regard as printable,
// names outside ASCII, an empty host behind an empty user name, `C|` behind `file://`, and control
// characters next to a drive.
function jsonDifferenceIsKnown(input, ours, theirs) {
  const printable = (s) => s.replace(/\\u\{[0-9a-f]+\}|[^\x20-\x7e]/g, "");
  return printable(ours) === printable(theirs);
}

function urlDifferenceIsKnown(input, ours, theirs) {
  const invalid = "ERR InvalidInput: URL parse: invalid international domain name";
  const url = input.replace(/^[\0-\x20]+|[\t\n\r]/g, "");
  if (ours === "ERR InvalidInput: URL parse: empty host" && /:\/\/:?@/.test(url)) return true;
  const drive = (t) => t.replace(/^(file\|.*?\|-1\|\/[a-z]):/i, "$1|");
  if (/^file:.*[a-z][:|]/i.test(url) && (drive(ours) === drive(theirs) || /[\t\n\r]/.test(input.trim()))) return true;
  return theirs === invalid && (/xn--/i.test(url) || ours === "ERR InvalidInput: URL parse: domain names with characters outside ASCII are not supported");
}

// --- Comparison ---

const SUITES = [
  { name: "json", program: jsonProgram(), input: jsonInput, inputs: 400, known: jsonDifferenceIsKnown },
  { name: "url", program: URL_PROGRAM, input: urlInput, inputs: 6000, known: urlDifferenceIsKnown },
];

async function main() {
  const start = Date.now();
  const ctx = await createContext(parseCommonArgs(process.argv));
  const seed = option("--seed", 27);
  const rounds = option("--rounds", 4);
  const base = path.join(repoRoot, ".avocet", "tmp");
  mkdirSync(base, { recursive: true });
  const dir = mkdtempSync(path.join(base, "codec-"));
  const at = (name) => toTargetPath(ctx, path.join(dir, name));
  const exe = ctx.targetLinux ? "" : ".exe";
  const failures = [];
  let compared = 0;
  let known = 0;
  try {
    // MinGW has no sanitizer runtime, and the batches of WSL limit the address space that ASan needs.
    const sanitize = ctx.targetLinux && !ctx.useWsl ? " -fsanitize=address,undefined -fno-sanitize-recover=all" : "";
    for (const s of SUITES) writeFileSync(path.join(dir, `${s.name}.avo`), s.program);
    const flags = { ...ctx, env: { ...ctx.env, AVO_CFLAGS: `-O1 -DAVO_RT_CHECK${sanitize}` } };
    const built = (await Promise.all([
      runBatch(flags, SUITES.map((s) => ({ bin: ctx.targetAvo, args: ["build", at(`${s.name}.avo`), "-o", at(`${s.name}-avo${exe}`)], timeoutMs: 120000 }))),
      runBatch(ctx, SUITES.map((s) => ({ bin: ctx.targetAvocet, args: ["build", at(`${s.name}.avo`), "-o", at(`${s.name}-pinned${exe}`)], timeoutMs: 120000 }))),
    ])).flat();
    for (const r of built) if (r.code !== 0) failures.push(`a program does not build: ${(r.stderr || r.stdout).slice(0, 800)}`);
    if (failures.length) return;
    const runs = [];
    for (const s of SUITES) {
      for (let i = 0; i < rounds; i++) {
        const r = randomSource(seed + i);
        const inputs = Array.from({ length: s.inputs }, () => s.input(r));
        const file = `${s.name}-${i}.txt`;
        writeFileSync(path.join(dir, file), inputs.join(SEPARATOR));
        runs.push({ s, inputs, file });
      }
    }
    const results = await runBatch(ctx, runs.flatMap(({ s, file }) => ["avo", "pinned"].map((by) => ({ bin: at(`${s.name}-${by}${exe}`), args: [at(file)], timeoutMs: 120000 }))));
    runs.forEach(({ s, inputs, file }, n) => {
      const [ours, theirs] = [results[2 * n], results[2 * n + 1]];
      if (ours.code !== 0 || theirs.code !== 0) { failures.push(`${file}: exit ${ours.code}, pinned ${theirs.code}: ${ours.stderr.slice(0, 1500)}`); return; }
      const [a, b] = [ours, theirs].map((r) => normLf(r.stdout).split(`${SEPARATOR}\n`));
      if (a.length !== b.length || a.length !== inputs.length + 1) { failures.push(`${file}: ${a.length} results, pinned ${b.length}, inputs ${inputs.length}`); return; }
      let shown = 0;
      for (let i = 0; i < a.length - 1; i++) {
        compared++;
        if (a[i] === b[i]) continue;
        const [x, y] = [a[i], b[i]].map((t) => t.split("\n"));
        const line = x.findIndex((l, k) => l !== y[k]);
        if (s.known(inputs[i], x[line], y[line] ?? "")) known++;
        else if (shown++ < 5) failures.push(`${file}: ${JSON.stringify(inputs[i]).slice(0, 300)}\n  avo    ${(x[line] ?? "").slice(0, 200)}\n  pinned ${(y[line] ?? "").slice(0, 200)}`);
      }
    });
  } catch (err) {
    failures.push(err.stack || String(err));
  } finally {
    rmSync(dir, { recursive: true, force: true });
    for (const f of failures) console.log(`FAIL ${f}`);
    console.log(`SUMMARY: ${failures.length ? "FAIL" : "PASS"} compare-codec (inputs=${compared}, known differences=${known}, seed=${seed}, failures=${failures.length}, ${Date.now() - start} ms)`);
    process.exitCode = failures.length ? 1 : 0;
  }
}

main();
