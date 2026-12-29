# TASK: docs/weekplan/weekplan-16.md (W16-01 .. W16-04)
1. docs/rfcs/0002-value-layout.md (follow docs/rfcs/template.md; status 채택): per-target size/alignment/layout of scalars, pointers, object header, str, list, map, record, tuple, enum, Optional, Result, closure, Pool Id (128 bit). Logical semantics must stay independent of representation.
2. src/layout.avo: target description (x86_64-windows, x86_64-linux), layout computation with overflow checks, field offsets, list element stride, recursion handled via pointers. `avo layout <file> --target <t>` dump.
3. Verification: generate a C file from computed layouts containing _Static_assert on sizeof/_Alignof/offsetof and compile it with gcc (script scripts/check-layout.mjs, usable on Windows and Linux; the reviewer runs Linux).
