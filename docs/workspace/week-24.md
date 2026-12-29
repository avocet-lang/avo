# TASK: docs/weekplan/weekplan-24.md (W24-01 .. W24-04)
1. docs/design/errors-and-cleanup.md (Korean): runtime errors, Optional/Result propagation, arithmetic failures, traps, contracts between failure and cleanup.
2. Cleanup and diagnostics on failure and early exit in the C backend; assert failures; test runner isolating and reporting failures; requires/ensures/invariant: either implement runtime checks (preferred, E3012-E3014) or keep rejecting with E4017 and say so.
3. Compare normal/error/trap outcomes and resource cleanup with the pinned compiler (tests/ui/fail_runtime and tests/run); compile the native suite at -O0 and -O2 and require equal results.
4. docs/design/execution-phase-report.md: differences by backend/opt level and Phase 5 gaps.
