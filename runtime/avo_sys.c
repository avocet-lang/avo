/* std.fs, std.path, std.env, std.io, std.process and std.time (docs/design/closures-and-effects.md). */
#include "avo_os.h"

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

#ifdef _WIN32
#define ON_WINDOWS true
#else
#define ON_WINDOWS false
#endif

/* --- Bytes ----------------------------------------------------------------------------------------- */

uint8_t *avo_bytes_room(avo_bytes *b, uint64_t extra) {
    if (b->capacity - b->length < extra) {
        if (extra > (uint64_t)PTRDIFF_MAX - b->length) avo_out_of_memory(1, extra);
        uint64_t capacity = b->capacity * 2;
        if (capacity < b->length + extra) capacity = b->length + extra;
        if (capacity < 64) capacity = 64;
        b->data = avo_mem_grow(b->data, b->capacity, capacity, 1);
        b->capacity = capacity;
    }
    return b->data + b->length;
}

void avo_bytes_add(avo_bytes *b, const void *data, uint64_t length) {
    if (length == 0) return;
    memcpy(avo_bytes_room(b, length), data, (size_t)length);
    b->length += length;
}

void avo_bytes_free(avo_bytes *b) {
    avo_mem_free(b->data);
    *b = (avo_bytes){0};
}

static void add_text(avo_bytes *b, const char *text) { avo_bytes_add(b, text, strlen(text)); }

static avo_str *take_str(avo_bytes *b) {
    avo_str *s = avo_str_new(b->data, b->length);
    avo_bytes_free(b);
    return s;
}

/* A path or name as the system wants it. The first two are the usual case. */
typedef struct c_text {
    const char *text;
    char *heap;
    char small[256];
} c_text;

/* False if the text contains a zero byte, which no path or name of the system can. */
static bool c_text_start(c_text *c, const avo_str *s) {
    c->heap = NULL;
    c->text = c->small;
    if (s->length && memchr(s->data, 0, (size_t)s->length)) return false;
    char *to = c->small;
    if (s->length >= sizeof(c->small)) c->text = to = c->heap = avo_mem_alloc(s->length + 1, 1);
    if (s->length) memcpy(to, s->data, (size_t)s->length);
    to[s->length] = '\0';
    return true;
}

static void c_text_end(c_text *c) { avo_mem_free(c->heap); }

/* --- UTF-8 ------------------------------------------------------------------------------------------- */

/* The length of the valid character at `p`, or minus the length of the longest invalid part, which one U+FFFD replaces. */
static int utf8_step(const uint8_t *p, uint64_t left) {
    uint8_t c = p[0];
    if (c < 0x80) return 1;
    int width = c >= 0xc2 && c <= 0xdf ? 2 : c >= 0xe0 && c <= 0xef ? 3 : c >= 0xf0 && c <= 0xf4 ? 4 : 0;
    if (width == 0) return -1;
    uint8_t low = c == 0xe0 ? 0xa0 : c == 0xf0 ? 0x90 : 0x80;
    uint8_t high = c == 0xed ? 0x9f : c == 0xf4 ? 0x8f : 0xbf;
    for (int i = 1; i < width; i++) {
        if ((uint64_t)i >= left || p[i] < low || p[i] > high) return -i;
        low = 0x80;
        high = 0xbf;
    }
    return width;
}

static bool is_utf8(const uint8_t *p, uint64_t length) {
    for (uint64_t at = 0; at < length;) {
        int step = utf8_step(p + at, length - at);
        if (step < 0) return false;
        at += (uint64_t)step;
    }
    return true;
}

static avo_str *lossy_str(const uint8_t *p, uint64_t length) {
    if (is_utf8(p, length)) return avo_str_new(p, length);
    avo_bytes out = {0};
    for (uint64_t at = 0; at < length;) {
        int step = utf8_step(p + at, length - at);
        if (step > 0) avo_bytes_add(&out, p + at, (uint64_t)step);
        else add_text(&out, "\xef\xbf\xbd");
        at += (uint64_t)(step > 0 ? step : -step);
    }
    return take_str(&out);
}

/* --- Results --------------------------------------------------------------------------------------------- */

/* The field of the variant `tag` of a tagged type, or NULL if the variant holds nothing. */
static const avo_field *payload(uint32_t kind, uint32_t tag) {
    const avo_desc *d = &avo_rt_descs[kind];
    return d->variants[tag] == d->variants[tag + 1] ? NULL : &d->fields[d->variants[tag]];
}

enum { TAG_OK, TAG_ERR };

/* An owned value whose payload `value` is moved in; NULL for `()`. */
static avo_tagged *tagged(uint32_t kind, uint32_t tag, const void *value) {
    avo_tagged *t = avo_obj_new(kind, AVO_C_TAGGED, avo_rt_descs[kind].size);
    t->tag = tag;
    const avo_field *f = payload(kind, tag);
    if (f && value) memcpy((char *)t + f->offset, value, avo_slot_size[avo_rt_descs[f->desc].slot]);
    return t;
}

static avo_str *error_str(const char *subject, uint64_t subject_length, const avo_os_error *e) {
    avo_bytes b = {0};
    add_text(&b, e->kind);
    add_text(&b, ": ");
    avo_bytes_add(&b, subject, subject_length);
    add_text(&b, ": ");
    if (e->text) {
        add_text(&b, e->text);
    } else {
        char message[256], number[32];
        avo_os_message(e->code, message, sizeof(message));
        snprintf(number, sizeof(number), " (os error %d)", e->code);
        add_text(&b, message);
        add_text(&b, number);
    }
    return take_str(&b);
}

static avo_tagged *failure(uint32_t kind, const char *subject, uint64_t length, const avo_os_error *e) {
    avo_str *text = error_str(subject, length, e);
    return tagged(kind, TAG_ERR, &text);
}

static avo_tagged *path_failure(uint32_t kind, const avo_str *path, const avo_os_error *e) {
    return failure(kind, (const char *)path->data, path->length, e);
}

static const avo_os_error has_nul = {"InvalidInput", "file name contained an unexpected NUL byte", 0};
static const avo_os_error not_utf8 = {"InvalidData", "stream did not contain valid UTF-8", 0};

static avo_list *new_list(uint32_t kind, uint64_t capacity) {
    return avo_list_new(kind, capacity, avo_rt_descs[kind].size);
}

static void push_str(avo_list *l, avo_str *s) { avo_list_push(l, &s); }

static avo_list *byte_list(uint32_t kind, avo_bytes *b) {
    avo_list *l = new_list(kind, b->length);
    if (b->length) memcpy(l->data, b->data, (size_t)b->length);
    l->length = b->length;
    avo_bytes_free(b);
    return l;
}

/* The strings of a sequence in which each is followed by a zero byte. */
static avo_list *str_list(uint32_t kind, avo_bytes *b) {
    avo_list *l = new_list(kind, 0);
    for (uint64_t at = 0; at < b->length;) {
        uint64_t length = strlen((const char *)b->data + at);
        push_str(l, lossy_str(b->data + at, length));
        at += length + 1;
    }
    avo_bytes_free(b);
    return l;
}

/* --- std.path -------------------------------------------------------------------------------------------- */

/* A part of a path. */
typedef struct part {
    const char *p;
    uint64_t n;
} part;

static bool part_is(part a, const char *text) { return a.n == strlen(text) && memcmp(a.p, text, (size_t)a.n) == 0; }

/* The path with `/` as separator. `b` owns the bytes if they differ from the string. */
static part slashed(const avo_str *s, avo_bytes *b) {
    if (!ON_WINDOWS || s->length == 0 || !memchr(s->data, '\\', (size_t)s->length)) return (part){(const char *)s->data, s->length};
    avo_bytes_add(b, s->data, s->length);
    for (uint64_t i = 0; i < b->length; i++) if (b->data[i] == '\\') b->data[i] = '/';
    return (part){(const char *)b->data, b->length};
}

static bool is_letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

/* Length of the root: `/`, on Windows also `//`, `C:/` and `C:`. */
static uint64_t root_length(part p) {
    if (ON_WINDOWS && p.n >= 2 && is_letter(p.p[0]) && p.p[1] == ':') return p.n > 2 && p.p[2] == '/' ? 3 : 2;
    if (ON_WINDOWS && p.n >= 2 && p.p[0] == '/' && p.p[1] == '/') return 2;
    return p.n > 0 && p.p[0] == '/';
}

static bool is_rooted(part p, uint64_t root) { return root > 0 && p.p[root - 1] == '/'; }

static uint64_t trim_slashes(part p, uint64_t from) {
    while (p.n > from && p.p[p.n - 1] == '/') p.n--;
    return p.n;
}

/* Position behind the last `c` in p[from..n], or `from`. */
static uint64_t behind_last(part p, uint64_t from, char c) {
    uint64_t at = p.n;
    while (at > from && p.p[at - 1] != c) at--;
    return at;
}

/* The last component. Empty if the path has none that is a name. */
static part name_of(part p) {
    uint64_t root = root_length(p);
    p.n = trim_slashes(p, root);
    uint64_t start = behind_last(p, root, '/');
    part name = {p.p + start, p.n - start};
    return part_is(name, ".") || part_is(name, "..") ? (part){name.p, 0} : name;
}

/* Length of the name without its extension. A dot at the start does not begin an extension. */
static uint64_t stem_length(part name) {
    uint64_t dot = behind_last(name, 0, '.');
    return dot <= 1 ? name.n : dot - 1;
}

static void normalize(part p, avo_bytes *out) {
    uint64_t root = root_length(p);
    bool rooted = is_rooted(p, root);
    avo_bytes_add(out, p.p, root);
    uint64_t kept = 0; /* names that `..` can remove */
    for (uint64_t at = root; at < p.n;) {
        const char *end = memchr(p.p + at, '/', (size_t)(p.n - at));
        part c = {p.p + at, end ? (uint64_t)(end - (p.p + at)) : p.n - at};
        at += c.n + 1;
        if (c.n == 0 || part_is(c, ".")) continue;
        if (part_is(c, "..")) {
            if (kept) {
                out->length = behind_last((part){(const char *)out->data, out->length}, root, '/');
                if (out->length > root) out->length--;
                kept--;
                continue;
            }
            if (rooted) continue;
        } else {
            kept++;
        }
        if (out->length > root) add_text(out, "/");
        avo_bytes_add(out, c.p, c.n);
    }
    if (out->length == 0) add_text(out, ".");
}

bool avo_path_is_absolute(const avo_str *path) {
    avo_bytes b = {0};
    part p = slashed(path, &b);
    bool absolute = is_rooted(p, root_length(p));
    avo_bytes_free(&b);
    return absolute;
}

avo_str *avo_path_join(const avo_str *a, const avo_str *b) {
    if (a->length == 0 || avo_path_is_absolute(b)) return avo_dup((void *)b);
    if (b->length == 0) return avo_dup((void *)a);
    uint64_t n = a->length;
    while (n > 0 && (a->data[n - 1] == '/' || (ON_WINDOWS && a->data[n - 1] == '\\'))) n--;
    uint8_t *to;
    avo_str *s = avo_str_uninit(n + 1 + b->length, &to);
    memcpy(to, a->data, (size_t)n);
    to[n] = '/';
    memcpy(to + n + 1, b->data, (size_t)b->length);
    return s;
}

avo_str *avo_path_normalize(const avo_str *path) {
    avo_bytes b = {0}, out = {0};
    normalize(slashed(path, &b), &out);
    avo_bytes_free(&b);
    return take_str(&out);
}

avo_tagged *avo_path_parent(const avo_str *path, uint32_t opt) {
    avo_bytes b = {0};
    part p = slashed(path, &b);
    uint64_t root = root_length(p);
    p.n = trim_slashes(p, root);
    avo_tagged *result;
    if (p.n == root) {
        result = avo_none(opt);
    } else {
        p.n = trim_slashes((part){p.p, behind_last(p, root, '/')}, root);
        /* A relative path that begins with several separators does not exist, so an empty rest means one component. */
        avo_str *s = p.n == 0 ? avo_str_new(".", 1) : avo_str_new(p.p, p.n);
        result = avo_some(opt, &s);
    }
    avo_bytes_free(&b);
    return result;
}

static avo_tagged *some_part(part p, avo_bytes *b, uint32_t opt) {
    avo_tagged *result;
    if (p.n == 0) {
        result = avo_none(opt);
    } else {
        avo_str *s = avo_str_new(p.p, p.n);
        result = avo_some(opt, &s);
    }
    avo_bytes_free(b);
    return result;
}

avo_tagged *avo_path_file_name(const avo_str *path, uint32_t opt) {
    avo_bytes b = {0};
    return some_part(name_of(slashed(path, &b)), &b, opt);
}

avo_tagged *avo_path_stem(const avo_str *path, uint32_t opt) {
    avo_bytes b = {0};
    part name = name_of(slashed(path, &b));
    name.n = stem_length(name);
    return some_part(name, &b, opt);
}

avo_tagged *avo_path_extension(const avo_str *path, uint32_t opt) {
    avo_bytes b = {0};
    part name = name_of(slashed(path, &b));
    uint64_t stem = stem_length(name);
    uint64_t skip = stem == name.n ? stem : stem + 1;
    return some_part((part){name.p + skip, name.n - skip}, &b, opt);
}

avo_str *avo_path_with_extension(const avo_str *path, const avo_str *extension) {
    avo_bytes b = {0}, out = {0};
    part p = slashed(path, &b);
    part name = name_of(p);
    if (name.n == 0) {
        avo_bytes_free(&b);
        return avo_dup((void *)path);
    }
    avo_bytes_add(&out, p.p, (uint64_t)(name.p - p.p) + stem_length(name));
    uint64_t dots = 0;
    while (dots < extension->length && extension->data[dots] == '.') dots++;
    if (dots < extension->length) {
        add_text(&out, ".");
        avo_bytes_add(&out, extension->data + dots, extension->length - dots);
    }
    avo_bytes_free(&b);
    return take_str(&out);
}

avo_list *avo_path_components(const avo_str *path, uint32_t kind) {
    avo_bytes b = {0}, out = {0};
    normalize(slashed(path, &b), &out);
    avo_bytes_free(&b);
    part p = {(const char *)out.data, out.length};
    uint64_t root = root_length(p);
    avo_list *l = new_list(kind, 0);
    if (root) push_str(l, avo_str_new(p.p, root));
    for (uint64_t at = root; at < p.n;) {
        const char *end = memchr(p.p + at, '/', (size_t)(p.n - at));
        part c = {p.p + at, end ? (uint64_t)(end - (p.p + at)) : p.n - at};
        if (!part_is(c, ".")) push_str(l, avo_str_new(c.p, c.n));
        at += c.n + 1;
    }
    avo_bytes_free(&out);
    return l;
}

avo_str *avo_path_to_native(const avo_str *path) {
    if (!ON_WINDOWS || path->length == 0) return avo_dup((void *)path);
    uint8_t *to;
    avo_str *s = avo_str_uninit(path->length, &to);
    for (uint64_t i = 0; i < path->length; i++) to[i] = path->data[i] == '/' ? '\\' : path->data[i];
    return s;
}

avo_str *avo_path_separator(void) { return avo_str_new(ON_WINDOWS ? "\\" : "/", 1); }

/* --- std.fs ------------------------------------------------------------------------------------------------ */

static avo_tagged *finish(uint32_t kind, const avo_str *subject, bool ok, const avo_os_error *e) {
    return ok ? tagged(kind, TAG_OK, NULL) : path_failure(kind, subject, e);
}

/* Runs `call` with the C string `path` of the Avo string `name`. */
#define WITH_PATH(name, call)                       \
    avo_os_error e = has_nul;                       \
    c_text c;                                       \
    bool ok = c_text_start(&c, name);               \
    if (ok) {                                       \
        const char *path = c.text;                  \
        ok = (call);                                \
        c_text_end(&c);                             \
    }

static bool read_text(const avo_str *name, avo_bytes *bytes, avo_os_error *error) {
    WITH_PATH(name, avo_os_read(path, bytes, &e))
    if (ok && !is_utf8(bytes->data, bytes->length)) {
        ok = false;
        e = not_utf8;
    }
    if (!ok) avo_bytes_free(bytes);
    *error = e;
    return ok;
}

avo_tagged *avo_fs_read_text(const avo_str *name, uint32_t kind) {
    avo_bytes bytes = {0};
    avo_os_error e;
    if (!read_text(name, &bytes, &e)) return path_failure(kind, name, &e);
    avo_str *text = take_str(&bytes);
    return tagged(kind, TAG_OK, &text);
}

avo_tagged *avo_fs_read_lines(const avo_str *name, uint32_t kind) {
    avo_bytes bytes = {0};
    avo_os_error e;
    if (!read_text(name, &bytes, &e)) return path_failure(kind, name, &e);
    avo_str *text = take_str(&bytes);
    avo_list *lines = avo_str_lines(text, payload(kind, TAG_OK)->desc);
    avo_drop(text);
    return tagged(kind, TAG_OK, &lines);
}

avo_tagged *avo_fs_read_bytes(const avo_str *name, uint32_t kind) {
    avo_bytes bytes = {0};
    WITH_PATH(name, avo_os_read(path, &bytes, &e))
    if (!ok) {
        avo_bytes_free(&bytes);
        return path_failure(kind, name, &e);
    }
    avo_list *list = byte_list(payload(kind, TAG_OK)->desc, &bytes);
    return tagged(kind, TAG_OK, &list);
}

static avo_tagged *write_file(const avo_str *name, avo_os_mode mode, const void *data, uint64_t length, uint32_t kind) {
    WITH_PATH(name, avo_os_write(path, mode, data, length, &e))
    return finish(kind, name, ok, &e);
}

avo_tagged *avo_fs_write_bytes(const avo_str *name, const avo_list *bytes, uint32_t kind) {
    return write_file(name, AVO_OS_REPLACE, bytes->data, bytes->length, kind);
}

avo_tagged *avo_fs_write_text(const avo_str *name, const avo_str *text, uint32_t kind) {
    return write_file(name, AVO_OS_REPLACE, text->data, text->length, kind);
}

avo_tagged *avo_fs_write_new(const avo_str *name, const avo_str *text, uint32_t kind) {
    return write_file(name, AVO_OS_NEW, text->data, text->length, kind);
}

avo_tagged *avo_fs_append_text(const avo_str *name, const avo_str *text, uint32_t kind) {
    return write_file(name, AVO_OS_APPEND, text->data, text->length, kind);
}

/* An error means that there is nothing to find. */
static avo_os_info info_of(const avo_str *name) {
    avo_os_info info = {0};
    WITH_PATH(name, avo_os_stat(path, &info, &e))
    return ok ? info : (avo_os_info){0};
}

bool avo_fs_is_file(const avo_str *name) { return info_of(name).is_file; }
bool avo_fs_is_dir(const avo_str *name) { return info_of(name).is_dir; }

bool avo_fs_exists(const avo_str *name) {
    avo_os_info info;
    WITH_PATH(name, avo_os_stat(path, &info, &e))
    return ok;
}

avo_tagged *avo_fs_file_size(const avo_str *name, uint32_t kind) {
    avo_os_info info = {0};
    WITH_PATH(name, avo_os_stat(path, &info, &e))
    return ok ? tagged(kind, TAG_OK, &info.size) : path_failure(kind, name, &e);
}

avo_tagged *avo_fs_modified_ms(const avo_str *name, uint32_t kind) {
    avo_os_info info = {0};
    WITH_PATH(name, avo_os_stat(path, &info, &e))
    return ok ? tagged(kind, TAG_OK, &info.modified_ms) : path_failure(kind, name, &e);
}

static bool is_dir(const char *path) {
    avo_os_info info;
    avo_os_error e;
    return avo_os_stat(path, &info, &e) && info.is_dir;
}

/* Creates the folder at `path`. A folder that exists is not an error. */
static bool make_one(const char *path, avo_os_error *error) { return avo_os_make_dir(path, error) || is_dir(path); }

/* Creates the folder and those above it that are missing. */
static bool make_dirs(char *path, avo_os_error *error) {
    if (path[0] == '\0' || make_one(path, error)) return true;
    if (strcmp(error->kind, "NotFound") != 0) return false;
    size_t root = (size_t)root_length((part){path, strlen(path)});
    for (size_t i = root + 1; path[i - 1] != '\0' && path[i] != '\0'; i++) {
        bool separator = path[i] == '/' || (ON_WINDOWS && path[i] == '\\');
        if (!separator || path[i - 1] == '/') continue;
        char kept = path[i];
        path[i] = '\0';
        bool ok = make_one(path, error);
        path[i] = kept;
        if (!ok) return false;
    }
    return make_one(path, error);
}

avo_tagged *avo_fs_create_dir(const avo_str *name, uint32_t kind) {
    /* `make_dirs` writes into the copy, which it restores. */
    WITH_PATH(name, make_dirs((char *)path, &e))
    return finish(kind, name, ok, &e);
}

static int by_bytes(const void *a, const void *b) {
    return avo_str_compare(*(const avo_str *const *)a, *(const avo_str *const *)b);
}

avo_tagged *avo_fs_list_dir(const avo_str *name, uint32_t kind) {
    avo_bytes names = {0};
    WITH_PATH(name, avo_os_list(path, &names, &e))
    if (!ok) {
        avo_bytes_free(&names);
        return path_failure(kind, name, &e);
    }
    avo_list *list = str_list(payload(kind, TAG_OK)->desc, &names);
    if (list->length) qsort(list->data, (size_t)list->length, sizeof(void *), by_bytes);
    return tagged(kind, TAG_OK, &list);
}

avo_tagged *avo_fs_remove_file(const avo_str *name, uint32_t kind) {
    WITH_PATH(name, avo_os_remove_file(path, &e))
    return finish(kind, name, ok, &e);
}

avo_tagged *avo_fs_remove_dir(const avo_str *name, uint32_t kind) {
    WITH_PATH(name, avo_os_remove_dir(path, &e))
    return finish(kind, name, ok, &e);
}

avo_tagged *avo_fs_remove_dir_all(const avo_str *name, uint32_t kind) {
    WITH_PATH(name, avo_os_remove_tree(path, &e))
    return finish(kind, name, ok, &e);
}

#define WITH_PATHS(from, to, call)                                   \
    avo_os_error e = has_nul;                                        \
    c_text a, b;                                                     \
    bool has_from = c_text_start(&a, from);                          \
    bool has_to = c_text_start(&b, to);                              \
    bool ok = has_from && has_to;                                    \
    if (ok) {                                                        \
        const char *from_path = a.text, *to_path = b.text;           \
        ok = (call);                                                 \
    }                                                                \
    c_text_end(&a);                                                  \
    c_text_end(&b);

avo_tagged *avo_fs_rename(const avo_str *from, const avo_str *to, uint32_t kind) {
    WITH_PATHS(from, to, avo_os_rename(from_path, to_path, &e))
    return finish(kind, from, ok, &e);
}

/* The error names the target, which is what usually stands in the way. */
avo_tagged *avo_fs_rename_new(const avo_str *from, const avo_str *to, uint32_t kind) {
    WITH_PATHS(from, to, avo_os_rename_new(from_path, to_path, &e))
    return finish(kind, to, ok, &e);
}

avo_tagged *avo_fs_copy(const avo_str *from, const avo_str *to, uint32_t kind) {
    int64_t size = 0;
    WITH_PATHS(from, to, avo_os_copy(from_path, to_path, &size, &e))
    return ok ? tagged(kind, TAG_OK, &size) : path_failure(kind, from, &e);
}

/* A folder that the system names: `/` as separator and none at the end. */
static avo_str *folder_str(avo_bytes *b) {
    if (ON_WINDOWS) for (uint64_t i = 0; i < b->length; i++) if (b->data[i] == '\\') b->data[i] = '/';
    uint64_t n = trim_slashes((part){(const char *)b->data, b->length}, 0);
    if (n == 0 || b->data[n - 1] == ':') n = b->length;
    avo_str *s = lossy_str(b->data, n);
    avo_bytes_free(b);
    return s;
}

avo_str *avo_fs_temp_dir(void) {
    avo_bytes b = {0};
    avo_os_temp_dir(&b);
    return folder_str(&b);
}

avo_tagged *avo_fs_current_dir(uint32_t kind) {
    avo_bytes b = {0};
    avo_os_error e;
    if (!avo_os_current_dir(&b, &e)) return failure(kind, ".", 1, &e);
    avo_str *s = folder_str(&b);
    return tagged(kind, TAG_OK, &s);
}

/* --- std.env ------------------------------------------------------------------------------------------------- */

static int argument_count;
static char **arguments;
static const char *fixed_argument;

void avo_rt_args(int count, char **args) {
    argument_count = count;
    arguments = args;
}

void avo_rt_args_fixed(const char *name) { fixed_argument = name; }

avo_list *avo_env_args(uint32_t kind) {
    avo_bytes b = {0};
    if (fixed_argument) avo_bytes_add(&b, fixed_argument, strlen(fixed_argument) + 1);
    else avo_os_arguments(argument_count, arguments, &b);
    return str_list(kind, &b);
}

avo_tagged *avo_env_var(const avo_str *name, uint32_t opt) {
    avo_bytes value = {0};
    c_text c;
    bool ok = name->length > 0 && !memchr(name->data, '=', (size_t)name->length) && c_text_start(&c, name);
    if (ok) {
        ok = avo_os_variable(c.text, &value) && is_utf8(value.data, value.length);
        c_text_end(&c);
    }
    if (!ok) {
        avo_bytes_free(&value);
        return avo_none(opt);
    }
    avo_str *s = take_str(&value);
    return avo_some(opt, &s);
}

/* --- std.io ---------------------------------------------------------------------------------------------------- */

/* What the program printed must be visible before an effect that others can see happens. */
static void show_output(void) { fflush(stdout); }

void avo_io_eprint(const avo_str *text, bool newline) {
    show_output();
    if (text->length) fwrite(text->data, 1, (size_t)text->length, stderr);
    if (newline) putc('\n', stderr);
    fflush(stderr);
}

/* `Result<str?, IoError>`: IoError is a record with the text. */
avo_tagged *avo_io_read_line(uint32_t kind) {
    show_output();
    avo_bytes line = {0};
    avo_os_error e = {NULL, NULL, 0};
    int c;
    for (;;) {
        errno = 0;
        c = getc(stdin);
        if (c == EOF && ferror(stdin) && errno == EINTR) {
            clearerr(stdin);
            continue;
        }
        if (c == EOF) break;
        *avo_bytes_room(&line, 1) = (uint8_t)c;
        line.length++;
        if (c == '\n') break;
    }
    /* A process that was started without stdin reads an empty stream. */
    if (c == EOF && ferror(stdin) && errno != EBADF) {
        e = errno == EISDIR ? (avo_os_error){"IsADirectory", NULL, errno} : (avo_os_error){"Other", NULL, errno};
    } else if (!is_utf8(line.data, line.length)) {
        e = not_utf8;
    }
    clearerr(stdin);
    if (e.kind) {
        avo_bytes_free(&line);
        avo_str *text = error_str("stdin", 5, &e);
        uint32_t io_error = payload(kind, TAG_ERR)->desc;
        const avo_desc *d = &avo_rt_descs[io_error];
        void *record = avo_obj_new(io_error, AVO_C_RECORD, d->size);
        memcpy((char *)record + d->fields[0].offset, &text, sizeof(text));
        return tagged(kind, TAG_ERR, &record);
    }
    uint32_t opt = payload(kind, TAG_OK)->desc;
    avo_tagged *value;
    if (line.length == 0) {
        value = avo_none(opt);
    } else {
        if (line.data[line.length - 1] == '\n') {
            line.length--;
            if (line.length && line.data[line.length - 1] == '\r') line.length--;
        }
        avo_str *s = take_str(&line);
        value = avo_some(opt, &s);
    }
    avo_bytes_free(&line);
    return tagged(kind, TAG_OK, &value);
}

/* --- std.process -------------------------------------------------------------------------------------------------- */

static bool has_zero(const avo_str *s) { return s->length && memchr(s->data, 0, (size_t)s->length); }

/* `args` is a list of strings, `input` is `[u8]?`. The result is `Result<ProcessOutput, str>`. */
avo_tagged *avo_process_run(const avo_str *program, const avo_list *args, const avo_tagged *input, int64_t timeout_ms,
                            int64_t limit, uint32_t kind) {
    avo_str *const *items = args->data;
    avo_os_error e = {"InvalidInput", NULL, 0};
    if (timeout_ms <= 0 || limit <= 0) e.text = "timeout_ms and max_output_bytes must be positive";
    bool broken = program->length == 0 || has_zero(program);
    for (uint64_t i = 0; i < args->length && !broken; i++) broken = has_zero(items[i]);
    if (!e.text && broken) e.text = "expected an executable and arguments without NUL bytes";
    if (e.text) return failure(kind, "subprocess", 10, &e);
    show_output();

    /* The pointers and behind them the texts. */
    uint64_t size = program->length + 1;
    for (uint64_t i = 0; i < args->length; i++) size += items[i]->length + 1;
    char **list = avo_mem_alloc(1, (args->length + 2) * sizeof(char *) + size);
    char *to = (char *)(list + args->length + 2);
    for (uint64_t i = 0; i <= args->length; i++) {
        const avo_str *s = i == 0 ? program : items[i - 1];
        list[i] = to;
        if (s->length) memcpy(to, s->data, (size_t)s->length);
        to += s->length + 1;
    }
    avo_os_process p = {.args = (const char *const *)list, .timeout_ms = (uint64_t)timeout_ms, .limit = (uint64_t)limit};
    if (input->tag == AVO_SOME) {
        const avo_list *bytes = (const avo_list *)avo_slot_obj((const char *)input + payload(input->h.kind, AVO_SOME)->offset);
        p.input = bytes->data;
        p.input_length = bytes->length;
    }
    bool ok = avo_os_run(&p, &e);
    avo_mem_free(list);
    if (!ok) return failure(kind, "subprocess", 10, &e);

    uint32_t output = payload(kind, TAG_OK)->desc;
    const avo_desc *d = &avo_rt_descs[output];
    char *record = avo_obj_new(output, AVO_C_RECORD, d->size);
    avo_list *out = byte_list(d->fields[2].desc, &p.out);
    avo_list *err = byte_list(d->fields[3].desc, &p.err);
    memcpy(record + d->fields[0].offset, &p.exit_code, sizeof(int64_t));
    memcpy(record + d->fields[1].offset, &p.signal, sizeof(int64_t));
    memcpy(record + d->fields[2].offset, &out, sizeof(out));
    memcpy(record + d->fields[3].offset, &err, sizeof(err));
    return tagged(kind, TAG_OK, &record);
}

_Noreturn void avo_process_exit(int64_t code) { avo_exit((int)(int32_t)(uint32_t)(uint64_t)code); }

/* --- std.time ------------------------------------------------------------------------------------------------------- */

/* Nanoseconds since the first use of the clock. */
int64_t avo_time_now(void) {
    static uint64_t base;
    static bool started;
    uint64_t now = avo_os_monotonic_ns();
    if (!started) {
        started = true;
        base = now;
    }
    return (int64_t)(now - base);
}

int64_t avo_time_unix_ms(void) { return avo_os_unix_ms(); }

void avo_time_sleep(int64_t ns) {
    show_output();
    if (ns > 0) avo_os_sleep_ns((uint64_t)ns);
}

avo_str *avo_duration_to_str(int64_t ns) {
    uint64_t value = ns < 0 ? 0 - (uint64_t)ns : (uint64_t)ns;
    uint64_t unit = value >= 1000000000 ? 1000000000 : value >= 1000000 ? 1000000 : value >= 1000 ? 1000 : 1;
    const char *name = unit == 1000000000 ? "s" : unit == 1000000 ? "ms" : unit == 1000 ? "us" : "ns";
    char text[48];
    int n = snprintf(text, sizeof(text), "%s%" PRIu64, ns < 0 ? "-" : "", value / unit);
    uint64_t rest = value % unit;
    if (rest) {
        text[n++] = '.';
        while (rest) {
            unit /= 10;
            text[n++] = (char)('0' + rest / unit);
            rest %= unit;
        }
    }
    n += snprintf(text + n, sizeof(text) - (size_t)n, "%s", name);
    return avo_str_new(text, (uint64_t)n);
}
