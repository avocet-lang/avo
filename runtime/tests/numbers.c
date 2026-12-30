/* Text of numbers and the inline operations of generated code. The expected texts are those of the baseline compiler
   (docs/design/numeric-and-collections.md); random values are compared with the C library. */
#include "../avo_ops.h"
#include "test.h"

typedef struct some_f64 { avo_tagged t; double value; } some_f64;

enum { O_F64 = AVO_T_FIRST, TABLE_SIZE };

static const avo_field f[] = {{offsetof(some_f64, value), 13}};
static const uint32_t option[] = {0, 0, 1};
static const avo_desc table[TABLE_SIZE] = {
    [13] = {"f64", f, option, 0, 0, 0, AVO_S_F64, 0, 0, 0},
    [AVO_T_STR] = {"str", f, option, 0, 0, 0, AVO_S_OBJ, AVO_C_STR, 0, 0},
    [O_F64] = {"f64?", f, option, 1, 2, sizeof(some_f64), AVO_S_OBJ, AVO_C_TAGGED, 0, 0},
};

static bool is(avo_str *s, const char *want) {
    bool ok = s->length == strlen(want) && memcmp(s->data, want, s->length) == 0;
    if (!ok) printf("got \"%.*s\", want \"%s\"\n", (int)s->length, (const char *)s->data, want);
    avo_drop(s);
    return ok;
}

#define FORMAT(name, T)                                                    \
    static avo_str *format_##name(T value, avo_format format) {            \
        avo_sb b;                                                          \
        avo_sb_start(&b);                                                  \
        avo_sb_##name(&b, value, &format);                                 \
        return avo_sb_finish(&b);                                          \
    }
FORMAT(i64, int64_t)
FORMAT(u64, uint64_t)
FORMAT(f64, double)
FORMAT(bool, bool)
FORMAT(str, const avo_str *)

/* The kind, width and precision of a spec and its other fields. */
#define SPEC(k, w, p, ...) ((avo_format){.kind = (k), .width = (w), .precision = (p), __VA_ARGS__})

static void integers(void) {
    CHECK(is(avo_i64_to_str(INT64_MIN), "-9223372036854775808"));
    CHECK(is(avo_i64_to_str(0), "0"));
    CHECK(is(avo_u64_to_str(UINT64_MAX), "18446744073709551615"));
    CHECK(is(avo_bool_to_str(true), "true"));
    CHECK(is(format_i64(-255, SPEC('x', -1, -1, .sign = false)), "-ff"));
    CHECK(is(format_i64(INT64_MIN, SPEC('b', -1, -1, .sign = false)), "-1000000000000000000000000000000000000000000000000000000000000000"));
    CHECK(is(format_u64(255, SPEC('X', -1, -1, .sign = true)), "+FF"));
    CHECK(is(format_u64(8, SPEC('o', 4, -1, .sign = false)), "  10"));
    CHECK(is(format_i64(-42, SPEC(0, 6, -1, .zero = true)), "-00042"));
    CHECK(is(format_i64(-42, SPEC(0, 6, -1, .zero = true, .align = AVO_ALIGN_LEFT)), "-42   "));
    CHECK(is(format_i64(7, SPEC(0, 4, -1, .fill = "é", .align = AVO_ALIGN_CENTER)), "é7éé"));
    CHECK(is(format_i64(1234, SPEC(0, 2, -1, .sign = false)), "1234"));
}

static void texts(void) {
    avo_str *s = avo_str_new("añb", 4);
    CHECK(is(format_str(s, SPEC(0, -1, 2, .sign = false)), "añ"));
    CHECK(is(format_str(s, SPEC(0, 5, 9, .sign = false)), "añb  "));
    CHECK(is(format_str(s, SPEC(0, 6, -1, .align = AVO_ALIGN_RIGHT, .fill = "→")), "→→→añb"));
    CHECK(is(format_str(s, SPEC(0, -1, 0, .sign = false)), ""));
    CHECK(is(format_bool(false, SPEC(0, 7, -1, .zero = true)), "false  "));
    avo_drop(s);
    /* The builder moves to the heap and pads there. */
    avo_sb b;
    avo_sb_start(&b);
    for (int i = 0; i < 1000; i++) avo_sb_i64(&b, i, &SPEC(0, 3, -1, .zero = true));
    avo_str *all = avo_sb_finish(&b);
    CHECK(all->length == 3000 && memcmp(all->data + 2991, "997998999", 9) == 0);
    avo_drop(all);
}

static void floats(void) {
    CHECK(is(avo_f64_to_str(0.1 + 0.2), "0.30000000000000004"));
    CHECK(is(avo_f64_to_str(-0.0), "-0"));
    CHECK(is(avo_f64_to_str((double)NAN), "NaN"));
    CHECK(is(avo_f64_to_str(-HUGE_VAL), "-inf"));
    CHECK(is(avo_f64_to_str(1e20), "100000000000000000000"));
    CHECK(is(avo_f64_to_str(1e-6), "0.000001"));
    CHECK(is(avo_f64_to_str(18446744073709551616.0), "18446744073709552000"));
    CHECK(is(avo_f64_to_str((double)0.1f), "0.10000000149011612"));
    CHECK(is(avo_f64_to_str(9007199254740992.0), "9007199254740992"));
    CHECK(is(format_f64(5e-324, SPEC('e', -1, -1, .sign = false)), "5e-324"));
    CHECK(is(format_f64(2.2250738585072014e-308, SPEC('e', -1, -1, .sign = false)), "2.2250738585072014e-308"));
    CHECK(is(format_f64(1.7976931348623157e308, SPEC('e', -1, -1, .sign = false)), "1.7976931348623157e308"));
    CHECK(is(avo_f64_to_fixed(1.25, 1), "1.2"));
    CHECK(is(avo_f64_to_fixed(1.35, 1), "1.4"));
    CHECK(is(avo_f64_to_fixed(2.5, 0), "2"));
    CHECK(is(avo_f64_to_fixed(3.5, -1), "4"));
    CHECK(is(avo_f64_to_fixed(9.996, 2), "10.00"));
    CHECK(is(avo_f64_to_fixed(-0.0, 2), "-0.00"));
    CHECK(is(avo_f64_to_fixed(-0.001, 2), "-0.00"));
    CHECK(is(avo_f64_to_fixed(0.1, 99), "0.10000000000000001"));
    CHECK(is(format_f64(-0.0, SPEC(0, -1, 2, .sign = false)), "0.00"));
    CHECK(is(format_f64(0.0004, SPEC(0, -1, 2, .sign = false)), "0.00"));
    CHECK(is(format_f64(1234.5, SPEC('e', -1, -1, .sign = false)), "1.2345e3"));
    CHECK(is(format_f64(1234.5, SPEC('e', -1, 2, .sign = false)), "1.23e3"));
    CHECK(is(format_f64(9.996, SPEC('e', -1, 2, .sign = false)), "1.00e1"));
    CHECK(is(format_f64(0, SPEC('e', -1, 2, .sign = false)), "0.00e0"));
    CHECK(is(format_f64(-1.5, SPEC(0, 8, 2, .zero = true)), "-0001.50"));
    CHECK(is(format_f64(HUGE_VAL, SPEC(0, 5, -1, .sign = true)), " +inf"));
    avo_str *deep = format_f64(5e-324, SPEC(0, -1, 3000, .sign = false));
    CHECK(deep->length == 3002 && deep->data[3001] == '0' && deep->data[325] == '4');
    avo_drop(deep);
}

static uint64_t state = 88172645463325252u;
static uint64_t next_random(void) {
    state ^= state << 13;
    state ^= state >> 7;
    return state ^= state << 17;
}

static void random_floats(void) {
    for (int i = 0; i < 20000; i++) {
        uint64_t bits = next_random();
        if (i % 5 == 0) bits &= UINT64_MAX << 52; /* powers of two, whose lower neighbour is closer */
        double x = fabs(avo_f64_bits(bits));
        if (!(x <= 1.7976931348623157e308)) continue;
        char want[2000];
        avo_str *shortest = format_f64(x, SPEC('e', -1, -1, .sign = false));
        memcpy(want, shortest->data, shortest->length);
        want[shortest->length] = '\0';
        CHECK(strtod(want, NULL) == x);
        int digits = (int)(strchr(want, 'e') - want) - (strchr(want, '.') ? 1 : 0);
        if (digits > 1) {
            snprintf(want, sizeof(want), "%.*e", digits - 2, x);
            CHECK(strtod(want, NULL) != x);
        }
        avo_drop(shortest);
        int precision = (int)(next_random() % 20);
        snprintf(want, sizeof(want), "%.*f", precision, x);
        CHECK(is(format_f64(x, SPEC(0, -1, precision, .sign = false)), want));
        double small = (double)(next_random() % 100000) / 64; /* many ties */
        snprintf(want, sizeof(want), "%.*f", precision % 6, small);
        CHECK(is(format_f64(small, SPEC(0, -1, precision % 6, .sign = false)), want));
    }
}

static bool parses(const char *text, uint64_t want) {
    avo_str *s = avo_str_new(text, strlen(text));
    avo_tagged *t = avo_str_parse_float(s, O_F64);
    uint64_t bits = 0;
    if (t->tag == AVO_SOME) memcpy(&bits, &((some_f64 *)t)->value, sizeof(bits));
    bool ok = t->tag == AVO_SOME && bits == want;
    avo_drop(t);
    avo_drop(s);
    return ok;
}

static bool rejected(const char *text) {
    avo_str *s = avo_str_new(text, strlen(text));
    avo_tagged *t = avo_str_parse_float(s, O_F64);
    bool ok = t->tag == AVO_NONE;
    avo_drop(t);
    avo_drop(s);
    return ok;
}

static void parsing(void) {
    CHECK(parses("1.5", UINT64_C(0x3ff8000000000000)));
    CHECK(parses("+1.", UINT64_C(0x3ff0000000000000)));
    CHECK(parses("-.5E0", UINT64_C(0xbfe0000000000000)));
    CHECK(parses("-0", UINT64_C(0x8000000000000000)));
    CHECK(parses("1e400", UINT64_C(0x7ff0000000000000)));
    CHECK(parses("1e-400", 0));
    CHECK(parses("-InFinity", UINT64_C(0xfff0000000000000)));
    CHECK(parses("inf", UINT64_C(0x7ff0000000000000)));
    /* Halfway between two values, and just above it after more digits than any buffer holds. */
    CHECK(parses("9007199254740993", UINT64_C(0x4340000000000000)));
    CHECK(parses("9007199254740993.00000000000000000000000000000000000000000000000000000000000000000000000001", UINT64_C(0x4340000000000001)));
    const char *bad[] = {"", "+", ".", "1 ", " 1", "1e", "1e+", "e5", "1_0", "0x10", "1.2.3", "infin", "1f", "--1"};
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) CHECK(rejected(bad[i]));
}

#define TRAPS(code, message, expression)                    \
    do {                                                    \
        EXPECT_TRAP(code, (void)(expression));              \
        CHECK(strcmp(avo_test_trap_message, message) == 0); \
    } while (0)

static void operations(void) {
    CHECK(avo_add_i8(100, 27, "") == 127 && avo_sub_u16(3, 3, "") == 0 && avo_mul_i32(-65536, 32768, "") == INT32_MIN);
    TRAPS("E3021", "Integer overflow: the value does not fit in 'i8'.", avo_add_i8(100, 28, ""));
    TRAPS("E3021", "Integer overflow: unsigned underflow in 'u8'.", avo_sub_u8(1, 2, ""));
    TRAPS("E3021", "Integer overflow: the value does not fit in 'u64'.", avo_mul_u64(UINT64_MAX, 2, ""));
    TRAPS("E3020", "Integer division by zero.", avo_div_i64(1, 0, ""));
    TRAPS("E3020", "Integer remainder by zero.", avo_rem_u32(1, 0, ""));
    TRAPS("E3021", "Integer overflow: division of minimum 'i64' by -1.", avo_div_i64(INT64_MIN, -1, ""));
    TRAPS("E3021", "Integer overflow: cannot negate minimum 'i16'.", avo_neg_i16(INT16_MIN, ""));
    TRAPS("E3021", "Integer overflow: cannot negate minimum 'i32'.", avo_abs_i32(INT32_MIN, ""));
    CHECK(avo_rem_i64(INT64_MIN, -1, "") == 0 && avo_rem_i64(-7, 3, "") == -1 && avo_div_i64(-7, 2, "") == -3);
    CHECK(avo_shl_i8(1, 7) == INT8_MIN && avo_shl_u8(128, 1) == 0 && avo_shr_i8(-1, 1) == -1 && avo_shl_i64(-1, 63) == INT64_MIN);
    CHECK(avo_shift_count(31, "i64", 32, "i32", "") == 31);
    TRAPS("E3024", "Invalid shift count -1 (i64) for i32 (32-bit integer).", avo_shift_count(-1, "i64", 32, "i32", ""));
    TRAPS("E3024", "Invalid shift count 18446744073709551615 (u64) for u8 (8-bit integer).", avo_shift_count_unsigned(UINT64_MAX, "u64", 8, "u8", ""));
    CHECK(avo_clamp_i64(9, 1, 5, "") == 5 && avo_clamp_u8(0, 1, 5, "") == 1);
    TRAPS("E3025", "invalid_clamp_bounds: lo=5, hi=-1 (i64); expected non-NaN lo <= hi", avo_clamp_i64(9, 5, -1, ""));
    TRAPS("E3025", "invalid_clamp_bounds: lo=NaN, hi=1.5 (f64); expected non-NaN lo <= hi", avo_clamp_f64(9, (double)NAN, 1.5, ""));
    CHECK(avo_i32_from_i64(INT32_MIN, "") == INT32_MIN && avo_u8_from_i64(255, "") == 255 && avo_i64_from_u64(5, "") == 5);
    TRAPS("E3021", "Integer overflow: negative value does not fit in 'u8'.", avo_u8_from_i64(-1, ""));
    TRAPS("E3021", "Integer overflow: the value does not fit in 'u8'.", avo_u8_from_i64(256, ""));
    TRAPS("E3021", "Integer overflow: the value does not fit in 'i64'.", avo_i64_from_u64(UINT64_MAX, ""));
}

static void float_operations(void) {
    double nan = (double)NAN;
    CHECK(avo_min_f64(nan, 1) != avo_min_f64(nan, 1) && avo_max_f32(1, NAN) != avo_max_f32(1, NAN));
    CHECK(signbit(avo_min_f64(0.0, -0.0)) && signbit(avo_min_f64(-0.0, 0.0)) && !signbit(avo_max_f64(-0.0, 0.0)) && !signbit(avo_max_f64(0.0, -0.0)));
    CHECK(avo_i64_saturated(nan) == 0 && avo_i64_saturated(1e300) == INT64_MAX && avo_i64_saturated(-HUGE_VAL) == INT64_MIN);
    CHECK(avo_i64_saturated(-2.9) == -2);
    CHECK(avo_u64_from_f64(-0.0, "") == 0 && avo_u64_from_f64(18446744073709549568.0, "") == UINT64_C(18446744073709549568));
    TRAPS("E3021", "Integer overflow: the value does not fit in 'u64'.", avo_u64_from_f64(-0.5, ""));
    TRAPS("E3021", "Integer overflow: the value does not fit in 'u64'.", avo_u64_from_f64(0x1p64, ""));
    TRAPS("E3021", "Integer overflow: the value does not fit in 'u64'.", avo_u64_from_f64(nan, ""));
    double x = avo_clamp_f64(nan, 0, 1, "");
    CHECK(x != x && avo_f32_bits(UINT32_C(0x3fc00000)) == 1.5f);
}

int main(void) {
    avo_rt_start(AVO_ABI_VERSION, table, TABLE_SIZE);
    RUN(integers);
    RUN(texts);
    RUN(floats);
    RUN(random_floats);
    RUN(parsing);
    RUN(operations);
    RUN(float_operations);
    return test_report();
}
