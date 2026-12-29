You are implementing Avo, a compiler for the Avocet language written in Avocet itself. Work directly in `c:\avocet\avo` or `~/avocet/avo` on the current branch.

READ FIRST: AGENTS.md, docs/rfcs/0001-compiler-architecture.md (binding decisions), docs/spec.md (language), the current weekplan, the previous docs/logs/weeklog-*.md, and any docs/design/*.md. Detailed grammar and diagnostics reference: .avocet/week03-pinned-40cfdff/source/docs/spec/grammar-ebnf.md and .avocet/week03-pinned-40cfdff/source/docs/reference/diagnostics.md. Existing tests to compare with: .avocet/week03-pinned-40cfdff/source/tests/ui/. You may consult the Rust sources there to understand observable behaviour, but do not copy or port its modules, runtime or backend.

BOOTSTRAP COMPILER (pinned; always use this, not the avocet on PATH).
Linux host (~/avocet/avo), node is installed and scripts/*.mjs run natively:
  export AVOCET_RT_DIR=$HOME/avocet/avo/.avocet/week03-pinned-40cfdff/target-linux/debug
  $AVOCET_RT_DIR/avocet check|test|build|run        # build with: build -o target-linux/debug/avo
  target-linux-opt/debug holds the same commit built with CARGO_PROFILE_DEV_OPT_LEVEL=2 (debug assertions and overflow checks kept). It gives the same results about 7x faster; prefer it for iteration by setting AVOCET_RT_DIR to it, and AVOCET_BIN to its avocet for scripts/*.mjs.
Windows host, PowerShell:
  $env:AVOCET_RT_DIR='C:/avocet/avo/.avocet/week03-pinned-40cfdff/target-windows/debug'
  & 'C:/avocet/avo/.avocet/week03-pinned-40cfdff/target-windows/debug/avocet.exe' check|test|build|run
`test` at the repo root runs inline tests of all modules reachable from src/main.avo; `test src/x.avo` runs one module.

RULES

- Avo source may use only the self-build subset in RFC-0001 (no user generics, traits, impl methods, closures, defer, floats arithmetic, contracts in src/). Put inline `test` blocks in the module they test; large suites go in src/<module>_test.avo style modules reachable from main only if needed.
- A module over 3,000 lines is a signal to review its structure, not a reason to split it mechanically. Split only where a separate responsibility exists, the result fits the module structure of RFC-0001 without import cycles, and the code becomes easier to maintain. If splitting would scatter one rule over several files, keep it together and record why. 5,000 lines stays the hard limit (AGENTS.md).
- COMPILE TIME MUST GROW LINEARLY WITH INPUT SIZE. This is a design condition of every phase ("컴파일 시간의 원칙" in RFC-0001, binding): no scan of a whole list per item, no repeated analysis of the same thing, no walk of the whole CFG per statement; use indexes, worklists, bit sets and memo tables from the start. Update containers in place, keep growing lists out of Map values, read text only through `source.source_slice`. Run `node scripts/check-scale.mjs --no-build` and add an axis for every new construct or phase.
- No stubs, fake results, tests weakened to pass, or special-casing of test inputs. Unsupported language features must be rejected with a diagnostic (E4017), never silently accepted.
- Do not run any git command that changes state (no commit, stash, checkout, reset, clean). Do not create worktrees. Do not touch docs/spec.md, docs/research/, .avocet/week03-*, weekplan checkboxes, or files outside the repo. Scratch files go in .avocet/tmp/.
- On the Linux host, run the Linux checks yourself, including gcc and ASan/UBSan; Windows cannot be run there, so report it as unverified. On the Windows host, WSL is blocked in your sandbox and the reviewer runs Linux. Keep everything portable to both.
- Test commands should be fast (aim for about a minute per script); run independent suites in parallel, with at most 8 jobs each. Never drop or shrink a check to save time.
- Documents are written in Korean, in the style of the existing docs. Code comments in English, only where needed.
- Finish the whole task, run all tests, and fix failures before you stop.

FINAL REPORT (short): files changed, design decisions with reasons, exact test commands with results, and everything incomplete, unsupported or uncertain. Be honest about gaps.

LINUX MODE FROM WINDOWS (does not apply on the Linux host): node is NOT installed inside WSL. Every script in scripts/*.mjs must therefore run on Windows node and accept `--linux`, which runs the compiler, gcc and produced programs through `wsl.exe -e` (translate C:/x to /mnt/c/x; pinned Linux compiler: .avocet/week03-pinned-40cfdff/target-linux/debug/avocet with AVOCET_RT_DIR set to that directory and ~/.cargo/bin on PATH; keep Linux build outputs in a directory separate from Windows ones). Batch many cases into few wsl.exe invocations and use at most 6 parallel jobs. When run directly on a Linux host with node, the same scripts must work natively. Put this in one shared helper, scripts/lib.mjs. You cannot execute --linux yourself; the reviewer will, and will send failures back to you. Scripts exit nonzero on failure and print a one-line summary last.

Known quirk of the pinned compiler: `assert s.list[0].flag` may trap with a bogus E3023; bind `let item = s.list[0]` first. If you hit other bootstrap compiler bugs, work around them in Avo source and report them.
Add rows to docs/design/traceability.md for the rules you implement. The weekly log is written by the reviewer, not by you.
