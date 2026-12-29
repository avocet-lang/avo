# TASK: docs/weekplan/weekplan-25.md (W25-01 .. W25-04)
1. docs/rfcs/0006-target-abi.md: data layout and calling conventions for Windows x64 and SysV x86-64 (scalars, narrow ints extension, structs by value/hidden pointer, 16-byte Id, stack alignment, varargs excluded) and what Avo relies on the C compiler for.
2. Tests: scripts/test-abi.mjs builds separately compiled C callers/callees against avo-generated functions (scalar and composite args/returns of all widths, >6 args, mixed float/int, negative narrow values, 128-bit Id) on each target; layout checks at boundaries and alignment.
3. Record mismatches, platform constraints and resolution plan in the RFC.
