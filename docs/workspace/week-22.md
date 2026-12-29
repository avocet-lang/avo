# TASK: docs/weekplan/weekplan-22.md (W22-01 .. W22-04)
1. docs/design/calls-and-patterns.md (Korean): calls, argument passing, returns, pattern matching.
2. src/emit_c*.avo: the C backend for MIR after the RC pass: all types, functions, recursion, mut parameters, composite construction/access, enum switch and nested patterns, monomorphized generics, traps with source location, RC ops via descriptors, print/format/str/list/map/Optional/Result built-ins. src/driver.avo: `avo build <file|dir> [-o out] [--emit-c path]` and `avo run`, writing the C file, finding runtime/ (AVO_HOME, then relative to the executable, then the source checkout), calling the C compiler via await std.process.run with AVO_CC override and a clear diagnostic if missing. `avo test` running inline tests natively.
   Generated C compiles with -std=c11 -Wall -Wextra -Werror (list any flags disabled and why in RFC-0001).
3. scripts/compare-run.mjs gains a native mode: pinned vs interpreter vs C backend on all tests/run, in parallel, with the runtime's leak accounting enabled; all must agree.
4. docs/design/link-notes.md (Korean): platform constraints of building/linking.
