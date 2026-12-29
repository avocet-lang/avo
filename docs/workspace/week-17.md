# TASK: docs/weekplan/weekplan-17.md (W17-01 .. W17-04)
1. docs/rfcs/0003-runtime-memory.md: allocation, release, storage ownership and failure contracts; allocation failure is a trap with a defined message and exit code; size overflow checked.
2. runtime/avo_rt.h + runtime/avo_rt.c (new, C11, -Wall -Wextra -Werror clean, Windows and Linux): allocator interface with header, live-object accounting in debug/test mode, fault injection (fail the nth allocation) for tests only via explicit test build flag, storage for scalars, str, list, records, tuples; trap and exit primitives.
3. runtime/tests/*.c with a script scripts/test-runtime.mjs that builds and runs suites in parallel; allocation failure, partial initialization cleanup, scope-end release; use -fsanitize=address,undefined when the platform supports it (Linux; the reviewer runs it).
4. ABI assumptions and platform differences appended to docs/design/traceability.md.
