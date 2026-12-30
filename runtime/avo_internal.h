/* Shared by the runtime sources, not by generated code. */
#ifndef AVO_INTERNAL_H
#define AVO_INTERNAL_H

#include "avo_rt.h"

#include <string.h>

/* Reports exhausted memory or an unrepresentable size and exits with AVO_EXIT_TRAP. */
_Noreturn void avo_out_of_memory(uint64_t count, uint64_t size);

void avo_sb_bytes(avo_sb *b, const void *bytes, uint64_t count);
void avo_sb_drop(avo_sb *b);

/* The shortest digits that name the value, with an exponent if it is far from 1; `null` if it is not finite. `single` asks
   for the digits that name it as f32. */
void avo_sb_json_float(avo_sb *b, double value, bool single);

/* Writes a character as UTF-8 unless `out` is NULL, and returns the number of its bytes. */
uint64_t avo_put_char(uint8_t *out, uint32_t c);

/* A string of bytes in which U+FFFD replaces what is not UTF-8. */
avo_str *avo_lossy_str(const uint8_t *bytes, uint64_t length);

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

/* The field of the variant `tag` of a tagged type, or NULL if the variant holds nothing. */
static inline const avo_field *avo_payload(uint32_t kind, uint32_t tag) {
    const avo_desc *d = &avo_rt_descs[kind];
    return d->variants[tag] == d->variants[tag + 1] ? NULL : &d->fields[d->variants[tag]];
}

/* An owned value of a tagged type whose payload is moved in from a slot; NULL for `()`. */
avo_tagged *avo_result(uint32_t kind, uint32_t tag, const void *value);

/* An owned Some with a shared value from a slot, or none for NULL. */
avo_tagged *avo_some_shared(uint32_t kind, uint32_t desc, const void *slot);

#endif
