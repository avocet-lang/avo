/* Avo runtime interface. Contracts: docs/rfcs/0002-value-layout.md (layout), 0003-runtime-memory.md (memory). */
#ifndef AVO_RT_H
#define AVO_RT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* --- Objects --------------------------------------------------------------------------------- */

/* Every heap object starts with this header (RFC-0002). `kind` is the index of the type descriptor,
   `flags` holds the storage class in its low byte and the AVO_F_* bits above it. */
typedef struct avo_obj {
    uint64_t rc;
    uint32_t kind;
    uint32_t flags;
} avo_obj;

typedef enum avo_class {
    AVO_C_RECORD = 1, /* struct, tuple: fields after the header */
    AVO_C_TAGGED = 2, /* enum, Optional, Result: u32 tag and payload */
    AVO_C_STR = 3,    /* bytes stored directly behind the object */
    AVO_C_LIST = 4,   /* owns the buffer `data` */
    AVO_C_MAP = 5,    /* owns the buffer `entries` */
    AVO_C_CLOSURE = 6 /* owns the buffer `captures` */
} avo_class;

#define AVO_CLASS_MASK 0xffu
#define AVO_F_IMMORTAL 0x100u /* static object: never counted, changed in place or freed */

typedef struct avo_str {
    avo_obj h;
    uint64_t length;
    uint64_t capacity;
    const uint8_t *data;
} avo_str;

typedef struct avo_list {
    avo_obj h;
    uint64_t length; /* number of initialised elements */
    uint64_t capacity;
    void *data;
} avo_list;

typedef struct avo_map {
    avo_obj h;
    uint64_t length;
    uint64_t capacity;
    void *entries;
} avo_map;

typedef void (*avo_code)(void);

typedef struct avo_closure {
    avo_obj h;
    avo_code code;
    uint64_t capture_count;
    void *captures;
} avo_closure;

typedef struct avo_tagged {
    avo_obj h;
    uint32_t tag;
} avo_tagged;

typedef struct avo_id {
    uint64_t pool_id;
    uint32_t index;
    uint32_t generation;
} avo_id;

static inline avo_class avo_class_of(const avo_obj *o) { return (avo_class)(o->flags & AVO_CLASS_MASK); }

/* Descriptor index of `str`; the compiler's primitive type ids 0..14 are the first descriptors. */
#define AVO_T_STR 14u

/* --- Process --------------------------------------------------------------------------------- */

#define AVO_EXIT_TRAP 101

/* Must run before any other runtime function. */
void avo_rt_start(void);

/* Writes buffered output and ends the process. Values still owned by the program are not released. */
_Noreturn void avo_exit(int code);

/* Reports `error[code]: message` with the source position on stderr and exits with AVO_EXIT_TRAP. */
_Noreturn void avo_trap(const char *code, const char *message, const char *where);

/* Reports exhausted memory or an unrepresentable size and exits with AVO_EXIT_TRAP. */
_Noreturn void avo_out_of_memory(uint64_t count, uint64_t size);

/* Reports a broken runtime invariant: a compiler or runtime defect, never a user error. */
_Noreturn void avo_internal_error(const char *message);

/* --- Memory ---------------------------------------------------------------------------------- */

/* Returned memory is zeroed and aligned for every value slot. These functions do not return on failure,
   and nothing that existed before the call has been changed when they fail. */
void *avo_mem_alloc(uint64_t count, uint64_t size);
void *avo_mem_grow(void *old, uint64_t old_count, uint64_t new_count, uint64_t size);
void avo_mem_free(void *p);

/* Allocations that are not freed yet: objects and buffers, without static objects. */
uint64_t avo_mem_live(void);

/* --- Storage --------------------------------------------------------------------------------- */

/* All constructors return one owned reference (rc == 1). Slots that are not stored yet are zero. */
void *avo_obj_new(uint32_t kind, avo_class cls, uint64_t size);
avo_str *avo_str_new(const void *bytes, uint64_t length);
avo_str *avo_str_uninit(uint64_t length, uint8_t **bytes);
avo_list *avo_list_new(uint32_t kind, uint64_t capacity, uint64_t stride);
avo_closure *avo_closure_new(uint32_t kind, avo_code code, uint64_t capture_count, uint64_t capture_size);

/* Makes room for `extra` more elements in a list that the caller owns alone. */
void avo_list_reserve(avo_list *l, uint64_t extra, uint64_t stride);

/* Frees the storage of one object: its own buffer and the object. The caller has already released or moved
   out all values stored in it. */
void avo_obj_free(avo_obj *o);

/* --- Test build ------------------------------------------------------------------------------ */

#ifdef AVO_RT_TEST
#include <setjmp.h>
/* The nth allocation from now (0 is the next one) fails once; UINT64_MAX turns this off. */
void avo_test_fail_alloc(uint64_t nth);
/* While set, a trap or a failed allocation jumps here instead of ending the process. */
extern jmp_buf *avo_test_trap;
extern const char *avo_test_trap_text;
#endif

#endif
