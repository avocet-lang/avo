/* Memory, storage and the failure contract of RFC-0003. With an argument the program ends in that way and
   the script checks its exit code and output. */
#include "test.h"

#define KIND 40u

static void some_code(void) {}

static void memory_is_zeroed_and_aligned(void) {
    static const uint64_t sizes[] = {0, 1, 7, 8, 16, 24, 40, 100, 4096};
    void *p[9];
    for (int i = 0; i < 9; i++) {
        p[i] = avo_mem_alloc(1, sizes[i]);
        CHECK((uintptr_t)p[i] % 16 == 0);
        for (uint64_t b = 0; b < sizes[i]; b++) CHECK(((unsigned char *)p[i])[b] == 0);
        memset(p[i], 0xff, sizes[i]);
    }
    for (int i = 0; i < 9; i++) avo_mem_free(p[i]);
    avo_mem_free(NULL);
}

static void impossible_sizes_trap(void) {
    EXPECT_TRAP("memory", avo_mem_alloc(UINT64_MAX, 2));
    EXPECT_TRAP("memory", avo_mem_alloc(UINT64_C(1) << 62, 8));
    EXPECT_TRAP("memory", avo_mem_alloc(1, (uint64_t)PTRDIFF_MAX + 1));
    uint8_t *bytes;
    EXPECT_TRAP("memory", avo_str_uninit(UINT64_MAX - 8, &bytes));
    EXPECT_TRAP("memory", avo_list_new(KIND, UINT64_C(1) << 61, 16));
}

static void growth_keeps_contents_and_zeroes_the_rest(void) {
    uint32_t *p = avo_mem_alloc(3, 4);
    for (uint32_t i = 0; i < 3; i++) p[i] = i + 1;
    p = avo_mem_grow(p, 3, 1000, 4);
    for (uint32_t i = 0; i < 1000; i++) CHECK(p[i] == (i < 3 ? i + 1 : 0));
    EXPECT_TRAP("memory", p = avo_mem_grow(p, 1000, UINT64_MAX, 4));
    CHECK(p[2] == 3);
    EXPECT_TRAP("internal", p = avo_mem_grow(p, 1000, 10, 4));
    avo_mem_free(p);
}

static void scalars_use_their_natural_width(void) {
    /* One record with every scalar slot, laid out as RFC-0002 requires. */
    typedef struct { avo_obj h; uint8_t unit; bool b; int8_t i8; uint8_t u8; int16_t i16; uint16_t u16; int32_t i32;
                     uint32_t u32; float f32; int64_t i64; uint64_t u64; double f64; avo_id id; } all;
    all *r = avo_obj_new(KIND, AVO_C_RECORD, sizeof(all));
    CHECK(r->h.rc == 1 && r->h.kind == KIND && avo_class_of(&r->h) == AVO_C_RECORD);
    CHECK(!r->b && r->i64 == 0 && r->f64 == 0.0 && r->id.pool_id == 0);
    r->i8 = INT8_MIN, r->u16 = UINT16_MAX, r->i64 = INT64_MIN, r->u64 = UINT64_MAX, r->f32 = -0.5f, r->b = true;
    r->id = (avo_id){7, 8, 9};
    CHECK(r->i8 == INT8_MIN && r->u16 == UINT16_MAX && r->i64 == INT64_MIN && r->u64 == UINT64_MAX && r->f32 == -0.5f);
    CHECK(r->b && r->u8 == 0 && r->i16 == 0 && r->id.generation == 9);
    avo_obj_free(&r->h);
}

static void strings_own_their_bytes(void) {
    char text[] = "caf\xc3\xa9\0x";
    avo_str *s = avo_str_new(text, 7);
    text[0] = 'X';
    CHECK(s->length == 7 && s->h.kind == AVO_T_STR && memcmp(s->data, "caf\xc3\xa9\0x", 7) == 0);
    avo_str *empty = avo_str_new(NULL, 0);
    CHECK(empty->length == 0 && empty->data != NULL);
    avo_obj_free(&s->h);
    avo_drop(empty);
}

static void lists_grow_on_demand(void) {
    avo_list *l = avo_list_new(KIND, 0, 8);
    CHECK(l->data == NULL && l->capacity == 0);
    uint64_t moves = 0;
    for (int64_t i = 0; i < 10000; i++) {
        uint64_t before = l->capacity;
        avo_list_reserve(l, 1, 8);
        moves += l->capacity != before;
        ((int64_t *)l->data)[l->length++] = i;
    }
    CHECK(moves < 16); /* geometric growth */
    for (int64_t i = 0; i < 10000; i++) CHECK(((int64_t *)l->data)[i] == i);
    EXPECT_TRAP("memory", avo_list_reserve(l, UINT64_MAX, 8));
    EXPECT_TRAP("memory", avo_list_reserve(l, UINT64_C(1) << 61, 8));
    CHECK(l->length == 10000 && ((int64_t *)l->data)[9999] == 9999);
    avo_obj_free(&l->h);
}

/* What generated code does for `Pair { name: "..", items: [..] }`: build parts, store them, release on exit. */
typedef struct { avo_obj h; avo_str *name; avo_list *items; } pair;

static void free_pair(pair *p) {
    if (!p) return;
    if (p->name) avo_obj_free(&p->name->h);
    if (p->items) {
        for (uint64_t i = 0; i < p->items->length; i++) avo_obj_free(((avo_obj **)p->items->data)[i]);
        avo_obj_free(&p->items->h);
    }
    avo_obj_free(&p->h);
}

static void build_pair(pair *volatile *slot) {
    pair *p = avo_obj_new(KIND, AVO_C_RECORD, sizeof(pair));
    *slot = p;
    p->name = avo_str_new("name", 4);
    p->items = avo_list_new(KIND + 1, 1, sizeof(avo_str *));
    for (int i = 0; i < 6; i++) {
        avo_list_reserve(p->items, 1, sizeof(avo_str *));
        avo_str *s = avo_str_new("item", 4);
        ((avo_str **)p->items->data)[p->items->length++] = s;
    }
}

static void scope_end_releases_nested_values(void) {
    pair *volatile p = NULL;
    build_pair(&p);
    CHECK(p->items->length == 6 && avo_mem_live() >= 10);
    free_pair(p);
}

/* Fails each allocation of the build in turn. The value must be releasable in every partial state. */
static void partial_values_can_be_released(void) {
    volatile uint64_t steps = 0;
    for (;; steps++) {
        pair *volatile p = NULL;
        jmp_buf env;
        avo_test_trap = &env;
        avo_test_fail_alloc(steps);
        volatile bool done = false;
        if (setjmp(env) == 0) {
            build_pair(&p);
            done = true;
        } else {
            CHECK(strcmp(avo_test_trap_text, "memory") == 0);
        }
        avo_test_trap = NULL;
        avo_test_fail_alloc(UINT64_MAX);
        free_pair(p);
        if (done) break;
        CHECK(steps < 100);
    }
    /* record, name, list, list buffer, 6 strings, growth 1 -> 4 -> 8 */
    CHECK(steps == 12);
}

static void failed_constructors_keep_nothing(void) {
    avo_test_fail_alloc(1);
    EXPECT_TRAP("memory", avo_list_new(KIND, 4, 8));
    avo_test_fail_alloc(1);
    EXPECT_TRAP("memory", avo_closure_new(KIND, some_code, 2, 16));
}

static void failed_growth_keeps_the_list(void) {
    avo_list *l = avo_list_new(KIND, 2, 8);
    ((int64_t *)l->data)[0] = 11, ((int64_t *)l->data)[1] = 12, l->length = 2;
    void *data = l->data;
    avo_test_fail_alloc(0);
    EXPECT_TRAP("memory", avo_list_reserve(l, 1, 8));
    CHECK(l->data == data && l->capacity == 2 && l->length == 2 && ((int64_t *)l->data)[1] == 12);
    avo_obj_free(&l->h);
}

static void closures_own_their_captures(void) {
    avo_closure *none = avo_closure_new(KIND, some_code, 0, 0);
    CHECK(none->captures == NULL && none->code == some_code);
    avo_closure *two = avo_closure_new(KIND, some_code, 2, 16);
    ((int64_t *)two->captures)[1] = 5;
    CHECK(two->capture_count == 2);
    avo_obj_free(&none->h);
    avo_obj_free(&two->h);
}

static void defects_are_reported(void) {
    static avo_str fixed = {{1, AVO_T_STR, AVO_C_STR | AVO_F_IMMORTAL}, 0, 0, (const uint8_t *)""};
    EXPECT_TRAP("internal", avo_obj_free(&fixed.h));
    avo_obj *o = avo_obj_new(KIND, (avo_class)77, sizeof(avo_obj));
    EXPECT_TRAP("internal", avo_obj_free(o));
    avo_mem_free(o);
    EXPECT_TRAP("internal", avo_obj_new(KIND, AVO_C_RECORD, 8));
#ifdef AVO_RT_CHECK
    void *p = avo_mem_alloc(1, 8);
    avo_mem_free(p);
    EXPECT_TRAP("internal", avo_mem_free(p));
    uint64_t foreign[8] = {0};
    EXPECT_TRAP("internal", avo_mem_free(foreign + 4));
#endif
}

int main(int argc, char **argv) {
    avo_rt_start(AVO_ABI_VERSION, NULL, 0);
    if (argc > 1) {
        printf("before\n");
        if (strcmp(argv[1], "exit") == 0) avo_exit(7);
        if (strcmp(argv[1], "trap") == 0) avo_trap("E3099", "assertion failed", "main.avo:3:5");
        if (strcmp(argv[1], "memory") == 0) avo_mem_alloc(UINT64_C(1) << 62, 16);
        return 0;
    }
    RUN(memory_is_zeroed_and_aligned);
    RUN(impossible_sizes_trap);
    RUN(growth_keeps_contents_and_zeroes_the_rest);
    RUN(scalars_use_their_natural_width);
    RUN(strings_own_their_bytes);
    RUN(lists_grow_on_demand);
    RUN(scope_end_releases_nested_values);
    RUN(partial_values_can_be_released);
    RUN(failed_constructors_keep_nothing);
    RUN(failed_growth_keeps_the_list);
    RUN(closures_own_their_captures);
    RUN(defects_are_reported);
    CHECK(avo_mem_live() == 0);
    return test_report();
}
