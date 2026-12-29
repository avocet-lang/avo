# TASK: docs/weekplan/weekplan-07.md (W07-01 .. W07-04)

1. docs/design/generics-traits-mutability.md (Korean): contract for generics (inference order: arguments, then expected type; explicit args), traits and bounds, impl methods, mutability, scope-bound types.
2. Implement in the checker and HIR: generic functions, structs, enums, impl blocks, methods with own type parameters, inference incl. expected types and E4001 'cannot infer type parameter', traits, bounds (E4014), missing trait methods (E4010), Display for printing, comparability of generic equality at instantiation. HIR carries concrete type arguments at each use so later weeks can monomorphize; include the monomorphization instance collection (with a depth limit diagnosed for infinite instantiation).
3. Mutability (E2042), scope-bound types TaskHandle/TaskScope (E2044), ffi.View/ffi.PinGuard (E6010) at any nesting depth incl. generic instantiations, attributes validation E4020-E4024 and warnings W4025/W4026.
4. Consistency tests AST <-> checker <-> HIR of type representation, and malformed input tests. Extend scripts/compare-check.mjs coverage; report numbers before/after and remaining mismatches by cause.
5. `avo check src/main.avo` must still succeed cleanly.
6. Write docs/design/type-phase-report.md (Korean): remaining type-model scope, gaps and evidence, for closing Phase 1.
