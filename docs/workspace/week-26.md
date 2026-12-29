# TASK: docs/weekplan/weekplan-26.md (W26-01 .. W26-04)
1. docs/rfcs/0007-runtime-abi.md: runtime symbols, conventions, value representation, ownership per parameter (borrowed/owned), error handling, an ABI version constant checked at link or startup.
2. A machine-checked symbol manifest: a script (scripts/check-runtime-abi.mjs) verifying that every runtime symbol the emitter can use is declared, defined and documented with ownership, and that signatures match (compile generated checks). Mismatching version must fail clearly.
3. Link/call/failure tests runnable on both OSes; scripts/env-info.mjs recording tool versions and hashes for reproduction; docs/research is off-limits so put the record in docs/reports/.
