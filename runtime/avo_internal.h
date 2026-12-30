/* Shared by the runtime sources, not by generated code. */
#ifndef AVO_INTERNAL_H
#define AVO_INTERNAL_H

#include "avo_rt.h"

#include <string.h>

/* Reports exhausted memory or an unrepresentable size and exits with AVO_EXIT_TRAP. */
_Noreturn void avo_out_of_memory(uint64_t count, uint64_t size);

void avo_sb_bytes(avo_sb *b, const void *bytes, uint64_t count);

/* Bytes of a value slot, by avo_slot. */
extern const uint8_t avo_slot_size[];

static inline const avo_desc *avo_desc_of(const avo_obj *o) {
    if (o->kind >= avo_rt_desc_count) avo_internal_error("an object has no descriptor");
    const avo_desc *d = &avo_rt_descs[o->kind];
    if (d->cls != avo_class_of(o)) avo_internal_error("an object does not match its descriptor");
    return d;
}

static inline avo_obj *avo_slot_obj(const void *slot) { return *(avo_obj *const *)slot; }

/* Copies a value into an empty slot and shares it. */
static inline void avo_slot_copy(uint32_t desc, void *to, const void *from) {
    uint8_t slot = avo_rt_descs[desc].slot;
    memcpy(to, from, avo_slot_size[slot]);
    if (slot == AVO_S_OBJ) avo_dup(avo_slot_obj(from));
}

static inline void avo_slot_drop(uint32_t desc, const void *slot) {
    if (avo_rt_descs[desc].slot == AVO_S_OBJ) avo_drop(avo_slot_obj(slot));
}

static inline avo_pool_slot *avo_pool_slot_at(const avo_pool *p, const avo_desc *d, uint64_t index) {
    return (avo_pool_slot *)(void *)((char *)p->slots + index * d->size);
}

/* The generation of a live slot is never 0. */
static inline bool avo_pool_is_live(const avo_pool_slot *s, uint64_t index) { return s->next == index && s->generation != 0; }

/* Allocates a buffer for a new object. On failure the object does not outlive the call. */
void *avo_object_buffer(void *object, uint64_t count, uint64_t size);

/* A new map with the same bytes, whose values are not shared yet. */
avo_map *avo_map_copy(const avo_map *m, const avo_desc *d);

/* An owned Some with a shared value from a slot, or none for NULL. */
avo_tagged *avo_some_shared(uint32_t kind, uint32_t desc, const void *slot);

#endif
