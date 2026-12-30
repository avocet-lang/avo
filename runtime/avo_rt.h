/* Avo runtime interface. Contracts: docs/rfcs/0002-value-layout.md (layout), 0003-runtime-memory.md (memory),
   0004-value-descriptors.md (descriptors and release), 0005-resources-and-pool-id.md (pools), 0007-runtime-abi.md
   (symbols, ownership and versions). */
#ifndef AVO_RT_H
#define AVO_RT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Changes with every incompatible change of this header or of avo_ops.h. The compiler writes the version that it was
   made for into every program. scripts/check-runtime-abi.mjs notices a change without a new version. */
#define AVO_ABI_VERSION 3

/* Ownership of the objects in arguments and results. Without a mark, an argument is borrowed for the time of the call
   and a returned object is a reference that the caller owns. The marks have no effect on the C code. */
#define AVO_MOVES   /* the function takes over the reference, or the value in the slot that the pointer names */
#define AVO_CHANGES /* the function changes the object, which only the caller may own */
#define AVO_SHARES  /* the function adds a reference, which is its result */
#define AVO_WITHIN  /* the result points into an argument and is valid until that object changes */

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
    AVO_C_STR = 3,    /* bytes stored directly behind the object, followed by a zero byte */
    AVO_C_LIST = 4,   /* owns the buffer `data` */
    AVO_C_MAP = 5,    /* owns the buffer `entries` */
    AVO_C_CLOSURE = 6, /* owns the buffer `captures` */
    AVO_C_POOL = 7     /* owns the buffer `slots` */
} avo_class;

#define AVO_CLASS_MASK 0xffu
/* The checked build fills freed memory with 0xdd, which reads as a dead object. */
#define AVO_F_DEAD 0x100u     /* the last reference is gone, the object waits for its release */
#define AVO_F_IMMORTAL 0x200u /* static object: never counted, changed in place or freed */
#define AVO_PIN 0x400u        /* every pin adds this, so the bits from here on count the pins of the object */

typedef struct avo_str {
    avo_obj h;
    uint64_t length;
    uint64_t capacity;
    const uint8_t *data; /* data[length] is 0, so that C can read the string */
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
    void *entries; /* `length` entries without gaps, room for `capacity`, then the uint32_t hash index */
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

/* A slot starts with this and holds the value behind it. A live slot points to itself, a vacant one to the next vacant
   slot. Generation 0 marks a retired slot, which is never used again. */
typedef struct avo_pool_slot {
    uint32_t generation;
    uint32_t next;
} avo_pool_slot;

typedef struct avo_pool {
    avo_obj h;
    uint64_t pool_id;  /* identity, shared by all copies */
    uint64_t length;   /* live slots */
    uint64_t used;     /* slots that ever held a value */
    uint64_t capacity;
    uint64_t vacant;   /* slots in the list that starts at `first_vacant` */
    uint32_t first_vacant;
    void *slots;
} avo_pool;

static inline avo_class avo_class_of(const avo_obj *o) { return (avo_class)(o->flags & AVO_CLASS_MASK); }

/* Descriptor indexes of `()` and `str`; the compiler's primitive type ids 0..14 are the first descriptors. */
#define AVO_T_UNIT 1u
#define AVO_T_STR 14u
#define AVO_T_FIRST 15u /* first descriptor that is not a primitive type */

/* --- Value descriptors ----------------------------------------------------------------------- */

/* How a value is stored in a variable, field, element or capture. */
typedef enum avo_slot {
    AVO_S_NONE, AVO_S_UNIT, AVO_S_BOOL, AVO_S_I8, AVO_S_I16, AVO_S_I32, AVO_S_I64, AVO_S_U8, AVO_S_U16, AVO_S_U32,
    AVO_S_U64, AVO_S_F32, AVO_S_F64, AVO_S_ID,
    AVO_S_PTR, /* foreign pointer, not owned */
    AVO_S_OBJ  /* counted reference to an object, or NULL while the slot is not initialised */
} avo_slot;

/* A value inside an object: byte offset and descriptor index. */
typedef struct avo_field {
    uint32_t offset;
    uint32_t desc;
} avo_field;

/* What JSON needs to know about a struct. `invariant` returns the text of the first clause that the object violates, or an
   empty string; NULL if the struct has no invariant. */
typedef struct avo_record {
    const char *const *names; /* of the fields, in the order of the descriptor */
    void *(*invariant)(void *object);
} avo_record;

/* One per type, and one per closure body for its captures. `avo_obj.kind` is the index of the descriptor.
   Offsets start at the object (record, tagged), the element (list), the entry (map), the slot (pool) or the captures. */
typedef struct avo_desc {
    const char *name;
    const avo_field *fields;  /* list, pool: the element; map: key and value; tagged: grouped by variant */
    const uint32_t *variants; /* tagged: variant v owns the fields variants[v] .. variants[v + 1] */
    uint32_t field_count;
    uint32_t variant_count;
    uint32_t size; /* object (record, tagged), element (list), entry (map), slot (pool) or all captures (closure) */
    uint8_t slot;
    uint8_t cls;
    uint8_t counted; /* objects of this type can hold counted references */
    const avo_record *record; /* of a struct that the program reads or writes as JSON, else NULL */
} avo_desc;

/* The table that avo_rt_start received. */
extern const avo_desc *avo_rt_descs;
extern uint32_t avo_rt_desc_count;

/* --- Process --------------------------------------------------------------------------------- */

#define AVO_EXIT_TRAP 101

/* Must run before any other runtime function. `version` is the AVO_ABI_VERSION that the program was translated for; the
   process ends if it is not the version of this library. `descs` stays in use until the process ends. */
void avo_rt_start(uint32_t version, const avo_desc *descs, uint32_t count);

/* Writes buffered output and ends the process. Values still owned by the program are not released. */
_Noreturn void avo_exit(int code);

/* Reports `error[code]: message` with the source position on stderr and exits with AVO_EXIT_TRAP. */
_Noreturn void avo_trap(const char *code, const char *message, const char *where);

/* The end of `main`. The checked build requires that every allocation was freed. */
_Noreturn void avo_finish(int code);

/* Runs one test and prints its result. A trap ends the test and not the process. */
void avo_run_test(const char *name, void (*body)(void));

/* Prints the summary and ends the process with 0, or with 1 if a test failed. */
_Noreturn void avo_finish_tests(void);

/* Traps whose message contains values. */
_Noreturn void avo_shift_trap(int64_t count, const char *count_type, uint32_t width, const char *type, const char *where);
_Noreturn void avo_shift_trap_unsigned(uint64_t count, const char *count_type, uint32_t width, const char *type, const char *where);
_Noreturn void avo_clamp_trap(int64_t low, int64_t high, const char *type, const char *where);
_Noreturn void avo_clamp_trap_unsigned(uint64_t low, uint64_t high, const char *type, const char *where);
_Noreturn void avo_clamp_trap_float(double low, double high, const char *type, const char *where);
/* `message`, followed by the text of the program if it is not empty. */
_Noreturn void avo_trap_with(const char *code, const char *message, const avo_str *detail, const char *where);

/* Functions that can call themselves compare their frame with this address, which leaves AVO_STACK_RESERVE bytes for the
   functions that do not check. Zero if the stack has no limit. */
extern uintptr_t avo_stack_limit;
#define AVO_STACK_RESERVE (256 * 1024)

/* Ends the process, or the test, like a trap. */
_Noreturn void avo_stack_overflow(const char *function, const char *where);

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
void avo_list_reserve(AVO_CHANGES avo_list *l, uint64_t extra, uint64_t stride);

/* Frees the storage of one object: its own buffer and the object. The caller has already released or moved
   out all values stored in it. */
void avo_obj_free(AVO_MOVES avo_obj *o);

/* --- Counting ---------------------------------------------------------------------------------- */

/* The contract is in docs/design/rc-cow.md. */

/* Adds one reference. 2^64 references cannot exist, so the count cannot overflow. */
static inline void *avo_dup(AVO_SHARES void *object) {
    avo_obj *o = object;
    if (o && !(o->flags & AVO_F_IMMORTAL)) o->rc++;
    return object;
}

/* Gives up one reference. After the last one, the object and everything that only it owned are released
   without recursion and without allocating memory. NULL and static objects are ignored. */
void avo_drop(AVO_MOVES void *object);

/* A copy of the object itself. The values in it are shared: each gets one more reference. */
void *avo_clone(const void *object);

/* Returns an object with the same value that only the caller owns, and takes over the caller's reference. */
static inline void *avo_unique(AVO_MOVES void *object) {
    avo_obj *o = object;
    if (o->rc == 1 && !(o->flags & AVO_F_IMMORTAL)) return object;
    void *copy = avo_clone(object);
    avo_drop(object);
    return copy;
}

/* Structural equality of two slots of the type `desc`. Floats compare by IEEE 754, so a value that contains NaN is
   not equal to itself. Needs no stack for deep values. */
bool avo_equal(uint32_t desc, const void *a, const void *b);

/* --- Tagged values --------------------------------------------------------------------------- */

#define AVO_NONE 0u
#define AVO_SOME 1u
#define AVO_OK 0u
#define AVO_ERR 1u

/* Optionals of the type `kind`. `value` points to a slot. */
avo_tagged *avo_none(uint32_t kind);
avo_tagged *avo_some(uint32_t kind, AVO_MOVES const void *value);

/* --- Lists ----------------------------------------------------------------------------------- */

/* Elements are passed as pointers to slots. `opt` and `kind` are the descriptors of the result type, `where` is the source position for a trap. */
void avo_list_push(AVO_CHANGES avo_list *l, AVO_MOVES const void *value);
void avo_list_insert(AVO_CHANGES avo_list *l, int64_t index, AVO_MOVES const void *value, const char *where);
avo_tagged *avo_list_pop(AVO_CHANGES avo_list *l, uint32_t opt);
avo_tagged *avo_list_remove(AVO_CHANGES avo_list *l, int64_t index, uint32_t opt);
void avo_list_clear(AVO_CHANGES avo_list *l);
avo_tagged *avo_list_get(const avo_list *l, int64_t index, uint32_t opt);
bool avo_list_contains(const avo_list *l, const void *value);
avo_tagged *avo_list_index_of(const avo_list *l, const void *value, uint32_t opt);
avo_list *avo_list_slice(const avo_list *l, int64_t start, int64_t end);
avo_list *avo_list_concat(const avo_list *a, const avo_list *b);
avo_list *avo_list_reversed(const avo_list *l);
avo_list *avo_list_sorted(const avo_list *l);
void avo_list_sum(const avo_list *l, void *sum, const char *where);
avo_tagged *avo_list_min(const avo_list *l, uint32_t opt);
avo_tagged *avo_list_max(const avo_list *l, uint32_t opt);
avo_str *avo_list_join(const avo_list *l, const avo_str *separator);
avo_list *avo_list_enumerate(const avo_list *l, uint32_t kind);
_Noreturn void avo_index_trap(int64_t index, uint64_t length, const char *where);

/* --- Maps ------------------------------------------------------------------------------------ */

/* Entries keep the order of insertion; removing one moves the last entry into its place. */
avo_map *avo_map_new(uint32_t kind);
/* The value slot of a key, or NULL. */
AVO_WITHIN void *avo_map_find(const avo_map *m, const void *key);
/* The value slot of a key that must exist. */
AVO_WITHIN void *avo_map_at(const avo_map *m, const void *key, const char *where);
/* Drops the value that was there. */
void avo_map_set(AVO_CHANGES avo_map *m, const void *key, AVO_MOVES const void *value);
avo_tagged *avo_map_get(const avo_map *m, const void *key, uint32_t opt);
avo_tagged *avo_map_remove(AVO_CHANGES avo_map *m, const void *key, uint32_t opt);
/* The slots of the entry at a position below `length`, for loops. */
AVO_WITHIN const void *avo_map_key_at(const avo_map *m, int64_t at);
AVO_WITHIN const void *avo_map_value_at(const avo_map *m, int64_t at);
avo_list *avo_map_keys(const avo_map *m, uint32_t kind);
avo_list *avo_map_enumerate(const avo_map *m, uint32_t kind);

/* --- Pools ----------------------------------------------------------------------------------- */

#define AVO_POOL_MAX_SLOTS (UINT64_C(1) << 32)
#define AVO_POOL_DEFAULT INT64_MIN /* the capacity of `Pool.new` */

/* Ids that do not name a live slot of the pool find nothing. */
avo_pool *avo_pool_new(uint32_t kind, int64_t capacity, const char *where);
avo_id avo_pool_insert(AVO_CHANGES avo_pool *p, AVO_MOVES const void *value, const char *where);
bool avo_pool_contains(const avo_pool *p, avo_id id);
avo_tagged *avo_pool_get(const avo_pool *p, avo_id id, uint32_t opt);
bool avo_pool_set(AVO_CHANGES avo_pool *p, avo_id id, AVO_MOVES const void *value); /* drops the value if it returns false */
avo_tagged *avo_pool_remove(AVO_CHANGES avo_pool *p, avo_id id, uint32_t opt);
void avo_pool_clear(AVO_CHANGES avo_pool *p);

/* --- Strings --------------------------------------------------------------------------------- */

/* Strings are valid UTF-8 and never change. Offsets and lengths count bytes, widths count characters. */
int avo_str_compare(const avo_str *a, const avo_str *b); /* -1, 0 or 1 */
bool avo_str_equal(const avo_str *a, const avo_str *b);
avo_str *avo_str_concat(const avo_str *a, const avo_str *b);
bool avo_str_contains(const avo_str *s, const avo_str *part);
bool avo_str_starts_with(const avo_str *s, const avo_str *part);
bool avo_str_ends_with(const avo_str *s, const avo_str *part);
avo_tagged *avo_str_find(const avo_str *s, const avo_str *part, uint32_t opt);
avo_str *avo_str_trim(const avo_str *s, bool start, bool end);
avo_str *avo_str_to_upper(const avo_str *s);
avo_str *avo_str_to_lower(const avo_str *s);
avo_str *avo_str_replace(const avo_str *s, const avo_str *from, const avo_str *to);
avo_str *avo_str_repeat(const avo_str *s, int64_t times);
avo_list *avo_str_split(const avo_str *s, const avo_str *separator, uint32_t kind);
avo_list *avo_str_lines(const avo_str *s, uint32_t kind);
avo_list *avo_str_chars(const avo_str *s, uint32_t kind);
avo_str *avo_str_char_at(const avo_str *s, int64_t at); /* the character that starts at a byte offset, for loops */
avo_str *avo_str_slice(const avo_str *s, int64_t start, int64_t end);
avo_tagged *avo_str_parse_int(const avo_str *s, uint32_t opt);
avo_str *avo_str_pad(const avo_str *s, int64_t width, const avo_str *fill, bool left);
uint64_t avo_str_char_count(const uint8_t *bytes, uint64_t length);
avo_tagged *avo_str_parse_float(const avo_str *s, uint32_t opt);

/* --- Text of values -------------------------------------------------------------------------- */

typedef enum avo_align { AVO_ALIGN_DEFAULT, AVO_ALIGN_LEFT, AVO_ALIGN_RIGHT, AVO_ALIGN_CENTER } avo_align;

/* `{value:spec}`. Text is aligned to the left and numbers to the right unless `align` says otherwise. */
typedef struct avo_format {
    const char *fill; /* one character, or NULL for a space */
    int64_t width;    /* in characters, -1 if absent */
    int64_t precision; /* -1 if absent */
    avo_align align;
    char kind; /* 0, or one of x X b o e */
    bool sign, zero;
} avo_format;

/* A string under construction. The bytes move to the heap when they no longer fit. */
typedef struct avo_sb {
    uint8_t *data;
    uint64_t length, capacity;
    uint8_t small[232];
} avo_sb;

/* A format of NULL is the default text of the value, which keeps the sign of a zero. */
void avo_sb_start(avo_sb *b);
void avo_sb_str(avo_sb *b, const avo_str *s, const avo_format *f);
void avo_sb_bool(avo_sb *b, bool value, const avo_format *f);
void avo_sb_i64(avo_sb *b, int64_t value, const avo_format *f);
void avo_sb_u64(avo_sb *b, uint64_t value, const avo_format *f);
void avo_sb_f64(avo_sb *b, double value, const avo_format *f);
avo_str *avo_sb_finish(avo_sb *b);

avo_str *avo_i64_to_str(int64_t value);
avo_str *avo_u64_to_str(uint64_t value);
avo_str *avo_bool_to_str(bool value);
avo_str *avo_f64_to_str(double value);
avo_str *avo_f64_to_fixed(double value, int64_t digits); /* 0 to 17 digits, others mean the nearest of these */

void avo_print(const avo_str *s, bool newline);

/* --- Standard library ------------------------------------------------------------------------ */

/* The contract is in docs/design/closures-and-effects.md. `kind` and `opt` are the descriptors of the result type.
   Output of `avo_print` becomes visible before any effect of these functions that others can observe. */

/* What `std.env.args` returns: the arguments of `main`, or only this name. */
void avo_rt_args(int count, char **args);
void avo_rt_args_fixed(const char *name);
avo_list *avo_env_args(uint32_t kind);
avo_tagged *avo_env_var(const avo_str *name, uint32_t opt);

void avo_io_eprint(const avo_str *text, bool newline);
avo_tagged *avo_io_read_line(uint32_t kind);

_Noreturn void avo_process_exit(int64_t code);
avo_tagged *avo_process_run(const avo_str *program, const avo_list *args, const avo_tagged *input, int64_t timeout_ms,
                            int64_t limit, uint32_t kind);

/* Nanoseconds; `now` counts from its first call. */
int64_t avo_time_now(void);
int64_t avo_time_unix_ms(void);
void avo_time_sleep(int64_t ns);
avo_str *avo_duration_to_str(int64_t ns);

avo_str *avo_path_join(const avo_str *a, const avo_str *b);
avo_str *avo_path_normalize(const avo_str *path);
bool avo_path_is_absolute(const avo_str *path);
avo_tagged *avo_path_parent(const avo_str *path, uint32_t opt);
avo_tagged *avo_path_file_name(const avo_str *path, uint32_t opt);
avo_tagged *avo_path_stem(const avo_str *path, uint32_t opt);
avo_tagged *avo_path_extension(const avo_str *path, uint32_t opt);
avo_str *avo_path_with_extension(const avo_str *path, const avo_str *extension);
avo_list *avo_path_components(const avo_str *path, uint32_t kind);
avo_str *avo_path_to_native(const avo_str *path);
avo_str *avo_path_separator(void);

avo_tagged *avo_fs_read_text(const avo_str *name, uint32_t kind);
avo_tagged *avo_fs_read_lines(const avo_str *name, uint32_t kind);
avo_tagged *avo_fs_read_bytes(const avo_str *name, uint32_t kind);
avo_tagged *avo_fs_write_text(const avo_str *name, const avo_str *text, uint32_t kind);
avo_tagged *avo_fs_write_bytes(const avo_str *name, const avo_list *bytes, uint32_t kind);
avo_tagged *avo_fs_write_new(const avo_str *name, const avo_str *text, uint32_t kind);
avo_tagged *avo_fs_append_text(const avo_str *name, const avo_str *text, uint32_t kind);
bool avo_fs_exists(const avo_str *name);
bool avo_fs_is_file(const avo_str *name);
bool avo_fs_is_dir(const avo_str *name);
avo_tagged *avo_fs_file_size(const avo_str *name, uint32_t kind);
avo_tagged *avo_fs_modified_ms(const avo_str *name, uint32_t kind);
avo_tagged *avo_fs_create_dir(const avo_str *name, uint32_t kind);
avo_tagged *avo_fs_list_dir(const avo_str *name, uint32_t kind);
avo_tagged *avo_fs_copy(const avo_str *from, const avo_str *to, uint32_t kind);
avo_tagged *avo_fs_rename(const avo_str *from, const avo_str *to, uint32_t kind);
avo_tagged *avo_fs_rename_new(const avo_str *from, const avo_str *to, uint32_t kind);
avo_tagged *avo_fs_remove_file(const avo_str *name, uint32_t kind);
avo_tagged *avo_fs_remove_dir(const avo_str *name, uint32_t kind);
avo_tagged *avo_fs_remove_dir_all(const avo_str *name, uint32_t kind);
avo_str *avo_fs_temp_dir(void);
avo_tagged *avo_fs_current_dir(uint32_t kind);

/* The contract is in docs/design/json-and-url.md. `value` points to a slot of the type `desc`. A decoded struct that violates
   an invariant traps at `where`. */
avo_str *avo_json_encode(const void *value, uint32_t desc);
avo_tagged *avo_json_decode(const avo_str *text, uint32_t kind, const char *where);
avo_tagged *avo_url_parse(const avo_str *input, uint32_t kind);
avo_tagged *avo_mime_from_extension(const avo_str *extension, uint32_t opt);

/* --- Calls to C -------------------------------------------------------------------------------- */

/* The contract is in docs/rfcs/0008-ffi.md. A foreign pointer is a value without an owner. */

/* A guard that keeps an object, and the bytes that C got from it, until its release. A guard that is dropped before keeps
   them for good. `kind` is the descriptor of the guard. */
void *avo_ffi_pin(const void *object, uint32_t kind);
void avo_ffi_release(AVO_CHANGES void *guard); /* does nothing the second time */

/* The bytes of a string or a list, also through a guard; never NULL unless the guard is released. */
AVO_WITHIN const void *avo_ffi_bytes(const void *object);

/* Like avo_unique, but pins do not count as other owners: C then writes into the buffer that is pinned. */
void *avo_ffi_unique(AVO_MOVES void *object);

/* Between a foreign pointer that may be NULL and an optional of the type `opt`. */
avo_tagged *avo_ffi_pointer(void *pointer, uint32_t opt);
void *avo_ffi_raw(const avo_tagged *optional);
static inline bool avo_ffi_is_null(const void *pointer) { return !pointer; }

/* Text that ends with a zero byte. Bytes that are not UTF-8 become U+FFFD in the copy. */
static inline void *avo_ffi_c_str_view(void *text) { return text; }
avo_str *avo_ffi_to_owned(const void *text);
int64_t avo_ffi_view_len(const void *text);

/* The user data of a function value while C runs. `failed` is set when a trap ended a call of it; under test the C code
   goes on without a result and the caller of the C function ends the test with avo_ffi_failed. */
typedef struct avo_callback {
    const avo_closure *function;
    bool failed;
} avo_callback;

/* Runs `body(frame)`, unless an earlier call of the callback failed. */
void avo_ffi_run(avo_callback *callback, void (*body)(void *frame), void *frame);
_Noreturn void avo_ffi_failed(void);
static inline void avo_ffi_returned(const avo_callback *callback) {
    if (callback->failed) avo_ffi_failed();
}
static inline avo_code avo_ffi_code(const avo_callback *callback) { return callback->function->code; }
AVO_WITHIN static inline void *avo_ffi_captures(const avo_callback *callback) { return callback->function->captures; }

/* --- Test build ------------------------------------------------------------------------------ */

#ifdef AVO_RT_TEST
#include <setjmp.h>
/* The nth allocation from now (0 is the next one) fails once; UINT64_MAX turns this off. */
void avo_test_fail_alloc(uint64_t nth);
/* While set, a trap or a failed allocation jumps here instead of ending the process. */
extern jmp_buf *avo_test_trap;
extern const char *avo_test_trap_text; /* the code of the trap */
extern char avo_test_trap_message[128];
/* The identity of the next pool (0: none left) and the bound of the slot indexes. */
extern uint64_t avo_test_next_pool_id;
extern uint64_t avo_test_pool_slots;
#endif

#endif
