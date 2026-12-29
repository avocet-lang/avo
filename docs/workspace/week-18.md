# TASK: docs/weekplan/weekplan-18.md (W18-01 .. W18-04)
1. docs/rfcs/0004-release-plan-and-value-descriptor.md: storage/release classes and value descriptor contract, designed from the language spec, not copied from the existing implementation; invariants preventing double and missed release.
2. src/release.avo: per-type descriptors and release plans derived from types+layout, connected to MIR Drop and to the runtime descriptor structs (drop, clone-children, equality hooks as appropriate). `avo release-plan <file>` dump.
3. Runtime consumes descriptors for nested values; tests for nested values, partial initialization, error paths, both in the RC-checked interpreter and in C runtime tests (descriptor tables emitted by avo, compiled into a C test).
