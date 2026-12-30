/* What crosses to C: pins, buffers, pointers and text (docs/rfcs/0008-ffi.md). tests/ffi covers callbacks with whole programs. */
#include "test.h"

typedef struct guard { avo_obj h; void *pinned; } guard;
typedef struct some_ptr { avo_tagged t; void *value; } some_ptr;

enum { L_I64 = AVO_T_FIRST, PTR, GUARD, O_PTR, TABLE_SIZE };

static const avo_field f[] = {{0, 7}, {offsetof(guard, pinned), PTR}, {offsetof(some_ptr, value), PTR}};
static const uint32_t option[] = {0, 0, 1};
static const avo_desc table[TABLE_SIZE] = {
    [7] = {"i64", f, option, 0, 0, 0, AVO_S_I64, 0, 0, 0},
    [AVO_T_STR] = {"str", f, option, 0, 0, 0, AVO_S_OBJ, AVO_C_STR, 0, 0},
    [L_I64] = {"[i64]", f, option, 1, 0, 8, AVO_S_OBJ, AVO_C_LIST, 0, 0},
    [PTR] = {"ffi.Ptr<i64>", f, option, 0, 0, 0, AVO_S_PTR, 0, 0, 0},
    [GUARD] = {"ffi.PinGuard<[i64]>", f + 1, option, 1, 0, sizeof(guard), AVO_S_OBJ, AVO_C_RECORD, 0, 0},
    [O_PTR] = {"ffi.Ptr<i64>?", f + 2, option, 1, 2, sizeof(some_ptr), AVO_S_OBJ, AVO_C_TAGGED, 0, 0},
};

static avo_list *numbers(int64_t n) {
    avo_list *l = avo_list_new(L_I64, (uint64_t)n, 8);
    for (int64_t i = 0; i < n; i++) ((int64_t *)l->data)[i] = i;
    l->length = (uint64_t)n;
    return l;
}

static void a_pin_outlives_the_owner(void) {
    avo_list *l = numbers(3);
    const int64_t *kept = avo_ffi_bytes(l);
    void *g = avo_ffi_pin(l, GUARD);
    CHECK(avo_ffi_bytes(g) == kept);
    avo_drop(l);
    CHECK(kept[2] == 2);
    avo_ffi_release(g);
    CHECK(avo_ffi_bytes(g) == NULL);
    avo_ffi_release(g);
    avo_drop(g);
}

static void c_writes_into_a_pinned_buffer_and_a_program_does_not(void) {
    avo_list *l = numbers(2);
    void *a = avo_ffi_pin(l, GUARD);
    void *b = avo_ffi_pin(l, GUARD);
    CHECK(avo_ffi_unique(l) == l);
    avo_list *shared = avo_dup(l);
    avo_list *copy = avo_ffi_unique(l);
    CHECK(copy != shared && ((int64_t *)copy->data)[1] == 1);
    avo_drop(copy);
    avo_list *changed = avo_unique(shared);
    CHECK(changed != avo_ffi_bytes(a) && changed->data != avo_ffi_bytes(a));
    avo_drop(changed);
    avo_ffi_release(b);
    CHECK(((const int64_t *)avo_ffi_bytes(a))[1] == 1);
    avo_ffi_release(a);
    avo_drop(a);
    avo_drop(b);
}

static void static_values_can_be_pinned(void) {
    static avo_str fixed = {{1, AVO_T_STR, AVO_C_STR | AVO_F_IMMORTAL}, 2, 2, (const uint8_t *)"ab"};
    void *g = avo_ffi_pin(&fixed, GUARD);
    CHECK(avo_ffi_bytes(g) == fixed.data);
    avo_ffi_release(g);
    avo_drop(g);
    CHECK(fixed.h.rc == 1 && fixed.h.flags == (AVO_C_STR | AVO_F_IMMORTAL));
}

static void too_many_pins_are_an_error(void) {
    avo_list *l = numbers(1);
    uint32_t flags = l->h.flags;
    l->h.flags = flags + (UINT32_MAX / AVO_PIN) * AVO_PIN;
    uint64_t live = avo_mem_live();
    void *g = NULL;
    EXPECT_TRAP("E3099", g = avo_ffi_pin(l, GUARD));
    CHECK(!g && l->h.rc == 1);
    l->h.flags = flags;
    CHECK(avo_mem_live() == live);
    avo_drop(l);
}

static void an_empty_list_has_an_address(void) {
    avo_list *l = numbers(0);
    CHECK(avo_ffi_bytes(l) != NULL);
    avo_drop(l);
}

static void pointers_become_optionals(void) {
    int64_t n = 5;
    avo_tagged *some = avo_ffi_pointer(&n, O_PTR), *none = avo_ffi_pointer(NULL, O_PTR);
    CHECK(some->tag == AVO_SOME && avo_ffi_raw(some) == &n && !avo_ffi_is_null(avo_ffi_raw(some)));
    CHECK(none->tag == AVO_NONE && avo_ffi_is_null(avo_ffi_raw(none)));
    avo_drop(some);
    avo_drop(none);
}

static void text_is_copied_as_utf8(void) {
    static const struct { const char *text, *copy; } cases[] = {
        {"", ""}, {"abc", "abc"}, {"\xc3\xa9", "\xc3\xa9"}, {"a\xff", "a\xef\xbf\xbd"}, {"\xe2\x82z", "\xef\xbf\xbdz"}, {"\xed\xa0\x80", "\xef\xbf\xbd\xef\xbf\xbd\xef\xbf\xbd"},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); i++) {
        char text[8];
        memcpy(text, cases[i].text, strlen(cases[i].text) + 1);
        CHECK(avo_ffi_view_len(avo_ffi_c_str_view(text)) == (int64_t)strlen(text));
        avo_str *s = avo_ffi_to_owned(text);
        CHECK(s->length == strlen(cases[i].copy) && memcmp(s->data, cases[i].copy, s->length) == 0);
        avo_drop(s);
    }
}

/* C reads up to the zero byte, whatever made the string. */
static void every_string_ends_with_zero(void) {
    for (int c = 1; c < 128; c++) {
        char one[2] = {(char)c, 0};
        avo_str *s = avo_str_new(one, 1);
        CHECK(strlen((const char *)avo_ffi_bytes(s)) == 1);
        avo_drop(s);
    }
    for (size_t n = 0; n < 70; n++) {
        char text[70];
        memset(text, 'x', sizeof(text));
        avo_str *s = avo_str_new(text, n);
        CHECK(strlen((const char *)avo_ffi_bytes(s)) == n);
        avo_drop(s);
    }
}

static void failed_allocations_leave_nothing(void) {
    avo_list *l = numbers(1);
    int64_t n = 0;
    EXPECT_TRAP("memory", (avo_test_fail_alloc(0), avo_ffi_pin(l, GUARD)));
    CHECK(l->h.rc == 1 && l->h.flags / AVO_PIN == 0);
    EXPECT_TRAP("memory", (avo_test_fail_alloc(0), avo_ffi_pointer(&n, O_PTR)));
    avo_drop(l);
}

int main(void) {
    avo_rt_start(AVO_ABI_VERSION, table, TABLE_SIZE);
    RUN(a_pin_outlives_the_owner);
    RUN(c_writes_into_a_pinned_buffer_and_a_program_does_not);
    RUN(static_values_can_be_pinned);
    RUN(too_many_pins_are_an_error);
    RUN(an_empty_list_has_an_address);
    RUN(pointers_become_optionals);
    RUN(text_is_copied_as_utf8);
    RUN(every_string_ends_with_zero);
    RUN(failed_allocations_leave_nothing);
    return test_report();
}
