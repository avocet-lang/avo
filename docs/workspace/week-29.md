# TASK: docs/weekplan/weekplan-29.md (W29-01 .. W29-04)
1. docs/design/bootstrap-scope.md (Korean): the features, library functions and CLI needed to build Avo with Avo, extracted from the actual source (write scripts/feature-inventory.mjs or an avo subcommand rather than by hand), with missing/blocked items and priorities.
2. Fix every gap so that `avo build` (stage 1, built by the pinned compiler) compiles Avo's own source to C and gcc links it into a stage 2 executable. Verify stage 2 on the test suites. Profile compile time and memory of self compilation; fix algorithmic problems (quadratic behaviour), no micro-optimizations.
3. scripts/bootstrap-env.mjs + docs/reports/bootstrap-environment.md: pinned versions, hashes and the reproduction procedure for Windows and Linux.
