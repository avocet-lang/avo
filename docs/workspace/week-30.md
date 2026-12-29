# TASK: docs/weekplan/weekplan-30.md (W30-01 .. W30-04)
1. scripts/bootstrap.mjs: build stage 1 with the pinned avocet on Windows or Linux, record executable hash/size/dependencies (objdump -p / ldd), run all suites (inline tests, compare-lex/parse/check/run, runtime, layout, abi, ffi) in parallel where independent, and write a JSON result to docs/reports/results/.
2. Compare stage 1 diagnostics and the selected programs' compile/run results with the baseline cases in docs/research/baseline/cases and its results; fix differences or classify them.
3. docs/reports/bootstrap-stage1.md (Korean): results, dependencies of the stage 1 executable, classification of differences, blocked items and follow-up for Week 31.
