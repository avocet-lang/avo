/* Release of values through their descriptors (RFC-0004). */
#include "avo_rt.h"

static const avo_desc *desc_of(const avo_obj *o) {
    if (o->kind >= avo_rt_desc_count) avo_internal_error("an object has no descriptor");
    const avo_desc *d = &avo_rt_descs[o->kind];
    if (d->cls != avo_class_of(o)) avo_internal_error("an object does not match its descriptor");
    return d;
}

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

static avo_obj *give_up_fields(const avo_desc *d, uint32_t from, uint32_t to, const void *base, avo_obj *work) {
    for (uint32_t i = from; i < to; i++) {
        const avo_field *f = &d->fields[i];
        if (avo_rt_descs[f->desc].slot == AVO_S_OBJ) work = give_up(*(avo_obj *const *)(const void *)((const char *)base + f->offset), work);
    }
    return work;
}

static avo_obj *give_up_children(avo_obj *o, const avo_desc *d, avo_obj *work) {
    if (!d->counted) return work;
    switch (avo_class_of(o)) {
    case AVO_C_RECORD:
        return give_up_fields(d, 0, d->field_count, o, work);
    case AVO_C_TAGGED: {
        uint32_t tag = ((avo_tagged *)o)->tag;
        if (tag >= d->variant_count) avo_internal_error("a value has an unknown variant");
        return give_up_fields(d, d->variants[tag], d->variants[tag + 1], o, work);
    }
    case AVO_C_LIST: {
        const avo_list *l = (const avo_list *)o;
        avo_obj *const *items = l->data;
        for (uint64_t i = 0; i < l->length; i++) work = give_up(items[i], work);
        return work;
    }
    case AVO_C_MAP: {
        const avo_map *m = (const avo_map *)o;
        const char *entry = m->entries;
        for (uint64_t i = 0; i < m->length; i++, entry += d->size) work = give_up_fields(d, 0, d->field_count, entry, work);
        return work;
    }
    case AVO_C_CLOSURE:
        return give_up_fields(d, 0, d->field_count, ((avo_closure *)o)->captures, work);
    case AVO_C_STR:
        break;
    }
    return work;
}

void avo_drop(void *object) {
    avo_obj *work = give_up(object, NULL);
    while (work) {
        avo_obj *o = work;
        work = (avo_obj *)(uintptr_t)o->rc;
        work = give_up_children(o, desc_of(o), work);
        avo_obj_free(o);
    }
}
