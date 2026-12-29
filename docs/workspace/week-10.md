# TASK: docs/weekplan/weekplan-10.md (W10-01 .. W10-04)

1. docs/design/numeric-and-collections.md (Korean): integers (all widths, checked ops, shifts, conversions), floats (IEEE compare, NaN, min/max/abs/clamp, float->int conversion, shortest formatting), lists, maps, tuples, equality.
2. Implement in checker/const-eval/MIR/interpreter: all integer arithmetic and conversions with E3020/E3021/E3024/E3025, u64 fully, floats, list/map/tuple creation, access, equality, bounds errors E3023, missing key E3099, statically known violations as compile errors exactly where the pinned compiler reports them, all built-in str/list/map/number methods and Optional/Result methods, format specs. Trap messages on stderr and exit code 101 like the pinned compiler (codes and location must match).
3. tests/run programs: overflow at every width, index errors, empty collections, nested values, conversions, NaN, formatting; compare against the pinned compiler through scripts/compare-run.mjs.
4. docs/design/value-phase-report.md (Korean): remaining value-model items, implementation locations and evidence.
