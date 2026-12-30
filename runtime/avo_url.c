/* std.url and std.mime. The parser follows the URL Standard of WHATWG for absolute URLs (docs/design/json-and-url.md). */
#include "avo_internal.h"

#include <stdlib.h>

/* --- Characters -------------------------------------------------------------------------------------- */

static bool is_digit(uint8_t c) { return c >= '0' && c <= '9'; }

static uint8_t lower(uint8_t c) { return c >= 'A' && c <= 'Z' ? c | 0x20 : c; }

static bool is_alpha(uint8_t c) { return lower(c) >= 'a' && lower(c) <= 'z'; }

static int hex_value(uint8_t c) {
    if (is_digit(c)) return c - '0';
    c = lower(c);
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

static bool one_of(uint8_t c, const char *set) { return c && strchr(set, c); }

/* Writes a byte as it is, or percent-encoded if it is a control, not ASCII, or in `set`. */
static void put_encoded(avo_sb *b, uint8_t c, const char *set) {
    static const char digits[] = "0123456789ABCDEF";
    if (c >= 0x20 && c < 0x7f && !one_of(c, set)) {
        avo_sb_bytes(b, &c, 1);
        return;
    }
    char text[3] = {'%', digits[c >> 4], digits[c & 15]};
    avo_sb_bytes(b, text, 3);
}

static const char QUERY_SET[] = " \"#<>";
static const char SPECIAL_QUERY_SET[] = " \"#<>'";
static const char FRAGMENT_SET[] = " \"<>`";
static const char PATH_SET[] = " \"#<>?^`{}";

/* --- Schemes --------------------------------------------------------------------------------------------- */

typedef struct text {
    const uint8_t *p;
    uint64_t length;
} text;

static bool is(text t, const char *word) { return t.length == strlen(word) && memcmp(t.p, word, (size_t)t.length) == 0; }

static text part(text t, uint64_t from, uint64_t to) { return (text){t.p + from, to - from}; }

/* Special schemes are always followed by an authority and treat `\` like `/`. The port is -1 if the scheme has none. */
static bool is_special(text scheme, int32_t *port) {
    static const struct { const char *name; int32_t port; } known[] = {
        {"http", 80}, {"https", 443}, {"ws", 80}, {"wss", 443}, {"ftp", 21}, {"file", -1},
    };
    *port = -1;
    for (size_t i = 0; i < sizeof(known) / sizeof(known[0]); i++) {
        if (is(scheme, known[i].name)) {
            *port = known[i].port;
            return true;
        }
    }
    return false;
}

/* --- Hosts ----------------------------------------------------------------------------------------------- */

/* A part of an IPv4 address: decimal, octal with a leading 0, or hexadecimal. False if it is no number. */
static bool ipv4_number(text t, uint64_t *value) {
    if (t.length == 0) return false;
    unsigned base = 10;
    if (t.length >= 2 && t.p[0] == '0') {
        base = lower(t.p[1]) == 'x' ? 16 : 8;
        t = part(t, base == 16 ? 2 : 1, t.length);
    }
    *value = 0;
    for (uint64_t i = 0; i < t.length; i++) {
        int digit = hex_value(t.p[i]);
        if (digit < 0 || digit >= (int)base) return false;
        if (*value <= UINT32_MAX) *value = *value * base + (unsigned)digit;
    }
    return true;
}

/* Whether the last label of a domain is a number, which makes the host an IPv4 address or an error. */
static bool ends_in_number(text host) {
    if (host.length && host.p[host.length - 1] == '.') host.length--;
    uint64_t start = host.length;
    while (start && host.p[start - 1] != '.') start--;
    text last = part(host, start, host.length);
    uint64_t value, digits = 0;
    while (digits < last.length && is_digit(last.p[digits])) digits++;
    return (digits && digits == last.length) || (last.length >= 2 && ipv4_number(last, &value));
}

static const char *put_ipv4(avo_sb *b, text host) {
    static const char invalid[] = "invalid IPv4 address";
    uint64_t parts[4], count = 0, start = 0;
    if (host.p[host.length - 1] == '.') host.length--;
    for (uint64_t i = 0; i <= host.length; i++) {
        if (i < host.length && host.p[i] != '.') continue;
        if (count == 4 || !ipv4_number(part(host, start, i), &parts[count])) return invalid;
        count++;
        start = i + 1;
    }
    uint64_t address = parts[count - 1];
    if (address >= UINT64_C(1) << (8 * (5 - count))) return invalid;
    for (uint64_t i = 0; i + 1 < count; i++) {
        if (parts[i] > 255) return invalid;
        address += parts[i] << (8 * (3 - i));
    }
    for (int shift = 24; shift >= 0; shift -= 8) {
        avo_sb_u64(b, address >> shift & 255, NULL);
        if (shift) avo_sb_bytes(b, ".", 1);
    }
    return NULL;
}

/* The IPv4 address at the end of an IPv6 address: four decimal numbers without leading zeros. */
static bool ipv6_tail(text t, uint16_t *pieces) {
    uint64_t at = 0;
    for (int i = 0; i < 4; i++) {
        if (i && (at >= t.length || t.p[at++] != '.')) return false;
        uint64_t start = at;
        unsigned value = 0;
        while (at < t.length && is_digit(t.p[at]) && at - start < 4) value = value * 10 + (t.p[at++] - '0');
        if (at == start || value > 255 || (at - start > 1 && t.p[start] == '0')) return false;
        pieces[i / 2] = (uint16_t)(i % 2 ? pieces[i / 2] | value : value << 8);
    }
    return at == t.length;
}

static bool ipv6_pieces(text t, uint16_t pieces[8]) {
    int count = 0, gap = -1;
    uint64_t at = 0;
    if (t.length >= 1 && t.p[0] == ':') {
        if (t.length < 2 || t.p[1] != ':') return false;
        at = 2;
        gap = 0;
    }
    while (at < t.length) {
        if (count == 8) return false;
        if (t.p[at] == ':') {
            if (gap >= 0) return false;
            at++;
            gap = count;
            continue;
        }
        uint64_t start = at;
        unsigned value = 0;
        while (at < t.length && at - start < 4 && hex_value(t.p[at]) >= 0) value = value * 16 + (unsigned)hex_value(t.p[at++]);
        if (at < t.length && t.p[at] == '.') {
            if (at == start || count > 6 || !ipv6_tail(part(t, start, t.length), pieces + count)) return false;
            count += 2;
            break;
        }
        if (at < t.length && (t.p[at++] != ':' || at == t.length)) return false;
        pieces[count++] = (uint16_t)value;
    }
    if (gap < 0) return count == 8;
    if (count == 8) return false;
    memmove(pieces + 8 - (count - gap), pieces + gap, (size_t)(count - gap) * sizeof(pieces[0]));
    memset(pieces + gap, 0, (size_t)(8 - count) * sizeof(pieces[0]));
    return true;
}

/* The longest run of two or more zeros becomes `::`. */
static void put_ipv6(avo_sb *b, const uint16_t pieces[8]) {
    int best = -1, best_length = 1;
    for (int i = 0; i < 8; i++) {
        int end = i;
        while (end < 8 && pieces[end] == 0) end++;
        if (end - i > best_length) {
            best = i;
            best_length = end - i;
        }
        if (end > i) i = end;
    }
    avo_format hex = {NULL, -1, -1, AVO_ALIGN_DEFAULT, 'x', false, false};
    avo_sb_bytes(b, "[", 1);
    for (int i = 0; i < 8; i++) {
        if (i == best) {
            avo_sb_bytes(b, i ? ":" : "::", i ? 1 : 2);
            i += best_length - 1;
            continue;
        }
        avo_sb_u64(b, pieces[i], &hex);
        if (i < 7) avo_sb_bytes(b, ":", 1);
    }
    avo_sb_bytes(b, "]", 1);
}

/* Writes the host in its normal form, or returns what is wrong with it. Domains must be ASCII: the runtime has no tables
   to normalise other names (IDNA). */
static const char *put_host(avo_sb *b, text host, bool special) {
    if (host.length && host.p[0] == '[') {
        uint16_t pieces[8];
        if (host.p[host.length - 1] != ']' || !ipv6_pieces(part(host, 1, host.length - 1), pieces)) return "invalid IPv6 address";
        put_ipv6(b, pieces);
        return NULL;
    }
    if (!special) {
        for (uint64_t i = 0; i < host.length; i++) if (host.p[i] == 0 || one_of(host.p[i], "\t\n\r #/:<>?@[\\]^|")) return "invalid domain character";
        for (uint64_t i = 0; i < host.length; i++) put_encoded(b, host.p[i], "");
        return NULL;
    }
    static const char invalid[] = "invalid international domain name";
    uint64_t from = b->length;
    for (uint64_t i = 0; i < host.length; i++) {
        uint8_t c = host.p[i];
        if (c == '%' && i + 2 < host.length && hex_value(host.p[i + 1]) >= 0 && hex_value(host.p[i + 2]) >= 0) {
            c = (uint8_t)(hex_value(host.p[i + 1]) << 4 | hex_value(host.p[i + 2]));
            i += 2;
        }
        if (c >= 0x80) return "domain names with characters outside ASCII are not supported";
        if (c <= 0x20 || c == 0x7f || one_of(c, "#%/:<>?@[\\]^|")) return invalid;
        c = lower(c);
        avo_sb_bytes(b, &c, 1);
    }
    text domain = {b->data + from, b->length - from};
    if (domain.length == 0) return "empty host";
    if (!ends_in_number(domain)) return NULL;
    char few[64];
    if (domain.length > sizeof(few)) return "invalid IPv4 address";
    memcpy(few, domain.p, (size_t)domain.length);
    b->length = from;
    return put_ipv4(b, (text){(const uint8_t *)few, domain.length});
}

/* --- Paths ----------------------------------------------------------------------------------------------- */

/* The length of a `.` or `%2e` at the start, or 0. */
static uint64_t dot(text t) {
    if (t.length >= 1 && t.p[0] == '.') return 1;
    return t.length >= 3 && t.p[0] == '%' && t.p[1] == '2' && lower(t.p[2]) == 'e' ? 3 : 0;
}

/* 1 for `.`, 2 for `..`, also if their dots are encoded, else 0. */
static int dots(text t) {
    uint64_t first = dot(t);
    if (!first) return 0;
    if (first == t.length) return 1;
    text rest = part(t, first, t.length);
    uint64_t second = dot(rest);
    return second && second == rest.length ? 2 : 0;
}

/* `C:` or `C|` */
static bool is_drive(text t) { return t.length == 2 && is_alpha(t.p[0]) && (t.p[1] == ':' || t.p[1] == '|'); }

/* Writes a path that starts with a separator or is empty, without its `.` and `..` segments. The path of a file URL starts
   with one separator only, and `C|` as its first segment becomes `C:`. */
static void put_path(avo_sb *b, text path, bool special, bool file) {
    uint64_t from = b->length, at = 0;
    if (path.length == 0) {
        if (special) avo_sb_bytes(b, "/", 1);
        return;
    }
    while (at < path.length) {
        at++;
        uint64_t end = at;
        while (end < path.length && path.p[end] != '/' && !(special && path.p[end] == '\\')) end++;
        text segment = part(path, at, end);
        bool last = end == path.length;
        int count = dots(segment);
        if (count == 2) {
            /* A segment that names a drive stays. The standard says so for the first segment of file URLs only; this follows
               the reference compiler, for which a drive also ends at a `\` that is no separator. */
            uint64_t start = b->length;
            while (start > from && b->data[start - 1] != '/') start--;
            text before = {b->data + start, b->length - start};
            if (before.length > 2 && before.p[2] == '\\') before.length = 2;
            if (start > from && !is_drive(before)) b->length = start - 1;
        }
        if (count == 0 || last) avo_sb_bytes(b, "/", 1);
        if (count == 0) {
            if (file && b->length == from + 1 && is_drive(segment)) {
                avo_sb_bytes(b, segment.p, 1);
                avo_sb_bytes(b, ":", 1);
            } else {
                for (uint64_t i = 0; i < segment.length; i++) put_encoded(b, segment.p[i], PATH_SET);
            }
        }
        at = end;
    }
    if (file) {
        uint64_t extra = 0;
        while (from + extra + 1 < b->length && b->data[from + extra + 1] == '/') extra++;
        b->length -= extra;
        memmove(b->data + from, b->data + from + extra, (size_t)(b->length - from));
    }
}

/* --- Parsing ---------------------------------------------------------------------------------------------- */

enum { SCHEME, HOST, PATH, QUERY, FRAGMENT, PARTS };

typedef struct url {
    avo_sb parts[PARTS];
    bool present[PARTS];
    int64_t port; /* -1 if absent */
} url;

static uint64_t find(text t, uint64_t from, const char *set) {
    while (from < t.length && !one_of(t.p[from], set)) from++;
    return from;
}

static const char *parse_authority(url *u, text t, bool special, int32_t default_port) {
    uint64_t start = 0;
    for (uint64_t i = 0; i < t.length; i++) if (t.p[i] == '@') start = i + 1;
    text host = part(t, start, t.length);
    uint64_t colon = 0;
    for (bool inside = false; colon < host.length && (inside || host.p[colon] != ':'); colon++)
        inside = host.p[colon] == '[' || (inside && host.p[colon] != ']');
    text port = colon < host.length ? part(host, colon + 1, host.length) : (text){host.p, 0};
    host.length = colon;
    if (host.length == 0 && (special || start || colon < t.length - start)) return "empty host";
    const char *problem = put_host(&u->parts[HOST], host, special);
    if (problem) return problem;
    u->present[HOST] = host.length != 0;
    int64_t value = 0;
    for (uint64_t i = 0; i < port.length; i++) {
        if (!is_digit(port.p[i])) return "invalid port number";
        value = value * 10 + (port.p[i] - '0');
        if (value > 65535) return "invalid port number";
    }
    if (port.length && value != default_port) u->port = value;
    return NULL;
}

/* The host and the path of a file URL; `t` is what follows the scheme. */
static const char *parse_file(url *u, text t) {
    uint64_t slashes = 0;
    while (slashes < 2 && slashes < t.length && one_of(t.p[slashes], "/\\")) slashes++;
    text path = t;
    if (slashes == 2) {
        uint64_t end = find(t, 2, "/\\");
        text host = part(t, 2, end);
        if (is_drive(host)) {
            path = part(t, 1, t.length);
        } else {
            path = part(t, end, t.length);
            if (host.length) {
                const char *problem = put_host(&u->parts[HOST], host, true);
                if (problem) return problem;
                text written = {u->parts[HOST].data, u->parts[HOST].length};
                u->present[HOST] = !is(written, "localhost");
            }
        }
    }
    if (path.length && slashes == 0) {
        /* A path without a separator starts at the root. */
        avo_sb rooted;
        avo_sb_start(&rooted);
        avo_sb_bytes(&rooted, "/", 1);
        avo_sb_bytes(&rooted, path.p, path.length);
        put_path(&u->parts[PATH], (text){rooted.data, rooted.length}, true, true);
        avo_sb_drop(&rooted);
    } else {
        put_path(&u->parts[PATH], path, true, true);
    }
    return NULL;
}

static const char *parse(url *u, text t) {
    uint64_t colon = 0;
    while (colon < t.length && (is_alpha(t.p[colon]) || (colon && (is_digit(t.p[colon]) || one_of(t.p[colon], "+-."))))) colon++;
    if (colon == 0 || colon == t.length || t.p[colon] != ':') return "relative URL without a base";
    for (uint64_t i = 0; i < colon; i++) {
        uint8_t c = lower(t.p[i]);
        avo_sb_bytes(&u->parts[SCHEME], &c, 1);
    }
    int32_t default_port;
    text scheme = {u->parts[SCHEME].data, colon};
    bool special = is_special(scheme, &default_port), file = is(scheme, "file");
    t = part(t, colon + 1, t.length);

    uint64_t hash = find(t, 0, "#");
    if (hash < t.length) {
        u->present[FRAGMENT] = true;
        for (uint64_t i = hash + 1; i < t.length; i++) put_encoded(&u->parts[FRAGMENT], t.p[i], FRAGMENT_SET);
        t.length = hash;
    }
    uint64_t question = find(t, 0, "?");
    if (question < t.length) {
        u->present[QUERY] = true;
        for (uint64_t i = question + 1; i < t.length; i++) put_encoded(&u->parts[QUERY], t.p[i], special ? SPECIAL_QUERY_SET : QUERY_SET);
        t.length = question;
    }

    if (file) return parse_file(u, t);
    const char *separators = special ? "/\\" : "/";
    uint64_t start = 0;
    if (special) {
        while (start < t.length && one_of(t.p[start], separators)) start++;
    } else if (t.length >= 2 && t.p[0] == '/' && t.p[1] == '/') {
        start = 2;
    } else if (t.length && t.p[0] == '/') {
        put_path(&u->parts[PATH], t, false, false);
        return NULL;
    } else {
        for (uint64_t i = 0; i < t.length; i++) put_encoded(&u->parts[PATH], t.p[i], "");
        return NULL;
    }
    uint64_t end = find(t, start, separators);
    const char *problem = parse_authority(u, part(t, start, end), special, default_port);
    if (!problem) put_path(&u->parts[PATH], part(t, end, t.length), special, false);
    return problem;
}

avo_tagged *avo_url_parse(const avo_str *input, uint32_t kind) {
    text t = {input->data, input->length};
    while (t.length && t.p[0] <= ' ') t = part(t, 1, t.length);
    while (t.length && t.p[t.length - 1] <= ' ') t.length--;
    avo_sb clean;
    avo_sb_start(&clean);
    for (uint64_t i = 0; i < t.length; i++) if (!one_of(t.p[i], "\t\n\r")) avo_sb_bytes(&clean, t.p + i, 1);
    url u = {.port = -1};
    for (int i = 0; i < PARTS; i++) avo_sb_start(&u.parts[i]);
    const char *problem = parse(&u, (text){clean.data, clean.length});
    avo_sb_drop(&clean);
    if (problem) {
        for (int i = 0; i < PARTS; i++) avo_sb_drop(&u.parts[i]);
        avo_sb b;
        avo_sb_start(&b);
        avo_sb_bytes(&b, "InvalidInput: URL parse: ", 25);
        avo_sb_bytes(&b, problem, strlen(problem));
        avo_str *message = avo_sb_finish(&b);
        return avo_result(kind, AVO_ERR, &message);
    }
    u.present[SCHEME] = u.present[PATH] = true;
    uint32_t desc = avo_payload(kind, AVO_OK)->desc;
    const avo_desc *d = &avo_rt_descs[desc];
    void *object = avo_obj_new(desc, AVO_C_RECORD, d->size);
    static const int order[] = {SCHEME, HOST, -1, PATH, QUERY, FRAGMENT}; /* the fields of `std.url.Url`; -1 is the port */
    for (uint32_t i = 0; i < d->field_count; i++) {
        const avo_field *f = &d->fields[i];
        void *value;
        if (order[i] < 0) {
            value = u.port < 0 ? avo_none(f->desc) : avo_some(f->desc, &u.port);
        } else {
            avo_str *s = avo_sb_finish(&u.parts[order[i]]);
            value = s;
            if (!u.present[order[i]]) {
                avo_drop(s);
                value = avo_none(f->desc);
            } else if (f->desc != AVO_T_STR) {
                value = avo_some(f->desc, &s);
            }
        }
        memcpy((char *)object + f->offset, &value, sizeof(value));
    }
    return avo_result(kind, AVO_OK, &object);
}

/* --- std.mime ------------------------------------------------------------------------------------------------ */

avo_tagged *avo_mime_from_extension(const avo_str *extension, uint32_t opt) {
    static const char *const known[][2] = {
        {"avif", "image/avif"}, {"bmp", "image/bmp"}, {"css", "text/css"}, {"gif", "image/gif"}, {"htm", "text/html"},
        {"html", "text/html"}, {"ico", "image/vnd.microsoft.icon"}, {"jpeg", "image/jpeg"}, {"jpg", "image/jpeg"},
        {"js", "text/javascript"}, {"json", "application/json"}, {"mjs", "text/javascript"}, {"pdf", "application/pdf"},
        {"png", "image/png"}, {"svg", "image/svg+xml"}, {"tif", "image/tiff"}, {"tiff", "image/tiff"}, {"txt", "text/plain"},
        {"wasm", "application/wasm"}, {"webp", "image/webp"}, {"zip", "application/zip"},
    };
    uint64_t start = extension->length && extension->data[0] == '.', length = extension->length - start;
    for (size_t i = 0; i < sizeof(known) / sizeof(known[0]); i++) {
        if (strlen(known[i][0]) != length) continue;
        uint64_t same = 0;
        while (same < length && lower(extension->data[start + same]) == (uint8_t)known[i][0][same]) same++;
        if (same < length) continue;
        avo_str *type = avo_str_new(known[i][1], strlen(known[i][1]));
        return avo_some(opt, &type);
    }
    return avo_none(opt);
}
