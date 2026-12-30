/* Copy-on-write, equality, lists and maps (docs/design/rc-cow.md). */
#include "test.h"

#include <math.h>

typedef struct entry { uint64_t hash; void *key; int64_t value; } entry;
typedef struct entry_i { uint64_t hash; int64_t key; void *value; } entry_i;
typedef struct entry_b { uint64_t hash; bool key; uint8_t value; } entry_b;
typedef struct some_ptr { avo_tagged t; void *value; } some_ptr;
typedef struct some_i64 { avo_tagged t; int64_t value; } some_i64;
typedef struct some_u8 { avo_tagged t; uint8_t value; } some_u8;
typedef struct pair_is { avo_obj h; int64_t number; void *value; } pair_is;
typedef struct pair_si { avo_obj h; void *text; int64_t value; } pair_si;

enum {
    I8 = 4, I64 = 7, BOOL = 3, U8 = 8, F32 = 12, F64 = 13, STR = AVO_T_STR,
    L_I64 = AVO_T_FIRST, L_STR, L_L_STR, L_F64, L_I8, L_BOOL, L_F32, O_I64, O_STR, O_U8, M_STR_I64, M_I64_STR, M_BOOL_U8,
    P_IS, L_P_IS, P_SI, P_I_SI, L_P_I_SI, TABLE_SIZE
};

#define AT(T, member, desc) {offsetof(T, member), desc}
static const avo_field f[] = {
    /* 0 */ {0, I64}, {0, STR}, {0, L_STR}, {0, F64}, {0, I8}, {0, BOOL}, {0, F32},
    /* 7 */ AT(some_i64, value, I64), AT(some_ptr, value, STR), AT(some_ptr, value, L_STR), AT(some_u8, value, U8),
    /* 11 */ AT(entry, key, STR), AT(entry, value, I64),
    /* 13 */ AT(entry_i, key, I64), AT(entry_i, value, STR),
    /* 15 */ AT(entry_b, key, BOOL), AT(entry_b, value, U8),
    /* 17 */ AT(pair_is, number, I64), AT(pair_is, value, STR), {0, P_IS},
    /* 20 */ AT(pair_si, text, STR), AT(pair_si, value, I64),
    /* 22 */ AT(pair_is, number, I64), AT(pair_is, value, P_SI), {0, P_I_SI},
};
static const uint32_t option[] = {0, 0, 1};
#define SCALAR(name, slot) {name, f, option, 0, 0, 0, slot, 0, 0, 0}
#define LIST(name, first, stride, counted) {name, f + first, option, 1, 0, stride, AVO_S_OBJ, AVO_C_LIST, counted, 0}
#define OPT(name, first, T, counted) {name, f + first, option, 1, 2, sizeof(T), AVO_S_OBJ, AVO_C_TAGGED, counted, 0}
#define MAP(name, first, T, counted) {name, f + first, option, 2, 0, sizeof(T), AVO_S_OBJ, AVO_C_MAP, counted, 0}
#define PAIR(name, first, T) {name, f + first, option, 2, 0, sizeof(T), AVO_S_OBJ, AVO_C_RECORD, 1, 0}
static const avo_desc table[TABLE_SIZE] = {
    [BOOL] = SCALAR("bool", AVO_S_BOOL), [I8] = SCALAR("i8", AVO_S_I8), [I64] = SCALAR("i64", AVO_S_I64),
    [U8] = SCALAR("u8", AVO_S_U8), [F32] = SCALAR("f32", AVO_S_F32), [F64] = SCALAR("f64", AVO_S_F64),
    [STR] = {"str", f, option, 0, 0, 0, AVO_S_OBJ, AVO_C_STR, 0, 0},
    [L_I64] = LIST("[i64]", 0, 8, 0), [L_STR] = LIST("[str]", 1, 8, 1), [L_L_STR] = LIST("[[str]]", 2, 8, 1),
    [L_F64] = LIST("[f64]", 3, 8, 0), [L_I8] = LIST("[i8]", 4, 1, 0), [L_BOOL] = LIST("[bool]", 5, 1, 0), [L_F32] = LIST("[f32]", 6, 4, 0),
    [O_I64] = OPT("i64?", 7, some_i64, 0), [O_STR] = OPT("str?", 8, some_ptr, 1), [O_U8] = OPT("u8?", 10, some_u8, 0),
    [M_STR_I64] = MAP("{str: i64}", 11, entry, 1), [M_I64_STR] = MAP("{i64: str}", 13, entry_i, 1), [M_BOOL_U8] = MAP("{bool: u8}", 15, entry_b, 0),
    [P_IS] = PAIR("(i64, str)", 17, pair_is), [L_P_IS] = LIST("[(i64, str)]", 19, 8, 1),
    [P_SI] = PAIR("(str, i64)", 20, pair_si), [P_I_SI] = PAIR("(i64, (str, i64))", 22, pair_is), [L_P_I_SI] = LIST("[(i64, (str, i64))]", 24, 8, 1),
};

static avo_str *text(const char *s) { return avo_str_new(s, strlen(s)); }

/* A heap string, also for short texts. */
static avo_str *numbered(int64_t n) {
    char buffer[32];
    snprintf(buffer, sizeof(buffer), "key-%lld", (long long)n);
    return text(buffer);
}

static avo_list *numbers(uint32_t kind, uint64_t n, const void *values) {
    avo_list *l = avo_list_new(kind, 0, table[kind].size);
    for (uint64_t i = 0; i < n; i++) avo_list_push(l, (const char *)values + i * table[kind].size);
    return l;
}
#define LIST_OF(kind, T, ...) numbers(kind, sizeof((T[]){__VA_ARGS__}) / sizeof(T), (T[]){__VA_ARGS__})

/* Compares two objects and drops both. */
static bool same(void *a, void *b) {
    bool equal = avo_equal(((avo_obj *)a)->kind, &a, &b);
    avo_drop(a);
    avo_drop(b);
    return equal;
}

static bool is_none(avo_tagged *t) {
    bool none = t->tag == AVO_NONE;
    avo_drop(t);
    return none;
}

static bool is_i64(avo_tagged *t, int64_t want) {
    bool ok = t->tag == AVO_SOME && ((some_i64 *)t)->value == want;
    avo_drop(t);
    return ok;
}

/* --- Copy-on-write ---------------------------------------------------------------------------------- */

static void writes_do_not_reach_other_owners(void) {
    avo_list *a = avo_list_new(L_STR, 0, 8);
    for (int i = 0; i < 5; i++) avo_list_push(a, &(void *){numbered(i)});
    avo_list *b = avo_dup(a);
    CHECK(a->h.rc == 2);
    b = avo_unique(b);
    CHECK(b != a && a->h.rc == 1 && b->h.rc == 1);
    avo_str *shared = ((avo_str **)a->data)[0];
    CHECK(shared->h.rc == 2);
    avo_list_push(b, &(void *){numbered(9)});
    avo_drop(avo_list_remove(b, 0, O_STR));
    CHECK(a->length == 5 && b->length == 5 && shared->h.rc == 1);
    CHECK(avo_unique(b) == b);
    avo_drop(a);
    CHECK(((avo_str **)b->data)[0]->h.rc == 1);
    avo_drop(b);
}

static void static_objects_are_copied_before_a_write(void) {
    static int64_t items[] = {1, 2, 3};
    static avo_list fixed = {{1, L_I64, AVO_C_LIST | AVO_F_IMMORTAL}, 3, 3, items};
    avo_list *l = avo_unique(avo_dup(&fixed));
    CHECK(l != &fixed);
    avo_list_push(l, &(int64_t){4});
    CHECK(fixed.length == 3 && fixed.h.rc == 1);
    avo_drop(l);
}

/* A failed copy or change leaves every value as it was. */
static void failures_change_nothing(void) {
    avo_map *m = avo_map_new(M_STR_I64);
    avo_list *l = avo_list_new(L_STR, 0, 8);
    for (int64_t i = 0; i < 8; i++) {
        avo_str *key = numbered(i);
        avo_map_set(m, &key, &i);
        avo_list_push(l, &(void *){key});
    }
    avo_str *extra = numbered(100), *known = numbered(3);
    uint64_t live = avo_mem_live();
    avo_obj *shared = avo_dup(m);
    EXPECT_TRAP("memory", (avo_test_fail_alloc(0), avo_unique(shared)));
    EXPECT_TRAP("memory", (avo_test_fail_alloc(1), avo_unique(shared)));
    avo_drop(shared);
    shared = avo_dup(l);
    EXPECT_TRAP("memory", (avo_test_fail_alloc(1), avo_unique(shared)));
    avo_drop(shared);
    EXPECT_TRAP("memory", (avo_test_fail_alloc(0), avo_map_set(m, &extra, &(int64_t){1})));
    EXPECT_TRAP("memory", (avo_test_fail_alloc(0), avo_map_remove(m, &known, O_I64)));
    EXPECT_TRAP("memory", (avo_test_fail_alloc(0), avo_list_push(l, &extra)));
    EXPECT_TRAP("memory", (avo_test_fail_alloc(0), avo_list_insert(l, 0, &extra, "x")));
    EXPECT_TRAP("memory", (avo_test_fail_alloc(0), avo_list_pop(l, O_STR)));
    EXPECT_TRAP("E3023", avo_list_insert(l, 9, &extra, "x"));
    EXPECT_TRAP("E3023", avo_list_insert(l, -1, &extra, "x"));
    CHECK(avo_mem_live() == live && m->length == 8 && l->length == 8 && extra->h.rc == 1);
    CHECK(avo_map_find(m, &extra) == NULL && *(int64_t *)avo_map_find(m, &known) == 3);
    avo_drop(m);
    for (int i = 0; i < 8; i++) CHECK(((avo_str **)l->data)[i]->h.rc == 1);
    avo_drop(l);
    avo_drop(extra);
    avo_drop(known);
}

/* --- Equality ---------------------------------------------------------------------------------------------- */

static void equality_is_structural(void) {
    CHECK(same(LIST_OF(L_I64, int64_t, 1, 2), LIST_OF(L_I64, int64_t, 1, 2)));
    CHECK(!same(LIST_OF(L_I64, int64_t, 1, 2), LIST_OF(L_I64, int64_t, 1, 2, 3)));
    CHECK(!same(LIST_OF(L_I64, int64_t, 1, 2), LIST_OF(L_I64, int64_t, 1, 3)));
    CHECK(same(LIST_OF(L_F64, double, 0.0, 1.5), LIST_OF(L_F64, double, -0.0, 1.5)));
    avo_list *nan_list = LIST_OF(L_F64, double, NAN);
    CHECK(!same(avo_dup(nan_list), nan_list));
    CHECK(!same(avo_none(O_I64), avo_some(O_I64, &(int64_t){0})));
    CHECK(same(avo_some(O_STR, &(void *){text("ab")}), avo_some(O_STR, &(void *){text("ab")})));
    CHECK(!same(avo_some(O_STR, &(void *){text("ab")}), avo_some(O_STR, &(void *){text("ac")})));
}

static void equality_of_maps_ignores_the_order(void) {
    avo_map *a = avo_map_new(M_STR_I64), *b = avo_map_new(M_STR_I64);
    for (int64_t i = 0; i < 50; i++) {
        avo_str *k = numbered(i), *r = numbered(49 - i);
        avo_map_set(a, &k, &i);
        avo_map_set(b, &r, &(int64_t){49 - i});
        avo_drop(k);
        avo_drop(r);
    }
    CHECK(avo_equal(M_STR_I64, &a, &b));
    avo_str *k = numbered(7);
    avo_map_set(b, &k, &(int64_t){8});
    CHECK(!avo_equal(M_STR_I64, &a, &b));
    avo_drop(avo_map_remove(b, &k, O_I64));
    CHECK(!avo_equal(M_STR_I64, &a, &b));
    avo_drop(k);
    avo_drop(a);
    avo_drop(b);
}

static void wide_equality_moves_its_work_to_the_heap(void) {
    avo_list *l = avo_list_new(L_L_STR, 0, 8);
    for (int i = 0; i < 1000; i++) {
        avo_list *inner = avo_list_new(L_STR, 0, 8);
        avo_list_push(inner, &(void *){numbered(i)});
        avo_list_push(l, &inner);
    }
    avo_list *twin = avo_unique(avo_dup(l));
    void **first = twin->data;
    first[0] = avo_unique(first[0]);
    CHECK(avo_equal(L_L_STR, &l, &twin));
    avo_list_push(first[0], &(void *){numbered(0)});
    CHECK(!avo_equal(L_L_STR, &l, &twin));
    avo_drop(l);
    avo_drop(twin);
}

/* --- Lists ------------------------------------------------------------------------------------------------------ */

static void list_results(void) {
    avo_list *l = LIST_OF(L_I64, int64_t, 5, 3, 9, 3);
    CHECK(is_i64(avo_list_get(l, 2, O_I64), 9) && is_none(avo_list_get(l, 4, O_I64)) && is_none(avo_list_get(l, -1, O_I64)));
    CHECK(avo_list_contains(l, &(int64_t){9}) && !avo_list_contains(l, &(int64_t){4}));
    CHECK(is_i64(avo_list_index_of(l, &(int64_t){3}, O_I64), 1) && is_none(avo_list_index_of(l, &(int64_t){4}, O_I64)));
    CHECK(is_i64(avo_list_min(l, O_I64), 3) && is_i64(avo_list_max(l, O_I64), 9));
    CHECK(same(avo_list_slice(l, 1, 3), LIST_OF(L_I64, int64_t, 3, 9)));
    CHECK(same(avo_list_slice(l, -9, 99), avo_dup(l)));
    CHECK(same(avo_list_slice(l, 3, 1), avo_list_new(L_I64, 0, 8)));
    CHECK(same(avo_list_slice(l, INT64_MAX, INT64_MIN), avo_list_new(L_I64, 0, 8)));
    CHECK(same(avo_list_concat(l, l), LIST_OF(L_I64, int64_t, 5, 3, 9, 3, 5, 3, 9, 3)));
    CHECK(same(avo_list_reversed(l), LIST_OF(L_I64, int64_t, 3, 9, 3, 5)));
    CHECK(same(avo_list_sorted(l), LIST_OF(L_I64, int64_t, 3, 3, 5, 9)));
    int64_t sum = 0;
    avo_list_sum(l, &sum, "x");
    CHECK(sum == 20);
    avo_list_insert(l, 4, &(int64_t){7}, "x");
    avo_list_insert(l, 0, &(int64_t){1}, "x");
    CHECK(is_i64(avo_list_remove(l, 2, O_I64), 3) && is_i64(avo_list_pop(l, O_I64), 7) && is_none(avo_list_remove(l, 4, O_I64)));
    CHECK(same(avo_dup(l), LIST_OF(L_I64, int64_t, 1, 5, 9, 3)));
    avo_list_clear(l);
    CHECK(l->length == 0 && is_none(avo_list_pop(l, O_I64)) && is_none(avo_list_min(l, O_I64)));
    CHECK(same(avo_list_sorted(l), avo_dup(l)));
    avo_drop(l);
}

static void sums_check_the_element_type(void) {
    avo_list *l = LIST_OF(L_I8, int8_t, 100, 27);
    int8_t sum = 0;
    avo_list_sum(l, &sum, "x");
    CHECK(sum == 127);
    avo_list_push(l, &(int8_t){1});
    EXPECT_TRAP("E3021", avo_list_sum(l, &sum, "x"));
    avo_drop(l);
}

static void order_of_special_floats(void) {
    avo_list *l = LIST_OF(L_F64, double, 1.0, NAN, 0.0, -INFINITY, -0.0, -NAN, INFINITY, -1.0);
    avo_list *s = avo_list_sorted(l);
    const double *v = s->data;
    CHECK(isnan(v[0]) && v[1] == -INFINITY && v[2] == -1.0 && signbit(v[3]) && v[3] == 0 && !signbit(v[4]) && v[4] == 0 && v[5] == 1.0 && v[6] == INFINITY && isnan(v[7]));
    avo_drop(s);
    avo_drop(l);
    l = LIST_OF(L_F32, float, 2.5f, -3.0f, 0.5f);
    s = avo_list_sorted(l);
    CHECK(same(s, LIST_OF(L_F32, float, -3.0f, 0.5f, 2.5f)));
    float sum = 0;
    avo_list_sum(l, &sum, "x");
    CHECK(sum == 0.0f);
    avo_drop(l);
}

static void lists_of_strings(void) {
    avo_list *l = avo_list_new(L_STR, 0, 8);
    const char *const words[] = {"pear", "apple", "fig", "apple pie", ""};
    for (int i = 0; i < 5; i++) avo_list_push(l, &(void *){text(words[i])});
    avo_str *comma = text(", "), *joined = avo_list_join(l, comma);
    CHECK(strncmp((const char *)joined->data, "pear, apple, fig, apple pie, ", 29) == 0 && joined->length == 29);
    avo_drop(joined);
    avo_list *s = avo_list_sorted(l);
    avo_str *line = text("|");
    joined = avo_list_join(s, line);
    CHECK(joined->length == 25 && memcmp(joined->data, "|apple|apple pie|fig|pear", 25) == 0);
    avo_tagged *max = avo_list_max(l, O_STR);
    CHECK(((some_ptr *)max)->value == ((void **)l->data)[0] && ((avo_obj *)((some_ptr *)max)->value)->rc == 3);
    avo_drop(max);
    avo_list *pairs = avo_list_enumerate(s, L_P_IS);
    pair_is *second = ((pair_is **)pairs->data)[1];
    CHECK(pairs->length == 5 && second->number == 1 && second->value == ((void **)s->data)[1]);
    avo_drop(s);
    avo_drop(l);
    CHECK(((avo_obj *)second->value)->rc == 1);
    avo_drop(pairs);
    avo_drop(joined);
    avo_drop(comma);
}

static void clearing_releases_the_elements(void) {
    avo_str *kept = numbered(1);
    avo_list *l = avo_list_new(L_STR, 0, 8);
    avo_list_push(l, &(void *){avo_dup(kept)});
    avo_list_push(l, &(void *){numbered(2)});
    avo_list_clear(l);
    CHECK(l->length == 0 && kept->h.rc == 1);
    avo_list_push(l, &(void *){kept});
    CHECK(l->length == 1);
    avo_drop(l);
}

/* Equal keys must keep their order, which only strings with the same bytes in different objects can show. */
static void sorting_is_stable_and_complete(void) {
    avo_list *l = avo_list_new(L_STR, 0, 8);
    uint32_t state = 1;
    for (int i = 0; i < 1000; i++) {
        state = state * 1103515245u + 12345u;
        avo_list_push(l, &(void *){numbered(state >> 16 & 63)});
    }
    avo_list *s = avo_list_sorted(l);
    avo_str **v = s->data, **from = l->data;
    CHECK(s->length == 1000);
    for (int i = 1; i < 1000; i++) {
        int order = avo_str_compare(v[i - 1], v[i]);
        CHECK(order <= 0);
        if (order == 0) {
            int a = 0, b = 0;
            while (from[a] != v[i - 1]) a++;
            while (from[b] != v[i]) b++;
            CHECK(a < b);
        }
    }
    avo_drop(l);
    avo_drop(s);
}

/* --- Maps ---------------------------------------------------------------------------------------------------------- */

/* Random operations against plain arrays with the documented order. */
static void maps_follow_the_model(void) {
    enum { KEYS = 600 };
    static int64_t keys[KEYS], values[KEYS];
    int count = 0;
    avo_map *m = avo_map_new(M_STR_I64), *old = NULL;
    int64_t old_count = 0;
    uint32_t state = 7;
    for (int step = 0; step < 60000; step++) {
        state = state * 1103515245u + 12345u;
        int64_t k = (state >> 16) % KEYS;
        bool shrink = step / 5000 % 2;
        int at = 0;
        while (at < count && keys[at] != k) at++;
        avo_str *key = numbered(k);
        if ((state >> 8) % 4 < (shrink ? 3 : 1)) {
            avo_tagged *removed = avo_map_remove(m, &key, O_I64);
            if (at < count) {
                CHECK(is_i64(removed, values[at]));
                count--;
                keys[at] = keys[count];
                values[at] = values[count];
            } else CHECK(is_none(removed));
        } else {
            avo_map_set(m, &key, &(int64_t){step});
            if (at == count) keys[count++] = k;
            values[at] = step;
        }
        avo_drop(key);
        CHECK(m->length == (uint64_t)count);
        if (step % 2000 == 0) {
            const entry *e = m->entries;
            for (int i = 0; i < count; i++) {
                avo_str *want = numbered(keys[i]);
                CHECK(avo_map_key_at(m, i) == &e[i].key && avo_map_value_at(m, i) == &e[i].value);
                CHECK(avo_str_equal(want, e[i].key) && e[i].value == values[i] && *(int64_t *)avo_map_find(m, &want) == values[i]);
                avo_drop(want);
            }
            if (old) CHECK((int64_t)old->length == old_count);
            avo_drop(old);
            old = avo_dup(m);
            old_count = count;
            m = avo_unique(m);
        }
    }
    avo_drop(old);
    avo_drop(m);
}

static void maps_with_other_keys(void) {
    avo_map *m = avo_map_new(M_I64_STR);
    for (int64_t k = -20; k < 20; k++) avo_map_set(m, &(int64_t){k * (INT64_C(1) << 40)}, &(void *){numbered(k)});
    avo_map_set(m, &(int64_t){0}, &(void *){text("zero")});
    CHECK(m->length == 40 && avo_map_find(m, &(int64_t){1}) == NULL);
    avo_tagged *zero = avo_map_get(m, &(int64_t){0}, O_STR);
    CHECK(zero->tag == AVO_SOME && ((avo_obj *)((some_ptr *)zero)->value)->rc == 2);
    avo_drop(zero);
    avo_list *keys = avo_map_keys(m, L_I64);
    CHECK(keys->length == 40 && ((int64_t *)keys->data)[0] == -20 * (INT64_C(1) << 40));
    avo_drop(keys);
    avo_drop(m);

    avo_map *flags = avo_map_new(M_BOOL_U8);
    avo_map_set(flags, &(bool){true}, &(uint8_t){1});
    avo_map_set(flags, &(bool){false}, &(uint8_t){2});
    avo_map_set(flags, &(bool){true}, &(uint8_t){3});
    CHECK(flags->length == 2 && *(uint8_t *)avo_map_find(flags, &(bool){true}) == 3 && *(uint8_t *)avo_map_find(flags, &(bool){false}) == 2);
    avo_tagged *gone = avo_map_remove(flags, &(bool){true}, O_U8);
    CHECK(((some_u8 *)gone)->value == 3 && is_none(avo_map_remove(flags, &(bool){true}, O_U8)));
    avo_drop(gone);
    avo_drop(flags);
}

/* The key that is passed in can be the one inside the entry that goes away. */
static void a_key_may_come_from_the_map(void) {
    avo_map *m = avo_map_new(M_STR_I64);
    for (int64_t i = 0; i < 3; i++) {
        avo_str *k = numbered(i);
        avo_map_set(m, &k, &i);
        avo_drop(k);
    }
    CHECK(is_i64(avo_map_remove(m, &((entry *)m->entries)[0].key, O_I64), 0));
    avo_map_set(m, &((entry *)m->entries)[1].key, &(int64_t){5});
    avo_list *all = avo_map_enumerate(m, L_P_I_SI);
    avo_drop(m);
    pair_is *second = ((pair_is **)all->data)[1];
    pair_si *inner = second->value;
    CHECK(all->length == 2 && second->number == 1 && inner->value == 5 && ((avo_str *)inner->text)->data[4] == '1');
    avo_drop(all);
}

int main(void) {
    avo_rt_start(AVO_ABI_VERSION, table, TABLE_SIZE);
    RUN(writes_do_not_reach_other_owners);
    RUN(static_objects_are_copied_before_a_write);
    RUN(failures_change_nothing);
    RUN(equality_is_structural);
    RUN(equality_of_maps_ignores_the_order);
    RUN(wide_equality_moves_its_work_to_the_heap);
    RUN(list_results);
    RUN(sums_check_the_element_type);
    RUN(order_of_special_floats);
    RUN(lists_of_strings);
    RUN(clearing_releases_the_elements);
    RUN(sorting_is_stable_and_complete);
    RUN(maps_follow_the_model);
    RUN(maps_with_other_keys);
    RUN(a_key_may_come_from_the_map);
    return test_report();
}
