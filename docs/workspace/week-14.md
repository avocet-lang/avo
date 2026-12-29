# TASK: docs/weekplan/weekplan-14.md (W14-01 .. W14-04)
1. docs/design/rc-cow.md (Korean): Dup/Drop ownership contract, MakeUnique preconditions, one-level copy along the update path.
2. A MIR pass inserting Dup, Drop and MakeUnique (separate module own_rc.avo) for all value categories, on all edges incl. early exits. The interpreter gets an RC-checked mode that simulates counted heap objects: it detects leaks, double drop, use after free and in-place mutation of a shared object, and is used by tests/run for every program.
3. Tests: sharing, copying, mutation, scope end results; a post-pass verifier checking ownership balance on every path (each owned local dropped or moved exactly once), diagnosing hand-broken MIR.
