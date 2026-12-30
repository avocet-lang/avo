/* String operations. The expected results are those of the baseline compiler (docs/design/numeric-and-collections.md). */
#include "test.h"

typedef struct some_i64 { avo_tagged t; int64_t value; } some_i64;

enum { L_STR = AVO_T_FIRST, O_I64, TABLE_SIZE };

static const avo_field f[] = {{0, AVO_T_STR}, {offsetof(some_i64, value), 7}};
static const uint32_t option[] = {0, 0, 1};
static const avo_desc table[TABLE_SIZE] = {
    [7] = {"i64", f, option, 0, 0, 0, AVO_S_I64, 0, 0, 0},
    [AVO_T_STR] = {"str", f, option, 0, 0, 0, AVO_S_OBJ, AVO_C_STR, 0, 0},
    [L_STR] = {"[str]", f, option, 1, 0, 8, AVO_S_OBJ, AVO_C_LIST, 1, 0},
    [O_I64] = {"i64?", f + 1, option, 1, 2, sizeof(some_i64), AVO_S_OBJ, AVO_C_TAGGED, 0, 0},
};

/* Arguments of the operation under test. They stay alive until the check is over. */
static avo_str *held[8];
static int held_count;

static avo_str *text(const char *s) { return held[held_count++] = avo_str_new(s, strlen(s)); }

static void release_held(void) {
    while (held_count) avo_drop(held[--held_count]);
}

static bool is(avo_str *s, const char *want) {
    bool ok = s->length == strlen(want) && memcmp(s->data, want, s->length) == 0;
    if (!ok) printf("got \"%.*s\", want \"%s\"\n", (int)s->length, (const char *)s->data, want);
    avo_drop(s);
    release_held();
    return ok;
}

static bool list_is(avo_list *l, uint64_t length, const char *want) {
    bool ok = l->length == length;
    if (!ok) printf("got %llu parts\n", (unsigned long long)l->length);
    avo_str *joined = avo_list_join(l, text("|"));
    avo_drop(l);
    return is(joined, want) && ok;
}

/* `none` stands for an absent result. */
#define none INT64_C(-77)
static bool int_is(avo_tagged *t, int64_t want) {
    int64_t got = t->tag == AVO_SOME ? ((some_i64 *)t)->value : none;
    avo_drop(t);
    release_held();
    if (got != want) printf("got %lld, want %lld\n", (long long)got, (long long)want);
    return got == want;
}

static void case_mapping(void) {
    CHECK(is(avo_str_to_upper(text("straße ŉ ﬁ ΑΣ İ i ı ǆ é ᾳ ა ꭰ az")), "STRASSE ʼN FI ΑΣ İ I I Ǆ É ΑΙ Ა Ꭰ AZ"));
    CHECK(is(avo_str_to_lower(text("STRASSE ΑΣ ΣΑΣ. ΑΣΑ İI Ǆ É Σ Ω ẞ [")), "strasse ας σας. ασα i̇i ǆ é σ ω ß ["));
    CHECK(is(avo_str_to_lower(text("ΑΣ1")), "ας1"));
    CHECK(is(avo_str_to_lower(text("ΑΣ́")), "ας́"));
    CHECK(is(avo_str_to_lower(text("1Σ")), "1σ"));
    CHECK(is(avo_str_to_lower(text("Α.Σ.Α")), "α.σ.α"));
    CHECK(is(avo_str_to_upper(text("")), ""));
}

static void trimming_and_padding(void) {
    const char *spaces = "\u00a0\u2003 x\xc2\x85\ufeff\t\v";
    CHECK(is(avo_str_trim(text(spaces), true, true), "x\xc2\x85\ufeff"));
    CHECK(is(avo_str_trim(text(spaces), true, false), "x\xc2\x85\ufeff\t\v"));
    CHECK(is(avo_str_trim(text(" é "), false, true), " é"));
    CHECK(is(avo_str_trim(text(" \n\u3000"), true, true), ""));
    CHECK(is(avo_str_pad(text("ab"), 7, text("xyz"), true), "xxxxxab"));
    CHECK(is(avo_str_pad(text("ab"), 7, text("xyz"), false), "abxxxxx"));
    CHECK(is(avo_str_pad(text("é"), 3, text(""), true), "  é"));
    CHECK(is(avo_str_pad(text("abc"), -1, text("x"), true), "abc"));
    CHECK(is(avo_str_pad(text("ab"), 4, text("éa"), true), "ééab"));
}

static void slices_round_down_to_characters(void) {
    const char *e = "aé한😀z";
    CHECK(is(avo_str_slice(text(e), 0, 2), "a"));
    CHECK(is(avo_str_slice(text(e), 2, 4), "é"));
    CHECK(is(avo_str_slice(text(e), 3, 1), ""));
    CHECK(is(avo_str_slice(text(e), -5, 100), e));
    CHECK(is(avo_str_slice(text(e), 6, 10), "😀"));
    CHECK(is(avo_str_slice(text(e), INT64_MAX, -1), ""));
    CHECK(avo_str_char_count((const uint8_t *)e, strlen(e)) == 5);
}

static void splitting(void) {
    CHECK(list_is(avo_str_split(text("a,b,,c,"), text(","), L_STR), 5, "a|b||c|"));
    CHECK(list_is(avo_str_split(text(""), text(","), L_STR), 1, ""));
    CHECK(list_is(avo_str_split(text("aé"), text(""), L_STR), 2, "a|é"));
    CHECK(list_is(avo_str_split(text(""), text(""), L_STR), 0, ""));
    CHECK(list_is(avo_str_split(text("aaaa"), text("aa"), L_STR), 3, "||"));
    CHECK(list_is(avo_str_lines(text("a\nb\r\nc\r\r\n\nd\r"), L_STR), 5, "a|b|c\r||d\r"));
    CHECK(list_is(avo_str_lines(text("\n"), L_STR), 1, ""));
    CHECK(list_is(avo_str_lines(text(""), L_STR), 0, ""));
    CHECK(list_is(avo_str_lines(text("x\r\n"), L_STR), 1, "x"));
    CHECK(list_is(avo_str_chars(text("aé한😀"), L_STR), 4, "a|é|한|😀"));
    CHECK(is(avo_str_char_at(text("aé한😀"), 0), "a") && is(avo_str_char_at(text("aé한😀"), 1), "é"));
    CHECK(is(avo_str_char_at(text("aé한😀"), 3), "한") && is(avo_str_char_at(text("aé한😀"), 6), "😀"));
}

static void searching(void) {
    CHECK(int_is(avo_str_find(text("abc"), text(""), O_I64), 0));
    CHECK(int_is(avo_str_find(text("abc"), text("c"), O_I64), 2));
    CHECK(int_is(avo_str_find(text("abc"), text("abcd"), O_I64), none));
    CHECK(int_is(avo_str_find(text("éa"), text("a"), O_I64), 2));
    CHECK(avo_str_contains(text(""), text("")) && avo_str_starts_with(text("abc"), text("ab")) && !avo_str_starts_with(text("abc"), text("bc")));
    release_held();
    CHECK(avo_str_ends_with(text("abc"), text("bc")) && !avo_str_ends_with(text("bc"), text("abc")));
    release_held();
    CHECK(is(avo_str_replace(text("aaa"), text(""), text("x")), "aaa"));
    CHECK(is(avo_str_replace(text("aaa"), text("aa"), text("b")), "ba"));
    CHECK(is(avo_str_replace(text("abab"), text("ab"), text("")), ""));
    CHECK(is(avo_str_replace(text("a.b.c"), text("."), text("--")), "a--b--c"));
    CHECK(is(avo_str_repeat(text("ab"), 3), "ababab"));
    CHECK(is(avo_str_repeat(text("ab"), -3), ""));
    CHECK(is(avo_str_repeat(text(""), INT64_MAX), ""));
    EXPECT_TRAP("memory", avo_str_repeat(text("ab"), INT64_MAX));
    release_held();
    CHECK(is(avo_str_concat(text("ab"), text("é")), "abé"));
    CHECK(avo_str_compare(text("a"), text("b")) == -1 && avo_str_compare(text("ab"), text("a")) == 1 && avo_str_compare(text("é"), text("z")) == 1);
    release_held();
}

/* Texts over two letters have many partial matches, which reach the rolling hash as well. */
static void search_agrees_with_a_simple_one(void) {
    uint32_t state = 3;
    for (int round = 0; round < 3000; round++) {
        char t[1200], p[80];
        state = state * 1103515245u + 12345u;
        size_t n = (state >> 16) % sizeof(t), m = 1 + (state >> 8) % (sizeof(p) - 1);
        for (size_t i = 0; i < n; i++) t[i] = i % 97 == 96 ? 'b' : 'a';
        for (size_t i = 0; i < m; i++) p[i] = 'a';
        if (round % 3) p[(state >> 5) % m] = 'b';
        int64_t want = none;
        for (size_t i = 0; i + m <= n && want == none; i++) if (memcmp(t + i, p, m) == 0) want = (int64_t)i;
        held[held_count++] = avo_str_new(t, n);
        held[held_count++] = avo_str_new(p, m);
        CHECK(int_is(avo_str_find(held[0], held[1], O_I64), want));
    }
}

/* Takes minutes if the time depends on the product of the lengths. */
static void search_takes_linear_time(void) {
    enum { N = 4000000, M = 40000 };
    uint8_t *bytes;
    avo_str *t = avo_str_uninit(N, &bytes);
    memset(bytes, 'a', N);
    avo_str *p = avo_str_uninit(M, &bytes);
    memset(bytes, 'a', M);
    bytes[M - 1] = 'b';
    CHECK(!avo_str_contains(t, p));
    memset(bytes, 'a', M);
    bytes[M / 2] = 'b';
    avo_str *x = avo_str_new("xy", 2), *same = avo_str_replace(t, p, x);
    CHECK(avo_str_equal(same, t));
    avo_drop(same);
    avo_drop(x);
    avo_drop(p);
    avo_drop(t);
}

static void integers(void) {
    static const struct { const char *s; int64_t want; } cases[] = {
        {"5", 5}, {" 5", none}, {"+5", 5}, {"-5", -5}, {"--5", none}, {"+", none}, {"", none}, {"9223372036854775807", INT64_MAX},
        {"9223372036854775808", none}, {"-9223372036854775808", INT64_MIN}, {"-9223372036854775809", none}, {"1_000", none}, {"0x10", none},
        {"٣", none}, {"007", 7}, {"-0", 0}, {"99999999999999999999999", none},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) CHECK(int_is(avo_str_parse_int(text(cases[i].s), O_I64), cases[i].want));
}

int main(void) {
    avo_rt_start(AVO_ABI_VERSION, table, TABLE_SIZE);
    RUN(case_mapping);
    RUN(trimming_and_padding);
    RUN(slices_round_down_to_characters);
    RUN(splitting);
    RUN(searching);
    RUN(search_agrees_with_a_simple_one);
    RUN(search_takes_linear_time);
    RUN(integers);
    return test_report();
}
