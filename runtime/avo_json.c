/* std.json: values as JSON text and back, guided by the type descriptors (docs/design/json-and-url.md).
   The checker admits only types whose depth the program text bounds, so the functions may recurse over them. */
#include "avo_internal.h"

#include <math.h>
#include <stdlib.h>

static void put(avo_sb *b, const char *text) { avo_sb_bytes(b, text, strlen(text)); }

static const avo_desc *desc_at(uint32_t desc) { return &avo_rt_descs[desc]; }

static void *slot_at(const void *object, const avo_field *f) { return (char *)(uintptr_t)object + f->offset; }

/* --- Encoding ---------------------------------------------------------------------------------------- */

static void put_quoted(avo_sb *b, const uint8_t *p, uint64_t length) {
    static const char digits[] = "0123456789abcdef";
    put(b, "\"");
    uint64_t start = 0;
    for (uint64_t i = 0; i < length; i++) {
        uint8_t c = p[i];
        if (c >= 0x20 && c != '"' && c != '\\') continue;
        avo_sb_bytes(b, p + start, i - start);
        start = i + 1;
        const char *at = strchr("\"\"\\\\\bb\tt\nn\ff\rr", c);
        char text[6] = {'\\', at && c ? at[1] : 'u', '0', '0', digits[c >> 4], digits[c & 15]};
        avo_sb_bytes(b, text, text[1] == 'u' ? 6 : 2);
    }
    avo_sb_bytes(b, p + start, length - start);
    put(b, "\"");
}

static int by_key(const void *a, const void *b) {
    return avo_str_compare(*(const avo_str *const *)*(const void *const *)a, *(const avo_str *const *)*(const void *const *)b);
}

static void put_value(avo_sb *b, uint32_t desc, const void *slot);

static void put_map(avo_sb *b, const avo_map *m, const avo_desc *d) {
    const char *entries = m->entries;
    const void **keys = avo_mem_alloc(m->length, sizeof(void *));
    for (uint64_t i = 0; i < m->length; i++) keys[i] = entries + i * d->size + d->fields[0].offset;
    qsort(keys, (size_t)m->length, sizeof(void *), by_key);
    put(b, "{");
    for (uint64_t i = 0; i < m->length; i++) {
        const avo_str *key = (const avo_str *)avo_slot_obj(keys[i]);
        if (i) put(b, ",");
        put_quoted(b, key->data, key->length);
        put(b, ":");
        put_value(b, d->fields[1].desc, (const char *)keys[i] - d->fields[0].offset + d->fields[1].offset);
    }
    put(b, "}");
    avo_mem_free(keys);
}

static void put_object(avo_sb *b, const avo_obj *o) {
    const avo_desc *d = avo_desc_of(o);
    switch (d->cls) {
    case AVO_C_STR:
        put_quoted(b, ((const avo_str *)o)->data, ((const avo_str *)o)->length);
        return;
    case AVO_C_LIST: {
        const avo_list *l = (const avo_list *)o;
        put(b, "[");
        for (uint64_t i = 0; i < l->length; i++) {
            if (i) put(b, ",");
            put_value(b, d->fields[0].desc, (const char *)l->data + i * d->size);
        }
        put(b, "]");
        return;
    }
    case AVO_C_MAP:
        put_map(b, (const avo_map *)o, d);
        return;
    case AVO_C_RECORD:
        put(b, d->record ? "{" : "[");
        for (uint32_t i = 0; i < d->field_count; i++) {
            if (i) put(b, ",");
            if (d->record) {
                put_quoted(b, (const uint8_t *)d->record->names[i], strlen(d->record->names[i]));
                put(b, ":");
            }
            put_value(b, d->fields[i].desc, slot_at(o, &d->fields[i]));
        }
        put(b, d->record ? "}" : "]");
        return;
    case AVO_C_TAGGED:
        if (((const avo_tagged *)o)->tag == AVO_NONE) put(b, "null");
        else put_value(b, d->fields[0].desc, slot_at(o, &d->fields[0]));
        return;
    default: avo_internal_error("a value without a JSON form");
    }
}

#define PUT_INTEGER(slot_kind, T, put_as) \
    case slot_kind: {                     \
        T v;                              \
        memcpy(&v, slot, sizeof(v));      \
        put_as(b, v, NULL);               \
        return;                           \
    }

static void put_value(avo_sb *b, uint32_t desc, const void *slot) {
    switch (desc_at(desc)->slot) {
    case AVO_S_UNIT: put(b, "null"); return;
    PUT_INTEGER(AVO_S_BOOL, bool, avo_sb_bool)
    PUT_INTEGER(AVO_S_I8, int8_t, avo_sb_i64)
    PUT_INTEGER(AVO_S_I16, int16_t, avo_sb_i64)
    PUT_INTEGER(AVO_S_I32, int32_t, avo_sb_i64)
    PUT_INTEGER(AVO_S_I64, int64_t, avo_sb_i64)
    PUT_INTEGER(AVO_S_U8, uint8_t, avo_sb_u64)
    PUT_INTEGER(AVO_S_U16, uint16_t, avo_sb_u64)
    PUT_INTEGER(AVO_S_U32, uint32_t, avo_sb_u64)
    case AVO_S_F32: {
        float v;
        memcpy(&v, slot, sizeof(v));
        avo_sb_json_float(b, (double)v, true);
        return;
    }
    case AVO_S_F64: {
        double v;
        memcpy(&v, slot, sizeof(v));
        avo_sb_json_float(b, v, false);
        return;
    }
    case AVO_S_OBJ: put_object(b, avo_slot_obj(slot)); return;
    default: avo_internal_error("a value without a JSON form");
    }
}

avo_str *avo_json_encode(const void *value, uint32_t desc) {
    avo_sb b;
    avo_sb_start(&b);
    put_value(&b, desc, value);
    return avo_sb_finish(&b);
}

/* --- Reading ----------------------------------------------------------------------------------------- */

/* After a failure, `message` holds the description. Errors of the syntax know their position at once; the position of a
   value that does not fit is the end of the innermost value around it, which `placed` tells apart. */
typedef struct reader {
    const uint8_t *data;
    uint64_t length, at;
    bool failed, placed;
    bool skipping; /* the messages differ inside a value that is skipped */
    uint64_t position;
    avo_sb message;
} reader;

static bool fail(reader *r) {
    r->failed = true;
    return false;
}

/* `ahead` is 1 if the byte that is wrong has not been consumed, else 0. */
static bool syntax(reader *r, const char *text, uint64_t ahead) {
    put(&r->message, text);
    r->placed = true;
    r->position = r->at + ahead > r->length ? r->length : r->at + ahead;
    return fail(r);
}

static bool mismatch(reader *r, const char *text) {
    put(&r->message, text);
    return fail(r);
}

static void place(reader *r) {
    if (r->failed && !r->placed) {
        r->placed = true;
        r->position = r->at;
    }
}

/* The next byte, or 0 at the end. */
static uint8_t peek(const reader *r) { return r->at < r->length ? r->data[r->at] : 0; }

static bool at_end(const reader *r) { return r->at >= r->length; }

static uint8_t skip_space(reader *r) {
    while (!at_end(r) && (peek(r) == ' ' || peek(r) == '\n' || peek(r) == '\t' || peek(r) == '\r')) r->at++;
    return peek(r);
}

static bool read_word(reader *r, const char *word) {
    for (; *word; word++) {
        if (at_end(r)) return syntax(r, "EOF while parsing a value", 0);
        if (r->data[r->at++] != (uint8_t)*word) return syntax(r, "expected ident", 0);
    }
    return true;
}

typedef struct number {
    enum { POSITIVE, NEGATIVE, REAL } kind;
    uint64_t magnitude; /* of an integer */
    double real;
} number;

static bool is_digit(uint8_t c) { return c >= '0' && c <= '9'; }

/* `n` is NULL for a number that is skipped: only its syntax counts. */
static bool read_number(reader *r, number *n) {
    const char *missing = n ? "EOF while parsing a value" : "invalid number";
    uint64_t start = r->at;
    bool negative = peek(r) == '-';
    if (negative) r->at++;
    if (at_end(r)) return syntax(r, missing, 0);
    uint8_t first = r->data[r->at++];
    if (!is_digit(first)) return syntax(r, "invalid number", 0);
    if (first == '0' && is_digit(peek(r))) return syntax(r, "invalid number", 1);
    uint64_t magnitude = first - '0';
    bool real = false, zero = first == '0';
    for (; is_digit(peek(r)); r->at++) {
        uint8_t digit = peek(r) - '0';
        if (__builtin_mul_overflow(magnitude, 10, &magnitude) || __builtin_add_overflow(magnitude, digit, &magnitude)) real = true;
    }
    if (peek(r) == '.') {
        real = true;
        r->at++;
        if (!is_digit(peek(r))) return syntax(r, at_end(r) ? missing : "invalid number", 1);
        for (; is_digit(peek(r)); r->at++) zero = zero && peek(r) == '0';
    }
    if (peek(r) == 'e' || peek(r) == 'E') {
        real = true;
        r->at++;
        bool small = peek(r) == '-';
        if (small || peek(r) == '+') r->at++;
        if (at_end(r)) return syntax(r, missing, 0);
        first = r->data[r->at++];
        if (!is_digit(first)) return syntax(r, "invalid number", 0);
        int64_t exponent = first - '0';
        for (; is_digit(peek(r)); r->at++) {
            exponent = exponent * 10 + (peek(r) - '0');
            if (exponent > INT32_MAX) {
                exponent = INT32_MAX;
                if (n && !zero && !small) {
                    r->at++;
                    return syntax(r, "number out of range", 0);
                }
            }
        }
    }
    if (!n) return true;
    /* -0 is a real number, and so is a negative number below the smallest i64. */
    if (negative && !real && (magnitude == 0 || magnitude > UINT64_C(1) << 63)) real = true;
    n->kind = real ? REAL : negative ? NEGATIVE : POSITIVE;
    n->magnitude = magnitude;
    if (!real) return true;
    uint64_t size = r->at - start;
    char small[64], *text = size < sizeof(small) ? small : avo_mem_alloc(size + 1, 1);
    memcpy(text, r->data + start, (size_t)size);
    text[size] = '\0';
    n->real = strtod(text, NULL);
    if (text != small) avo_mem_free(text);
    return isinf(n->real) ? syntax(r, "number out of range", 0) : true;
}

static bool read_hex(reader *r, uint32_t *unit) {
    if (r->length - r->at < 4) {
        r->at = r->length;
        return syntax(r, "EOF while parsing a string", 0);
    }
    *unit = 0;
    bool valid = true;
    for (int i = 0; i < 4; i++) {
        uint8_t c = r->data[r->at++], letter = c | 0x20;
        if (is_digit(c)) *unit = *unit * 16 + (c - '0');
        else if (letter >= 'a' && letter <= 'f') *unit = *unit * 16 + (letter - 'a' + 10);
        else valid = false;
    }
    return valid || syntax(r, "invalid escape", 0);
}

/* The part of a surrogate pair that must follow the first one. */
static bool read_pair_start(reader *r, uint8_t expected) {
    if (at_end(r)) return syntax(r, "EOF while parsing a string", 0);
    if (r->data[r->at++] != expected) return syntax(r, "unexpected end of hex escape", 0);
    return true;
}

static bool read_unicode(reader *r, avo_sb *out) {
    uint32_t c, low;
    if (!read_hex(r, &c)) return false;
    if (!out) return true;
    if (c >= 0xdc00 && c <= 0xdfff) return syntax(r, "lone leading surrogate in hex escape", 0);
    if (c >= 0xd800 && c <= 0xdbff) {
        if (!read_pair_start(r, '\\') || !read_pair_start(r, 'u') || !read_hex(r, &low)) return false;
        if (low < 0xdc00 || low > 0xdfff) return syntax(r, "lone leading surrogate in hex escape", 0);
        c = ((c - 0xd800) << 10 | (low - 0xdc00)) + 0x10000;
    }
    uint8_t text[4];
    avo_sb_bytes(out, text, avo_put_char(text, c));
    return true;
}

/* A string whose first quote is consumed. `out` is NULL for a string that is skipped: only its syntax counts. */
static bool read_string(reader *r, avo_sb *out) {
    for (;;) {
        uint64_t start = r->at;
        while (!at_end(r) && peek(r) >= 0x20 && peek(r) != '"' && peek(r) != '\\') r->at++;
        if (out) avo_sb_bytes(out, r->data + start, r->at - start);
        if (at_end(r)) return syntax(r, "EOF while parsing a string", 0);
        uint8_t c = r->data[r->at++];
        if (c == '"') return true;
        if (c < 0x20 && !out) r->at--;
        if (c != '\\') return syntax(r, "control character (\\u0000-\\u001F) found while parsing a string", 0);
        if (at_end(r)) return syntax(r, "EOF while parsing a string", 0);
        c = r->data[r->at++];
        const char *at = c ? strchr("\"\"\\\\//b\bf\fn\nr\rt\t", c) : NULL;
        if (c == 'u') {
            if (!read_unicode(r, out)) return false;
        } else if (at && c >= 0x20) {
            if (out) avo_sb_bytes(out, at + 1, 1);
        } else {
            return syntax(r, "invalid escape", 0);
        }
    }
}

/* Whether another element follows in a list, or another key in an object. False as well after a failure. */
static bool has_next(reader *r, bool first, char close) {
    bool object = close == '}';
    uint8_t c = skip_space(r);
    if (at_end(r)) return syntax(r, object ? "EOF while parsing an object" : "EOF while parsing a list", 1);
    if (c == close) return false;
    if (!first) {
        if (c != ',') return syntax(r, object ? "expected `,` or `}`" : "expected `,` or `]`", 1);
        r->at++;
        c = skip_space(r);
        if (r->skipping) {
            if (object && at_end(r)) return syntax(r, "EOF while parsing an object", 1);
        } else {
            if (at_end(r)) return syntax(r, "EOF while parsing a value", 1);
            if (c == close) return syntax(r, "trailing comma", 1);
        }
    }
    return !object || c == '"' || syntax(r, "key must be a string", 1);
}

/* Consumes the end of a list or an object. After a value that does not fit, this only moves the position. */
static void close_group(reader *r, char close) {
    uint8_t c = skip_space(r);
    if (c == close) r->at++;
    if (!r->failed || r->placed) return;
    if (c == ',' && close == ']') {
        r->at++;
        skip_space(r);
    }
    place(r);
}

static bool read_colon(reader *r) {
    uint8_t c = skip_space(r);
    if (at_end(r)) return syntax(r, "EOF while parsing an object", 1);
    if (c != ':') return syntax(r, "expected `:`", 1);
    r->at++;
    return true;
}

static bool read_scalar(reader *r, uint8_t c, number *n, avo_sb *text) {
    switch (c) {
    case 'n': return read_word(r, "null");
    case 't': return read_word(r, "true");
    case 'f': return read_word(r, "false");
    case '"': r->at++; return read_string(r, text);
    default: return c == '-' || is_digit(c) ? read_number(r, n) : syntax(r, "expected value", 1);
    }
}

/* Checks the syntax of a value of any depth. `closers` are the ends of the groups around the current position. */
static bool skip_value(reader *r) {
    avo_sb closers;
    avo_sb_start(&closers);
    bool first = false, value_next = true;
    r->skipping = true;
    do {
        if (value_next) {
            uint8_t c = skip_space(r);
            if (at_end(r)) {
                syntax(r, "EOF while parsing a value", 1);
            } else if (c == '[' || c == '{') {
                r->at++;
                avo_sb_bytes(&closers, c == '[' ? "]" : "}", 1);
                first = true;
            } else {
                read_scalar(r, c, NULL, NULL);
                first = false;
            }
        }
        if (r->failed || closers.length == 0) break;
        char close = (char)closers.data[closers.length - 1];
        value_next = has_next(r, first, close);
        first = false;
        if (value_next && close == '}') {
            r->at++;
            if (read_string(r, NULL)) read_colon(r);
        } else if (!value_next && !r->failed) {
            r->at++;
            closers.length--;
        }
    } while (!r->failed && (value_next || closers.length));
    r->skipping = false;
    avo_sb_drop(&closers);
    return !r->failed;
}

/* --- Decoding -------------------------------------------------------------------------------------------- */

static const char *expected(uint32_t desc) {
    const avo_desc *d = desc_at(desc);
    switch (d->slot) {
    case AVO_S_UNIT: return "null";
    case AVO_S_BOOL: return "a boolean";
    case AVO_S_F32:
    case AVO_S_F64: return "a finite number in range";
    case AVO_S_OBJ: return d->cls == AVO_C_STR ? "a string" : d->cls == AVO_C_LIST || (d->cls == AVO_C_RECORD && !d->record) ? "an array" : "an object";
    default: return "an integer in range";
    }
}

static bool unexpected(reader *r, uint32_t desc) {
    put(&r->message, ", expected ");
    return mismatch(r, expected(desc));
}

/* The text as the reference compiler shows it. */
static void put_debug(avo_sb *b, const uint8_t *p, uint64_t length) {
    put(b, "\"");
    for (uint64_t i = 0; i < length; i++) {
        const char *at = p[i] ? strchr("\"\"\\\\\tt\nn\rr", p[i]) : "\0000";
        if (at && (p[i] < 0x20 || p[i] == '"' || p[i] == '\\')) {
            put(b, "\\");
            avo_sb_bytes(b, at + 1, 1);
        } else if (p[i] < 0x20 || p[i] == 0x7f) {
            avo_format hex = {NULL, -1, -1, AVO_ALIGN_DEFAULT, 'x', false, false};
            put(b, "\\u{");
            avo_sb_u64(b, p[i], &hex);
            put(b, "}");
        } else {
            avo_sb_bytes(b, p + i, 1);
        }
    }
    put(b, "\"");
}

static void put_found(avo_sb *b, const number *n) {
    if (n->kind == REAL) {
        put(b, "floating point `");
        avo_sb_json_float(b, n->real, false);
    } else {
        put(b, n->kind == NEGATIVE ? "integer `-" : "integer `");
        avo_sb_u64(b, n->magnitude, NULL);
    }
    put(b, "`");
}

static bool store_number(reader *r, uint32_t desc, const number *n, void *slot) {
    uint8_t kind = desc_at(desc)->slot;
    double real = n->kind == REAL ? n->real : n->kind == NEGATIVE ? -(double)n->magnitude : (double)n->magnitude;
    if (kind == AVO_S_F64) {
        memcpy(slot, &real, sizeof(real));
        return true;
    }
    if (kind == AVO_S_F32 && isfinite((float)real)) {
        float narrow = (float)real;
        memcpy(slot, &narrow, sizeof(narrow));
        return true;
    }
    if (n->kind != REAL) {
        bool is_signed = kind >= AVO_S_I8 && kind <= AVO_S_I64, is_unsigned = kind >= AVO_S_U8 && kind <= AVO_S_U64;
        if (is_signed || is_unsigned) {
            unsigned bits = 8u << (kind - (is_signed ? AVO_S_I8 : AVO_S_U8));
            uint64_t limit = is_signed ? (UINT64_C(1) << (bits - 1)) - (n->kind == POSITIVE) : UINT64_MAX >> (64 - bits);
            if (n->magnitude <= limit && (is_signed || n->kind == POSITIVE)) {
                /* The low bytes come first on both targets. */
                uint64_t word = n->kind == NEGATIVE ? -n->magnitude : n->magnitude;
                memcpy(slot, &word, bits / 8);
                return true;
            }
        }
    }
    put(&r->message, "invalid value: ");
    put_found(&r->message, n);
    return unexpected(r, desc);
}

/* A value that starts another kind of JSON than the type wants. */
static bool wrong_kind(reader *r, uint32_t desc, uint8_t c, const number *n, const avo_sb *text) {
    put(&r->message, "invalid type: ");
    if (c == 'n') put(&r->message, "null");
    else if (c == 't') put(&r->message, "boolean `true`");
    else if (c == 'f') put(&r->message, "boolean `false`");
    else if (c == '[') put(&r->message, "sequence");
    else if (c == '{') put(&r->message, "map");
    else if (c == '"') {
        put(&r->message, "string ");
        put_debug(&r->message, text->data, text->length);
    } else {
        put_found(&r->message, n);
    }
    return unexpected(r, desc);
}

static bool read_value(reader *r, uint32_t desc, void *slot);

static bool read_list(reader *r, const avo_desc *d, avo_list *l) {
    for (bool first = true; has_next(r, first, ']'); first = false) {
        uint64_t value[2] = {0, 0};
        if (!read_value(r, d->fields[0].desc, value)) return false;
        avo_list_push(l, value);
    }
    return !r->failed;
}

static bool wrong_length(reader *r, uint64_t length) {
    put(&r->message, "invalid length ");
    avo_sb_u64(&r->message, length, NULL);
    return mismatch(r, ", expected an array");
}

static bool read_tuple(reader *r, const avo_desc *d, void *object) {
    for (uint32_t i = 0; i < d->field_count; i++) {
        if (!has_next(r, i == 0, ']')) return r->failed ? false : wrong_length(r, i);
        if (!read_value(r, d->fields[i].desc, slot_at(object, &d->fields[i]))) return false;
    }
    if (has_next(r, d->field_count == 0, ']') && skip_value(r)) return wrong_length(r, (uint64_t)d->field_count + 1);
    return !r->failed;
}

static bool named(reader *r, const char *problem, const uint8_t *name, uint64_t length) {
    put(&r->message, problem);
    put(&r->message, " `");
    avo_sb_bytes(&r->message, name, length);
    return mismatch(r, "`");
}

/* The names of the fields usually come in the order of the declaration, so the search starts behind the last one. */
static bool read_fields(reader *r, const avo_desc *d, void *object, uint8_t *seen) {
    uint32_t next = 0;
    for (bool first = true; has_next(r, first, '}'); first = false) {
        avo_sb key;
        avo_sb_start(&key);
        r->at++;
        bool ok = read_string(r, &key);
        uint32_t tried = 0;
        while (ok && tried < d->field_count) {
            const char *name = d->record->names[next];
            if (strlen(name) == key.length && memcmp(name, key.data, (size_t)key.length) == 0) break;
            tried++;
            next = next + 1 == d->field_count ? 0 : next + 1;
        }
        if (ok && tried == d->field_count) ok = named(r, "unknown field", key.data, key.length);
        else if (ok && seen[next]) ok = named(r, "duplicate field", key.data, key.length);
        avo_sb_drop(&key);
        if (!ok || !read_colon(r) || !read_value(r, d->fields[next].desc, slot_at(object, &d->fields[next]))) return false;
        seen[next] = 1;
        next = next + 1 == d->field_count ? 0 : next + 1;
    }
    if (r->failed) return false;
    for (uint32_t i = 0; i < d->field_count; i++)
        if (!seen[i]) return named(r, "missing field", (const uint8_t *)d->record->names[i], strlen(d->record->names[i]));
    return true;
}

static bool read_map(reader *r, const avo_desc *d, avo_map *m) {
    for (bool first = true; has_next(r, first, '}'); first = false) {
        avo_sb text;
        avo_sb_start(&text);
        r->at++;
        if (!read_string(r, &text)) {
            avo_sb_drop(&text);
            return false;
        }
        avo_str *key = avo_sb_finish(&text);
        uint64_t value[2] = {0, 0};
        bool ok = !avo_map_find(m, &key) || named(r, "duplicate key", key->data, key->length);
        ok = ok && read_colon(r) && read_value(r, d->fields[1].desc, value);
        if (ok) avo_map_set(m, &key, value);
        avo_drop(key);
        if (!ok) return false;
    }
    return !r->failed;
}

/* The object goes to its slot before it is filled, so whoever owns the slot releases what a failure leaves. */
static bool read_group(reader *r, uint32_t desc, uint8_t c, void *slot) {
    const avo_desc *d = desc_at(desc);
    bool is_list = d->cls == AVO_C_LIST, is_tuple = d->cls == AVO_C_RECORD && !d->record;
    char close = is_list || is_tuple ? ']' : '}';
    if (c != (close == ']' ? '[' : '{')) {
        number n = {POSITIVE, 0, 0};
        avo_sb text;
        avo_sb_start(&text);
        if (c == '[' || c == '{' || read_scalar(r, c, &n, &text)) wrong_kind(r, desc, c, &n, &text);
        avo_sb_drop(&text);
        place(r);
        return false;
    }
    r->at++;
    void *object = is_list ? (void *)avo_list_new(desc, 0, d->size)
        : d->cls == AVO_C_MAP ? (void *)avo_map_new(desc) : avo_obj_new(desc, AVO_C_RECORD, d->size);
    memcpy(slot, &object, sizeof(object));
    if (is_list) {
        read_list(r, d, object);
    } else if (is_tuple) {
        read_tuple(r, d, object);
    } else if (d->cls == AVO_C_MAP) {
        read_map(r, d, object);
    } else {
        uint8_t few[64] = {0}, *seen = d->field_count <= sizeof(few) ? few : avo_mem_alloc(d->field_count, 1);
        read_fields(r, d, object, seen);
        if (seen != few) avo_mem_free(seen);
    }
    close_group(r, close);
    if (!r->failed) return true;
    avo_drop(object);
    memset(slot, 0, sizeof(object));
    return false;
}

static bool read_value(reader *r, uint32_t desc, void *slot) {
    const avo_desc *d = desc_at(desc);
    uint8_t c = skip_space(r);
    if (at_end(r)) return syntax(r, "EOF while parsing a value", 1);
    if (d->slot == AVO_S_OBJ && d->cls != AVO_C_STR) return read_group(r, desc, c, slot);
    if (c == '[' || c == '{') {
        r->at++;
        wrong_kind(r, desc, c, NULL, NULL);
        close_group(r, c == '[' ? ']' : '}');
        return false;
    }
    number n = {POSITIVE, 0, 0};
    avo_sb text;
    avo_sb_start(&text);
    if (!read_scalar(r, c, &n, &text)) {
        avo_sb_drop(&text);
        return false;
    }
    if (c == '"' && d->slot == AVO_S_OBJ) {
        avo_str *s = avo_sb_finish(&text);
        memcpy(slot, &s, sizeof(s));
        return true;
    }
    if (c == '-' || is_digit(c)) {
        store_number(r, desc, &n, slot);
    } else if (d->slot == AVO_S_BOOL && (c == 't' || c == 'f')) {
        bool v = c == 't';
        memcpy(slot, &v, sizeof(v));
    } else if (d->slot != AVO_S_UNIT || c != 'n') {
        wrong_kind(r, desc, c, &n, &text);
    }
    avo_sb_drop(&text);
    place(r);
    return !r->failed;
}

/* The records inside a record come first. Lists, tuples and maps contain none. */
static void check_records(uint32_t desc, const void *slot, const char *where) {
    const avo_desc *d = desc_at(desc);
    if (d->slot != AVO_S_OBJ || !d->record) return;
    void *object = avo_slot_obj(slot);
    for (uint32_t i = 0; i < d->field_count; i++) check_records(d->fields[i].desc, slot_at(object, &d->fields[i]), where);
    if (!d->record->invariant) return;
    avo_str *violated = d->record->invariant(object);
    if (violated->length) {
        avo_sb b;
        avo_sb_start(&b);
        put(&b, "Invariant of '");
        put(&b, d->name);
        put(&b, "' failed");
        avo_sb_bytes(&b, "", 1);
        avo_trap_with("E3014", (const char *)b.data, violated, where);
    }
    avo_drop(violated);
}

/* A `JsonError`: the message, the line and the column. */
static avo_tagged *decode_error(reader *r, uint32_t kind) {
    uint64_t line = 1, start = 0;
    for (uint64_t i = 0; i < r->position; i++) {
        if (r->data[i] == '\n') {
            line++;
            start = i + 1;
        }
    }
    int64_t numbers[2] = {(int64_t)line, (int64_t)(r->position - start)};
    put(&r->message, " at line ");
    avo_sb_i64(&r->message, numbers[0], NULL);
    put(&r->message, " column ");
    avo_sb_i64(&r->message, numbers[1], NULL);
    avo_str *text = avo_sb_finish(&r->message);
    uint32_t error = avo_payload(kind, AVO_ERR)->desc;
    const avo_desc *d = desc_at(error);
    void *object = avo_obj_new(error, AVO_C_RECORD, d->size);
    memcpy(slot_at(object, &d->fields[0]), &text, sizeof(text));
    for (int i = 0; i < 2; i++) memcpy(slot_at(object, &d->fields[1 + i]), &numbers[i], sizeof(numbers[i]));
    return avo_result(kind, AVO_ERR, &object);
}

avo_tagged *avo_json_decode(const avo_str *text, uint32_t kind, const char *where) {
    reader r = {.data = text->data, .length = text->length};
    avo_sb_start(&r.message);
    const avo_field *f = avo_payload(kind, AVO_OK);
    uint32_t desc = f ? f->desc : AVO_T_UNIT;
    uint64_t value[2] = {0, 0};
    if (read_value(&r, desc, value)) {
        skip_space(&r);
        if (!at_end(&r)) {
            syntax(&r, "trailing characters", 1);
            avo_slot_drop(desc, value);
        }
    }
    if (r.failed) return decode_error(&r, kind);
    check_records(desc, value, where);
    avo_sb_drop(&r.message);
    return avo_result(kind, AVO_OK, value);
}
