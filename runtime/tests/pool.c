/* Pools: ids, generations, reuse, copies and exhausted identities (docs/rfcs/0005-resources-and-pool-id.md). */
#include "test.h"

typedef struct some_ptr { avo_tagged t; void *value; } some_ptr;
typedef struct some_u8 { avo_tagged t; uint8_t value; } some_u8;
typedef struct some_id { avo_tagged t; avo_id value; } some_id;
typedef struct slot_ptr { avo_pool_slot s; void *value; } slot_ptr;
typedef struct slot_u8 { avo_pool_slot s; uint8_t value; } slot_u8;
typedef struct slot_id { avo_pool_slot s; avo_id value; } slot_id;

enum { U8 = 8, STR = AVO_T_STR, ID = AVO_T_FIRST, O_STR, O_U8, O_ID, P_STR, P_U8, P_ID, P_P_STR, O_P_STR, TABLE_SIZE };

#define AT(T, member, desc) {offsetof(T, member), desc}
static const avo_field f[] = {
    AT(some_ptr, value, STR), AT(some_u8, value, U8), AT(some_id, value, ID),
    AT(slot_ptr, value, STR), AT(slot_u8, value, U8), AT(slot_id, value, ID),
    AT(slot_ptr, value, P_STR), AT(some_ptr, value, P_STR),
};
static const uint32_t option[] = {0, 0, 1};
#define OPT(name, first, T, counted) {name, f + first, option, 1, 2, sizeof(T), AVO_S_OBJ, AVO_C_TAGGED, counted, 0}
#define POOL(name, first, T, counted) {name, f + first, option, 1, 0, sizeof(T), AVO_S_OBJ, AVO_C_POOL, counted, 0}
static const avo_desc table[TABLE_SIZE] = {
    [U8] = {"u8", f, option, 0, 0, 0, AVO_S_U8, 0, 0, 0}, [STR] = {"str", f, option, 0, 0, 0, AVO_S_OBJ, AVO_C_STR, 0, 0},
    [ID] = {"Id<str>", f, option, 0, 0, 0, AVO_S_ID, 0, 0, 0},
    [O_STR] = OPT("str?", 0, some_ptr, 1), [O_U8] = OPT("u8?", 1, some_u8, 0), [O_ID] = OPT("Id<str>?", 2, some_id, 0),
    [P_STR] = POOL("Pool<str>", 3, slot_ptr, 1), [P_U8] = POOL("Pool<u8>", 4, slot_u8, 0), [P_ID] = POOL("Pool<Id<str>>", 5, slot_id, 0),
    [P_P_STR] = POOL("Pool<Pool<str>>", 6, slot_ptr, 1), [O_P_STR] = OPT("Pool<str>?", 7, some_ptr, 1),
};

static avo_str *text(const char *s) { return avo_str_new(s, strlen(s)); }
static avo_id put(avo_pool *p, const char *s) { return avo_pool_insert(p, &(void *){text(s)}, "t.avo:1:1"); }
static bool id_is(avo_id id, uint32_t index, uint32_t generation) { return id.index == index && id.generation == generation; }

/* Compares an optional string and drops it; NULL stands for none. */
static bool is(avo_tagged *t, const char *want) {
    const avo_str *s = t->tag == AVO_SOME ? ((some_ptr *)t)->value : NULL;
    bool ok = want ? s && s->length == strlen(want) && memcmp(s->data, want, (size_t)s->length) == 0 : !s;
    avo_drop(t);
    return ok;
}

static void ids_name_one_value(void) {
    avo_pool *p = avo_pool_new(P_STR, AVO_POOL_DEFAULT, NULL);
    CHECK(p->length == 0 && p->capacity == 0 && p->pool_id != 0);
    avo_id a = put(p, "aa"), b = put(p, "bb");
    CHECK(id_is(a, 0, 1) && id_is(b, 1, 1) && a.pool_id == p->pool_id && p->length == 2);
    CHECK(avo_pool_contains(p, a) && is(avo_pool_get(p, a, O_STR), "aa") && is(avo_pool_get(p, b, O_STR), "bb"));
    CHECK(avo_pool_set(p, a, &(void *){text("changed")}) && is(avo_pool_get(p, a, O_STR), "changed"));
    /* Removing twice, reading and writing after the removal. */
    CHECK(is(avo_pool_remove(p, a, O_STR), "changed") && is(avo_pool_remove(p, a, O_STR), NULL));
    CHECK(!avo_pool_contains(p, a) && is(avo_pool_get(p, a, O_STR), NULL) && p->length == 1);
    CHECK(!avo_pool_set(p, a, &(void *){text("dropped")}));
    /* The slot is used again, the old id stays invalid. */
    avo_id c = put(p, "cc");
    CHECK(id_is(c, 0, 2) && !avo_pool_contains(p, a) && is(avo_pool_get(p, c, O_STR), "cc") && p->used == 2);
    /* Ids that no pool issued. */
    CHECK(!avo_pool_contains(p, (avo_id){0, 0, 0}) && !avo_pool_contains(p, (avo_id){p->pool_id, 2, 1}));
    CHECK(!avo_pool_contains(p, (avo_id){p->pool_id, UINT32_MAX, 1}) && !avo_pool_contains(p, (avo_id){p->pool_id, 0, 0}));
    avo_drop(p);
}

static void other_pools_reject_an_id(void) {
    avo_pool *p = avo_pool_new(P_STR, 3, NULL), *q = avo_pool_new(P_STR, -4, NULL);
    CHECK(p->capacity == 3 && q->capacity == 0 && p->pool_id != q->pool_id);
    avo_id a = put(p, "pp"), b = put(q, "qq");
    CHECK(id_is(a, 0, 1) && id_is(b, 0, 1));
    CHECK(!avo_pool_contains(q, a) && is(avo_pool_get(q, a, O_STR), NULL) && is(avo_pool_remove(q, a, O_STR), NULL));
    CHECK(!avo_pool_set(q, a, &(void *){text("no")}) && is(avo_pool_get(q, b, O_STR), "qq"));
    avo_drop(p);
    avo_drop(q);
}

static void slots_are_reused_last_in_first_out(void) {
    avo_pool *p = avo_pool_new(P_U8, AVO_POOL_DEFAULT, NULL);
    avo_id ids[7];
    for (uint8_t i = 0; i < 7; i++) ids[i] = avo_pool_insert(p, &i, NULL);
    uint32_t gone[] = {1, 4, 2};
    for (int i = 0; i < 3; i++) avo_drop(avo_pool_remove(p, ids[gone[i]], O_U8));
    CHECK(p->length == 4 && p->vacant == 3);
    CHECK(id_is(avo_pool_insert(p, &(uint8_t){1}, NULL), 2, 2) && id_is(avo_pool_insert(p, &(uint8_t){1}, NULL), 4, 2));
    avo_pool_clear(p);
    CHECK(p->length == 0 && p->vacant == 7 && p->used == 7);
    avo_pool_clear(p);
    uint32_t order[][2] = {{6, 2}, {5, 2}, {4, 3}, {3, 2}, {2, 3}, {0, 2}, {1, 2}, {7, 1}};
    for (int i = 0; i < 8; i++) CHECK(id_is(avo_pool_insert(p, &(uint8_t){7}, NULL), order[i][0], order[i][1]));
    for (int i = 0; i < 7; i++) CHECK(!avo_pool_contains(p, ids[i]));
    avo_drop(p);
}

static void copies_share_the_identity(void) {
    avo_pool *p = avo_pool_new(P_STR, AVO_POOL_DEFAULT, NULL);
    avo_id a = put(p, "aa"), b = put(p, "bb"), c = put(p, "cc");
    avo_drop(avo_pool_remove(p, b, O_STR));
    avo_pool *q = avo_unique(avo_dup(p));
    CHECK(q != p && q->pool_id == p->pool_id && q->length == 2 && q->vacant == 1 && p->h.rc == 1);
    CHECK(is(avo_pool_remove(q, a, O_STR), "aa") && is(avo_pool_get(p, a, O_STR), "aa"));
    CHECK(avo_pool_set(q, c, &(void *){text("new")}) && is(avo_pool_get(p, c, O_STR), "cc"));
    /* Both copies can now issue the same id. */
    avo_id left = put(p, "left"), right = put(q, "x");
    CHECK(id_is(left, 1, 2) && id_is(right, 0, 2));
    right = put(q, "right");
    CHECK(avo_equal(ID, &left, &right) && is(avo_pool_get(p, right, O_STR), "left") && is(avo_pool_get(q, left, O_STR), "right"));
    avo_drop(p);
    CHECK(q->length == 3);
    avo_drop(q);
}

static void the_last_generation_retires_a_slot(void) {
    avo_pool *p = avo_pool_new(P_STR, AVO_POOL_DEFAULT, NULL);
    avo_id a = put(p, "aa"), b = put(p, "bb");
    slot_ptr *slots = p->slots;
    slots[0].s.generation = UINT32_MAX - 1;
    a.generation = UINT32_MAX - 1;
    CHECK(is(avo_pool_remove(p, a, O_STR), "aa"));
    a = put(p, "last");
    CHECK(id_is(a, 0, UINT32_MAX) && is(avo_pool_get(p, a, O_STR), "last"));
    CHECK(is(avo_pool_remove(p, a, O_STR), "last") && p->vacant == 0 && slots[0].s.generation == 0);
    CHECK(!avo_pool_contains(p, a) && !avo_pool_contains(p, (avo_id){p->pool_id, 0, 0}) && !avo_pool_contains(p, (avo_id){p->pool_id, 0, 1}));
    avo_id c = put(p, "cc");
    CHECK(id_is(c, 2, 1) && p->length == 2);
    /* Clearing retires a slot in its last generation, too, and leaves retired and vacant slots alone. */
    ((slot_ptr *)p->slots)[1].s.generation = UINT32_MAX;
    b.generation = UINT32_MAX;
    CHECK(avo_pool_contains(p, b));
    avo_pool_clear(p);
    CHECK(p->length == 0 && p->vacant == 1 && ((slot_ptr *)p->slots)[1].s.generation == 0);
    avo_pool *copy = avo_clone(p);
    CHECK(id_is(put(copy, "dd"), 2, 2) && id_is(put(copy, "ee"), 3, 1));
    avo_drop(copy);
    avo_drop(p);
}

static void identities_run_out(void) {
    uint64_t next = avo_test_next_pool_id;
    avo_test_next_pool_id = UINT64_MAX;
    avo_pool *p = avo_pool_new(P_STR, 1, NULL);
    CHECK(p->pool_id == UINT64_MAX);
    uint64_t live = avo_mem_live();
    EXPECT_TRAP("E3026", avo_pool_new(P_STR, AVO_POOL_DEFAULT, "t.avo:1:1"));
    CHECK(strcmp(avo_test_trap_message, "kind=pool_identity_exhausted operation=Pool.new") == 0);
    EXPECT_TRAP("E3026", avo_pool_new(P_STR, 0, "t.avo:1:1"));
    CHECK(strcmp(avo_test_trap_message, "kind=pool_identity_exhausted operation=Pool.with_capacity") == 0);
    CHECK(avo_mem_live() == live);
    avo_test_next_pool_id = next;
    /* No slot index is left: the pool and the value stay as they are. */
    avo_test_pool_slots = 2;
    static avo_str *value;
    avo_id a = put(p, "aa");
    put(p, "bb");
    value = text("kept");
    EXPECT_TRAP("E3026", avo_pool_insert(p, &value, "t.avo:1:1"));
    CHECK(strcmp(avo_test_trap_message, "kind=pool_slot_identity_exhausted operation=Pool.insert") == 0);
    CHECK(value->h.rc == 1 && p->length == 2 && p->used == 2 && p->vacant == 0);
    avo_drop(avo_pool_remove(p, a, O_STR));
    CHECK(id_is(avo_pool_insert(p, &value, "t.avo:1:1"), 0, 2));
    avo_test_pool_slots = AVO_POOL_MAX_SLOTS;
    avo_drop(p);
}

static void failed_allocations_change_nothing(void) {
    static avo_pool *p;
    static avo_str *value;
    for (volatile uint64_t nth = 0; nth < 2; nth++) {
        avo_test_fail_alloc(nth);
        EXPECT_TRAP("memory", avo_pool_new(P_STR, 5, NULL));
    }
    EXPECT_TRAP("memory", avo_pool_new(P_STR, INT64_MAX, NULL));
    p = avo_pool_new(P_STR, 1, NULL);
    static avo_id a;
    a = put(p, "aa");
    value = text("bb");
    avo_test_fail_alloc(0);
    EXPECT_TRAP("memory", avo_pool_insert(p, &value, NULL));
    CHECK(p->length == 1 && p->used == 1 && value->h.rc == 1);
    avo_drop(value);
    avo_test_fail_alloc(0);
    EXPECT_TRAP("memory", avo_pool_remove(p, a, O_STR));
    CHECK(p->length == 1 && is(avo_pool_get(p, a, O_STR), "aa"));
    for (volatile uint64_t nth = 0; nth < 2; nth++) {
        avo_test_fail_alloc(nth);
        EXPECT_TRAP("memory", avo_clone(p));
    }
    avo_drop(p);
}

static void ids_and_pools_are_values(void) {
    avo_pool *inner = avo_pool_new(P_STR, AVO_POOL_DEFAULT, NULL);
    avo_id a = put(inner, "aa");
    avo_pool *ids = avo_pool_new(P_ID, AVO_POOL_DEFAULT, NULL);
    avo_id at = avo_pool_insert(ids, &a, NULL);
    some_id *back = (some_id *)avo_pool_get(ids, at, O_ID);
    CHECK(back->t.tag == AVO_SOME && avo_equal(ID, &back->value, &a) && !avo_equal(ID, &back->value, &at));
    avo_drop(back);
    avo_pool *outer = avo_pool_new(P_P_STR, AVO_POOL_DEFAULT, NULL);
    avo_id o = avo_pool_insert(outer, &inner, NULL);
    some_ptr *shared = (some_ptr *)avo_pool_get(outer, o, O_P_STR);
    CHECK(shared->value == inner && inner->h.rc == 2);
    avo_drop(outer);
    CHECK(inner->h.rc == 1);
    avo_drop(shared);
    avo_drop(ids);
}

/* Random operations on several copies against a plain table. */
static void operations_match_a_model(void) {
    enum { COPIES = 3, SLOTS = 64 };
    typedef struct model { uint32_t generation[SLOTS]; int value[SLOTS]; } model;
    static model m[COPIES];
    avo_pool *p[COPIES];
    memset(m, 0, sizeof(m));
    p[0] = avo_pool_new(P_STR, AVO_POOL_DEFAULT, NULL);
    for (int i = 1; i < COPIES; i++) p[i] = avo_dup(p[0]);
    uint32_t state = 7;
    for (int step = 0; step < 20000; step++) {
        state = state * 1103515245u + 12345u;
        uint32_t r = state >> 8;
        int c = (int)(r % COPIES);
        uint32_t index = (r >> 4) % SLOTS;
        avo_id id = {p[c]->pool_id, index, m[c].generation[index] - (r >> 11) % 2};
        bool live = m[c].value[index] && id.generation == m[c].generation[index];
        char name[16];
        snprintf(name, sizeof(name), "v%d", m[c].value[index]);
        switch ((r >> 12) % 8) {
        case 0: case 1: case 2: {
            if (p[c]->length == SLOTS) break;
            snprintf(name, sizeof(name), "v%d", step + 1);
            p[c] = avo_unique(p[c]);
            avo_id fresh = put(p[c], name);
            CHECK(fresh.index < SLOTS && !m[c].value[fresh.index] && fresh.generation == (m[c].generation[fresh.index] ? m[c].generation[fresh.index] : 1));
            m[c].generation[fresh.index] = fresh.generation;
            m[c].value[fresh.index] = step + 1;
            break;
        }
        case 3: case 4:
            p[c] = avo_unique(p[c]);
            CHECK(is(avo_pool_remove(p[c], id, O_STR), live ? name : NULL));
            if (live) { m[c].value[index] = 0; m[c].generation[index]++; }
            break;
        case 5:
            CHECK(avo_pool_contains(p[c], id) == live && is(avo_pool_get(p[c], id, O_STR), live ? name : NULL));
            break;
        case 6:
            snprintf(name, sizeof(name), "v%d", step + 1);
            p[c] = avo_unique(p[c]);
            CHECK(avo_pool_set(p[c], id, &(void *){text(name)}) == live);
            if (live) m[c].value[index] = step + 1;
            break;
        default: {
            if ((r >> 16) % 16) break;
            int from = (c + 1) % COPIES;
            avo_drop(p[c]);
            p[c] = avo_dup(p[from]);
            m[c] = m[from];
            if ((r >> 20) % 4) break;
            p[c] = avo_unique(p[c]);
            avo_pool_clear(p[c]);
            for (int i = 0; i < SLOTS; i++) if (m[c].value[i]) { m[c].value[i] = 0; m[c].generation[i]++; }
        }
        }
        uint64_t length = 0;
        for (int i = 0; i < SLOTS; i++) length += m[c].value[i] != 0;
        CHECK(p[c]->length == length && p[c]->used == length + p[c]->vacant);
    }
    for (int i = 0; i < COPIES; i++) avo_drop(p[i]);
}

int main(void) {
    avo_rt_start(AVO_ABI_VERSION, table, TABLE_SIZE);
    RUN(ids_name_one_value);
    RUN(other_pools_reject_an_id);
    RUN(slots_are_reused_last_in_first_out);
    RUN(copies_share_the_identity);
    RUN(the_last_generation_retires_a_slot);
    RUN(identities_run_out);
    RUN(failed_allocations_change_nothing);
    RUN(ids_and_pools_are_values);
    RUN(operations_match_a_model);
    return test_report();
}
