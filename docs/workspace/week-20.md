# TASK: docs/weekplan/weekplan-20.md (W20-01 .. W20-04)
1. docs/rfcs/0005-resources-and-pool-id.md: external resource lifetime (file handles, child processes in the runtime; defer as language mechanism), Pool/Id identity, slot, generation per docs/spec.md (generation retirement, identity exhaustion E3026).
2. Implement Pool<T> and Id<T> in checker, MIR, interpreter and runtime, `defer` lowering (LIFO on return, ?, scope end, not on process exit or trap as the spec says).
3. Tests: use after remove, double remove, stale id, foreign pool id, clear, copies sharing identity, generation at u32 max (test hook only in test builds), exhaustion.
4. docs/design/memory-phase-report.md and traceability update for Phase 4.
