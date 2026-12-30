/* Strings: immutable UTF-8 whose bytes lie behind the object. */
#include "avo_internal.h"
#include "avo_unicode.h"

/* --- Characters ---------------------------------------------------------------------------------- */

static bool is_boundary(const avo_str *s, uint64_t at) { return at >= s->length || (s->data[at] & 0xc0) != 0x80; }

static uint32_t width_of(uint8_t first) { return first < 0x80 ? 1 : first < 0xe0 ? 2 : first < 0xf0 ? 3 : 4; }

/* Reads the character at `*at` and moves past it. */
static uint32_t next_char(const uint8_t *p, uint64_t *at) {
    uint32_t width = width_of(p[*at]);
    uint32_t c = width == 1 ? p[*at] : p[*at] & (0x7fu >> width);
    for (uint32_t i = 1; i < width; i++) c = c << 6 | (p[*at + i] & 0x3f);
    *at += width;
    return c;
}

/* Reads the character that ends before `*at` and moves to its start. */
static uint32_t previous_char(const uint8_t *p, uint64_t *at) {
    do --*at; while ((p[*at] & 0xc0) == 0x80);
    uint64_t start = *at;
    return next_char(p, &start);
}

uint64_t avo_put_char(uint8_t *out, uint32_t c) {
    if (c < 0x80) {
        if (out) out[0] = (uint8_t)c;
        return 1;
    }
    uint32_t width = c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
    if (out) {
        for (uint32_t i = width - 1; i > 0; i--, c >>= 6) out[i] = (uint8_t)(0x80 | (c & 0x3f));
        out[0] = (uint8_t)(0xf00u >> width | c);
    }
    return width;
}

uint64_t avo_str_char_count(const uint8_t *bytes, uint64_t length) {
    uint64_t count = 0;
    for (uint64_t i = 0; i < length; i++) count += (bytes[i] & 0xc0) != 0x80;
    return count;
}

/* Finds the last row of a sorted table that starts at or before `c`; every row begins with that number. */
#define LAST_ROW(table, first, c)                                    \
    size_t low = 0, high = sizeof(table) / sizeof((table)[0]);       \
    while (low < high) {                                             \
        size_t mid = (low + high) / 2;                               \
        if ((table)[mid].first <= (c)) low = mid + 1;                \
        else high = mid;                                             \
    }

#define IN_RANGES(name, table)                                       \
    static bool name(uint32_t c) {                                   \
        LAST_ROW(table, first, c)                                    \
        return low > 0 && c <= (table)[low - 1].last;                \
    }
IN_RANGES(is_space, space_ranges)
IN_RANGES(is_cased, cased_ranges)
IN_RANGES(is_ignorable, ignorable_ranges)

#define MAPPING(name, runs, many)                                                               \
    static uint32_t name(uint32_t c, uint32_t to[3]) {                                          \
        {                                                                                       \
            LAST_ROW(many, from, c)                                                             \
            if (low > 0 && (many)[low - 1].from == c) {                                         \
                memcpy(to, (many)[low - 1].to, sizeof((many)[0].to));                           \
                return to[2] ? 3 : 2;                                                           \
            }                                                                                   \
        }                                                                                       \
        LAST_ROW(runs, first, c)                                                                \
        to[0] = c;                                                                              \
        if (low > 0 && c <= (runs)[low - 1].last && (c - (runs)[low - 1].first) % (runs)[low - 1].step == 0) \
            to[0] = (uint32_t)((int32_t)c + (runs)[low - 1].delta);                             \
        return 1;                                                                               \
    }
MAPPING(upper_of, upper_runs, upper_many)
MAPPING(lower_of, lower_runs, lower_many)

/* --- Comparison and search ----------------------------------------------------------------------- */

int avo_str_compare(const avo_str *a, const avo_str *b) {
    uint64_t shorter = a->length < b->length ? a->length : b->length;
    int order = shorter ? memcmp(a->data, b->data, (size_t)shorter) : 0;
    if (order == 0) return (a->length > b->length) - (a->length < b->length);
    return order < 0 ? -1 : 1;
}

bool avo_str_equal(const avo_str *a, const avo_str *b) {
    return a == b || (a->length == b->length && memcmp(a->data, b->data, (size_t)a->length) == 0);
}

/* Offset of the first occurrence at or after `from`, or UINT64_MAX. Candidates are found by their first byte. When
   comparing them costs much more than the distance covered so far, a rolling hash takes over. The time is therefore
   proportional to that distance and the length of `part`, also over all steps of a split or replace. */
static uint64_t find_from(const avo_str *text, uint64_t from, const avo_str *part) {
    uint64_t m = part->length;
    if (m == 0) return from;
    if (text->length - from < m) return UINT64_MAX;
    const uint8_t *t = text->data, *p = part->data;
    uint64_t start = from, last = text->length - m, wasted = 0;
    while (wasted <= 4 * (from - start) + 256) {
        const uint8_t *hit = memchr(t + from, p[0], (size_t)(last - from + 1));
        if (!hit) return UINT64_MAX;
        from = (uint64_t)(hit - t);
        uint64_t same = 1;
        while (same < m && hit[same] == p[same]) same++;
        if (same == m) return from;
        wasted += same;
        if (++from > last) return UINT64_MAX;
    }
    const uint64_t base = UINT64_C(0x100000001b3);
    uint64_t want = 0, have = 0, top = 1;
    for (uint64_t i = 0; i < m; i++) {
        want = want * base + p[i];
        have = have * base + t[from + i];
        if (i) top *= base;
    }
    for (;; from++) {
        if (want == have && memcmp(t + from, p, (size_t)m) == 0) return from;
        if (from == last) return UINT64_MAX;
        have = (have - t[from] * top) * base + t[from + m];
    }
}

bool avo_str_contains(const avo_str *s, const avo_str *part) { return find_from(s, 0, part) != UINT64_MAX; }

bool avo_str_starts_with(const avo_str *s, const avo_str *part) {
    return part->length <= s->length && memcmp(s->data, part->data, (size_t)part->length) == 0;
}

bool avo_str_ends_with(const avo_str *s, const avo_str *part) {
    return part->length <= s->length && memcmp(s->data + (s->length - part->length), part->data, (size_t)part->length) == 0;
}

avo_tagged *avo_str_find(const avo_str *s, const avo_str *part, uint32_t opt) {
    uint64_t at = find_from(s, 0, part);
    return at == UINT64_MAX ? avo_none(opt) : avo_some(opt, &at);
}

/* --- New strings ----------------------------------------------------------------------------------- */

static uint64_t checked_length(uint64_t a, uint64_t b, uint64_t times) {
    uint64_t more, total;
    if (__builtin_mul_overflow(b, times, &more) || __builtin_add_overflow(a, more, &total)) avo_out_of_memory(times, b);
    return total;
}

avo_str *avo_str_concat(const avo_str *a, const avo_str *b) {
    uint8_t *out;
    avo_str *s = avo_str_uninit(checked_length(a->length, b->length, 1), &out);
    memcpy(out, a->data, (size_t)a->length);
    memcpy(out + a->length, b->data, (size_t)b->length);
    return s;
}

static avo_str *part_of(const avo_str *s, uint64_t start, uint64_t end) { return avo_str_new(s->data + start, end - start); }

avo_str *avo_str_trim(const avo_str *s, bool start, bool end) {
    uint64_t from = 0, to = s->length;
    while (start && from < to) {
        uint64_t next = from;
        if (!is_space(next_char(s->data, &next))) break;
        from = next;
    }
    while (end && to > from) {
        uint64_t before = to;
        if (!is_space(previous_char(s->data, &before))) break;
        to = before;
    }
    return part_of(s, from, to);
}

/* A capital sigma becomes a final one after a cased character and not before one, ignoring marks between. */
static bool is_final_sigma(const avo_str *s, uint64_t at, uint64_t after) {
    uint32_t c = 0;
    bool found = false;
    while (at > 0 && !found) found = !is_ignorable(c = previous_char(s->data, &at));
    if (!found || !is_cased(c)) return false;
    while (after < s->length) {
        c = next_char(s->data, &after);
        if (!is_ignorable(c)) return !is_cased(c);
    }
    return true;
}

static avo_str *map_case(const avo_str *s, bool upper) {
    uint64_t length = 0;
    uint8_t *out = NULL;
    avo_str *result = NULL;
    /* The first round only measures. */
    for (int round = 0; round < 2; round++) {
        length = 0;
        for (uint64_t at = 0; at < s->length;) {
            uint8_t b = s->data[at];
            if (b < 0x80) {
                if (out) out[length] = (uint8_t)(b ^ ((upper ? b >= 'a' && b <= 'z' : b >= 'A' && b <= 'Z') ? 0x20 : 0));
                length++;
                at++;
                continue;
            }
            uint64_t start = at;
            uint32_t c = next_char(s->data, &at), to[3];
            uint32_t n = upper ? upper_of(c, to) : lower_of(c, to);
            if (!upper && c == 0x3a3 && is_final_sigma(s, start, at)) to[0] = 0x3c2;
            for (uint32_t i = 0; i < n; i++) length += avo_put_char(out ? out + length : NULL, to[i]);
        }
        if (!result) result = avo_str_uninit(length, &out);
    }
    return result;
}

avo_str *avo_str_to_upper(const avo_str *s) { return map_case(s, true); }
avo_str *avo_str_to_lower(const avo_str *s) { return map_case(s, false); }

avo_str *avo_str_replace(const avo_str *s, const avo_str *from, const avo_str *to) {
    uint64_t count = 0;
    if (from->length)
        for (uint64_t at = find_from(s, 0, from); at != UINT64_MAX; at = find_from(s, at + from->length, from)) count++;
    uint8_t *out;
    avo_str *result = avo_str_uninit(checked_length(s->length - count * from->length, to->length, count), &out);
    uint64_t done = 0;
    for (; count; count--) {
        uint64_t at = find_from(s, done, from);
        memcpy(out, s->data + done, (size_t)(at - done));
        out += at - done;
        memcpy(out, to->data, (size_t)to->length);
        out += to->length;
        done = at + from->length;
    }
    memcpy(out, s->data + done, (size_t)(s->length - done));
    return result;
}

avo_str *avo_str_repeat(const avo_str *s, int64_t times) {
    uint64_t n = times > 0 && s->length ? (uint64_t)times : 0;
    uint8_t *out;
    avo_str *result = avo_str_uninit(checked_length(0, s->length, n), &out);
    for (; n; n--, out += s->length) memcpy(out, s->data, (size_t)s->length);
    return result;
}

avo_str *avo_str_char_at(const avo_str *s, int64_t at) {
    return part_of(s, (uint64_t)at, (uint64_t)at + width_of(s->data[at]));
}

avo_str *avo_str_slice(const avo_str *s, int64_t start, int64_t end) {
    uint64_t from = start < 0 ? 0 : (uint64_t)start < s->length ? (uint64_t)start : s->length;
    uint64_t to = end < 0 ? 0 : (uint64_t)end < s->length ? (uint64_t)end : s->length;
    while (!is_boundary(s, from)) from--;
    while (!is_boundary(s, to)) to--;
    return part_of(s, from, to < from ? from : to);
}

avo_str *avo_str_pad(const avo_str *s, int64_t width, const avo_str *fill, bool left) {
    static const uint8_t space[] = {' '};
    uint64_t present = avo_str_char_count(s->data, s->length);
    uint64_t missing = width > 0 && (uint64_t)width > present ? (uint64_t)width - present : 0;
    const uint8_t *unit = fill->length ? fill->data : space; /* only the first character of `fill` counts */
    uint32_t size = fill->length ? width_of(fill->data[0]) : 1;
    uint8_t *out;
    avo_str *result = avo_str_uninit(checked_length(s->length, size, missing), &out);
    memcpy(left ? out + missing * size : out, s->data, (size_t)s->length);
    if (!left) out += s->length;
    for (uint64_t i = 0; i < missing; i++) memcpy(out + i * size, unit, size);
    return result;
}

/* --- Lists of strings ------------------------------------------------------------------------------- */

static void push_part(avo_list *l, const avo_str *s, uint64_t start, uint64_t end) {
    avo_list_reserve(l, 1, sizeof(void *));
    ((avo_str **)l->data)[l->length] = part_of(s, start, end);
    l->length++;
}

avo_list *avo_str_chars(const avo_str *s, uint32_t kind) {
    avo_list *out = avo_list_new(kind, avo_str_char_count(s->data, s->length), sizeof(void *));
    for (uint64_t at = 0; at < s->length;) {
        uint64_t end = at + width_of(s->data[at]);
        push_part(out, s, at, end);
        at = end;
    }
    return out;
}

avo_list *avo_str_split(const avo_str *s, const avo_str *separator, uint32_t kind) {
    if (separator->length == 0) return avo_str_chars(s, kind);
    avo_list *out = avo_list_new(kind, 0, sizeof(void *));
    uint64_t start = 0;
    for (uint64_t at; (at = find_from(s, start, separator)) != UINT64_MAX; start = at + separator->length) push_part(out, s, start, at);
    push_part(out, s, start, s->length);
    return out;
}

avo_list *avo_str_lines(const avo_str *s, uint32_t kind) {
    avo_list *out = avo_list_new(kind, 0, sizeof(void *));
    for (uint64_t start = 0; start < s->length;) {
        const uint8_t *feed = memchr(s->data + start, '\n', (size_t)(s->length - start));
        uint64_t end = feed ? (uint64_t)(feed - s->data) : s->length;
        push_part(out, s, start, feed && end > start && s->data[end - 1] == '\r' ? end - 1 : end);
        start = end + 1;
    }
    return out;
}

/* --- Numbers ------------------------------------------------------------------------------------------ */

avo_tagged *avo_str_parse_int(const avo_str *s, uint32_t opt) {
    uint64_t at = s->length && (s->data[0] == '-' || s->data[0] == '+');
    bool negative = at && s->data[0] == '-';
    if (at == s->length) return avo_none(opt);
    int64_t value = 0;
    for (; at < s->length; at++) {
        uint8_t digit = (uint8_t)(s->data[at] - '0');
        /* Counts down for negative numbers, because the smallest i64 has no positive counterpart. */
        if (digit > 9 || __builtin_mul_overflow(value, 10, &value) || __builtin_add_overflow(value, negative ? -digit : digit, &value))
            return avo_none(opt);
    }
    return avo_some(opt, &value);
}
