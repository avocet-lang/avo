/* Counting, copying and comparing values through their descriptors (RFC-0004, docs/design/rc-cow.md). */
#include "avo_internal.h"

const uint8_t avo_slot_size[] = {0, 1, 1, 1, 2, 4, 8, 1, 2, 4, 8, 4, 8, 16, 8, 8};

/* --- Visiting the references of an object ------------------------------------------------------- */

typedef enum visit { SHARE, GIVE_UP } visit;

/* Gives up the reference in one slot. An object that loses its last reference joins the work list. Its count is
   not needed any more, so the list is linked through `rc` and needs no memory. */
static avo_obj *give_up(avo_obj *o, avo_obj *work) {
    if (!o || (o->flags & AVO_F_IMMORTAL)) return work;
    if (o->flags & AVO_F_DEAD) avo_internal_error("a value was released twice");
    if (--o->rc != 0) return work;
    o->flags |= AVO_F_DEAD;
    o->rc = (uint64_t)(uintptr_t)work;
    return o;
}

static inline avo_obj *visit_slot(visit action, avo_obj *o, avo_obj *work) {
    if (action == GIVE_UP) return give_up(o, work);
    avo_dup(o);
    return work;
}

static inline avo_obj *visit_fields(visit action, const avo_desc *d, uint32_t from, uint32_t to, const void *base, avo_obj *work) {
    for (uint32_t i = from; i < to; i++) {
        const avo_field *f = &d->fields[i];
        if (avo_rt_descs[f->desc].slot == AVO_S_OBJ) work = visit_slot(action, avo_slot_obj((const char *)base + f->offset), work);
    }
    return work;
}

static uint32_t variant_of(const avo_obj *o, const avo_desc *d) {
    uint32_t tag = ((const avo_tagged *)o)->tag;
    if (tag >= d->variant_count) avo_internal_error("a value has an unknown variant");
    return tag;
}

static inline avo_obj *visit_children(visit action, const avo_obj *o, const avo_desc *d, avo_obj *work) {
    if (!d->counted) return work;
    switch (avo_class_of(o)) {
    case AVO_C_RECORD:
        return visit_fields(action, d, 0, d->field_count, o, work);
    case AVO_C_TAGGED: {
        uint32_t v = variant_of(o, d);
        return visit_fields(action, d, d->variants[v], d->variants[v + 1], o, work);
    }
    case AVO_C_LIST: {
        const avo_list *l = (const avo_list *)o;
        avo_obj *const *items = l->data;
        for (uint64_t i = 0; i < l->length; i++) work = visit_slot(action, items[i], work);
        return work;
    }
    case AVO_C_MAP: {
        const avo_map *m = (const avo_map *)o;
        const char *entry = m->entries;
        for (uint64_t i = 0; i < m->length; i++, entry += d->size) work = visit_fields(action, d, 0, d->field_count, entry, work);
        return work;
    }
    case AVO_C_CLOSURE:
        return visit_fields(action, d, 0, d->field_count, ((const avo_closure *)o)->captures, work);
    case AVO_C_POOL: {
        const avo_pool *p = (const avo_pool *)o;
        for (uint64_t i = 0; i < p->used; i++) {
            const avo_pool_slot *s = avo_pool_slot_at(p, d, i);
            if (avo_pool_is_live(s, i)) work = visit_fields(action, d, 0, 1, s, work);
        }
        return work;
    }
    case AVO_C_STR:
        break;
    }
    return work;
}

/* --- Release ------------------------------------------------------------------------------------ */

void avo_drop(void *object) {
    avo_obj *work = give_up(object, NULL);
    while (work) {
        avo_obj *o = work;
        work = (avo_obj *)(uintptr_t)o->rc;
        work = visit_children(GIVE_UP, o, avo_desc_of(o), work);
        avo_obj_free(o);
    }
}

/* --- Copy --------------------------------------------------------------------------------------- */

void *avo_clone(const void *object) {
    const avo_obj *o = object;
    const avo_desc *d = avo_desc_of(o);
    avo_obj *copy = NULL;
    switch (avo_class_of(o)) {
    case AVO_C_RECORD:
    case AVO_C_TAGGED:
        copy = avo_obj_new(o->kind, avo_class_of(o), d->size);
        memcpy(copy + 1, o + 1, d->size - sizeof(avo_obj));
        break;
    case AVO_C_LIST: {
        const avo_list *l = object;
        avo_list *c = avo_list_new(o->kind, l->length, d->size);
        if (l->length) memcpy(c->data, l->data, (size_t)(l->length * d->size));
        c->length = l->length;
        copy = &c->h;
        break;
    }
    case AVO_C_MAP: {
        copy = &avo_map_copy(object, d)->h;
        break;
    }
    case AVO_C_CLOSURE: {
        const avo_closure *c = object;
        avo_closure *n = avo_closure_new(o->kind, c->code, c->capture_count, d->size);
        if (d->size) memcpy(n->captures, c->captures, d->size);
        copy = &n->h;
        break;
    }
    case AVO_C_POOL: {
        const avo_pool *p = object;
        avo_pool *n = avo_obj_new(o->kind, AVO_C_POOL, sizeof(avo_pool));
        n->slots = avo_object_buffer(n, p->used, d->size);
        if (p->used) memcpy(n->slots, p->slots, (size_t)(p->used * d->size));
        n->pool_id = p->pool_id;
        n->length = p->length;
        n->used = n->capacity = p->used;
        n->vacant = p->vacant;
        n->first_vacant = p->first_vacant;
        copy = &n->h;
        break;
    }
    case AVO_C_STR:
        /* Strings never change, so nobody needs a copy of one. */
        avo_internal_error("a string was copied");
    }
    visit_children(SHARE, copy, d, NULL);
    return copy;
}

/* --- Equality ------------------------------------------------------------------------------------- */

typedef struct pair {
    const avo_obj *a, *b;
} pair;

/* Pairs of objects that still have to be compared. Starts on the stack and moves to the heap when it grows. */
typedef struct pairs {
    pair *items;
    uint64_t length, capacity;
    pair first[32];
} pairs;

static void pairs_push(pairs *p, const avo_obj *a, const avo_obj *b) {
    if (p->length == p->capacity) {
        uint64_t capacity = p->capacity * 2;
        if (p->items == p->first) {
            pair *heap = avo_mem_alloc(capacity, sizeof(pair));
            memcpy(heap, p->first, sizeof(p->first));
            p->items = heap;
        } else {
            p->items = avo_mem_grow(p->items, p->capacity, capacity, sizeof(pair));
        }
        p->capacity = capacity;
    }
    p->items[p->length++] = (pair){a, b};
}

/* Compares two slots, or adds them to `p` if they hold objects with parts. */
static bool slots_equal(uint32_t desc, const void *a, const void *b, pairs *p) {
    const avo_desc *d = &avo_rt_descs[desc];
    switch (d->slot) {
    case AVO_S_UNIT:
        return true;
    case AVO_S_F32:
        return *(const float *)a == *(const float *)b;
    case AVO_S_F64:
        return *(const double *)a == *(const double *)b;
    case AVO_S_OBJ:
        if (d->cls == AVO_C_STR) return avo_str_equal((const avo_str *)avo_slot_obj(a), (const avo_str *)avo_slot_obj(b));
        pairs_push(p, avo_slot_obj(a), avo_slot_obj(b));
        return true;
    default:
        return memcmp(a, b, avo_slot_size[d->slot]) == 0;
    }
}

static bool fields_equal(const avo_desc *d, uint32_t from, uint32_t to, const void *a, const void *b, pairs *p) {
    for (uint32_t i = from; i < to; i++) {
        const avo_field *f = &d->fields[i];
        if (!slots_equal(f->desc, (const char *)a + f->offset, (const char *)b + f->offset, p)) return false;
    }
    return true;
}

static bool objects_equal(const avo_obj *a, const avo_obj *b, pairs *p) {
    const avo_desc *d = avo_desc_of(a);
    switch (avo_class_of(a)) {
    case AVO_C_RECORD:
        return fields_equal(d, 0, d->field_count, a, b, p);
    case AVO_C_TAGGED: {
        uint32_t v = variant_of(a, d);
        return v == variant_of(b, d) && fields_equal(d, d->variants[v], d->variants[v + 1], a, b, p);
    }
    case AVO_C_LIST: {
        const avo_list *x = (const avo_list *)a, *y = (const avo_list *)b;
        if (x->length != y->length) return false;
        const char *at = x->data, *bt = y->data;
        for (uint64_t i = 0; i < x->length; i++, at += d->size, bt += d->size)
            if (!slots_equal(d->fields[0].desc, at, bt, p)) return false;
        return true;
    }
    case AVO_C_MAP: {
        const avo_map *x = (const avo_map *)a, *y = (const avo_map *)b;
        if (x->length != y->length) return false;
        const char *entry = x->entries;
        for (uint64_t i = 0; i < x->length; i++, entry += d->size) {
            const void *other = avo_map_find(y, entry + d->fields[0].offset);
            if (!other || !slots_equal(d->fields[1].desc, entry + d->fields[1].offset, other, p)) return false;
        }
        return true;
    }
    case AVO_C_CLOSURE:
    case AVO_C_POOL:
    case AVO_C_STR:
        break;
    }
    avo_internal_error("values without equality were compared");
}

bool avo_equal(uint32_t desc, const void *a, const void *b) {
    pairs p;
    p.items = p.first;
    p.length = 0;
    p.capacity = sizeof(p.first) / sizeof(p.first[0]);
    bool equal = slots_equal(desc, a, b, &p);
    while (equal && p.length) {
        pair next = p.items[--p.length];
        equal = objects_equal(next.a, next.b, &p);
    }
    if (p.items != p.first) avo_mem_free(p.items);
    return equal;
}

/* --- Tagged values -------------------------------------------------------------------------------- */

avo_tagged *avo_none(uint32_t kind) { return avo_obj_new(kind, AVO_C_TAGGED, avo_rt_descs[kind].size); }

avo_tagged *avo_some(uint32_t kind, const void *value) {
    const avo_desc *d = &avo_rt_descs[kind];
    const avo_field *f = &d->fields[d->variants[AVO_SOME]];
    avo_tagged *t = avo_obj_new(kind, AVO_C_TAGGED, d->size);
    t->tag = AVO_SOME;
    memcpy((char *)t + f->offset, value, avo_slot_size[avo_rt_descs[f->desc].slot]);
    return t;
}

avo_tagged *avo_some_shared(uint32_t kind, uint32_t desc, const void *slot) {
    if (!slot) return avo_none(kind);
    avo_tagged *t = avo_some(kind, slot);
    if (avo_rt_descs[desc].slot == AVO_S_OBJ) avo_dup(avo_slot_obj(slot));
    return t;
}
