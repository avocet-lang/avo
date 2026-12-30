/* Numbers as text: the string builder of interpolations, exact float digits and float parsing.
   Contracts: docs/design/calls-and-patterns.md (interpolation), docs/design/numeric-and-collections.md (formats). */
#include "avo_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

/* --- Building a string --------------------------------------------------------------------------- */

void avo_sb_start(avo_sb *b) {
    b->data = b->small;
    b->length = 0;
    b->capacity = sizeof(b->small);
}

/* Room for `count` more bytes, which count as written. */
static uint8_t *extend(avo_sb *b, uint64_t count) {
    if (count > b->capacity - b->length) {
        uint64_t grown;
        if (__builtin_add_overflow(b->length, count, &grown)) avo_out_of_memory(count, 1);
        if (grown < b->capacity * 2) grown = b->capacity * 2;
        if (b->data == b->small) {
            b->data = avo_mem_alloc(grown, 1);
            memcpy(b->data, b->small, (size_t)b->length);
        } else {
            b->data = avo_mem_grow(b->data, b->capacity, grown, 1);
        }
        b->capacity = grown;
    }
    uint8_t *at = b->data + b->length;
    b->length += count;
    return at;
}

void avo_sb_bytes(avo_sb *b, const void *bytes, uint64_t count) {
    if (count) memcpy(extend(b, count), bytes, (size_t)count);
}

void avo_sb_drop(avo_sb *b) {
    if (b->data != b->small) avo_mem_free(b->data);
    avo_sb_start(b);
}

avo_str *avo_sb_finish(avo_sb *b) {
    avo_str *s = avo_str_new(b->data, b->length);
    avo_sb_drop(b);
    return s;
}

static void put_byte(avo_sb *b, char c) { *extend(b, 1) = (uint8_t)c; }

static void put_text(avo_sb *b, const char *text) { avo_sb_bytes(b, text, strlen(text)); }

static void put_times(avo_sb *b, const char *text, uint64_t times) {
    size_t width = strlen(text);
    uint64_t total;
    if (__builtin_mul_overflow(times, (uint64_t)width, &total)) avo_out_of_memory(times, width);
    if (total == 0) return;
    uint8_t *at = extend(b, total);
    if (width == 1) memset(at, text[0], (size_t)total);
    else for (uint64_t i = 0; i < times; i++) memcpy(at + i * width, text, width);
}

/* --- Format specs ---------------------------------------------------------------------------------- */

static const avo_format plain = {NULL, -1, -1, AVO_ALIGN_DEFAULT, 0, false, false};

/* Pads what was written since `from`: a sign of `sign` bytes and the text after it. */
static void pad(avo_sb *b, const avo_format *f, uint64_t from, uint64_t sign, bool number) {
    if (f->width <= 0) return;
    uint64_t bytes = b->length - from;
    uint64_t chars = avo_str_char_count(b->data + from, bytes);
    if (chars >= (uint64_t)f->width) return;
    uint64_t missing = (uint64_t)f->width - chars;
    avo_align align = f->align;
    const char *fill = f->fill ? f->fill : " ";
    if (align == AVO_ALIGN_DEFAULT) {
        align = number ? AVO_ALIGN_RIGHT : AVO_ALIGN_LEFT;
        if (number && f->zero) {
            fill = "0"; /* zeros go between the sign and the digits */
            from += sign;
            bytes -= sign;
        }
    }
    uint64_t before = align == AVO_ALIGN_LEFT ? 0 : align == AVO_ALIGN_RIGHT ? missing : missing / 2;
    if (before) {
        put_times(b, fill, before);
        uint64_t shift = b->length - from - bytes;
        uint8_t *text = b->data + from;
        memmove(text + shift, text, (size_t)bytes);
        b->length = from;
        put_times(b, fill, before);
        b->length = from + shift + bytes;
    }
    put_times(b, fill, missing - before);
}

static uint64_t put_sign(avo_sb *b, const avo_format *f, bool negative) {
    if (!negative && !f->sign) return 0;
    put_byte(b, negative ? '-' : '+');
    return 1;
}

static void put_integer(avo_sb *b, uint64_t magnitude, bool negative, const avo_format *f) {
    if (!f) f = &plain;
    uint64_t from = b->length, sign = put_sign(b, f, negative);
    const char *digits = f->kind == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
    uint64_t base = f->kind == 'x' || f->kind == 'X' ? 16 : f->kind == 'b' ? 2 : f->kind == 'o' ? 8 : 10;
    char text[64];
    size_t at = sizeof(text);
    do {
        text[--at] = digits[magnitude % base];
        magnitude /= base;
    } while (magnitude);
    avo_sb_bytes(b, text + at, sizeof(text) - at);
    pad(b, f, from, sign, true);
}

void avo_sb_i64(avo_sb *b, int64_t value, const avo_format *f) {
    put_integer(b, value < 0 ? -(uint64_t)value : (uint64_t)value, value < 0, f);
}

void avo_sb_u64(avo_sb *b, uint64_t value, const avo_format *f) { put_integer(b, value, false, f); }

void avo_sb_bool(avo_sb *b, bool value, const avo_format *f) {
    uint64_t from = b->length;
    avo_sb_bytes(b, value ? "true" : "false", value ? 4 : 5);
    if (f) pad(b, f, from, 0, false);
}

void avo_sb_str(avo_sb *b, const avo_str *s, const avo_format *f) {
    uint64_t from = b->length, end = s->length;
    if (f && f->precision >= 0) {
        uint64_t chars = 0;
        for (end = 0; end < s->length; end++) {
            if ((s->data[end] & 0xc0) != 0x80 && chars++ == (uint64_t)f->precision) break;
        }
    }
    avo_sb_bytes(b, s->data, end);
    if (f) pad(b, f, from, 0, false);
}

/* --- Natural numbers for exact float digits -------------------------------------------------------- */

/* The largest value is the mantissa of the smallest f64 times 5^1074, which has 2547 bits. */
typedef struct big {
    uint32_t length;
    uint32_t limb[84];
} big;

static void big_trim(big *a) {
    while (a->length && a->limb[a->length - 1] == 0) a->length--;
}

static big big_from(uint64_t v) {
    big a = {.length = 2, .limb = {(uint32_t)v, (uint32_t)(v >> 32)}};
    big_trim(&a);
    return a;
}

static void big_mul(big *a, uint32_t factor) {
    uint64_t carry = 0;
    for (uint32_t i = 0; i < a->length; i++) {
        carry += (uint64_t)a->limb[i] * factor;
        a->limb[i] = (uint32_t)carry;
        carry >>= 32;
    }
    if (carry) a->limb[a->length++] = (uint32_t)carry;
}

static void big_mul_power(big *a, uint32_t base, uint32_t exponent) {
    for (; exponent >= 9; exponent -= 9) big_mul(a, base == 5 ? 1953125u : 1000000000u);
    for (; exponent; exponent--) big_mul(a, base);
}

static void big_shift(big *a, uint32_t bits) {
    uint32_t limbs = bits / 32;
    bits %= 32;
    if (a->length == 0) return;
    for (uint32_t i = a->length; i-- > 0;) a->limb[i + limbs] = a->limb[i];
    memset(a->limb, 0, limbs * sizeof(uint32_t));
    a->length += limbs;
    if (bits) big_mul(a, 1u << bits);
}

static int big_compare(const big *a, const big *b) {
    if (a->length != b->length) return a->length < b->length ? -1 : 1;
    for (uint32_t i = a->length; i-- > 0;)
        if (a->limb[i] != b->limb[i]) return a->limb[i] < b->limb[i] ? -1 : 1;
    return 0;
}

static big big_sum(const big *a, const big *b) {
    big sum = a->length < b->length ? *b : *a;
    const big *other = a->length < b->length ? a : b;
    uint64_t carry = 0;
    for (uint32_t i = 0; i < sum.length; i++) {
        carry += (uint64_t)sum.limb[i] + (i < other->length ? other->limb[i] : 0);
        sum.limb[i] = (uint32_t)carry;
        carry >>= 32;
    }
    if (carry) sum.limb[sum.length++] = (uint32_t)carry;
    return sum;
}

/* a -= b for b <= a. */
static void big_subtract(big *a, const big *b) {
    int64_t borrow = 0;
    for (uint32_t i = 0; i < a->length; i++) {
        borrow += (int64_t)a->limb[i] - (i < b->length ? b->limb[i] : 0);
        a->limb[i] = (uint32_t)borrow;
        borrow >>= 32;
    }
    big_trim(a);
}

/* a /= divisor, returns the remainder. */
static uint32_t big_divide(big *a, uint32_t divisor) {
    uint64_t rest = 0;
    for (uint32_t i = a->length; i-- > 0;) {
        rest = rest << 32 | a->limb[i];
        a->limb[i] = (uint32_t)(rest / divisor);
        rest %= divisor;
    }
    big_trim(a);
    return (uint32_t)rest;
}

/* --- Float digits ------------------------------------------------------------------------------------ */

/* 0.d1 d2 d3 ... times 10^point, without zeros at the end. */
typedef struct decimal {
    int32_t length;
    int32_t point;
    char digit[800];
} decimal;

/* A finite, positive number as mantissa times 2^exponent. */
static uint64_t split(double x, int *exponent) {
    uint64_t bits;
    memcpy(&bits, &x, sizeof(bits));
    uint64_t fraction = bits & (UINT64_MAX >> 12);
    int raw = (int)(bits >> 52 & 0x7ff);
    *exponent = raw == 0 ? -1074 : raw - 1075;
    return raw == 0 ? fraction : fraction | UINT64_C(1) << 52;
}

static void strip_zeros(decimal *d) {
    while (d->length && d->digit[d->length - 1] == '0') d->length--;
}

/* All digits of the exact value. */
static void exact_digits(double x, decimal *d) {
    int exponent;
    big n = big_from(split(x, &exponent));
    if (exponent >= 0) big_shift(&n, (uint32_t)exponent);
    else big_mul_power(&n, 5, (uint32_t)-exponent);
    char reversed[sizeof(d->digit)];
    int32_t count = 0;
    while (n.length) {
        uint32_t group = big_divide(&n, 1000000000u);
        for (int i = 0; i < 9 && (n.length || group); i++, group /= 10) reversed[count++] = (char)('0' + group % 10);
    }
    for (int32_t i = 0; i < count; i++) d->digit[i] = reversed[count - 1 - i];
    d->length = count;
    d->point = count + (exponent < 0 ? exponent : 0);
    strip_zeros(d);
}

/* Keeps `keep` digits, rounding half to even. */
static void round_digits(decimal *d, int64_t keep) {
    if (keep >= d->length) return;
    if (keep < 0) {
        d->length = 0;
        return;
    }
    char next = d->digit[keep];
    bool odd = keep > 0 && (d->digit[keep - 1] - '0') % 2 == 1;
    bool up = next > '5' || (next == '5' && (keep + 1 < d->length || odd));
    d->length = (int32_t)keep;
    if (up) {
        while (d->length && d->digit[d->length - 1] == '9') d->length--;
        if (d->length) {
            d->digit[d->length - 1]++;
        } else {
            d->digit[d->length++] = '1';
            d->point++;
        }
    }
    strip_zeros(d);
}

/* The shortest digits that no other f64, or f32 if `single`, is closer to, and of these the closest to the value (Steele
   and White, Dragon4). The value is r / s, and `low` and `high` are the distances to the neighbours, halved. */
static void shortest_digits(double x, bool single, decimal *d) {
    int exponent, smallest = single ? -149 : -1074;
    uint64_t mantissa = split(x, &exponent);
    if (single) {
        /* Every f32 is a normal f64 whose last 29 bits are zero, and more of them if the f32 is subnormal. */
        int shift = exponent + 29 < smallest ? smallest - exponent : 29;
        mantissa >>= shift;
        exponent += shift;
    }
    bool narrow = mantissa == UINT64_C(1) << (single ? 23 : 52) && exponent > smallest; /* the lower neighbour is closer */
    bool inclusive = mantissa % 2 == 0;
    uint32_t extra = narrow ? 2 : 1;
    big r = big_from(mantissa), s = big_from(1), low = big_from(1), high = big_from(1);
    big_shift(&r, extra + (uint32_t)(exponent > 0 ? exponent : 0));
    big_shift(&s, extra + (uint32_t)(exponent < 0 ? -exponent : 0));
    if (exponent > 0) big_shift(&low, (uint32_t)exponent);
    high = low;
    if (narrow) big_shift(&high, 1);
    int k = (int)floor((exponent + 63 - __builtin_clzll(mantissa)) * 0.30102999566398120);
    if (k > 0) {
        big_mul_power(&s, 10, (uint32_t)k);
    } else {
        big_mul_power(&r, 10, (uint32_t)-k);
        big_mul_power(&low, 10, (uint32_t)-k);
        big_mul_power(&high, 10, (uint32_t)-k);
    }
    /* The estimate can only be too small. */
    for (;; k++) {
        big end = big_sum(&r, &high);
        int order = big_compare(&end, &s);
        if (order < 0 || (order == 0 && !inclusive)) break;
        big_mul(&s, 10);
    }
    d->point = k;
    d->length = 0;
    for (;;) {
        big_mul(&r, 10);
        big_mul(&low, 10);
        big_mul(&high, 10);
        int digit = 0;
        for (; big_compare(&r, &s) >= 0; digit++) big_subtract(&r, &s);
        big end = big_sum(&r, &high);
        int below = big_compare(&r, &low), above = big_compare(&end, &s);
        bool down = below < 0 || (below == 0 && inclusive), up = above > 0 || (above == 0 && inclusive);
        if (!down && !up) {
            d->digit[d->length++] = (char)('0' + digit);
            continue;
        }
        if (down && up) {
            big_mul(&r, 2);
            int middle = big_compare(&r, &s);
            up = middle > 0 || (middle == 0 && digit % 2 == 1);
        }
        d->digit[d->length++] = (char)('0' + digit + up);
        break;
    }
}

/* Digits [from, from + count) of a decimal, which continues with zeros at both ends. */
static void put_digits(avo_sb *b, const decimal *d, int64_t from, int64_t count) {
    int64_t before = from < 0 ? (-from < count ? -from : count) : 0;
    put_times(b, "0", (uint64_t)before);
    from += before;
    count -= before;
    int64_t present = from < d->length ? (d->length - from < count ? d->length - from : count) : 0;
    avo_sb_bytes(b, d->digit + (present ? from : 0), (uint64_t)present);
    put_times(b, "0", (uint64_t)(count - present));
}

static void put_positional(avo_sb *b, const decimal *d, int64_t fraction) {
    if (d->point > 0 && d->length) put_digits(b, d, 0, d->point);
    else put_byte(b, '0');
    if (fraction <= 0) return;
    put_byte(b, '.');
    put_digits(b, d, d->point, fraction);
}

/* The digits of a number that is not negative. `precision` < 0 asks for the shortest digits. */
static void put_magnitude(avo_sb *b, double x, bool scientific, int64_t precision) {
    if (x != x || x > 1.7976931348623157e308) {
        avo_sb_bytes(b, x != x ? "NaN" : "inf", 3);
        return;
    }
    decimal d;
    d.length = d.point = 0;
    if (x != 0) {
        if (precision < 0) shortest_digits(x, false, &d);
        else exact_digits(x, &d);
    }
    if (!scientific) {
        if (precision >= 0 && precision < 2000) round_digits(&d, d.point + precision);
        put_positional(b, &d, precision >= 0 ? precision : d.length - d.point);
        return;
    }
    if (precision >= 0 && precision < 2000) round_digits(&d, precision + 1);
    int64_t fraction = precision >= 0 ? precision : d.length - 1;
    put_digits(b, &d, 0, 1);
    if (fraction > 0) {
        put_byte(b, '.');
        put_digits(b, &d, 1, fraction);
    }
    char text[16];
    int count = snprintf(text, sizeof(text), "e%d", d.length ? d.point - 1 : 0);
    avo_sb_bytes(b, text, (uint64_t)count);
}

void avo_sb_f64(avo_sb *b, double value, const avo_format *f) {
    bool negative = signbit(value) && value == value;
    if (!f) {
        if (negative) put_byte(b, '-');
        put_magnitude(b, fabs(value), false, -1);
        return;
    }
    /* With a format spec, zero has no sign. */
    uint64_t from = b->length, sign = put_sign(b, f, negative && value != 0);
    put_magnitude(b, fabs(value), f->kind == 'e', f->precision);
    pad(b, f, from, sign, true);
}

void avo_sb_json_float(avo_sb *b, double value, bool single) {
    if (!isfinite(value)) {
        put_text(b, "null");
        return;
    }
    if (signbit(value)) put_byte(b, '-');
    decimal d;
    d.length = d.point = 0;
    if (value != 0) shortest_digits(fabs(value), single, &d);
    if (value == 0 || (d.point > (single ? -6 : -5) && d.point <= (single ? 13 : 16))) {
        put_positional(b, &d, d.length > d.point ? d.length - d.point : 1);
        return;
    }
    put_digits(b, &d, 0, 1);
    if (d.length > 1) {
        put_byte(b, '.');
        put_digits(b, &d, 1, d.length - 1);
    }
    put_text(b, d.point > 0 ? "e+" : "e");
    avo_sb_i64(b, d.point - 1, NULL);
}

/* --- Strings of single values ------------------------------------------------------------------------- */

#define TO_STR(name, T)                                   \
    avo_str *avo_##name##_to_str(T value) {               \
        avo_sb b;                                         \
        avo_sb_start(&b);                                 \
        avo_sb_##name(&b, value, NULL);                   \
        return avo_sb_finish(&b);                         \
    }
TO_STR(i64, int64_t)
TO_STR(u64, uint64_t)
TO_STR(bool, bool)
TO_STR(f64, double)

avo_str *avo_f64_to_fixed(double value, int64_t digits) {
    avo_sb b;
    avo_sb_start(&b);
    if (signbit(value) && value == value) put_byte(&b, '-');
    put_magnitude(&b, fabs(value), false, digits < 0 ? 0 : digits > 17 ? 17 : digits);
    return avo_sb_finish(&b);
}

/* --- Parsing ---------------------------------------------------------------------------------------------- */

static bool is_word(const uint8_t *p, uint64_t length, const char *word) {
    if (length != strlen(word)) return false;
    for (uint64_t i = 0; i < length; i++)
        if ((p[i] | 0x20) != word[i]) return false;
    return true;
}

static uint64_t skip_digits(const uint8_t *p, uint64_t at, uint64_t end) {
    while (at < end && p[at] >= '0' && p[at] <= '9') at++;
    return at;
}

/* [+-] (digits [. digits] | . digits) [e [+-] digits] | [+-] (inf | infinity | nan), letters in any case */
avo_tagged *avo_str_parse_float(const avo_str *s, uint32_t opt) {
    const uint8_t *p = s->data;
    uint64_t end = s->length, at = end && (p[0] == '-' || p[0] == '+');
    double sign = at && p[0] == '-' ? -1.0 : 1.0, value;
    if (is_word(p + at, end - at, "inf") || is_word(p + at, end - at, "infinity")) {
        value = sign * HUGE_VAL;
        return avo_some(opt, &value);
    }
    if (is_word(p + at, end - at, "nan")) {
        value = (double)NAN;
        return avo_some(opt, &value);
    }
    uint64_t whole = skip_digits(p, at, end), stop = whole, digits = whole - at;
    if (whole < end && p[whole] == '.') {
        stop = skip_digits(p, whole + 1, end);
        digits += stop - whole - 1;
    }
    if (digits == 0) return avo_none(opt);
    if (stop < end && (p[stop] | 0x20) == 'e') {
        uint64_t power = stop + 1;
        if (power < end && (p[power] == '-' || p[power] == '+')) power++;
        stop = skip_digits(p, power, end);
        if (stop == power) return avo_none(opt);
    }
    if (stop != end) return avo_none(opt);
    /* The C libraries of the supported targets round every length correctly (docs/design/link-notes.md). */
    char small[64], *text = end < sizeof(small) ? small : avo_mem_alloc(end + 1, 1);
    memcpy(text, p, (size_t)end);
    text[end] = '\0';
    value = strtod(text, NULL);
    if (text != small) avo_mem_free(text);
    return avo_some(opt, &value);
}

/* --- Output ------------------------------------------------------------------------------------------------ */

void avo_print(const avo_str *s, bool newline) {
    if (s->length) fwrite(s->data, 1, (size_t)s->length, stdout);
    if (newline) putchar('\n');
}

/* --- Traps with values ---------------------------------------------------------------------------------- */

/* Ends the process, or the test, so the text of the message is not freed. */
static _Noreturn void trap_text(avo_sb *b, const char *code, const char *where) {
    put_byte(b, '\0');
    avo_trap(code, (const char *)b->data, where);
}

#define VALUE_TRAPS(suffix, name, T)                                                                                \
    void avo_clamp_trap##suffix(T low, T high, const char *type, const char *where) {                               \
        avo_sb b;                                                                                                   \
        avo_sb_start(&b);                                                                                           \
        put_text(&b, "invalid_clamp_bounds: lo=");                                                                  \
        avo_sb_##name(&b, low, NULL);                                                                               \
        put_text(&b, ", hi=");                                                                                      \
        avo_sb_##name(&b, high, NULL);                                                                              \
        put_text(&b, " (");                                                                                         \
        put_text(&b, type);                                                                                         \
        put_text(&b, "); expected non-NaN lo <= hi");                                                               \
        trap_text(&b, "E3025", where);                                                                              \
    }
VALUE_TRAPS(, i64, int64_t)
VALUE_TRAPS(_unsigned, u64, uint64_t)
VALUE_TRAPS(_float, f64, double)

#define SHIFT_TRAPS(suffix, name, T)                                                                                \
    void avo_shift_trap##suffix(T count, const char *count_type, uint32_t width, const char *type, const char *where) { \
        avo_sb b;                                                                                                   \
        avo_sb_start(&b);                                                                                           \
        put_text(&b, "Invalid shift count ");                                                                       \
        avo_sb_##name(&b, count, NULL);                                                                             \
        put_text(&b, " (");                                                                                         \
        put_text(&b, count_type);                                                                                   \
        put_text(&b, ") for ");                                                                                     \
        put_text(&b, type);                                                                                         \
        put_text(&b, " (");                                                                                         \
        avo_sb_u64(&b, width, NULL);                                                                                \
        put_text(&b, "-bit integer).");                                                                             \
        trap_text(&b, "E3024", where);                                                                              \
    }
SHIFT_TRAPS(, i64, int64_t)
SHIFT_TRAPS(_unsigned, u64, uint64_t)

void avo_trap_with(const char *code, const char *message, const avo_str *detail, const char *where) {
    if (detail->length == 0) avo_trap(code, message, where);
    avo_sb b;
    avo_sb_start(&b);
    put_text(&b, message);
    put_text(&b, ": ");
    avo_sb_bytes(&b, detail->data, detail->length);
    trap_text(&b, code, where);
}
