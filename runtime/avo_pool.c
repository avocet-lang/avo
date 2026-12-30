/* Pools and their ids (RFC-0005). A pool that is changed belongs to the caller alone. */
#include "avo_internal.h"

#define LAST_GENERATION UINT32_MAX

#ifdef AVO_RT_TEST
uint64_t avo_test_next_pool_id = 1;
uint64_t avo_test_pool_slots = AVO_POOL_MAX_SLOTS;
#define next_pool_id avo_test_next_pool_id
#define MAX_SLOTS avo_test_pool_slots
#else
static uint64_t next_pool_id = 1;
#define MAX_SLOTS AVO_POOL_MAX_SLOTS
#endif

static void *value_of(avo_pool_slot *s, const avo_desc *d) { return (char *)s + d->fields[0].offset; }

/* The live slot that `id` names, or NULL. */
static avo_pool_slot *find(const avo_pool *p, const avo_desc *d, avo_id id) {
    if (id.pool_id != p->pool_id || id.index >= p->used) return NULL;
    avo_pool_slot *s = avo_pool_slot_at(p, d, id.index);
    return avo_pool_is_live(s, id.index) && s->generation == id.generation ? s : NULL;
}

/* Gives up the slot after its value has been moved out. Its next user gets a new generation, or there is none. */
static void vacate(avo_pool *p, avo_pool_slot *s, uint32_t index) {
    p->length--;
    if (s->generation == LAST_GENERATION) {
        s->generation = 0;
        return;
    }
    s->generation++;
    /* Any value but `index` marks a slot that is not live; the end of the list is known from `vacant`. */
    s->next = p->vacant ? p->first_vacant : ~index;
    p->first_vacant = index;
    p->vacant++;
}

avo_pool *avo_pool_new(uint32_t kind, int64_t capacity, const char *where) {
    if (next_pool_id == 0) {
        avo_trap("E3026", capacity == AVO_POOL_DEFAULT ? "kind=pool_identity_exhausted operation=Pool.new"
                                                       : "kind=pool_identity_exhausted operation=Pool.with_capacity", where);
    }
    uint64_t slots = capacity > 0 ? (uint64_t)capacity : 0;
    avo_pool *p = avo_obj_new(kind, AVO_C_POOL, sizeof(avo_pool));
    p->slots = avo_object_buffer(p, slots, avo_rt_descs[kind].size);
    p->capacity = slots;
    p->pool_id = next_pool_id++; /* becomes 0 after the last identity */
    return p;
}

avo_id avo_pool_insert(avo_pool *p, const void *value, const char *where) {
    const avo_desc *d = avo_desc_of(&p->h);
    uint32_t index;
    avo_pool_slot *s;
    if (p->vacant) {
        index = p->first_vacant;
        s = avo_pool_slot_at(p, d, index);
        p->first_vacant = s->next;
        p->vacant--;
    } else {
        if (p->used >= MAX_SLOTS) avo_trap("E3026", "kind=pool_slot_identity_exhausted operation=Pool.insert", where);
        if (p->used == p->capacity) {
            uint64_t grown = p->capacity < 4 ? 4 : p->capacity * 2;
            p->slots = avo_mem_grow(p->slots, p->capacity, grown, d->size);
            p->capacity = grown;
        }
        index = (uint32_t)p->used;
        s = avo_pool_slot_at(p, d, index);
        s->generation = 1;
        p->used++;
    }
    s->next = index;
    memcpy(value_of(s, d), value, avo_slot_size[avo_rt_descs[d->fields[0].desc].slot]);
    p->length++;
    return (avo_id){p->pool_id, index, s->generation};
}

bool avo_pool_contains(const avo_pool *p, avo_id id) { return find(p, avo_desc_of(&p->h), id) != NULL; }

avo_tagged *avo_pool_get(const avo_pool *p, avo_id id, uint32_t opt) {
    const avo_desc *d = avo_desc_of(&p->h);
    avo_pool_slot *s = find(p, d, id);
    return avo_some_shared(opt, d->fields[0].desc, s ? value_of(s, d) : NULL);
}

bool avo_pool_set(avo_pool *p, avo_id id, const void *value) {
    const avo_desc *d = avo_desc_of(&p->h);
    uint32_t element = d->fields[0].desc;
    avo_pool_slot *s = find(p, d, id);
    if (!s) {
        avo_slot_drop(element, value);
        return false;
    }
    uint64_t previous[2];
    size_t size = avo_slot_size[avo_rt_descs[element].slot];
    memcpy(previous, value_of(s, d), size);
    memcpy(value_of(s, d), value, size);
    avo_slot_drop(element, previous);
    return true;
}

avo_tagged *avo_pool_remove(avo_pool *p, avo_id id, uint32_t opt) {
    const avo_desc *d = avo_desc_of(&p->h);
    avo_pool_slot *s = find(p, d, id);
    if (!s) return avo_none(opt);
    avo_tagged *value = avo_some(opt, value_of(s, d)); /* moved, so its count stays */
    vacate(p, s, id.index);
    return value;
}

void avo_pool_clear(avo_pool *p) {
    const avo_desc *d = avo_desc_of(&p->h);
    for (uint64_t i = 0; p->length && i < p->used; i++) {
        avo_pool_slot *s = avo_pool_slot_at(p, d, (uint32_t)i);
        if (!avo_pool_is_live(s, (uint32_t)i)) continue;
        vacate(p, s, (uint32_t)i);
        avo_slot_drop(d->fields[0].desc, value_of(s, d));
    }
}
