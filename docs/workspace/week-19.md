# TASK: docs/weekplan/weekplan-19.md (W19-01 .. W19-04)
1. Runtime reference counting: inc/dec, last release, deferred drop (iterative worklist: million-deep chains must not overflow the stack), count overflow handling. Contract appended to docs/design/rc-cow.md.
2. COW: make-unique for str(immutable)/list/map/record/tuple/enum/closure per release plan; the full map implementation (i64, bool, str keys; insertion-order-deterministic iteration recommended, document it), all list/str primitives needed by the built-ins.
3. Tests: nested values, repeated release, failure cleanup, leak and double free detection, release order against the contract; ASan/UBSan clean on Linux (reviewer runs it).
4. RC elision and FBIP are NOT to be implemented; write down the conditions for doing it later.
