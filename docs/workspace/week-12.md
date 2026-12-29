# TASK: docs/weekplan/weekplan-12.md (W12-01 .. W12-04)
1. docs/design/borrow-and-lifetime.md (Korean): borrows (parameters, mut places, receivers, match scrutinee, loops), lifetimes and scope end, error conditions E2041/E2042/E2043/E2044 as applicable.
2. MIR storage live/dead or scope markers, borrow regions, analysis linked to diagnostics; result exposed as a structure the release planning of Weeks 14/18 consumes (which locals need release on which edges, including trap-free early exits: return, ?, break).
3. Tests for out-of-scope use (verifier), nested borrows accepted/rejected, compared to the pinned compiler (tests/ui/fail_mir etc.); evidence that the analysis output reaches diagnostics and the release plan.
