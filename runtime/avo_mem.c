/* Process control, memory and the storage of single objects (RFC-0003). */
#include "avo_internal.h"
#include "avo_os.h"

#include <inttypes.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

_Static_assert(sizeof(size_t) == 8 && sizeof(void *) == 8, "Avo supports 64-bit targets only");
_Static_assert(sizeof(avo_obj) == 16 && sizeof(avo_str) == 40 && sizeof(avo_list) == 40, "RFC-0002 object layout");
_Static_assert(sizeof(avo_map) == 40 && sizeof(avo_closure) == 40 && sizeof(avo_id) == 16, "RFC-0002 object layout");
_Static_assert(offsetof(avo_tagged, tag) == 16, "RFC-0002 tag offset");
_Static_assert(sizeof(avo_code) == sizeof(void *), "code pointers have the size of data pointers");

/* --- Process --------------------------------------------------------------------------------- */

#ifdef AVO_RT_TEST
jmp_buf *avo_test_trap;
const char *avo_test_trap_text;
char avo_test_trap_message[128];
#define TEST_TRAP(text)                       \
    do {                                      \
        if (avo_test_trap) {                  \
            avo_test_trap_text = (text);      \
            longjmp(*avo_test_trap, 1);       \
        }                                     \
    } while (0)
#else
#define TEST_TRAP(text) ((void)0)
#endif

const avo_desc *avo_rt_descs;
uint32_t avo_rt_desc_count;

uintptr_t avo_stack_limit;

static void prepare_strings(void);

/* Allocations that are not freed yet. */
static uint64_t live;

void avo_rt_start(uint32_t version, const avo_desc *descs, uint32_t count) {
    if (version != AVO_ABI_VERSION) {
        fprintf(stderr, "error: the program needs version %" PRIu32 " of the Avo runtime, but this is version %d\n", version, AVO_ABI_VERSION);
        exit(AVO_EXIT_TRAP);
    }
    avo_rt_descs = descs;
    avo_rt_desc_count = count;
    prepare_strings();
    uintptr_t bottom;
    uint64_t size;
    if (avo_os_stack(&bottom, &size)) avo_stack_limit = bottom + (size / 4 < AVO_STACK_RESERVE ? size / 4 : AVO_STACK_RESERVE);
#ifdef _WIN32
    /* Text mode would turn "\n" into "\r\n" and stop reading at Ctrl-Z. */
    _setmode(0, _O_BINARY);
    _setmode(1, _O_BINARY);
    _setmode(2, _O_BINARY);
#endif
}

_Noreturn void avo_exit(int code) {
    fflush(stdout);
    exit(code);
}

/* --- Tests --- */

static jmp_buf *test_exit; /* where a trap goes; NULL if it ends the process */
static uint64_t passed, failed;

void avo_run_test(const char *name, void (*body)(void)) {
    jmp_buf here;
    if (setjmp(here) == 0) {
        test_exit = &here;
        body();
        test_exit = NULL;
        passed++;
        printf("test \"%s\" ... ok\n", name);
    } else {
        test_exit = NULL;
        failed++;
        printf("test \"%s\" ... FAILED\n", name);
    }
}

/* A trap must not leave the frames of C code behind, so it only goes back to this function. */
void avo_ffi_run(avo_callback *callback, void (*body)(void *frame), void *frame) {
    if (callback->failed) return;
    if (!test_exit) {
        body(frame);
        return;
    }
    jmp_buf *outer = test_exit;
    jmp_buf here;
    if (setjmp(here) == 0) {
        test_exit = &here;
        body(frame);
    } else {
        callback->failed = true;
    }
    test_exit = outer;
}

/* The trap has printed its message already. */
_Noreturn void avo_ffi_failed(void) { longjmp(*test_exit, 1); }

_Noreturn void avo_finish_tests(void) {
    printf("test result: %s. %" PRIu64 " passed; %" PRIu64 " failed\n", failed ? "FAILED" : "ok", passed, failed);
    /* What a failed test owned is not released. */
    if (failed) avo_exit(1);
    avo_finish(0);
}

_Noreturn void avo_finish(int code) {
#ifdef AVO_RT_CHECK
    if (live) avo_internal_error("values are still alive at the end of the program");
#endif
    avo_exit(code);
}

_Noreturn void avo_trap(const char *code, const char *message, const char *where) {
#ifdef AVO_RT_TEST
    snprintf(avo_test_trap_message, sizeof(avo_test_trap_message), "%s", message);
#endif
    TEST_TRAP(code);
    fflush(stdout);
    fprintf(stderr, "error[%s]: %s\n", code, message);
    if (where) fprintf(stderr, " --> %s\n", where);
    if (test_exit) longjmp(*test_exit, 1);
    exit(AVO_EXIT_TRAP);
}

_Noreturn void avo_stack_overflow(const char *function, const char *where) {
    TEST_TRAP("stack");
    fflush(stdout);
    fprintf(stderr, "error: stack overflow: '%s' was called too deeply\n --> %s\n", function, where);
    if (test_exit) longjmp(*test_exit, 1);
    exit(AVO_EXIT_TRAP);
}

_Noreturn void avo_out_of_memory(uint64_t count, uint64_t size) {
    TEST_TRAP("memory");
    fflush(stdout);
    fprintf(stderr, "error: out of memory: cannot allocate %" PRIu64 " x %" PRIu64 " bytes\n", count, size);
    if (test_exit) longjmp(*test_exit, 1);
    exit(AVO_EXIT_TRAP);
}

_Noreturn void avo_internal_error(const char *message) {
    TEST_TRAP("internal");
    fflush(stdout);
    fprintf(stderr, "avo runtime defect: %s\n", message);
    abort();
}

/* --- Memory ---------------------------------------------------------------------------------- */

/* The checked build puts a guard in front of every allocation, so that defects are also found on hosts
   without AddressSanitizer. 32 bytes keep the 16-byte alignment of malloc. */
#ifdef AVO_RT_CHECK
typedef struct guard {
    uint64_t state;
    uint64_t bytes;
    uint64_t reserved[2];
} guard;
_Static_assert(sizeof(guard) == 32, "guard keeps the allocation alignment");
#define GUARD_LIVE UINT64_C(0x41564f4c49564531)
#define GUARD_DEAD UINT64_C(0x41564f4445414431)
#define GUARD_SIZE sizeof(guard)
#else
#define GUARD_SIZE 0u
#endif

/* Pointer differences must stay representable, so no allocation exceeds PTRDIFF_MAX. */
#define MAX_BYTES ((uint64_t)PTRDIFF_MAX - GUARD_SIZE)

#ifdef AVO_RT_TEST
static uint64_t fail_after = UINT64_MAX;

void avo_test_fail_alloc(uint64_t nth) { fail_after = nth; }

static bool injected_failure(void) {
    if (fail_after == UINT64_MAX) return false;
    return fail_after-- == 0;
}
#else
#define injected_failure() false
#endif

/* Bytes of an array, at least 1, or 0 if no allocation can have that size. */
static uint64_t array_bytes(uint64_t count, uint64_t size) {
    if (size != 0 && count > MAX_BYTES / size) return 0;
    return count == 0 || size == 0 ? 1 : count * size;
}

static void *try_alloc(uint64_t count, uint64_t size) {
    uint64_t bytes = array_bytes(count, size);
    unsigned char *p = bytes == 0 || injected_failure() ? NULL : calloc(1, (size_t)(bytes + GUARD_SIZE));
    if (!p) return NULL;
#ifdef AVO_RT_CHECK
    guard *g = (guard *)(void *)p;
    g->state = GUARD_LIVE;
    g->bytes = bytes;
#endif
    live++;
    return p + GUARD_SIZE;
}

void *avo_mem_alloc(uint64_t count, uint64_t size) {
    void *p = try_alloc(count, size);
    if (!p) avo_out_of_memory(count, size);
    return p;
}

#ifdef AVO_RT_CHECK
/* Freed blocks stay readable for a while, so that a second free finds GUARD_DEAD and not reused memory. */
#define QUARANTINE 4096
static void *quarantine[QUARANTINE];
static size_t quarantine_next;

static void release_block(void *base) {
    free(quarantine[quarantine_next]);
    quarantine[quarantine_next] = base;
    quarantine_next = (quarantine_next + 1) % QUARANTINE;
}
#else
static void release_block(void *base) { free(base); }
#endif

void avo_mem_free(void *p) {
    if (!p) return;
    unsigned char *base = (unsigned char *)p - GUARD_SIZE;
#ifdef AVO_RT_CHECK
    guard *g = (guard *)(void *)base;
    if (g->state == GUARD_DEAD) avo_internal_error("memory freed twice");
    if (g->state != GUARD_LIVE) avo_internal_error("freed memory does not come from the runtime");
    memset(p, 0xdd, (size_t)g->bytes);
    g->state = GUARD_DEAD;
#endif
    if (live == 0) avo_internal_error("more memory freed than allocated");
    live--;
    release_block(base);
}

void *avo_mem_grow(void *old, uint64_t old_count, uint64_t new_count, uint64_t size) {
    if (!old) return avo_mem_alloc(new_count, size);
    if (new_count < old_count) avo_internal_error("a buffer cannot grow to a smaller size");
    uint64_t bytes = array_bytes(new_count, size);
    if (bytes == 0) avo_out_of_memory(new_count, size);
    uint64_t kept = old_count * size;
#ifdef AVO_RT_CHECK
    /* Always moves, which exposes pointers into the old buffer. */
    void *p = avo_mem_alloc(1, bytes);
    memcpy(p, old, (size_t)kept);
    avo_mem_free(old);
#else
    unsigned char *p = injected_failure() ? NULL : realloc(old, (size_t)bytes);
    if (!p) avo_out_of_memory(new_count, size);
    memset(p + kept, 0, (size_t)(bytes - kept));
#endif
    return p;
}

uint64_t avo_mem_live(void) { return live; }

/* --- Storage --------------------------------------------------------------------------------- */

void *avo_obj_new(uint32_t kind, avo_class cls, uint64_t size) {
    if (size < sizeof(avo_obj)) avo_internal_error("an object is smaller than its header");
    avo_obj *o = avo_mem_alloc(1, size);
    o->rc = 1;
    o->kind = kind;
    o->flags = (uint32_t)cls;
    return o;
}

avo_str *avo_str_uninit(uint64_t length, uint8_t **bytes) {
    if (length >= MAX_BYTES - sizeof(avo_str)) avo_out_of_memory(1, length);
    avo_str *s = avo_obj_new(AVO_T_STR, AVO_C_STR, sizeof(avo_str) + length + 1);
    uint8_t *data = (uint8_t *)(s + 1);
    s->length = length;
    s->capacity = length;
    s->data = data;
    *bytes = data;
    return s;
}

/* Every one-byte string and the empty one exist once. Splitting text into characters produces many of them. */
static avo_str one_byte[129];
static uint8_t one_byte_data[129][2];

static void prepare_strings(void) {
    for (uint32_t c = 0; c < 129; c++) {
        one_byte_data[c][0] = (uint8_t)(c & 0x7f);
        one_byte[c] = (avo_str){{1, AVO_T_STR, AVO_C_STR | AVO_F_IMMORTAL}, c < 128, c < 128, one_byte_data[c]};
    }
}

avo_str *avo_str_new(const void *bytes, uint64_t length) {
    if (length == 0) return &one_byte[128];
    if (length == 1 && *(const uint8_t *)bytes < 128) return &one_byte[*(const uint8_t *)bytes];
    uint8_t *data;
    avo_str *s = avo_str_uninit(length, &data);
    memcpy(data, bytes, (size_t)length);
    return s;
}

void *avo_object_buffer(void *object, uint64_t count, uint64_t size) {
    if (count == 0 || size == 0) return NULL;
    void *p = try_alloc(count, size);
    if (p) return p;
    avo_mem_free(object);
    avo_out_of_memory(count, size);
}

avo_list *avo_list_new(uint32_t kind, uint64_t capacity, uint64_t stride) {
    avo_list *l = avo_obj_new(kind, AVO_C_LIST, sizeof(avo_list));
    l->data = avo_object_buffer(l, capacity, stride);
    l->capacity = capacity;
    return l;
}

void avo_list_reserve(avo_list *l, uint64_t extra, uint64_t stride) {
    if (l->capacity - l->length >= extra) return;
    if (extra > MAX_BYTES - l->length) avo_out_of_memory(extra, stride);
    uint64_t needed = l->length + extra;
    uint64_t grown = l->capacity <= MAX_BYTES / 2 ? l->capacity * 2 : needed;
    if (grown < 4) grown = 4;
    if (grown < needed) grown = needed;
    l->data = avo_mem_grow(l->data, l->capacity, grown, stride);
    l->capacity = grown;
}

avo_closure *avo_closure_new(uint32_t kind, avo_code code, uint64_t capture_count, uint64_t capture_size) {
    avo_closure *c = avo_obj_new(kind, AVO_C_CLOSURE, sizeof(avo_closure));
    c->captures = avo_object_buffer(c, 1, capture_size);
    c->code = code;
    c->capture_count = capture_count;
    return c;
}

void avo_obj_free(avo_obj *o) {
    if (o->flags & AVO_F_IMMORTAL) avo_internal_error("a static object was freed");
    switch (avo_class_of(o)) {
    case AVO_C_RECORD:
    case AVO_C_TAGGED:
    case AVO_C_STR:
        break;
    case AVO_C_LIST:
        avo_mem_free(((avo_list *)o)->data);
        break;
    case AVO_C_MAP:
        avo_mem_free(((avo_map *)o)->entries);
        break;
    case AVO_C_CLOSURE:
        avo_mem_free(((avo_closure *)o)->captures);
        break;
    case AVO_C_POOL:
        avo_mem_free(((avo_pool *)o)->slots);
        break;
    default:
        avo_internal_error("an object has an unknown storage class");
    }
    avo_mem_free(o);
}
