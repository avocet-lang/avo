/* Maps with i64, bool and str keys. The entries lie without gaps in insertion order. A hash index behind them holds
   entry numbers plus one, with linear probing; it has twice as many places as there is room for entries, so at least
   half of them are empty. Iteration never looks at the index, which keeps its order independent of the hashes. */
#include "avo_internal.h"

#define MIN_CAPACITY 8u
#define MAX_CAPACITY (UINT64_C(1) << 31) /* entry numbers fit in 32 bits */
#define INDEX_BYTES (2 * sizeof(uint32_t)) /* per entry */

static uint64_t mix(uint64_t x) {
    x ^= x >> 32;
    x *= UINT64_C(0xd6e8feb86659fd93);
    x ^= x >> 32;
    x *= UINT64_C(0xd6e8feb86659fd93);
    return x ^ (x >> 32);
}

static uint64_t hash_bytes(const uint8_t *p, uint64_t n) {
    uint64_t h = n;
    for (; n >= 8; p += 8, n -= 8) {
        uint64_t word;
        memcpy(&word, p, 8);
        h = mix(h ^ word) + UINT64_C(0x9e3779b97f4a7c15);
    }
    uint64_t rest = 0;
    for (uint64_t i = 0; i < n; i++) rest |= (uint64_t)p[i] << (8 * i);
    return mix(h ^ rest);
}

static uint64_t hash_key(uint8_t slot, const void *key) {
    if (slot == AVO_S_OBJ) {
        const avo_str *s = (const avo_str *)avo_slot_obj(key);
        return hash_bytes(s->data, s->length);
    }
    return mix(slot == AVO_S_I64 ? *(const uint64_t *)key : *(const uint8_t *)key);
}

static bool same_key(uint8_t slot, const void *a, const void *b) {
    if (slot == AVO_S_OBJ) return avo_str_equal((const avo_str *)avo_slot_obj(a), (const avo_str *)avo_slot_obj(b));
    return slot == AVO_S_I64 ? *(const uint64_t *)a == *(const uint64_t *)b : *(const uint8_t *)a == *(const uint8_t *)b;
}

static char *entry_at(const avo_map *m, const avo_desc *d, uint64_t i) { return (char *)m->entries + i * d->size; }
static uint64_t entry_hash(const avo_map *m, const avo_desc *d, uint64_t i) { return *(const uint64_t *)(const void *)entry_at(m, d, i); }
static uint32_t *index_of(const avo_map *m, const avo_desc *d) { return (uint32_t *)(void *)entry_at(m, d, m->capacity); }
static uint64_t mask_of(const avo_map *m) { return 2 * m->capacity - 1; }
static uint8_t key_slot(const avo_desc *d) { return avo_rt_descs[d->fields[0].desc].slot; }

/* The place in the index that refers to the key, or UINT64_MAX. */
static uint64_t find_place(const avo_map *m, const avo_desc *d, uint64_t hash, const void *key) {
    if (m->length == 0) return UINT64_MAX;
    const uint32_t *index = index_of(m, d);
    uint64_t mask = mask_of(m);
    uint8_t slot = key_slot(d);
    for (uint64_t at = hash & mask; index[at]; at = (at + 1) & mask) {
        uint64_t i = index[at] - 1;
        if (entry_hash(m, d, i) == hash && same_key(slot, entry_at(m, d, i) + d->fields[0].offset, key)) return at;
    }
    return UINT64_MAX;
}

static void add_to_index(const avo_map *m, const avo_desc *d, uint64_t i) {
    uint32_t *index = index_of(m, d);
    uint64_t mask = mask_of(m), at = entry_hash(m, d, i) & mask;
    while (index[at]) at = (at + 1) & mask;
    index[at] = (uint32_t)(i + 1);
}

static void grow(avo_map *m, const avo_desc *d) {
    uint64_t capacity = m->capacity ? m->capacity * 2 : MIN_CAPACITY;
    if (capacity > MAX_CAPACITY) avo_out_of_memory(capacity, d->size);
    void *old = m->entries;
    void *entries = avo_mem_alloc(capacity, d->size + INDEX_BYTES);
    if (old) memcpy(entries, old, (size_t)(m->length * d->size));
    m->entries = entries;
    m->capacity = capacity;
    for (uint64_t i = 0; i < m->length; i++) add_to_index(m, d, i);
    avo_mem_free(old);
}

avo_map *avo_map_new(uint32_t kind) { return avo_obj_new(kind, AVO_C_MAP, sizeof(avo_map)); }

avo_map *avo_map_copy(const avo_map *m, const avo_desc *d) {
    avo_map *copy = avo_map_new(m->h.kind);
    if (m->length == 0) return copy;
    copy->entries = avo_object_buffer(copy, m->capacity, d->size + INDEX_BYTES);
    copy->capacity = m->capacity;
    copy->length = m->length;
    memcpy(copy->entries, m->entries, (size_t)(m->length * d->size));
    memcpy(index_of(copy, d), index_of(m, d), (size_t)(m->capacity * INDEX_BYTES));
    return copy;
}

void *avo_map_find(const avo_map *m, const void *key) {
    const avo_desc *d = avo_desc_of(&m->h);
    uint64_t at = find_place(m, d, hash_key(key_slot(d), key), key);
    return at == UINT64_MAX ? NULL : entry_at(m, d, index_of(m, d)[at] - 1) + d->fields[1].offset;
}

void *avo_map_at(const avo_map *m, const void *key, const char *where) {
    void *slot = avo_map_find(m, key);
    if (!slot) avo_trap("E3099", "map key not found", where);
    return slot;
}

void avo_map_set(avo_map *m, const void *key, const void *value) {
    const avo_desc *d = avo_desc_of(&m->h);
    const avo_field *k = &d->fields[0], *v = &d->fields[1];
    size_t value_size = avo_slot_size[avo_rt_descs[v->desc].slot];
    uint64_t hash = hash_key(key_slot(d), key);
    uint64_t at = find_place(m, d, hash, key);
    if (at != UINT64_MAX) {
        char *slot = entry_at(m, d, index_of(m, d)[at] - 1) + v->offset;
        uint64_t old[2];
        memcpy(old, slot, value_size);
        memcpy(slot, value, value_size);
        avo_slot_drop(v->desc, old);
        return;
    }
    if (m->length == m->capacity) grow(m, d);
    char *entry = entry_at(m, d, m->length);
    *(uint64_t *)(void *)entry = hash;
    avo_slot_copy(k->desc, entry + k->offset, key);
    memcpy(entry + v->offset, value, value_size);
    add_to_index(m, d, m->length);
    m->length++;
}

avo_tagged *avo_map_get(const avo_map *m, const void *key, uint32_t opt) {
    return avo_some_shared(opt, avo_desc_of(&m->h)->fields[1].desc, avo_map_find(m, key));
}

/* Empties a place and moves later entries of the same run forward, so that searches never cross a hole. */
static void clear_place(const avo_map *m, const avo_desc *d, uint64_t hole) {
    uint32_t *index = index_of(m, d);
    uint64_t mask = mask_of(m);
    for (uint64_t at = (hole + 1) & mask; index[at]; at = (at + 1) & mask) {
        uint64_t home = entry_hash(m, d, index[at] - 1) & mask;
        if (((at - home) & mask) >= ((at - hole) & mask)) {
            index[hole] = index[at];
            hole = at;
        }
    }
    index[hole] = 0;
}

avo_tagged *avo_map_remove(avo_map *m, const void *key, uint32_t opt) {
    const avo_desc *d = avo_desc_of(&m->h);
    uint64_t at = find_place(m, d, hash_key(key_slot(d), key), key);
    if (at == UINT64_MAX) return avo_none(opt);
    uint32_t *index = index_of(m, d);
    uint64_t i = index[at] - 1, last = m->length - 1;
    char *entry = entry_at(m, d, i);
    avo_tagged *removed = avo_some(opt, entry + d->fields[1].offset);
    /* `key` can be the key that this entry owns, so the drop comes last. */
    uint64_t old_key;
    memcpy(&old_key, entry + d->fields[0].offset, avo_slot_size[key_slot(d)]);
    clear_place(m, d, at);
    if (i != last) {
        uint64_t mask = mask_of(m), moved = entry_hash(m, d, last) & mask;
        while (index[moved] != last + 1) moved = (moved + 1) & mask;
        index[moved] = (uint32_t)(i + 1);
        memcpy(entry, entry_at(m, d, last), d->size);
    }
    m->length = last;
    avo_slot_drop(d->fields[0].desc, &old_key);
    return removed;
}

static const void *part_at(const avo_map *m, int64_t at, int part) {
    const avo_desc *d = avo_desc_of(&m->h);
    return entry_at(m, d, (uint64_t)at) + d->fields[part].offset;
}

const void *avo_map_key_at(const avo_map *m, int64_t at) { return part_at(m, at, 0); }
const void *avo_map_value_at(const avo_map *m, int64_t at) { return part_at(m, at, 1); }

avo_list *avo_map_keys(const avo_map *m, uint32_t kind) {
    const avo_desc *d = avo_desc_of(&m->h);
    uint32_t stride = avo_rt_descs[kind].size;
    avo_list *keys = avo_list_new(kind, m->length, stride);
    for (uint64_t i = 0; i < m->length; i++) {
        avo_slot_copy(d->fields[0].desc, (char *)keys->data + i * stride, entry_at(m, d, i) + d->fields[0].offset);
        keys->length++;
    }
    return keys;
}

avo_list *avo_map_enumerate(const avo_map *m, uint32_t kind) {
    const avo_desc *d = avo_desc_of(&m->h);
    uint32_t numbered = avo_rt_descs[kind].fields[0].desc;
    const avo_field *outer = avo_rt_descs[numbered].fields; /* (i64, (K, V)) */
    const avo_field *inner = avo_rt_descs[outer[1].desc].fields;
    avo_list *out = avo_list_new(kind, m->length, sizeof(void *));
    for (uint64_t i = 0; i < m->length; i++) {
        char *item = avo_obj_new(numbered, AVO_C_RECORD, avo_rt_descs[numbered].size);
        ((void **)out->data)[out->length++] = item;
        *(int64_t *)(void *)(item + outer[0].offset) = (int64_t)i;
        char *pair = avo_obj_new(outer[1].desc, AVO_C_RECORD, avo_rt_descs[outer[1].desc].size);
        *(void **)(void *)(item + outer[1].offset) = pair;
        for (int f = 0; f < 2; f++) avo_slot_copy(inner[f].desc, pair + inner[f].offset, entry_at(m, d, i) + d->fields[f].offset);
    }
    return out;
}
