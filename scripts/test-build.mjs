#!/usr/bin/env node
// `avo build`, `avo run` and `avo test` as a user calls them. See docs/design/link-notes.md.
import { copyFileSync, existsSync, mkdirSync, mkdtempSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import path from "node:path";
import { createContext, normLf, parseCommonArgs, repoRoot, runBatch, toTargetPath } from "./lib.mjs";

const HELLO = `fn main() -> i32 {
    println("hello \\u{ac00}")
    return 7
}
test "sum" { assert 1 + 1 == 2 }
`;
const TRAP = `fn at(xs: [i64], i: i64) -> i64 { return xs[i] }
fn main() {
    println("before")
    println(at([1, 2], 2))
}
test "good" { assert at([1], 0) == 1 }
test "bad" { assert at([1], 0) == 2 }
`;

const DEEP = `fn down(n: i64) -> i64 {
    if n < 0 { return 0 }
    return down(n + 1) + 1
}
enum List { End Node(i64, List) }
fn main() {
    let mut list = List.End
    for i in 0..1000000 { list = List.Node(i, list) }
    list = List.End
    println("before")
    println(down(1))
}
test "deep" { assert down(1) == 0 }
test "after" { assert down(-1) == 0 }
`;

// Output, errors, input and the exit in the order of the program. The test sees its source file as the program.
const EFFECTS = `use std.env
use std.io
use std.process
use std.time
fn ask(question: str) -> str {
    print(question)
    return match io.read_line() { Ok(line) => "[{line ?? "end"}]" Err(e) => e.message }
}
async fn main() {
    let args = env.args()
    print("{args.len} {args[1]}|{args[2]}|")
    io.eprint("first")
    println(ask("? ") + ask("? ") + ask("? ") + ask("? "))
    print("before the child ")
    let _ = await process.run("sh", ["-c", "echo child >/dev/tty"], none, 1000, 10)
    io.eprintln("second")
    print("before the end")
    process.exit(5)
}
test "the program is the source file" {
    println(env.args().len)
    assert env.args()[0].ends_with("effects.avo")
}
`;

// A program with a library of C. The header is in a folder of its own, and `twice` is in the library of that name.
const TWICE_C = '#include "twice.h"\nint twice(int x) { return 2 * x; }\n';
const TWICE = `use c "twice.h" as t
fn main() { println(t.twice(21)) }
test "twice" { assert t.twice(2) == 4 }
`;

async function main() {
  const start = Date.now();
  const ctx = await createContext(parseCommonArgs(process.argv));
  const base = path.join(repoRoot, ".avocet", "tmp");
  mkdirSync(base, { recursive: true });
  const dir = mkdtempSync(path.join(base, "build-"));
  const exe = ctx.targetLinux ? "" : ".exe";
  const file = (...parts) => path.join(dir, ...parts);
  const target = (...parts) => toTargetPath(ctx, file(...parts));
  const failures = [];
  let checks = 0;
  const run = async (bin, args, env = {}) => {
    const extra = { TMPDIR: target("temp"), TMP: target("temp"), TEMP: target("temp"), ...env };
    const spec = { bin, args, timeoutMs: 120000 };
    if (ctx.useWsl) {
      const [r] = await runBatch(ctx, [{ ...spec, bin: "env", args: [...Object.entries(extra).map(([k, v]) => `${k}=${v}`), bin, ...args] }]);
      return r;
    }
    const [r] = await runBatch({ ...ctx, env: { ...ctx.env, ...extra } }, [spec]);
    return r;
  };
  const check = (label, r, code, stdout, stderr) => {
    checks++;
    const same = (actual, expected) => (expected instanceof RegExp ? expected.test(normLf(actual)) : normLf(actual) === expected);
    if (r.code !== code || !same(r.stdout, stdout) || !same(r.stderr, stderr)) {
      failures.push(`${label}: exit ${r.code}, stdout ${JSON.stringify(r.stdout)}, stderr ${JSON.stringify(r.stderr)}`);
    }
  };
  const avo = (args, env) => run(ctx.targetAvo, args, env);
  try {
    mkdirSync(file("temp"));
    mkdirSync(file("app folder", "src"), { recursive: true });
    mkdirSync(file("elsewhere", "bin"), { recursive: true });
    writeFileSync(file("hello.avo"), HELLO);
    writeFileSync(file("trap.avo"), TRAP);
    writeFileSync(file("effects.avo"), EFFECTS);
    writeFileSync(file("deep.avo"), DEEP);
    writeFileSync(file("wrong.avo"), 'fn main() { let x: i64 = "a" }\n');
    writeFileSync(file("library.avo"), "fn helper() -> i64 { return 1 }\n");
    writeFileSync(file("app folder", "src", "main.avo"), "use part\nfn main() { println(part.text()) }\n");
    writeFileSync(file("app folder", "src", "part.avo"), 'pub fn text() -> str { return "from a folder" }\n');
    // `part` is used by both other modules, `unused` by none. Only the tests of a folder include those of `part` and `sub.deep`.
    mkdirSync(file("tested", "src", "sub"), { recursive: true });
    writeFileSync(file("tested", "src", "main.avo"), 'use std.env\nuse sub.deep\nuse part\ntest "same" { println(env.args()[0]) }\nfn main() { println(deep.one() + part.one()) }\n');
    writeFileSync(file("tested", "src", "part.avo"), 'pub fn one() -> i64 { return 1 }\ntest "same" { assert one() == 1 }\ntest "wrong" { assert one() == 2 }\n');
    writeFileSync(file("tested", "src", "sub", "deep.avo"), 'use part\npub fn one() -> i64 { return part.one() }\ntest "same" { assert one() == 1 }\n');
    writeFileSync(file("tested", "src", "unused.avo"), 'test "never" { assert false }\n');
    for (const d of ["headers", "libs"]) mkdirSync(file(d));
    writeFileSync(file("headers", "twice.h"), "int twice(int x);\n");
    writeFileSync(file("twice.c"), TWICE_C);
    writeFileSync(file("twice.avo"), TWICE);
    const library = ctx.targetLinux ? "libtwice.so" : "twice.dll";
    const renamed = ctx.targetLinux ? "libother.so" : "other.dll";
    await Promise.all([library, renamed].map((name) => run("gcc", ["-shared", ...(ctx.targetLinux ? ["-fPIC"] : []), `-I${target("headers")}`, target("twice.c"), "-o", target("libs", name)])));
    const search = ctx.targetLinux ? {} : { PATH: `${file("libs")}${path.delimiter}${process.env.PATH}` };
    const lonely = `elsewhere/bin/avo${exe}`;
    copyFileSync(ctx.avoHost, file(lonely));

    await Promise.all([
      (async () => {
        check("build with the default name", await avo(["build", target("hello.avo")]), 0, "", "");
        check("the built program", await run(target(`hello${exe}`), []), 7, "hello \uac00\n", "");
      })(),
      (async () => {
        check("build a folder", await avo(["build", target("app folder"), "-o", target(`app folder/out${exe}`)]), 0, "", "");
        check("the program of the folder", await run(target(`app folder/out${exe}`), []), 0, "from a folder\n", "");
      })(),
      (async () => {
        check("--emit-c only writes the C code", await avo(["build", target("trap.avo"), "--emit-c", target("trap.c")]), 0, "", "");
        checks++;
        if (!existsSync(file("trap.c")) || existsSync(file(`trap${exe}`))) failures.push("--emit-c: wrong set of files");
      })(),
      (async () => {
        check("build the tests", await avo(["build", "--test", target("trap.avo"), "-o", target(`tests${exe}`)]), 0, "", "");
        check("the built tests", await run(target(`tests${exe}`), []), 1, /^test "trap::good" \.\.\. ok\ntest "trap::bad" \.\.\. FAILED\ntest result: FAILED\. 1 passed; 1 failed/, /error\[E3099\]/);
      })(),
      (async () => {
        check("build a program with effects", await avo(["build", target("effects.avo")]), 0, "", "");
        const expected = "3 a b|\u00e9|first? ? ? ? [x][][last][end]\nbefore the child second\nbefore the end";
        if (ctx.targetLinux) check("the order of effects", await run("sh", ["-c", 'printf "x\\r\\n\\nlast" | "$0" "a b" \u00e9 2>&1', target("effects")]), 5, expected, "");
      })(),
      (async () => check("a test with arguments", await avo(["test", target("effects.avo")]), 0, /^1\ntest "effects::the program is the source file" \.\.\. ok/, ""))(),
      (async () => check("run", await avo(["run", target("hello.avo")]), 7, "hello \uac00\n", ""))(),
      (async () => check("run a folder", await avo(["run", target("app folder")]), 0, "from a folder\n", ""))(),
      (async () => check("run with a trap", await avo(["run", target("trap.avo")]), 101, "before\n", /^error\[E3023\]: .*\n --> .*trap\.avo:1:44\n$/))(),
      (async () => check("too many calls", await avo(["run", target("deep.avo")]), 101, "before\n", /^error: stack overflow: 'down' was called too deeply\n --> .*deep\.avo:1:1\n$/))(),
      (async () => check("a test with too many calls", await avo(["test", target("deep.avo")]), 1, /^test "deep::deep" \.\.\. FAILED\ntest "deep::after" \.\.\. ok\ntest result: FAILED\. 1 passed; 1 failed/, /^error: stack overflow/))(),
      (async () => check("test", await avo(["test", target("hello.avo")]), 0, /^test "hello::sum" \.\.\. ok\ntest result: ok\. 1 passed; 0 failed/, ""))(),
      (async () => check("test with a failure", await avo(["test", target("trap.avo")]), 1, /1 passed; 1 failed/, /error\[E3099\]/))(),
      (async () => {
        const all = /^test "part::same" \.\.\. ok\ntest "part::wrong" \.\.\. FAILED\ntest "sub\.deep::same" \.\.\. ok\n.*tested\/src\/main\.avo\ntest "main::same" \.\.\. ok\ntest result: FAILED\. 3 passed; 1 failed\n$/;
        check("the tests of a folder", await avo(["test", target("tested")]), 1, all, /^error\[E3099\][^]*part\.avo:3:16\n$/);
        check("build the tests of a folder", await avo(["build", target("tested"), "--test", "-o", target(`tested/out${exe}`)]), 0, "", "");
        check("the built tests of a folder", await run(target(`tested/out${exe}`), []), 1, all, /^error\[E3099\]/);
      })(),
      (async () => check("the tests of the current folder", await run("sh", ["-c", 'cd "$1" && "$0" test', ctx.targetAvo, target("tested")]), 1, /3 passed; 1 failed\n$/, /^error\[E3099\]/))(),
      (async () => check("the tests of a file in a folder", await avo(["test", target("tested/src/sub/deep.avo")]), 1, "", /^error\[E4002\]: Module .part./))(),
      (async () => check("tests chosen by module", await avo(["test", target("tested"), "--filter", "deep::"]), 0, 'test "sub.deep::same" ... ok\ntest result: ok. 1 passed; 0 failed\n', ""))(),
      (async () => check("tests chosen by name", await avo(["test", "--filter", "wrong", target("tested")]), 1, 'test "part::wrong" ... FAILED\ntest result: FAILED. 0 passed; 1 failed\n', /^error\[E3099\]/))(),
      (async () => check("no test has the name", await avo(["test", target("tested"), "--filter", "none"]), 0, "test result: ok. 0 passed; 0 failed\n", ""))(),
      (async () => check("a filter without a value", await avo(["test", target("tested"), "--filter"]), 2, "", /^usage: avo test/))(),
      (async () => check("`run` has no filter", await avo(["run", target("tested"), "--filter", "x"]), 2, "", /^usage: avo run/))(),
      (async () => check("a folder needs a name", await avo(["build", target("app folder")]), 2, "", /has no default output name/))(),
      (async () => check("an invalid program", await avo(["build", target("wrong.avo")]), 1, "", /^error\[E4001\]/))(),
      (async () => check("no main", await avo(["build", target("library.avo")]), 2, "", /no 'fn main\(\)' entry point/))(),
      (async () => check("a missing file", await avo(["build", target("none.avo")]), 2, "", /none\.avo/))(),
      (async () => check("AVO_HOME without a runtime", await avo(["run", target("hello.avo")], { AVO_HOME: target("elsewhere") }), 1, "", /runtime was not found.*AVO_HOME/))(),
      (async () => check("AVO_HOME with a runtime", await avo(["run", target("hello.avo")], { AVO_HOME: ctx.targetRepoRoot }), 7, "hello \uac00\n", ""))(),
      (async () => check("an executable without a runtime", await run(target(lonely), ["run", target("hello.avo")]), 1, "", /runtime was not found/))(),
      (async () => check("no C compiler", await avo(["run", target("hello.avo")], { AVO_CC: "no-such-compiler" }), 1, "", /no C compiler was found.*no-such-compiler.*AVO_CC/))(),
      (async () => check("a failing C compiler", await avo(["run", target("hello.avo")], { AVO_CFLAGS: "-include no-such-header.h" }), 1, "", /the C compiler '.*' failed/))(),
      (async () => check("run with a C library", await avo(["run", target("twice.avo"), "-I", target("headers"), "-L", target("libs")], search), 0, "42\n", ""))(),
      (async () => check("the options may come first and have long names", await avo(["test", "--include-dir", target("headers"), "--lib-dir", target("libs"), target("twice.avo")], search), 0, /1 passed; 0 failed/, ""))(),
      (async () => check("a library with another name", await avo(["run", target("twice.avo"), `-I${target("headers")}`, "-L", target("libs"), "-l", "other"], search), 0, "42\n", ""))(),
      (async () => check("headers from the environment", await avo(["run", target("twice.avo"), "-L", target("libs")], { ...search, AVOCET_C_INCLUDE_PATH: target("headers") }), 0, "42\n", ""))(),
      (async () => {
        check("build with a C library", await avo(["build", target("twice.avo"), "-I", target("headers"), "-L", target("libs"), "-o", target(`twice${exe}`)]), 0, "", "");
        check("the program with a C library", await run(target(`twice${exe}`), [], ctx.targetLinux ? { LD_LIBRARY_PATH: target("libs") } : search), 0, "42\n", "");
      })(),
      (async () => check("a missing header", await avo(["build", target("twice.avo"), "-L", target("libs"), "--emit-c", target("twice-a.c")]), 1, "", /^error\[E4017\]: The C header 'twice\.h'/))(),
      (async () => check("a missing library", await avo(["build", target("twice.avo"), "-I", target("headers"), "-o", target(`twice-b${exe}`)]), 1, "", /ltwice[^]*the C compiler '.*' failed/))(),
      (async () => check("an option without a value", await avo(["run", target("twice.avo"), "-L"]), 2, "", /the option '-L' needs a value/))(),
      (async () => check("usage", await avo(["build"]), 2, "", /usage: avo build/))(),
    ]);
    checks++;
    const left = readdirSync(file("temp"));
    if (left.length) failures.push(`temporary files remain: ${left.join(", ")}`);
  } catch (err) {
    failures.push(err.stack || String(err));
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
  for (const f of failures) console.log(`FAIL ${f}`);
  console.log(`SUMMARY: ${failures.length ? "FAIL" : "PASS"} test-build (${checks} checks, failures=${failures.length}, ${Date.now() - start} ms)`);
  process.exitCode = failures.length ? 1 : 0;
}

main();
