# TASK: docs/weekplan/weekplan-21.md (W21-01 .. W21-04)
1. docs/design/execution-order.md (Korean): evaluation order, branch/loop/scope entry-exit contract.
2. Complete control-flow lowering for everything the checker accepts (excluding generics-trait dispatch only if already diagnosed) and verify block/branch invariants on all tests; remove remaining E4017 from control flow.
3. Tests with side effects in every operand position (binary, call args, receiver, literals, interpolation, range bounds, match scrutinee, compound assignment, map entry updates), short-circuit, early return, ? and trap stopping later operands; compare with the pinned compiler via scripts/compare-run.mjs. Report every difference; classify vs spec.
