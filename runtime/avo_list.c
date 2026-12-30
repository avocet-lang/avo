/* Lists. All elements have the size of one value slot, so a list of any type is an array of slots. */
#include "avo_internal.h"

#include <inttypes.h>
#include <stdio.h>

static const avo_desc *element_of(const avo_desc *d) { return &avo_rt_descs[d->fields[0].desc]; }
static char *slot_at(const avo_list *l, uint32_t stride, uint64_t i) { return (char *)l->data + i * stride; }

/* Adds `count` neighbouring slots and shares their values. The list has room for them. */
static void append_shared(avo_list *to, const avo_desc *d, const char *from, uint64_t count) {
    if (count == 0) return;
    char *at = slot_at(to, d->size, to->length);
    memcpy(at, from, (size_t)(count * d->size));
    if (d->counted) for (uint64_t i = 0; i < count; i++) avo_dup(((void **)(void *)at)[i]);
    to->length += count;
}

void avo_index_trap(int64_t index, uint64_t length, const char *where) {
    char message[96];
    snprintf(message, sizeof(message), "index_out_of_bounds index=%" PRId64 " len=%" PRIu64, index, length);
    avo_trap("E3023", message, where);
}

void avo_index_trap_unsigned(uint64_t index, uint64_t length, const char *where) {
    char message[96];
    snprintf(message, sizeof(message), "index_out_of_bounds index=%" PRIu64 " len=%" PRIu64, index, length);
    avo_trap("E3023", message, where);
}

/* --- Changing one list ---------------------------------------------------------------------------- */

void avo_list_push(avo_list *l, const void *value) {
    uint32_t stride = avo_desc_of(&l->h)->size;
    avo_list_reserve(l, 1, stride);
    memcpy(slot_at(l, stride, l->length), value, stride);
    l->length++;
}

void avo_list_insert(avo_list *l, int64_t index, const void *value, const char *where) {
    uint32_t stride = avo_desc_of(&l->h)->size;
    if (index < 0 || (uint64_t)index > l->length) avo_index_trap(index, l->length, where);
    avo_list_reserve(l, 1, stride);
    char *at = slot_at(l, stride, (uint64_t)index);
    memmove(at + stride, at, (size_t)((l->length - (uint64_t)index) * stride));
    memcpy(at, value, stride);
    l->length++;
}

avo_tagged *avo_list_pop(avo_list *l, uint32_t opt) { return avo_list_remove(l, (int64_t)l->length - 1, opt); }

avo_tagged *avo_list_remove(avo_list *l, int64_t index, uint32_t opt) {
    if (index < 0 || (uint64_t)index >= l->length) return avo_none(opt);
    uint32_t stride = avo_desc_of(&l->h)->size;
    char *at = slot_at(l, stride, (uint64_t)index);
    avo_tagged *removed = avo_some(opt, at);
    memmove(at, at + stride, (size_t)((l->length - (uint64_t)index - 1) * stride));
    l->length--;
    return removed;
}

void avo_list_clear(avo_list *l) {
    const avo_desc *d = avo_desc_of(&l->h);
    uint64_t length = l->length;
    l->length = 0;
    if (d->counted) for (uint64_t i = 0; i < length; i++) avo_drop(((void **)l->data)[i]);
}

/* --- Reading ---------------------------------------------------------------------------------------- */

avo_tagged *avo_list_get(const avo_list *l, int64_t index, uint32_t opt) {
    const avo_desc *d = avo_desc_of(&l->h);
    bool inside = index >= 0 && (uint64_t)index < l->length;
    return avo_some_shared(opt, d->fields[0].desc, inside ? slot_at(l, d->size, (uint64_t)index) : NULL);
}

static uint64_t find_value(const avo_list *l, const void *value) {
    const avo_desc *d = avo_desc_of(&l->h);
    for (uint64_t i = 0; i < l->length; i++)
        if (avo_equal(d->fields[0].desc, slot_at(l, d->size, i), value)) return i;
    return UINT64_MAX;
}

bool avo_list_contains(const avo_list *l, const void *value) { return find_value(l, value) != UINT64_MAX; }

avo_tagged *avo_list_index_of(const avo_list *l, const void *value, uint32_t opt) {
    uint64_t i = find_value(l, value);
    return i == UINT64_MAX ? avo_none(opt) : avo_some(opt, &i);
}

/* --- New lists --------------------------------------------------------------------------------------- */

avo_list *avo_list_slice(const avo_list *l, int64_t start, int64_t end) {
    const avo_desc *d = avo_desc_of(&l->h);
    int64_t length = (int64_t)l->length;
    start = start < 0 ? 0 : start > length ? length : start;
    end = end < start ? start : end > length ? length : end;
    avo_list *out = avo_list_new(l->h.kind, (uint64_t)(end - start), d->size);
    append_shared(out, d, slot_at(l, d->size, (uint64_t)start), (uint64_t)(end - start));
    return out;
}

avo_list *avo_list_concat(const avo_list *a, const avo_list *b) {
    const avo_desc *d = avo_desc_of(&a->h);
    avo_list *out = avo_list_new(a->h.kind, a->length + b->length, d->size);
    append_shared(out, d, a->data, a->length);
    append_shared(out, d, b->data, b->length);
    return out;
}

avo_list *avo_list_reversed(const avo_list *l) {
    const avo_desc *d = avo_desc_of(&l->h);
    avo_list *out = avo_list_new(l->h.kind, l->length, d->size);
    for (uint64_t i = l->length; i > 0; i--) append_shared(out, d, slot_at(l, d->size, i - 1), 1);
    return out;
}

avo_list *avo_list_enumerate(const avo_list *l, uint32_t kind) {
    const avo_desc *d = avo_desc_of(&l->h);
    uint32_t pair = avo_rt_descs[kind].fields[0].desc;
    const avo_field *f = avo_rt_descs[pair].fields;
    avo_list *out = avo_list_new(kind, l->length, sizeof(void *));
    for (uint64_t i = 0; i < l->length; i++) {
        char *item = avo_obj_new(pair, AVO_C_RECORD, avo_rt_descs[pair].size);
        ((void **)out->data)[out->length++] = item;
        *(int64_t *)(void *)(item + f[0].offset) = (int64_t)i;
        avo_slot_copy(f[1].desc, item + f[1].offset, slot_at(l, d->size, i));
    }
    return out;
}

avo_str *avo_list_join(const avo_list *l, const avo_str *separator) {
    avo_str *const *parts = l->data;
    uint64_t length = 0;
    for (uint64_t i = 0; i < l->length; i++) {
        uint64_t more = parts[i]->length + (i ? separator->length : 0);
        if (__builtin_add_overflow(length, more, &length)) avo_out_of_memory(l->length, separator->length);
    }
    uint8_t *at;
    avo_str *out = avo_str_uninit(length, &at);
    for (uint64_t i = 0; i < l->length; i++) {
        if (i) {
            memcpy(at, separator->data, (size_t)separator->length);
            at += separator->length;
        }
        memcpy(at, parts[i]->data, (size_t)parts[i]->length);
        at += parts[i]->length;
    }
    return out;
}

/* --- Order -------------------------------------------------------------------------------------------- */

/* IEEE 754 totalOrder: -NaN < -inf < .. < -0 < +0 < .. < inf < NaN. */
static int64_t total_key64(uint64_t bits) { return (int64_t)(bits >> 63 ? bits ^ (UINT64_MAX >> 1) : bits); }
static int32_t total_key32(uint32_t bits) { return (int32_t)(bits >> 31 ? bits ^ (UINT32_MAX >> 1) : bits); }

/* Stable merge sort from the bottom up. `t` has room for `n` elements; the result ends in `a`. */
#define SORT(name, T, LESS)                                                             \
    static void sort_##name(T *a, T *t, uint64_t n) {                                   \
        T *const result = a;                                                            \
        for (uint64_t width = 1; width < n; width *= 2) {                               \
            for (uint64_t left = 0; left < n; left += 2 * width) {                      \
                uint64_t mid = n - left < width ? n : left + width;                     \
                uint64_t right = n - mid < width ? n : mid + width;                     \
                uint64_t i = left, j = mid, out = left;                                 \
                while (i < mid && j < right) {                                          \
                    if (LESS(a[j], a[i])) t[out++] = a[j++];                            \
                    else t[out++] = a[i++];                                             \
                }                                                                       \
                while (i < mid) t[out++] = a[i++];                                      \
                while (j < right) t[out++] = a[j++];                                    \
            }                                                                           \
            T *swap = a;                                                                \
            a = t;                                                                      \
            t = swap;                                                                   \
        }                                                                               \
        if (a != result) memcpy(result, a, (size_t)n * sizeof(T));                      \
    }

#define LESS_NUMBER(x, y) ((x) < (y))
#define LESS_F32(x, y) (total_key32(x) < total_key32(y))
#define LESS_F64(x, y) (total_key64(x) < total_key64(y))
#define LESS_STR(x, y) (avo_str_compare(x, y) < 0)

SORT(i8, int8_t, LESS_NUMBER)
SORT(i16, int16_t, LESS_NUMBER)
SORT(i32, int32_t, LESS_NUMBER)
SORT(i64, int64_t, LESS_NUMBER)
SORT(u8, uint8_t, LESS_NUMBER)
SORT(u16, uint16_t, LESS_NUMBER)
SORT(u32, uint32_t, LESS_NUMBER)
SORT(u64, uint64_t, LESS_NUMBER)
SORT(f32, uint32_t, LESS_F32)
SORT(f64, uint64_t, LESS_F64)
SORT(str, avo_str *, LESS_STR)

avo_list *avo_list_sorted(const avo_list *l) {
    const avo_desc *d = avo_desc_of(&l->h);
    avo_list *out = avo_list_slice(l, 0, (int64_t)l->length);
    uint64_t n = l->length;
    if (n < 2) return out;
    void *a = out->data, *t = avo_mem_alloc(n, d->size);
    switch (element_of(d)->slot) {
    case AVO_S_BOOL:
    case AVO_S_U8: sort_u8(a, t, n); break;
    case AVO_S_U16: sort_u16(a, t, n); break;
    case AVO_S_U32: sort_u32(a, t, n); break;
    case AVO_S_U64: sort_u64(a, t, n); break;
    case AVO_S_I8: sort_i8(a, t, n); break;
    case AVO_S_I16: sort_i16(a, t, n); break;
    case AVO_S_I32: sort_i32(a, t, n); break;
    case AVO_S_I64: sort_i64(a, t, n); break;
    case AVO_S_F32: sort_f32(a, t, n); break;
    case AVO_S_F64: sort_f64(a, t, n); break;
    case AVO_S_OBJ:
        if (element_of(d)->cls == AVO_C_STR) {
            sort_str(a, t, n);
            break;
        }
        /* fall through */
    default: avo_internal_error("a list without an order was sorted");
    }
    avo_mem_free(t);
    return out;
}

#define NUMBER_TYPES(CASE)                                                                                   \
    CASE(AVO_S_I8, int8_t) CASE(AVO_S_I16, int16_t) CASE(AVO_S_I32, int32_t) CASE(AVO_S_I64, int64_t)        \
    CASE(AVO_S_U8, uint8_t) CASE(AVO_S_U16, uint16_t) CASE(AVO_S_U32, uint32_t) CASE(AVO_S_U64, uint64_t)

/* The first smallest or largest element. A NaN is neither smaller nor larger than the best so far. */
static avo_tagged *extreme(const avo_list *l, bool largest, uint32_t opt) {
    const avo_desc *d = avo_desc_of(&l->h);
    if (l->length == 0) return avo_none(opt);
    uint64_t best = 0;
#define EXTREME(slot, T)                                                                     \
    case slot: {                                                                             \
        const T *v = l->data;                                                                \
        for (uint64_t i = 1; i < l->length; i++)                                             \
            if (largest ? v[i] > v[best] : v[i] < v[best]) best = i;                         \
        break;                                                                               \
    }
    switch (element_of(d)->slot) {
        NUMBER_TYPES(EXTREME)
        EXTREME(AVO_S_F32, float)
        EXTREME(AVO_S_F64, double)
    case AVO_S_OBJ:
        if (element_of(d)->cls == AVO_C_STR) {
            avo_str *const *v = l->data;
            for (uint64_t i = 1; i < l->length; i++) {
                int order = avo_str_compare(v[i], v[best]);
                if (largest ? order > 0 : order < 0) best = i;
            }
            break;
        }
        /* fall through */
    default: avo_internal_error("a list without an order was searched");
    }
    return avo_list_get(l, (int64_t)best, opt);
}

avo_tagged *avo_list_min(const avo_list *l, uint32_t opt) { return extreme(l, false, opt); }
avo_tagged *avo_list_max(const avo_list *l, uint32_t opt) { return extreme(l, true, opt); }

void avo_list_sum(const avo_list *l, void *sum, const char *where) {
    const avo_desc *element = element_of(avo_desc_of(&l->h));
    bool overflow = false;
#define SUM(slot, T)                                                                                    \
    case slot: {                                                                                        \
        const T *v = l->data;                                                                           \
        T acc = 0;                                                                                      \
        for (uint64_t i = 0; i < l->length && !overflow; i++) overflow = __builtin_add_overflow(acc, v[i], &acc); \
        *(T *)sum = acc;                                                                                \
        break;                                                                                          \
    }
#define SUM_FLOAT(slot, T)                                                                              \
    case slot: {                                                                                        \
        const T *v = l->data;                                                                           \
        T acc = 0;                                                                                      \
        for (uint64_t i = 0; i < l->length; i++) acc += v[i];                                           \
        *(T *)sum = acc;                                                                                \
        break;                                                                                          \
    }
    switch (element->slot) {
        NUMBER_TYPES(SUM)
        SUM_FLOAT(AVO_S_F32, float)
        SUM_FLOAT(AVO_S_F64, double)
    default: avo_internal_error("a list without numbers was summed");
    }
    if (overflow) {
        char message[80];
        snprintf(message, sizeof(message), "Integer overflow: the value does not fit in '%s'.", element->name);
        avo_trap("E3021", message, where);
    }
}
