# TASK: docs/weekplan/weekplan-13.md (W13-01 .. W13-04)
1. docs/design/aliasing-and-sharing.md (Korean): aliasing, exclusive mutation, shared ownership, responsibility boundary vs RC/COW.
2. Place-conflict analysis for E2041: same variable, record vs its field, elements with possibly equal indexes, distinct fields allowed, distinct constant indexes per the reference behaviour, map keys, tuple elements, receivers of mutating methods, an ordinary argument with a mut argument allowed.
3. Tests for nested access, branches, calls: accept/reject compared to the pinned compiler for every fail_mir case that is in scope plus new cases under tests/check/ with expected codes and positions.
