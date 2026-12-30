/* The operations that generated code uses inline: places, checked arithmetic and numeric conversions.
   Contracts: docs/design/calls-and-patterns.md, docs/design/numeric-and-collections.md. */
#ifndef AVO_OPS_H
#define AVO_OPS_H

#include "avo_rt.h"

#include <math.h>
#include <string.h>

typedef uint8_t avo_unit; /* the only value is 0 */

/* Stands at the start of a function that can call itself. */
#define AVO_ENTER(name, where)                                                                \
    do {                                                                                      \
        if (__builtin_expect((uintptr_t)__builtin_frame_address(0) < avo_stack_limit, 0))     \
            avo_stack_overflow(name, where);                                                  \
    } while (0)

/* --- Places ------------------------------------------------------------------------------------ */

/* The value slot of type T at a byte offset of an object. Offsets come from the layout of the compiler. */
#define AVO_AT(T, object, offset) (*(T *)(void *)((char *)(object) + (offset)))
#define AVO_TAG(object) (((const avo_tagged *)(object))->tag)
#define AVO_LENGTH(T, object) ((int64_t)((const T *)(object))->length)

/* A static object, which is never counted or changed. `bytes` is the size of the whole object. */
#define AVO_STATIC_STR(name, bytes, text) \
    static avo_str name = {{1, AVO_T_STR, (uint32_t)AVO_C_STR | AVO_F_IMMORTAL}, bytes, bytes, (const uint8_t *)(text)}
#define AVO_STATIC_TAGGED(name, kind, bytes, tag) \
    static union { avo_tagged object; uint64_t space[(bytes) / 8]; } name = {{{1, kind, (uint32_t)AVO_C_TAGGED | AVO_F_IMMORTAL}, tag}}
#define AVO_STATIC_CLOSURE(name, kind, function) \
    static avo_closure name = {{1, kind, (uint32_t)AVO_C_CLOSURE | AVO_F_IMMORTAL}, (avo_code)(function), 0, NULL}

static inline void *avo_list_at(const void *list, int64_t index, uint64_t stride, const char *where) {
    const avo_list *l = list;
    if ((uint64_t)index >= l->length) avo_index_trap(index, l->length, where);
    return (char *)l->data + (uint64_t)index * stride;
}

static inline void *avo_list_at_unsigned(const void *list, uint64_t index, uint64_t stride, const char *where) {
    const avo_list *l = list;
    if (index >= l->length) avo_index_trap_unsigned(index, l->length, where);
    return (char *)l->data + index * stride;
}

/* Stores a counted value and gives up the one that was there. */
static inline void avo_store(void *slot, void *value) {
    void *old = *(void **)slot;
    *(void **)slot = value;
    avo_drop(old);
}

/* --- Integers ----------------------------------------------------------------------------------- */

#define AVO_NO_FIT(type) "Integer overflow: the value does not fit in '" type "'."

/* A shift count that is below the width of the shifted type. */
static inline uint32_t avo_shift_count(int64_t count, const char *count_type, uint32_t width, const char *type, const char *where) {
    if (count < 0 || count >= (int64_t)width) avo_shift_trap(count, count_type, width, type, where);
    return (uint32_t)count;
}

static inline uint32_t avo_shift_count_unsigned(uint64_t count, const char *count_type, uint32_t width, const char *type, const char *where) {
    if (count >= width) avo_shift_trap_unsigned(count, count_type, width, type, where);
    return (uint32_t)count;
}

#define AVO_INT_COMMON(name, T, U)                                                                   \
    static inline T avo_add_##name(T a, T b, const char *where) {                                    \
        T r;                                                                                         \
        if (__builtin_add_overflow(a, b, &r)) avo_trap("E3021", AVO_NO_FIT(#name), where);           \
        return r;                                                                                    \
    }                                                                                                \
    static inline T avo_mul_##name(T a, T b, const char *where) {                                    \
        T r;                                                                                         \
        if (__builtin_mul_overflow(a, b, &r)) avo_trap("E3021", AVO_NO_FIT(#name), where);           \
        return r;                                                                                    \
    }                                                                                                \
    static inline T avo_shl_##name(T a, uint32_t count) { return (T)((U)a << count); }               \
    static inline T avo_shr_##name(T a, uint32_t count) { return (T)(a >> count); }                  \
    static inline T avo_min_##name(T a, T b) { return a <= b ? a : b; }                              \
    static inline T avo_max_##name(T a, T b) { return a >= b ? a : b; }

#define AVO_SIGNED(name, T, U, MIN)                                                                  \
    AVO_INT_COMMON(name, T, U)                                                                       \
    static inline T avo_sub_##name(T a, T b, const char *where) {                                    \
        T r;                                                                                         \
        if (__builtin_sub_overflow(a, b, &r)) avo_trap("E3021", AVO_NO_FIT(#name), where);           \
        return r;                                                                                    \
    }                                                                                                \
    static inline T avo_div_##name(T a, T b, const char *where) {                                    \
        if (b == 0) avo_trap("E3020", "Integer division by zero.", where);                           \
        if (b == -1 && a == MIN) avo_trap("E3021", "Integer overflow: division of minimum '" #name "' by -1.", where); \
        return (T)(a / b);                                                                           \
    }                                                                                                \
    static inline T avo_rem_##name(T a, T b, const char *where) {                                    \
        if (b == 0) avo_trap("E3020", "Integer remainder by zero.", where);                          \
        return (T)(b == -1 ? 0 : a % b);                                                             \
    }                                                                                                \
    static inline T avo_neg_##name(T a, const char *where) {                                         \
        if (a == MIN) avo_trap("E3021", "Integer overflow: cannot negate minimum '" #name "'.", where); \
        return (T)-a;                                                                                \
    }                                                                                                \
    static inline T avo_abs_##name(T a, const char *where) { return a < 0 ? avo_neg_##name(a, where) : a; } \
    static inline T avo_clamp_##name(T a, T low, T high, const char *where) {                        \
        if (low > high) avo_clamp_trap(low, high, #name, where);                                     \
        return a < low ? low : a > high ? high : a;                                                  \
    }                                                                                                \
    static inline T avo_##name##_from_i64(int64_t v, const char *where) {                            \
        T r;                                                                                         \
        if (__builtin_add_overflow(v, INT64_C(0), &r)) avo_trap("E3021", AVO_NO_FIT(#name), where);  \
        return r;                                                                                    \
    }                                                                                                \
    static inline T avo_##name##_from_u64(uint64_t v, const char *where) {                           \
        T r;                                                                                         \
        if (__builtin_add_overflow(v, UINT64_C(0), &r)) avo_trap("E3021", AVO_NO_FIT(#name), where); \
        return r;                                                                                    \
    }

#define AVO_UNSIGNED(name, T, U)                                                                     \
    AVO_INT_COMMON(name, T, U)                                                                       \
    static inline T avo_sub_##name(T a, T b, const char *where) {                                    \
        if (a < b) avo_trap("E3021", "Integer overflow: unsigned underflow in '" #name "'.", where); \
        return (T)(a - b);                                                                           \
    }                                                                                                \
    static inline T avo_div_##name(T a, T b, const char *where) {                                    \
        if (b == 0) avo_trap("E3020", "Integer division by zero.", where);                           \
        return (T)(a / b);                                                                           \
    }                                                                                                \
    static inline T avo_rem_##name(T a, T b, const char *where) {                                    \
        if (b == 0) avo_trap("E3020", "Integer remainder by zero.", where);                          \
        return (T)(a % b);                                                                           \
    }                                                                                                \
    static inline T avo_clamp_##name(T a, T low, T high, const char *where) {                        \
        if (low > high) avo_clamp_trap_unsigned(low, high, #name, where);                            \
        return a < low ? low : a > high ? high : a;                                                  \
    }                                                                                                \
    static inline T avo_##name##_from_i64(int64_t v, const char *where) {                            \
        T r;                                                                                         \
        if (v < 0) avo_trap("E3021", "Integer overflow: negative value does not fit in '" #name "'.", where); \
        if (__builtin_add_overflow(v, INT64_C(0), &r)) avo_trap("E3021", AVO_NO_FIT(#name), where);  \
        return r;                                                                                    \
    }                                                                                                \
    static inline T avo_##name##_from_u64(uint64_t v, const char *where) {                           \
        T r;                                                                                         \
        if (__builtin_add_overflow(v, UINT64_C(0), &r)) avo_trap("E3021", AVO_NO_FIT(#name), where); \
        return r;                                                                                    \
    }

AVO_SIGNED(i8, int8_t, uint32_t, INT8_MIN)
AVO_SIGNED(i16, int16_t, uint32_t, INT16_MIN)
AVO_SIGNED(i32, int32_t, uint32_t, INT32_MIN)
AVO_SIGNED(i64, int64_t, uint64_t, INT64_MIN)
AVO_UNSIGNED(u8, uint8_t, uint32_t)
AVO_UNSIGNED(u16, uint16_t, uint32_t)
AVO_UNSIGNED(u32, uint32_t, uint32_t)
AVO_UNSIGNED(u64, uint64_t, uint64_t)

/* --- Floats --------------------------------------------------------------------------------------- */

static inline double avo_f64_bits(uint64_t bits) {
    double v;
    memcpy(&v, &bits, sizeof(v));
    return v;
}

static inline float avo_f32_bits(uint32_t bits) {
    float v;
    memcpy(&v, &bits, sizeof(v));
    return v;
}

/* The integer part, moved into the range of i64. NaN becomes 0. */
static inline int64_t avo_i64_saturated(double v) {
    if (v != v) return 0;
    if (v >= 0x1p63) return INT64_MAX;
    if (v <= -0x1p63) return INT64_MIN;
    return (int64_t)v;
}

static inline uint64_t avo_u64_from_f64(double v, const char *where) {
    if (!(v >= 0 && v < 0x1p64)) avo_trap("E3021", AVO_NO_FIT("u64"), where);
    return (uint64_t)v;
}

/* NaN wins over numbers, and -0.0 is smaller than 0.0. */
#define AVO_FLOAT(name, T)                                                                           \
    static inline T avo_min_##name(T a, T b) {                                                       \
        if (a != a) return a;                                                                        \
        if (b != b) return b;                                                                        \
        if (a == 0 && b == 0) return (T)-0.0;                                                        \
        return a <= b ? a : b;                                                                       \
    }                                                                                                \
    static inline T avo_max_##name(T a, T b) {                                                       \
        if (a != a) return a;                                                                        \
        if (b != b) return b;                                                                        \
        if (a == 0 && b == 0) return 0;                                                              \
        return a >= b ? a : b;                                                                       \
    }                                                                                                \
    static inline T avo_clamp_##name(T a, T low, T high, const char *where) {                        \
        if (!(low <= high)) avo_clamp_trap_float((double)low, (double)high, #name, where);           \
        return a < low ? low : a > high ? high : a;                                                  \
    }
AVO_FLOAT(f32, float)
AVO_FLOAT(f64, double)

#endif
