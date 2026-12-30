#!/usr/bin/env node
// Compile time must grow in proportion to the input size.
//
// Each axis is a program family that repeats one kind of construct. The check compiles it at size n
// and 4n. Linear work takes about 4 times longer and quadratic work 16 times longer, so a ratio above
// MAX_RATIO means that some step scans or analyses the whole input again for every item.
// `avo own` runs every phase from reading files through verified and ownership-checked MIR.
//
// usage: check-scale.mjs [--no-build] [--linux] [--jobs n] [--only axis,axis] [--verbose]
import { spawn } from "node:child_process";
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import path from "node:path";
import { createContext, parseCommonArgs, repoRoot, runPool, toTargetPath } from "./lib.mjs";

const FACTOR = 4;
const MAX_RATIO = 7; // growth exponent 1.4
const TIMEOUT_S = 20;
const MIN_LARGE_S = 0.08; // below this, process start-up and timer noise dominate

const rep = (n, f, sep = "\n") => Array.from({ length: n }, (_, i) => f(i)).join(sep);
const MAIN = "\nfn main() { }\n";
const body = (n, f, ret = "") => `fn g(x: i64) -> i64 {\n    let mut a = x\n${rep(n, f)}\n    return a${ret}\n}${MAIN}`;

const exitCleanup = (returns, locals, readAll = false) => `fn g(c: i64) -> i64 {\n${rep(locals, (i) => ` let mut a${i} = [${i}]`)}\n for x in 0..2 { for y in 0..2 {\n${rep(returns, (i) => ` if c == ${i} { return a${i % locals}.len() } else { a${i % locals}.push(x + y) }`)}\n } }\n${readAll ? ` let mut total = 0\n${rep(locals, (i) => ` total += a${i}.len()`)}\n return total` : " return a0.len()"}\n}${MAIN}`;
// name: [n, source generator]. A generator returns one file or { path: text } with a main.avo.
const AXES = {
  exit_cleanup_product: [500, (n) => exitCleanup(n, n)],
  functions: [2000, (n) => rep(n, (i) => `fn f${i}(a: i64, b: i64) -> i64 { let c = a + b\n return c * 2 }`) + MAIN],
  call_chain: [2000, (n) => `fn f0(a: i64) -> i64 { return a }\n` + rep(n, (i) => `fn f${i + 1}(a: i64) -> i64 { return f${i}(a) }`) + MAIN],
  assignments: [4000, (n) => body(n, (i) => `    a = a + ${i}`)],
  compound_assign: [2000, (n) => `fn g(xs: mut [i64]) -> i64 {\n${rep(n, (i) => `    xs[0] += ${i}`)}\n    return xs[0]\n}${MAIN}`],
  mut_calls: [2000, (n) => `fn inc(v: mut i64, d: i64) { v += d }\nfn g(x: i64) -> i64 {\n    let mut a = x\n${rep(n, (i) => `    inc(a, ${i})`)}\n    return a\n}${MAIN}`],
  nested_mut_reborrow: [1000, (n) => `fn append(xs: mut [i64], n: i64) { xs.push(n) }\nfn update(xs: mut [i64], snapshot: [i64]) -> i64 { append(xs, snapshot.len)\n return snapshot.len }\nfn g() -> i64 {\n let mut xs = [1]\n let mut result = 0\n${rep(n, () => ` result += update(xs, xs)`)}\n return result\n}${MAIN}`],
  nested_scopes: [12, (n) => rep(100, (f) => `fn g${f}() {\n${rep(n, (i) => ` if true { let s${i} = "${i}"`)}\n println("inside")\n${rep(n, () => ` }`)}\n}`) + MAIN],
  many_defers: [400, (n) => `fn g(k: i64) -> str {\n let mut s = "a"\n${rep(n, (i) => ` defer { s = s + "${i}" println(s) }\n if k == ${i} { return s }`)}\n return s\n}` + MAIN],
  match_int_arms: [1000, (n) => `fn g(x: i64) -> i64 {\n return match x {\n${rep(n, (i) => ` ${i} => ${i + 1}`)}\n _ => 0 } }` + MAIN],
  match_str_arms: [500, (n) => `fn g(x: str) -> i64 {\n return match x {\n${rep(n, (i) => ` "k${i}" => ${i}`)}\n _ => 0 } }` + MAIN],
  match_enum_arms: [500, (n) => `enum E {\n${rep(n, (i) => ` V${i}(str, i64)`)}\n}\nfn g(e: E) -> str {\n return match e {\n${rep(n, (i) => ` E.V${i}(s, 0) => s\n E.V${i}(s, k) if k > ${i} => "{s}{k}"`)}\n _ => "" } }` + MAIN],
  matches: [500, (n) => `fn g(o: str?, r: Result<[str], str>) -> i64 {\n let mut a = 0\n${rep(n, () => ` match (o, r) { (Some(s), Ok(xs)) if xs.len > a => { a += s.len }\n (none, Err(e)) => { a += e.len }\n _ => {} }`)}\n return a\n}` + MAIN],
  match_in_loop: [200, (n) => `fn g(xs: [str?]) -> str {\n let mut last = ""\n for x in xs {\n${rep(n, (i) => ` match x { Some(s) => { if s.len == ${i} { return s }\n last = s } none => {} }`)}\n }\n return last\n}` + MAIN],
  try_chain: [500, (n) => `fn f(s: str) -> Result<str, str> { return Ok(s) }\nfn g(s: str) -> Result<str, str> {\n let v0 = s\n${rep(n, (i) => ` let v${i + 1} = f(v${i})?`)}\n return Ok(v${n})\n}` + MAIN],
  try_with_defer: [250, (n) => `fn f(s: str) -> str? { return Some(s) }\nfn g(s: str) -> str? {\n let mut log: [str] = []\n${rep(n, (i) => ` let v${i} = f(s)?\n defer log.push(v${i})`)}\n return Some(s)\n}` + MAIN],
  for_maps_and_strings: [300, (n) => `fn g(m: {str: [i64]}, s: str) -> i64 {\n let mut a = 0\n${rep(n, () => ` for (k, v) in m { a += k.len + v.len }\n for c in s { a += c.len }`)}\n return a\n}` + MAIN],
  trait_calls: [500, (n) => `trait T { fn t(self, x: i64) -> i64 }\nfn b<X: T>(x: X) -> i64 { return ${rep(20, (i) => `x.t(${i})`, " + ")} }\n` + rep(n, (i) => `struct C${i} { s: str }\nimpl T for C${i} { fn t(self, x: i64) -> i64 { return self.s.len + x } }\nfn u${i}(c: C${i}) -> i64 { return b(c) }`) + MAIN],
  // Only code that `main` reaches is translated to C.
  // The verifier of reference counts needs the statements before a change of a nested value.
  nested_mutation_functions: [2000, (n) => `struct Row { cells: [i64] }\nstruct Grid { rows: [Row] }\n` + rep(n, (i) => `fn f${i}(g: mut Grid) { g.rows[0].cells[0] = ${i} }`) + MAIN],
  // Many functions that each use most constructs: finds work on the whole program that is repeated for every function.
  emit_mixed_functions: [250, (n) => `struct Row { cells: [i64], names: {str: i64} }\nstruct Grid { rows: [Row], title: str }\nenum Step { Add(i64) Rename(str) Stop }\n` + rep(n, (i) => `fn f${i}(g: mut Grid, step: Step, at: i64) -> Result<i64, str> {
    let before = g
    g.rows[at].cells[0] = ${i}
    g.rows[at].cells.push(at)
    g.rows[at].names["k${i}"] = at
    match step { Step.Add(k) => { g.rows[0].cells[0] += k } Step.Rename(t) => { g.title = "{t}-${i}" } Step.Stop => return Err("stop ${i}") }
    let mut sum = 0
    for row in before.rows { for c in row.cells { if c > ${i} { sum += c } } }
    while sum > 100 { sum -= before.rows[0].names.get("k${i}") ?? 7 }
    let total = sum
    let add = |v: i64| v + total
    return Ok(add(${i ? `f${i - 1}(g, step, at)?` : "at"}))
}`) + `\nfn main() {\n    let mut g = Grid { rows: [Row { cells: [1], names: {:} }], title: "t" }\n    println(f${n - 1}(g, Step.Add(1), 0) ?? 0)\n}\n`],
  emit_functions: [1000, (n) => `fn f0(a: i64) -> i64 { return a }\n` + rep(n, (i) => `fn f${i + 1}(a: i64) -> i64 { let b = a * 2\n return f${i}(b) - a }`) + `\nfn main() { println(f${n}(1)) }\n`],
  emit_strings: [1500, (n) => `fn main() {\n let mut s = ""\n${rep(n, (i) => ` s = "{s} text ${i} {s.len:0>5}"`)}\n}\n`],
  emit_literals: [2000, (n) => `fn main() {\n let xs = [${rep(n, (i) => `("k${i}", ${i}.5, [${i}])`, ", ")}]\n let m = {${rep(n, (i) => `"k${i}": ${i}`, ", ")}}\n println(xs.len + m.len)\n}\n`],
  emit_types: [300, (n) => `fn id<T>(x: T) -> T { return x }\n` + rep(n, (i) => `struct S${i} { a: [i64], b: str? }\nenum E${i} { A(S${i}) B }\nfn g${i}() -> i64 {\n let mut e = id(E${i}.A(S${i} { a: [${i}], b: none }))\n return match e { E${i}.A(s) => s.a[0] _ => 0 } }`) + `\nfn main() {\n${rep(n, (i) => ` println(g${i}())`)}\n}\n`],
  emit_closures: [500, (n) => `fn main() {\n let s = "x"\n${rep(n, (i) => ` let f${i} = |k: i64| "{s}{k}"\n println(f${i}(${i}))`)}\n}\n`],
  emit_switches: [500, (n) => `enum E {\n${rep(n, (i) => ` V${i}(str)`)}\n}\nfn g(e: E) -> str {\n return match e {\n${rep(n, (i) => ` E.V${i}(s) => s + "${i}"`)}\n } }\nfn main() { println(g(E.V1("a"))) }\n`],
  emit_places: [500, (n) => `struct P { xs: [i64], n: i64 }\nfn add(a: mut i64, b: i64) { a += b }\nfn main() {\n let mut m = {"k": [P { xs: [1], n: 2 }]}\n${rep(n, (i) => ` let s${i} = m\n m["k"][0].xs[0] += ${i}\n add(m["k"][0].n, m["k"][0].xs[0])`)}\n println(m["k"][0].n)\n}\n`],
  emit_arguments: [500, (n) => `fn f(${rep(n, (i) => `a${i}: mut i64, b${i}: str`, ", ")}) { a0 += b0.len }\nfn main() {\n let mut xs = [${rep(n, (i) => i, ", ")}]\n let w = ["w"]\n${rep(n, (i) => ` let mut v${i} = xs[${i}]`)}\n f(${rep(n, (i) => `v${i}, w[0]`, ", ")})\n}\n`],
  emit_std_calls: [500, (n) => `use std.fs\nuse std.path\nuse std.time\nfn g(p: str) -> Result<str, str> {\n let mut d = time.now().elapsed()\n${rep(n, (i) => ` let s${i} = fs.read_text(path.join(p, "${i}"))?\n d = d + time.ms(${i})\n if fs.exists(s${i}) { return Ok("{d}") }`)}\n return Ok(p)\n}\nfn main() { println(g("x") ?? "") }\n`],
  emit_json: [300, (n) => `use std.json\n` + rep(n, (i) => `struct P${i} { a: i64, s: str, invariant a >= 0 }\nstruct R${i} { p: P${i}, xs: [f64] }\nfn f${i}(t: str) -> str {\n match json.decode<R${i}>(t) { Ok(r) => return json.encode(r)\n Err(e) => return e.msg }\n}`) + `\nfn main() {\n${rep(n, (i) => ` println(f${i}("x"))`)}\n}\n`],
  emit_json_fields: [500, (n) => `use std.json\nstruct R { ${rep(n, (i) => `f${i}: str`, ", ")} }\nfn main() {\n match json.decode<R>("x") { Ok(r) => println(json.encode(r))\n Err(e) => println(e.msg) }\n}\n`],
  partly_known_types: [1000, (n) => `fn main() {\n${rep(n, (i) => ` println(Ok((${i}, [none])) == Ok((${i}, [Some("a")])))`)}\n}\n`],
  contract_clauses: [500, (n) => `fn g(xs: [i64], n: i64) -> i64\n${rep(n, (i) => ` requires n > ${i}\n ensures result > old(xs[${i}])`)}\n{\n${rep(n, (i) => ` if n == ${i} { return ${i} }`)}\n return n\n}` + MAIN],
  invariant_sites: [500, (n) => `struct S {\n a: i64\n b: str\n${rep(n, (i) => ` invariant a > ${i} or b.len > ${i}`)}\n}\nfn g() {\n let mut s = S { a: 1, b: "" }\n${rep(n, (i) => ` s.a += ${i}\n s.b = "${i}"`)}\n}` + MAIN],
  // Every level can leave its body early; copying the inner body per exit would double it at each level.
  nested_defers: [15, (n) => `fn g(k: i64) -> i64 {\n${rep(n, (i) => ` defer {\n if k == ${i} { return ${i} }`)}\n${" }".repeat(n)}\n return 0\n}` + MAIN],
  pool_updates: [1500, (n) => `fn g(p: mut Pool<str>, q: mut Pool<str>) {\n${rep(n, (i) => ` let a${i} = p.insert("x")\n let r${i} = q.remove(a${i})\n let s${i} = p.set(a${i}, r${i} ?? "y")`)}\n}` + MAIN],
  early_returns: [500, (n) => `fn g(x: i64) -> str {\n${rep(n, (i) => ` if x == ${i} { let s = "v${i}"\n return s }`)}\n return "end"\n}${MAIN}`],
  nested_loop_returns: [100, (n) => `fn g(xs: [str]) -> str {\n${rep(n, (i) => ` for s in xs { for t in xs { if s == "${i}" { return t } } }`)}\n return "none"\n}${MAIN}`],
  call_borrow_regions: [1000, (n) => `fn f(xs: mut [str], snapshot: [str]) { xs.push(snapshot[0]) }\nfn g() {\n let mut xs = ["x"]\n${rep(n, () => ` f(xs, xs)`)}\n}${MAIN}`],
  many_borrowed_args: [2000, (n) => `fn f(${rep(n, (i) => `a${i}: [str]`, ", ")}) {}\nfn main() { let xs = ["a"] f(${rep(n, () => "xs", ", ")}) }\n`],
  disjoint_mut_borrows: [1000, (n) => `struct P { a: i64, b: i64 }\nfn sw(x: mut i64, y: mut i64) { let t = x\n x = y\n y = t }\nfn g(i: i64, j: i64) {\n let mut ps = [P { a: 1, b: 2 }, P { a: 3, b: 4 }]\n${rep(n, () => ` sw(ps[i].a, ps[j].b)`)}\n}${MAIN}`],
  many_mut_places: [500, (n) => `fn touch(${rep(n, (i) => `a${i}: mut i64`, ", ")}) { a0 += 1 }\nfn g() {\n${rep(n, (i) => ` let mut x${i} = ${i}`)}\n touch(${rep(n, (i) => `x${i}`, ", ")})\n}${MAIN}`],
  shared_mutations: [500, (n) => `fn g(c: bool) -> i64 {\n let mut acc: i64 = 0\n${rep(n, (i) => ` let mut a${i} = [${i}, ${i + 1}]\n a${i}[0] = ${i + 2}\n if c { let s${i} = a${i}\n acc += s${i}[0] }\n a${i}[1] = ${i + 3}\n acc += a${i}[1]`)}\n return acc\n}${MAIN}`],
  rc_dup_drop_chain: [500, (n) => `fn g() -> i64 {\n let mut acc: i64 = 0\n${rep(n, (i) => ` let mut x${i} = ["a${i}", "b${i}"]\n let y${i} = x${i}\n x${i} = [y${i}[0], "c${i}"]\n acc += x${i}.len + y${i}.len`)}\n return acc\n}${MAIN}`],
  rc_cow_mutations: [400, (n) => `struct Box { xs: [i64] }\nfn g(c: bool) -> i64 {\n let mut acc: i64 = 0\n${rep(n, (i) => ` let mut b${i} = Box { xs: [${i}, ${i + 1}] }\n let s${i} = b${i}\n b${i}.xs[0] = ${i + 2}\n b${i}.xs.push(${i + 3})\n if c { acc += s${i}.xs[0] } else { acc += b${i}.xs[0] }`)}\n return acc\n}${MAIN}`],
  rc_branch_asymmetric_drops: [500, (n) => `fn g(c: bool) -> i64 {\n let mut acc: i64 = 0\n${rep(n, (i) => ` let t${i} = if c { ["a${i}", "b${i}"] } else { ["c${i}"] }\n acc += t${i}.len`)}\n return acc\n}${MAIN}`],
  rc_loop_cow_snapshots: [300, (n) => `fn g(xs: [str]) -> i64 {\n let mut acc: i64 = 0\n${rep(n, (i) => ` let mut a${i} = ["v${i}"]\n for s in xs { a${i}[0] = s\n acc += a${i}[0].len }`)}\n return acc\n}${MAIN}`],
  cross_block_move_share: [400, (n) => `fn g(c: bool) -> i64 {\n let mut acc: i64 = 0\n${rep(n, (i) => ` let mut u${i} = [${i}]\n let mut v${i} = [${i + 1}]\n if c { let k${i} = u${i}\n acc += k${i}[0] }\n if c { v${i} = u${i} }\n v${i}[0] = ${i + 2}\n acc += v${i}[0]`)}\n return acc\n}${MAIN}`],
  scope_release_edges: [500, (n) => `fn g(xs: [str], flag: bool) -> str {\n${rep(n, (i) => ` { let mut a = ["v${i}"]\n a.push("x")\n if flag { let b = "r${i}"\n return b } }`)}\n return "done"\n}${MAIN}`],
  index_access: [2000, (n) => `fn g(xs: mut [i64], m: mut {i64: i64}) -> i64 {\n    let mut s = xs.len + m.len\n${rep(n, (i) => `    xs[0] = ${i}\n    s += xs[0]\n    m[${i}] = s`)}\n    return s\n}${MAIN}`],
  locals: [4000, (n) => `fn g() -> i64 {\n let v0 = 1\n` + rep(n, (i) => ` let v${i + 1} = v${i} + 1`) + `\n return v${n} }` + MAIN],
  shadowing: [4000, (n) => `fn g() -> i64 {\n let v = 1\n` + rep(n, () => ` let v = v + 1`) + `\n return v }` + MAIN],
  calls: [4000, (n) => `fn h(a: i64) -> i64 { return a }\nfn g() {\n` + rep(n, (i) => ` let v${i} = h(${i})`) + `\n}` + MAIN],
  branches: [2000, (n) => body(n, (i) => `    if a > ${i} { a = a + 1 } else { a = a - 1 }`)],
  else_if_chain: [100, (n) => `fn g(x: i64) -> i64 {\n ${rep(n, (i) => `if x == ${i} { return ${i} }`, " else ")}\n return 0 }` + MAIN],
  loops: [1000, (n) => body(n, (i) => `    while a < ${i} { a = a + 1 }`)],
  for_range: [500, (n) => body(n, (i) => `    for k in 0..${i + 1} { a += k }`)],
  for_list: [500, (n) => `fn g(xs: [i64]) -> i64 {\n    let mut a: i64 = 0\n${rep(n, () => `    for x in xs { a += x }`)}\n    return a\n}${MAIN}`],
  short_circuit: [1500, (n) => body(n, (i) => `    let ok${i} = a > ${i} and a < ${i + 10} or a == ${i}`)],
  asserts: [2000, (n) => body(n, (i) => `    assert a >= -${i + 1}, "ok"`)],
  builtin_methods: [1500, (n) => `fn g(s: str, xs: mut [i64], m: mut {str: i64}) -> i64 {\n    let mut a = s.trim().len\n${rep(n, (i) => `    xs.push(${i})\n    a += (m.get("k") ?? ${i})`)}\n    return a\n}${MAIN}`],
  coalesce_chain: [1500, (n) => `fn g(o: i64?) -> i64 {\n    let mut a: i64 = 0\n${rep(n, (i) => `    a += (o ?? ${i})`)}\n    return a\n}${MAIN}`],
  float_ops: [2000, (n) => `fn g(x: f64) -> f64 {\n    let mut a = x\n${rep(n, (i) => `    a = (a + ${i}.5).min(${i + 10}.0)`)}\n    return a\n}${MAIN}`],
  list_adapters: [400, (n) => `fn g(xs: [i64]) -> i64 {\n    let mut a: i64 = 0\n${rep(n, (i) => `    a += xs.filter(|x| x > ${i}).count(|x| x > 0)`)}\n    return a\n}${MAIN}`],
  static_bounds: [2000, (n) => `fn g() -> i64 {\n    let xs = [1, 2, 3, 4]\n    let mut a: i64 = 0\n${rep(n, (i) => `    a += xs[${i % 4}]`)}\n    return a\n}${MAIN}`],
  loop_move_reassign: [1000, (n) => `fn eat(v: [i64]) -> i64 { return v.len() }\nfn main() {\n let mut t = 0\n${rep(n, (i) => ` let mut a${i} = [${i}]`)}\n for r in 0..2 {\n${rep(n, (i) => ` if t % 3 == ${i % 3} { t = t + eat(a${i})\n a${i} = [t] } else { a${(i * 7 + 1) % n}.push(r) }`)}\n }\n${rep(Math.ceil(n / 5), (i) => ` t += a${i * 5}.len()`)}\n println("{t}")\n}`],
  loop_return_fixed_live: [500, (n) => exitCleanup(n, 40)],
  loop_live_fixed_returns: [500, (n) => exitCleanup(8, n, true)],
  branch_chain_moves: [500, (n) => `fn eat(v: [i64]) -> i64 { return v.len() }\nfn g(c: i64) -> i64 {\n let mut t = 0\n${rep(n, (i) => ` let mut a${i} = [${i}]`)}\n${rep(n, (i) => ` if c == ${i} { t += eat(a${i})\n a${i} = [t] } else if c == ${i + n} { a${i}.push(t) } else { t += a${i}.len() }`)}\n return t\n}${MAIN}`],
  own_moves: [2000, (n) => `fn g() -> str {\n    let s0 = "a"\n${rep(n, (i) => `    let s${i + 1} = s${i}`)}\n    return s${n}\n}${MAIN}`],
  own_long_lived: [500, (n) => `fn g(c: i64) -> i64 {\n${rep(n, (i) => ` let v${i} = [c, ${i}]`)}\n let mut a = 0\n${rep(n, (i) => ` if c > ${i} { a = a + 1 } else { a = a - 1 }`)}\n${rep(n, (i) => ` a = a + v${i}[0]`)}\n return a\n}\nfn main() { println("{g(1)}") }\n`],
  own_live_in_loop: [500, (n) => `fn g(c: i64) -> i64 {\n let mut a = 0\n let mut k = 0\n while k < 2 { k = k + 1\n${rep(n, (i) => ` let v${i} = [c, ${i}]\n if c > ${i} { a = a + v${i}[0] } else { a = a - 1 }`)}\n${rep(n, (i) => ` a = a + v${i}[1]`)}\n }\n return a\n}\nfn main() { println("{g(1)}") }\n`],
  own_live_across_branches: [500, (n) => `fn g(c: bool) {\n${rep(n, (i) => `    let s${i} = "v${i}"`)}\n${rep(n, () => `    if c { println("a") } else { println("b") }`)}\n${rep(n, (i) => `    println(s${i})`)}\n}${MAIN}`],
  own_live_multiple_uses: [500, (n) => `fn g(c: bool) {\n${rep(n, (i) => `    let s${i} = "v${i}"`)}\n${rep(n, () => `    if c { println("a") } else { println("b") }`)}\n${rep(n, (i) => `    println(s${i})`)}\n    if c { println("end") }\n${rep(n, (i) => `    println(s${i})`)}\n}${MAIN}`],
  own_live_between_uses: [500, (n) => `fn g(c: bool) {\n${rep(n, (i) => `    let s${i} = "v${i}"`)}\n${rep(n, (i) => `    println(s${i})`)}\n${rep(n, () => `    if c { println("a") } else { println("b") }`)}\n${rep(n, (i) => `    println(s${i})`)}\n}${MAIN}`],
  own_branch_joins: [1000, (n) => `fn g(c: bool) -> str {\n    let mut acc = "init"\n${rep(n, (i) => `    let t${i} = "v${i}"\n    if c { acc = t${i} } else { acc = "alt" }`)}\n    return acc\n}${MAIN}`],
  own_loop_reinit: [500, (n) => `fn g(k: i64) -> str {\n    let mut s = "s"\n    let mut i: i64 = 0\n${rep(n, (i) => `    while i < ${i} { let t = s\n s = t + "x"\n i += 1 }`)}\n    return s\n}${MAIN}`],
  own_mut_params: [1500, (n) => `fn swap_in(dst: mut [str], src: [str]) -> i64 {\n    let prev = dst\n    dst = src\n    return prev.len\n}\nfn g() -> i64 {\n    let mut a = ["x"]\n    let mut total: i64 = 0\n${rep(n, (i) => `    total += swap_in(a, ["v${i}"])`)}\n    return total\n}${MAIN}`],
  layout_map_entries: [500, (n) => rep(n, (i) => `struct M${i} { v: i64 }\nfn map${i}(x: {str: M${i}}) {}`) + MAIN],
  layout_closure_envs: [500, (n) => rep(n, (i) => `fn cb${i}(s: str, x: i64) -> fn() -> i64 { return || s.len + x }`) + MAIN],
  layout_generic_envs: [400, (n) => `fn cb<T>(x: T) -> fn() -> T { return || x }\n` + rep(n, (i) => `struct G${i} { v: i64 }\nfn f${i}(x: G${i}) { let y = cb(x) }`) + MAIN],
  layout_records: [1000, (n) => rep(n, (i) => `struct S${i} { a: u8, b: i64, c: [i32] }`) + MAIN],
  layout_generic: [500, (n) => `struct Box<T> { a: u8, pair: (T, i64) }\n` + rep(n, (i) => `struct T${i} { v: i64 }\nfn f${i}(x: Box<T${i}>) {}`) + MAIN],
  release_descriptors: [400, (n) => rep(n, (i) => `struct R${i} { a: str, b: [${i ? `R${i - 1}` : "i64"}] }\nfn r${i}(x: R${i}) -> {str: R${i}} {\n let mut m: {str: R${i}} = {:}\n m[x.a] = x\n return m\n}`) + MAIN],
  release_closures: [400, (n) => rep(n, (i) => `fn rc${i}(s: str, x: [i64]) -> fn() -> i64 { return || s.len + x.len }`) + MAIN],
  layout_variants: [1000, (n) => `enum E {\n${rep(n, (i) => ` V${i}(u8, i64)`)}\n}` + MAIN],
  structs: [1500, (n) => rep(n, (i) => `struct S${i} { a: i64, b: str }\nfn m${i}() -> S${i} { return S${i} { a: 1, b: "x" } }`) + MAIN],
  struct_fields: [3000, (n) => `struct S {\n${rep(n, (i) => ` f${i}: i64,`)}\n}\nfn mk() -> S { return S { ${rep(n, (i) => `f${i}: ${i}`, ", ")} } }\n` +
    `fn g(s: S) {\n${rep(n, (i) => ` let v${i} = s.f${i}`)}\n}` + MAIN],
  enum_variants: [2500, (n) => `enum E {\n${rep(n, (i) => ` V${i}(i64)`)}\n}\nfn g(e: E) -> i64 {\n match e {\n${rep(n, (i) => `  E.V${i}(x) => { return x + ${i} }`)}\n } }` + MAIN],
  struct_variants: [1500, (n) => `enum E {\n${rep(n, (i) => ` V${i} { p: i64, q: i64 }`)}\n}\nfn g(e: E) -> i64 {\n match e {\n${rep(n, (i) => `  E.V${i} { p, q } => { return p + q }`)}\n } }` + MAIN],
  tuple_match: [1500, (n) => `enum E {\n${rep(n, (i) => ` V${i}`)}\n}\nfn g(a: E, b: bool) -> i64 {\n match (a, b) {\n${rep(n, (i) => `  (E.V${i}, true) => { return ${i} }\n  (E.V${i}, false) => { return 0 }`)}\n } }` + MAIN],
  int_match: [4000, (n) => `fn g(e: i64) -> i64 {\n match e {\n${rep(n, (i) => `  ${i} => { return ${i} }`)}\n  _ => { return 0 }\n } }` + MAIN],
  recursive_type: [500, (n) => `struct T {\n${rep(n, (i) => ` f${i}: [T],`)}\n}\nfn g(a: T, b: T) -> bool { return a == b }` + MAIN],
  shared_types: [1000, (n) => rep(n, (i) => `struct S${i} { a: S${i + 1}, b: S${i + 1} }\nfn e${i}(x: S${i}, y: S${i}) -> bool { return x == y }`) + `\nstruct S${n} { v: i64 }` + MAIN],
  list_literal: [8000, (n) => `fn g() -> [i64] { return [${rep(n, (i) => `${i}`, ", ")}] }` + MAIN],
  map_literal: [3000, (n) => `fn g() -> {i64: i64} { return {${rep(n, (i) => `${i}: ${i}`, ", ")}} }` + MAIN],
  long_expression: [150, (n) => `fn g(a: i64) -> i64 { return a${" + a".repeat(n)} }` + MAIN],
  generic_types: [1000, (n) => rep(n, (i) => `struct B${i}<T> { v: T }`) + `\nfn id<T>(x: T) -> T { return x }\nfn g() {\n${rep(n, (i) => ` let a${i} = id(B${i} { v: ${i} })`)}\n}` + MAIN],
  generic_functions: [1000, (n) => rep(n, (i) => `fn e${i}<T>(a: T, b: T) -> bool { return a == b }`) + `\nfn g() {\n${rep(n, (i) => ` let a${i} = e${i}(${i}, 1)`)}\n}` + MAIN],
  generic_equality: [2000, (n) => `fn e<T>(a: T, b: T) {\n${rep(n, (i) => ` let r${i} = a == b`)}\n}\nfn g() { e(1, 2) }` + MAIN],
  methods: [1500, (n) => `struct C { n: i64 }\nimpl C {\n${rep(n, (i) => ` fn m${i}(self) -> i64 { return self.n }`)}\n}\nfn g(c: C) {\n${rep(n, (i) => ` let a${i} = c.m${i}()`)}\n}` + MAIN],
  trait_impls: [1000, (n) => `trait T { fn t(self) -> i64 }\nfn b<X: T>(x: X) -> i64 { return x.t() }\n` + rep(n, (i) => `struct C${i} { n: i64 }\nimpl T for C${i} { fn t(self) -> i64 { return self.n } }\nfn u${i}(c: C${i}) -> i64 { return b(c) }`) + MAIN],
  display_impls: [800, (n) => `trait Display { fn show(self) -> str }\n` + rep(n, (i) => `struct C${i} { n: i64 }\nimpl Display for C${i} { fn show(self) -> str { return "c" } }\nfn u${i}(c: C${i}) { println("{c}") }`) + MAIN],
  constants: [3000, (n) => rep(n, (i) => `const K${i}: i64 = ${i}`) + `\nfn g() {\n${rep(n, (i) => ` let a${i} = K${i}`)}\n}` + MAIN],
  open_bindings: [2000, (n) => `fn g() {\n${rep(n, (i) => ` let mut l${i} = []\n l${i}.push(${i})`)}\n}` + MAIN],
  open_binding_chain: [1500, (n) => `fn g() {\n let v0 = none\n${rep(n, (i) => ` let v${i + 1} = v${i}`)}\n let r: i64? = v${n}\n}` + MAIN],
  api_warnings: [2000, (n) => `@deprecated(since: "0.1.0", note: "use h")\nfn prev(a: i64) -> i64 { return a }\nfn g() {\n${rep(n, (i) => ` let v${i} = prev(${i})`)}\n}` + MAIN],
  scope_callable_instances: [500, (n) => `struct Box<T> { value: T }\n` + rep(n, (i) => `fn f${i}(v: fn(TaskScope) -> i64) { let b = Box { value: v } }`) + MAIN],
  nested_capture_reports: [100, (n) => `struct N { children: [N], f: fn() -> i64 }\nfn zero() -> i64 { return 0 }\n` + rep(n, (i) => `fn f${i}(x: mut i64) -> N { return ${"N { children: [".repeat(8)}N { children: [], f: || x }${"], f: zero }".repeat(8)} }`) + MAIN],
  many_nested_escape_stores: [200, (n) => `struct N { children: [N] }\nfn g() {\n${rep(n, (i) => ` let v${i} = ${"N { children: [".repeat(12)}N { children: [] }${"] }".repeat(12)}`)}\n}` + MAIN],
  nested_escape_stores: [15, (n) => `struct N { children: [N] }\nfn g() -> N { return ${"N { children: [".repeat(n)}N { children: [] }${"] }".repeat(n)} }` + MAIN],
  nested_scope_diagnostics: [500, (n) => `fn g(h: TaskHandle<i64>) {\n${rep(n, (i) => ` let v${i} = [[h]]`)}\n}` + MAIN],
  scope_callable_fields: [500, (n) => rep(n, (i) => `struct S${i} { f: fn(TaskScope) -> i64 }`) + MAIN],
  task_capture_checks: [400, (n) => `async fn g() {\n let mut x = 0\n${rep(n, (i) => ` let v${i} = await task.scope(|s| x)`)}\n}` + MAIN],
  task_scope_checks: [400, (n) => `async fn g() {\n${rep(n, (i) => ` let v${i} = await task.scope(|s| 1)`)}\n}` + MAIN],
  closure_values: [400, (n) => `fn g(xs: [i64]) -> i64 {\n${rep(n, (i) => ` let f${i} = |x: i64| x + xs.len\n let v${i} = f${i}(${i})`)}\n return v0\n}` + MAIN],
  escape_flow: [400, (n) => `fn g() -> [i64] {\n let v0 = [1]\n${rep(n, (i) => ` let v${i + 1} = v${i}`)}\n return v${n}\n}` + MAIN],
  lambdas: [1000, (n) => `fn g(xs: [i64]) {\n${rep(n, (i) => ` let v${i} = xs.map(|x| x + ${i})`)}\n}` + MAIN],
  strings: [3000, (n) => `fn g(a: i64) {\n${rep(n, (i) => ` println("v {a} ${i} 한글")`)}\n}` + MAIN],
  long_string: [100000, (n) => `fn g() -> str { return "${"가a".repeat(n)}" }` + MAIN],
  comments: [40000, (n) => rep(n, (i) => `// line ${i}`) + MAIN],
  tests: [4000, (n) => rep(n, (i) => `test "t${i}" { let x = ${i} }`) + MAIN],
  type_errors: [2000, (n) => `fn g() {\n${rep(n, (i) => ` let a${i}: str = ${i}`)}\n}` + MAIN],
  name_errors: [3000, (n) => `fn g() {\n${rep(n, (i) => ` undefined${i}()`)}\n}` + MAIN],
  syntax_errors: [2000, (n) => rep(n, (i) => `fn e${i}( { }`) + MAIN],
  emit_ffi_header: [2000, (n) => ({
    "big.h": rep(n, (i) => `/* function ${i} */\ntypedef struct { int a; double b; } s${i};\nenum e${i} { X${i} = ${i}, Y${i} };\n#define N${i} (X${i} + ${i})\nint f${i}(s${i} *p, const char *text, enum e${i} e);`),
    "main.avo": 'use c "big.h" as c\nfn main() { println(c.f1(none, "a".as_c_str(), c.N2)) }\n' })],
  emit_ffi_calls: [500, (n) => ({
    "many.h": rep(n, (i) => `int f${i}(int a, const char *b);`),
    "main.avo": `use c "many.h" as c\nfn main() {\n${rep(n, (i) => ` println(c.f${i}(${i}, "a".as_c_str()))`)}\n}\n` })],
  emit_ffi_same_call: [1500, (n) => ({
    "one.h": "void f(long long *xs, int n);",
    "main.avo": `use c "one.h" as c\nfn main() {\n let mut xs = [1]\n${rep(n, (i) => ` c.f(xs, ${i})`)}\n}\n` })],
  emit_ffi_callbacks: [300, (n) => ({
    "back.h": rep(n, (i) => `int f${i}(int (*g)(int x, void *ctx), void *ctx);`),
    "main.avo": `use c "back.h" as c\nfn main() {\n${rep(n, (i) => ` println(c.f${i}(|x| x + ${i}))`)}\n}\n` })],
  emit_ffi_structs: [300, (n) => ({
    "wide.h": rep(n, (i) => `typedef struct { ${i ? `s${i - 1} *` : "int "}a; double b; const char *c; } s${i};\ns${i} f${i}(s${i} v);`),
    "main.avo": `use c "wide.h" as c\nfn main() {\n${rep(n, (i) => ` println(c.f${i}(c.s${i} { a: ${i ? "none" : "1"}, b: 1.0, c: none }).b)`)}\n}\n` })],
  ffi_macros: [1000, (n) => ({
    "macros.h": `#define ONE 1\n#define ADD(a, b) ((a) + (b))\n${rep(n, (i) => `#define M${i} ADD(ONE, ${i})`)}`,
    "main.avo": `use c "macros.h" as c\nfn main() {\n${rep(n, (i) => ` println(c.M${i})`)}\n}\n` })],
  ffi_includes: [48, (n) => ({
    ...Object.fromEntries(Array.from({ length: n }, (_, i) => [`h${i}.h`, `#ifndef H${i}\n#define H${i}\n${i ? `#include "h${i - 1}.h"\n` : ""}${i > 1 ? `#include "h${i - 2}.h"\n` : ""}int f${i}(int x);\n#endif\n`])),
    "main.avo": `use c "h${n - 1}.h" as c\nfn main() { println(c.f0(1)) }\n` })],
  module_chain: [50, (n) => Object.fromEntries([
    ...Array.from({ length: n }, (_, i) => [`m${i}.avo`, (i ? `use m${i - 1}\n` : "") + rep(40, (j) => `pub fn f${j}(a: i64) -> i64 { return ${i ? `m${i - 1}.f${j}(a)` : "a"} }`)]),
    ["main.avo", `use m${n - 1}\nfn main() { let x = m${n - 1}.f0(1) }\n`]])],
  module_fan: [100, (n) => Object.fromEntries([
    ...Array.from({ length: n }, (_, i) => [`m${i}.avo`, rep(10, (j) => `pub fn f${j}(a: i64) -> i64 { return a }`)]),
    ["main.avo", rep(n, (i) => `use m${i}`) + `\nfn main() {\n${rep(n, (i) => ` let v${i} = m${i}.f0(1)`)}\n}\n`]])],
};

// Axes that must be rejected with these codes. All others must pass.
const REJECTED = { nested_scope_diagnostics: "E2044", nested_capture_reports: "E", scope_callable_instances: "E2044", scope_callable_fields: "E2044", task_capture_checks: "E4017", task_scope_checks: "E4017", recursive_type: "E4001", type_errors: "E4001", name_errors: "E4002", syntax_errors: "E102" };
const EMITTED = Object.fromEntries(Object.keys(AXES).filter((axis) => axis.startsWith("emit_")).map((axis) => [axis, ["build"]]));
const MULTI_COMMANDS = {
  ...EMITTED,
  nested_mutation_functions: ["rc"],
  layout_map_entries: ["layout"],
  layout_closure_envs: ["layout"],
  layout_generic_envs: ["layout"],
  layout_records: ["layout"],
  layout_generic: ["layout"],
  layout_variants: ["layout"],
  release_descriptors: ["release-plan"],
  release_closures: ["release-plan"],
  match_enum_arms: ["rc"],
  matches: ["rc", "escape"],
  match_in_loop: ["rc", "escape"],
  try_chain: ["rc", "escape"],
  try_with_defer: ["rc"],
  for_maps_and_strings: ["rc", "escape"],
  many_defers: ["rc"],
  nested_defers: ["rc"],
  pool_updates: ["rc", "escape"],
  closure_values: ["rc", "escape"],
  escape_flow: ["escape"],
  exit_cleanup_product: ["mir", "own", "rc"],
  loop_move_reassign: ["mir", "own", "rc"],
  loop_return_fixed_live: ["mir", "own", "rc"],
  loop_live_fixed_returns: ["mir", "own", "rc"],
  branch_chain_moves: ["mir", "own", "rc"],
  rc_dup_drop_chain: ["rc"],
  rc_cow_mutations: ["rc"],
  rc_branch_asymmetric_drops: ["rc"],
  rc_loop_cow_snapshots: ["rc"],
};

function writeAxis(root, axis, n) {
  const dir = path.join(root, `${axis}-${n}`);
  mkdirSync(dir);
  const made = AXES[axis][1](n);
  for (const [name, text] of Object.entries(typeof made === "string" ? { "main.avo": made } : made)) {
    writeFileSync(path.join(dir, name), text);
  }
  return path.join(dir, "main.avo");
}

// Other work on the machine changes the elapsed time but hardly the processor time. Windows has only the former here.
const LINUX_RUN = 'ulimit -v 8000000; TIMEFORMAT="cpu=%U"; time "$@"';

function runOnce(ctx, file, command) {
  const options = { layout: ["--target", "x86_64-linux"], build: ["--emit-c", toTargetPath(ctx, `${file}.c`)] };
  const args = [command, toTargetPath(ctx, file), ...(options[command] || [])];
  const cmd = ctx.useWsl
    ? ["wsl.exe", ["-e", "bash", "-c", LINUX_RUN, "_", ctx.targetAvo, ...args]]
    : ctx.targetLinux ? ["bash", ["-c", LINUX_RUN, "_", ctx.targetAvo, ...args]] : [ctx.targetAvo, args];
  return new Promise((resolve) => {
    const start = process.hrtime.bigint();
    let err = "";
    const child = spawn(cmd[0], cmd[1], { cwd: repoRoot, env: ctx.env, stdio: ["ignore", "ignore", "pipe"], timeout: TIMEOUT_S * 1000, killSignal: "SIGKILL" });
    child.stderr.on("data", (d) => { err += d; });
    child.on("error", (e) => resolve({ time: 0, code: -1, err: String(e) }));
    child.on("close", (code) => {
      const cpu = /^cpu=([\d.]+)$/m.exec(err);
      resolve({ time: cpu ? Number(cpu[1]) : Number(process.hrtime.bigint() - start) / 1e9, code: code ?? 124, err });
    });
  });
}

function judge(axis, small, large) {
  for (const r of [small, large]) {
    if (r.code !== 0 && r.code !== 1) return `did not finish normally (exit=${r.code}) ${r.err.slice(0, 200)}`;
    if (r.err.includes("internal compiler error")) return `internal compiler error: ${r.err.slice(0, 200)}`;
    if (!(axis in REJECTED)) {
      if (r.code !== 0) return `expected success (exit=${r.code}): ${r.err.slice(0, 200)}`;
      continue;
    }
    const codes = [...r.err.matchAll(/^error\[(E\d+)\]/gm)].map((m) => m[1]);
    if (axis === "nested_capture_reports" && (!codes.includes("E2043") || !codes.includes("E4017") || codes.some((c) => c !== "E2043" && c !== "E4017"))) {
      return `unexpected capture diagnostics (exit=${r.code}): ${r.err.slice(0, 200)}`;
    }
    if (!codes.length || codes.some((c) => !c.startsWith(REJECTED[axis]))) {
      return `unexpected result (exit=${r.code}): ${r.err.slice(0, 200)}`;
    }
  }
  const ratio = large.time / small.time;
  return large.time >= MIN_LARGE_S && ratio > MAX_RATIO ? `time grew ${ratio.toFixed(1)} times for ${FACTOR} times the input` : "";
}

async function main() {
  const ctx = await createContext(parseCommonArgs(process.argv));
  const requested = process.argv.includes("--only") ? process.argv[process.argv.indexOf("--only") + 1].split(",") : Object.keys(AXES);
  const unknown = requested.filter((axis) => !Object.hasOwn(AXES, axis));
  const only = requested.filter((axis) => Object.hasOwn(AXES, axis));
  if (unknown.length) throw new Error(`unknown axis: ${unknown.join(", ")}`);
  const tmpBase = path.join(repoRoot, ".avocet", "tmp");
  mkdirSync(tmpBase, { recursive: true });
  const root = mkdtempSync(path.join(tmpBase, "scale-"));
  const start = Date.now();
  const failures = [];
  try {
    const items = only.flatMap((axis) => {
      const small = writeAxis(root, axis, AXES[axis][0]);
      const large = writeAxis(root, axis, AXES[axis][0] * FACTOR);
      const cmds = MULTI_COMMANDS[axis] || ["own"];
      return cmds.map((command) => ({ axis, command, small, large }));
    });
    const results = await runPool(items, ctx.jobs, async (item) => ({ small: await runOnce(ctx, item.small, item.command), large: await runOnce(ctx, item.large, item.command) }));
    for (let i = 0; i < items.length; i++) {
      let { small, large } = results[i];
      let problem = judge(items[i].axis, small, large);
      // Other work on the machine can distort one measurement. Confirm alone with the best of three.
      for (let k = 0; problem.startsWith("time grew") && k < 2; k++) {
        const s = await runOnce(ctx, items[i].small, items[i].command);
        const l = await runOnce(ctx, items[i].large, items[i].command);
        if (s.time < small.time) small = s;
        if (l.time < large.time) large = l;
        problem = judge(items[i].axis, small, large);
      }
      if (problem) failures.push(`${items[i].axis}/${items[i].command}: ${problem}`);
      if (problem || process.argv.includes("--verbose")) {
        console.log(`${(items[i].axis + "/" + items[i].command).padEnd(30)} n=${String(AXES[items[i].axis][0]).padEnd(7)} ${small.time.toFixed(3)}s -> ${large.time.toFixed(3)}s  ratio=${(large.time / small.time).toFixed(1)} exit=${large.code}`);
      }
    }
  } finally {
    rmSync(root, { recursive: true, force: true });
  }
  for (const f of failures) console.log(`FAIL ${f}`);
  console.log(`SUMMARY: ${failures.length ? "FAIL" : "PASS"} check-scale (axes=${only.length}, failed=${failures.length}, ${Date.now() - start} ms)`);
  process.exitCode = failures.length ? 1 : 0;
}

main().catch((e) => {
  console.error(e.stack || String(e));
  console.log("SUMMARY: FAIL check-scale (setup)");
  process.exitCode = 1;
});
