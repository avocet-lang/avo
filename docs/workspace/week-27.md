# TASK: docs/weekplan/weekplan-27.md (W27-01 .. W27-04)
1. docs/design/backend-interface.md (Korean): MIR -> backend input/output/error contract, codegen method.
2. Close remaining gaps in emit_c/driver for all MIR constructs; every MIR construct either emits or yields E4017 before writing output. Deterministic output: compile twice, byte-identical C.
3. Run the pinned repo's tests/ui/pass and parity suites (inline tests) through `avo test` natively vs pinned; compare diagnostics, output, exit status. Report pass/unsupported/mismatch numbers; fix mismatches (wrong behaviour) with priority over unsupported.
4. docs/reports/backend-equivalence.md (Korean): differences, external tool dependencies, open issues.
