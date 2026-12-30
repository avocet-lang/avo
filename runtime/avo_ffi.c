/* Values that cross to C and back (docs/rfcs/0008-ffi.md). */
#include "avo_internal.h"

/* --- Pins ------------------------------------------------------------------------------------------- */

#define PINS(flags) ((flags) / AVO_PIN)

static void **guarded(const void *guard) {
    const avo_desc *d = avo_desc_of(guard);
    return (void **)(void *)((char *)(uintptr_t)guard + d->fields[0].offset);
}

/* The guard names the object in a slot that is not counted. Its reference ends with the release and not with the guard. */
void *avo_ffi_pin(const void *object, uint32_t kind) {
    avo_obj *o = (avo_obj *)(uintptr_t)object;
    bool is_counted = !(o->flags & AVO_F_IMMORTAL);
    if (is_counted && PINS(o->flags) == PINS(UINT32_MAX)) avo_trap("E3099", "a value has too many pins", NULL);
    void *guard = avo_obj_new(kind, AVO_C_RECORD, avo_rt_descs[kind].size);
    if (is_counted) o->flags += AVO_PIN;
    *guarded(guard) = avo_dup(o);
    return guard;
}

void avo_ffi_release(void *guard) {
    void **slot = guarded(guard);
    avo_obj *o = *slot;
    if (!o) return;
    *slot = NULL;
    if (!(o->flags & AVO_F_IMMORTAL)) o->flags -= AVO_PIN;
    avo_drop(o);
}

void *avo_ffi_unique(void *object) {
    avo_obj *o = object;
    if (!(o->flags & AVO_F_IMMORTAL) && o->rc - PINS(o->flags) <= 1) return object;
    return avo_unique(object);
}

const void *avo_ffi_bytes(const void *object) {
    static const uint64_t empty[2];
    const avo_obj *o = object;
    if (avo_class_of(o) == AVO_C_RECORD) {
        o = *guarded(object);
        if (!o) return NULL;
    }
    if (avo_class_of(o) == AVO_C_STR) return ((const avo_str *)(const void *)o)->data;
    const void *data = ((const avo_list *)(const void *)o)->data;
    return data ? data : empty;
}

/* --- Pointers --------------------------------------------------------------------------------------- */

avo_tagged *avo_ffi_pointer(void *pointer, uint32_t opt) {
    return pointer ? avo_some(opt, &pointer) : avo_none(opt);
}

void *avo_ffi_raw(const avo_tagged *optional) {
    if (optional->tag == AVO_NONE) return NULL;
    void *pointer;
    memcpy(&pointer, (const char *)optional + avo_payload(optional->h.kind, AVO_SOME)->offset, sizeof(pointer));
    return pointer;
}

/* --- Text ------------------------------------------------------------------------------------------- */

avo_str *avo_ffi_to_owned(const void *text) { return avo_lossy_str(text, strlen(text)); }

int64_t avo_ffi_view_len(const void *text) { return (int64_t)strlen(text); }
