/* Linked with a descriptor table that `avo release-plan --emit-c` produced. Builds values of every described type,
   shares and releases them, and repeats the construction with each allocation failing in turn. */
#include "../test.h"

extern const avo_desc avo_descs[];
extern const uint32_t avo_desc_count;

static uint32_t rnd_state;

static uint32_t rnd(uint32_t limit) {
    rnd_state = rnd_state * 1103515245u + 12345u;
    return (rnd_state >> 16) % limit;
}

static const uint8_t slot_bytes[] = {0, 1, 1, 1, 2, 4, 8, 1, 2, 4, 8, 4, 8, 16, 8, 8};

static void build(uint32_t desc, avo_obj **owner, int depth);

/* Stores a new value into a zeroed slot that an object already owns. */
static void fill(uint32_t desc, void *slot, int depth) {
    const avo_desc *d = &avo_descs[desc];
    if (d->slot == AVO_S_OBJ) build(desc, slot, depth);
    else if (d->slot != AVO_S_UNIT) memset(slot, d->slot == AVO_S_BOOL ? 1 : 0x5a, slot_bytes[d->slot]);
}

static void fill_fields(const avo_desc *d, uint32_t from, uint32_t to, void *base, int depth) {
    for (uint32_t i = from; i < to; i++) fill(d->fields[i].desc, (char *)base + d->fields[i].offset, depth - 1);
}

static void no_code(void) {}

/* The last value has empty slots. It can be copied and released, but not compared. */
static bool truncated;

/* Objects become reachable from `owner` before their parts exist, as in generated code. Recursive types end with
   empty slots, which is a valid state of a partially built value. */
static void build(uint32_t desc, avo_obj **owner, int depth) {
    const avo_desc *d = &avo_descs[desc];
    if (depth < 0) {
        truncated = true;
        return;
    }
    switch (d->cls) {
    case AVO_C_STR:
        *owner = &avo_str_new("sample", 2 + rnd(5))->h;
        break;
    case AVO_C_RECORD: {
        *owner = avo_obj_new(desc, AVO_C_RECORD, d->size);
        fill_fields(d, 0, d->field_count, *owner, depth);
        break;
    }
    case AVO_C_TAGGED: {
        avo_tagged *t = avo_obj_new(desc, AVO_C_TAGGED, d->size);
        *owner = &t->h;
        t->tag = rnd(d->variant_count);
        fill_fields(d, d->variants[t->tag], d->variants[t->tag + 1], t, depth);
        break;
    }
    case AVO_C_LIST: {
        avo_list *l = avo_list_new(desc, rnd(2), d->size);
        *owner = &l->h;
        for (uint32_t n = depth ? rnd(4) : 0; n; n--) {
            avo_list_reserve(l, 1, d->size);
            fill(d->fields[0].desc, (char *)l->data + l->length++ * d->size, depth - 1);
        }
        break;
    }
    case AVO_C_MAP: {
        avo_map *m = avo_map_new(desc);
        *owner = &m->h;
        for (uint32_t n = depth ? rnd(3) : 0; n; n--) {
            /* The entry exists with an empty value before the value is built. */
            const avo_str *text[] = {avo_str_new("a", 1), avo_str_new("b", 1), avo_str_new("c", 1)};
            uint64_t key = n & 1, value[2] = {0, 0};
            if (avo_descs[d->fields[0].desc].slot == AVO_S_OBJ) memcpy(&key, &text[n], sizeof(key));
            avo_map_set(m, &key, value);
            fill(d->fields[1].desc, avo_map_find(m, &key), depth - 1);
        }
        break;
    }
    case AVO_C_CLOSURE: {
        avo_closure *c = avo_closure_new(desc, no_code, d->field_count, d->size);
        *owner = &c->h;
        if (d->size) fill_fields(d, 0, d->field_count, c->captures, depth);
        break;
    }
    case AVO_C_POOL: {
        avo_pool *p = avo_pool_new(desc, (int64_t)rnd(3), NULL);
        *owner = &p->h;
        for (uint32_t n = depth ? rnd(5) : 0; n; n--) {
            /* Clearing leaves vacant slots, whose old bytes are not references any more. */
            if (rnd(4) == 0) avo_pool_clear(p);
            avo_id id = avo_pool_insert(p, (uint64_t[2]){0, 0}, NULL);
            fill(d->fields[0].desc, (char *)p->slots + id.index * d->size + d->fields[0].offset, depth - 1);
        }
        break;
    }
    default:
        CHECK(!"a described object has a storage class");
    }
}

static uint32_t current;
static uint64_t failures_injected;

/* The values of fields from .. to fill the bytes start .. end: they do not overlap, and a hole of 8 bytes would mean
   that the table forgot a reference. */
static void check_placement(const avo_desc *d, uint32_t from, uint32_t to, uint32_t start, uint32_t end, bool full) {
    uint32_t used = start;
    for (;;) {
        uint32_t next = end, width = 0;
        for (uint32_t i = from; i < to; i++) {
            uint32_t at = d->fields[i].offset;
            CHECK(at >= start);
            if (at >= used && at < next) {
                next = at;
                width = slot_bytes[avo_descs[d->fields[i].desc].slot];
            }
        }
        if (next == end) break;
        CHECK(next - used < 8);
        used = next + width;
        CHECK(width > 0 && used <= end);
        if (width == 0) return;
    }
    if (full) CHECK(end - used < 8);
    uint64_t bytes = 0;
    for (uint32_t i = from; i < to; i++) bytes += slot_bytes[avo_descs[d->fields[i].desc].slot];
    CHECK(bytes <= end - start);
}

static void the_table_describes_whole_objects(void) {
    const avo_desc *d = &avo_descs[current];
    bool counted = false;
    for (uint32_t i = 0; i < d->field_count; i++) {
        CHECK(d->fields[i].desc < avo_desc_count);
        if (avo_descs[d->fields[i].desc].slot == AVO_S_OBJ) counted = true;
    }
    CHECK(d->counted == counted);
    switch (d->cls) {
    case AVO_C_RECORD: check_placement(d, 0, d->field_count, sizeof(avo_obj), d->size, true); break;
    case AVO_C_LIST: CHECK(d->field_count == 1); check_placement(d, 0, 1, 0, d->size, true); break;
    case AVO_C_MAP: CHECK(d->field_count == 2); check_placement(d, 0, 2, 8, d->size, true); break;
    case AVO_C_POOL: CHECK(d->field_count == 1); check_placement(d, 0, 1, sizeof(avo_pool_slot), d->size, true); break;
    case AVO_C_CLOSURE: check_placement(d, 0, d->field_count, 0, d->size, true); break;
    case AVO_C_TAGGED:
        CHECK(d->variants[0] == 0 && d->variants[d->variant_count] == d->field_count);
        for (uint32_t v = 0; v < d->variant_count; v++) {
            CHECK(d->variants[v] <= d->variants[v + 1]);
            check_placement(d, d->variants[v], d->variants[v + 1], offsetof(avo_tagged, tag) + 4, d->size, false);
        }
        break;
    default: break;
    }
}

static void every_value_is_released_once(void) {
    for (uint32_t seed = 0; seed < 6; seed++) {
        avo_obj *value = NULL;
        rnd_state = seed * 7919 + current;
        build(current, &value, 3);
        /* Three owners: only the last drop may free. */
        value->rc += 2;
        uint64_t live = avo_mem_live();
        avo_drop(value);
        avo_drop(value);
        CHECK(avo_mem_live() == live && value->rc == 1);
        avo_drop(value);
    }
}

/* Closures and pools have no equality; the comparison reports that instead of answering. */
static bool comparable(uint32_t desc, int depth) {
    const avo_desc *d = &avo_descs[desc];
    if (d->cls == AVO_C_CLOSURE || d->cls == AVO_C_POOL) return false;
    for (uint32_t i = 0; depth && i < d->field_count; i++) if (!comparable(d->fields[i].desc, depth - 1)) return false;
    return true;
}

static void copies_are_equal_and_independent(void) {
    if (avo_descs[current].cls == AVO_C_STR) return;
    for (uint32_t seed = 0; seed < 6; seed++) {
        avo_obj *value = NULL, *twin = NULL;
        truncated = false;
        rnd_state = seed * 104729 + current;
        build(current, &value, 3);
        rnd_state = seed * 104729 + current;
        build(current, &twin, 3);
        CHECK(avo_unique(value) == value);
        avo_obj *copy = avo_unique(avo_dup(value));
        CHECK(copy != value && value->rc == 1 && copy->rc == 1);
        bool compare = !truncated && comparable(current, 6);
        if (compare) {
            CHECK(avo_equal(current, &value, &copy));
            CHECK(avo_equal(current, &value, &twin));
        }
        avo_drop(value);
        if (compare) CHECK(avo_equal(current, &copy, &twin));
        avo_drop(copy);
        avo_drop(twin);
    }
}

static void every_partial_value_is_released(void) {
    for (volatile uint64_t nth = 0; nth < 60; nth++) {
        static avo_obj *value;
        value = NULL;
        rnd_state = 17 + current;
        volatile bool complete = false;
        jmp_buf env;
        avo_test_trap = &env;
        avo_test_fail_alloc(nth);
        if (setjmp(env) == 0) {
            build(current, &value, 3);
            complete = true;
        } else {
            CHECK(strcmp(avo_test_trap_text, "memory") == 0);
            failures_injected++;
        }
        avo_test_trap = NULL;
        avo_test_fail_alloc(UINT64_MAX);
        avo_drop(value);
        if (complete) break;
    }
}

int main(void) {
    avo_rt_start(AVO_ABI_VERSION, avo_descs, avo_desc_count);
    uint32_t objects = 0;
    for (current = 0; current < avo_desc_count; current++) {
        if (avo_descs[current].cls == 0) continue;
        objects++;
        int before = test_failures;
        RUN(the_table_describes_whole_objects);
        if (test_failures != before) {
            printf("in descriptor %u: %s\n", current, avo_descs[current].name);
            continue;
        }
        RUN(every_value_is_released_once);
        RUN(copies_are_equal_and_independent);
        RUN(every_partial_value_is_released);
        if (test_failures != before) printf("in descriptor %u: %s\n", current, avo_descs[current].name);
    }
    CHECK(avo_mem_live() == 0);
    printf("objects=%u injected=%llu\n", objects, (unsigned long long)failures_injected);
    return test_report();
}
