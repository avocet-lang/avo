# TASK: docs/weekplan/weekplan-23.md (W23-01 .. W23-04)
1. docs/design/closures-and-effects.md (Korean): capture, state mutation, I/O and external-effect ordering; effect invariants any optimizer or backend must preserve.
2. C backend: closure objects, captures, indirect calls, function values, adapters, std.fs/std.path/std.env/std.io/std.process/std.time functions with effects, defer. stdout buffering order relative to stderr and exit/trap as in the reference.
3. Tests: capture lifetime, call order, observable output, normal and error, native + interpreter + pinned; leak accounting clean.
