# TASK: docs/weekplan/weekplan-28.md (W28-01 .. W28-04)
1. docs/rfcs/0008-ffi.md: foreign value representation, resource ownership, error passing, platform differences; select a scope and state what is excluded (Python FFI excluded; full C header parsing may be limited: define exactly which declarations of a header are supported and reject the rest with a diagnostic).
2. Implement for the selected scope: `use c "header.h"`, `ffi { }`, C scalars, strings via as_c_str, ffi.Ptr<T>? with mandatory null check (E6022), defer release, pinning rule for list buffers, -I/-L/-l flags and [native] manifest keys.
3. Tests with a small own C library under tests/ffi (scalars, pointers, null, resource open/close with counters, error returns) buildable on both OSes; compare with the pinned compiler where it supports the same.
4. docs/design/interop-phase-report.md.
