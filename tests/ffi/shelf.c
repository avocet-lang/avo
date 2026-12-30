#include "shelf.h"

#include <stdlib.h>
#include <string.h>

int8_t echo_i8(int8_t v) { return v; }
int16_t echo_i16(int16_t v) { return v; }
int32_t echo_i32(int32_t v) { return v; }
int64_t echo_i64(int64_t v) { return v; }
uint8_t echo_u8(uint8_t v) { return v; }
uint16_t echo_u16(uint16_t v) { return v; }
uint32_t echo_u32(uint32_t v) { return v; }
uint64_t echo_u64(uint64_t v) { return v; }
float echo_f32(float v) { return v; }
double echo_f64(double v) { return v; }
bool echo_bool(bool v) { return v; }
char echo_char(char v) { return v; }
short echo_short(short v) { return v; }
long echo_long(long v) { return v; }
unsigned long echo_ulong(unsigned long v) { return v; }
long long echo_longlong(long long v) { return v; }
size_t echo_size(size_t v) { return v; }
unsigned echo_unsigned(unsigned v) { return v; }
int is_odd(int v) { return v % 2 != 0; }
shelf_size flip_size(shelf_size s) { return s == SMALL ? LARGE : SMALL; }
double mix(int8_t a, double b, uint16_t c, float d, int64_t e, bool f, uint32_t g, double h, int16_t i, float j) {
    return a + b * 2 + c * 3 + (double)d * 4 + (double)e * 5 + f * 6 + g * 7.0 + h * 8 + i * 9 + (double)j * 10;
}

struct shelf {
    int32_t room, used;
    double weight;
    char *names[8];
};
static int32_t live;

shelf *shelf_open(int32_t room) {
    if (room < 1 || room > 8) return NULL;
    shelf *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->room = room;
    live++;
    return s;
}

void shelf_close(shelf *s) {
    if (!s) return;
    for (int32_t i = 0; i < s->used; i++) free(s->names[i]);
    free(s);
    live--;
}

enum shelf_status shelf_put(shelf *s, const char *name, double weight) {
    if (!s) return SHELF_CLOSED;
    if (!*name) return SHELF_BAD;
    if (s->used == s->room) return SHELF_FULL;
    size_t n = strlen(name) + 1;
    s->names[s->used] = malloc(n);
    memcpy(s->names[s->used++], name, n);
    s->weight += weight;
    return SHELF_OK;
}

int shelf_open_into(int32_t room, shelf **out) {
    *out = shelf_open(room);
    return *out ? SHELF_OK : SHELF_BAD;
}

const char *shelf_name(const shelf *s, int32_t at) { return at >= 0 && at < s->used ? s->names[at] : NULL; }
double shelf_weight(const shelf *s) { return s->weight; }
int32_t shelf_live(void) { return live; }
const char *shelf_error(int status) {
    return status == SHELF_FULL ? "the shelf is full" : status == SHELF_CLOSED ? "closed" : status == SHELF_BAD ? "bad value" : NULL;
}
void *shelf_raw(shelf *s) { return s; }
bool shelf_same(const void *a, const void *b) { return a == b; }

size_t text_length(const char *s) { return strlen(s); }
int text_last(const char *s) { return *s ? (unsigned char)s[strlen(s) - 1] : -1; }
const char *text_broken(void) { return "a\xff\xe2\x82z\xc3\xa9"; }
const char *text_empty(void) { return ""; }
const unsigned char *text_bytes(void) { return (const unsigned char *)"grace"; }
int32_t text_write(char *to, size_t room, int32_t value) {
    int32_t n = 0;
    for (; (size_t)n < room && n < value; n++) to[n] = (char)('a' + n);
    return n;
}
int64_t sum_bytes(const void *data, size_t n) { return sum_u8(data, n); }
int64_t sum_u8(const uint8_t *xs, size_t n) { int64_t t = 0; for (size_t i = 0; i < n; i++) t += xs[i]; return t; }
int64_t sum_i64(const int64_t *xs, size_t n) { int64_t t = 0; for (size_t i = 0; i < n; i++) t += xs[i]; return t; }
double sum_f32(const float *xs, size_t n) { double t = 0; for (size_t i = 0; i < n; i++) t += (double)xs[i]; return t; }
void add_i64(int64_t *xs, size_t n, int64_t v) { for (size_t i = 0; i < n; i++) xs[i] += v; }
void swap_u16(uint16_t *a, uint16_t *b, size_t n) { for (size_t i = 0; i < n; i++) { uint16_t t = a[i]; a[i] = b[i]; b[i] = t; } }
void negate_bool(bool *xs, size_t n) { for (size_t i = 0; i < n; i++) xs[i] = !xs[i]; }
void clear_bytes(void *data, size_t n) { memset(data, 0, n); }
void split(double v, int64_t *whole, double *rest) { *whole = (int64_t)v; if (rest) *rest = v - (double)*whole; }
void count_up(int32_t *n) { ++*n; }

static const int64_t *kept;
static size_t kept_count;
void keep(const int64_t *xs, size_t n) { kept = xs; kept_count = n; }
int64_t kept_sum(void) { return sum_i64(kept, kept_count); }
void kept_add(int64_t v) { add_i64((int64_t *)(uintptr_t)kept, kept_count, v); }

point point_mid(point a, point b) { return (point){(a.x + b.x) / 2, (a.y + b.y) / 2}; }
struct box box_around(point p, double by, const char *label) {
    struct box b = {{p.x - by, p.y - by}, {p.x + by, p.y + by}, label, by > 1};
    return b;
}
double box_area(struct box b) { return (b.high.x - b.low.x) * (b.high.y - b.low.y) + (b.label ? 1000 : 0) + (b.solid ? 0.5 : 0); }
one one_next(one v) { v.a++; return v; }
color color_mix(color a, color b) { return (color){a.r + b.r, a.g + b.g, a.b + b.b, a.a * b.a}; }
node *node_push(node *head, int32_t value) {
    node *n = malloc(sizeof(*n));
    n->value = value;
    n->next = head;
    live++;
    return n;
}
void node_free(node *head) {
    while (head) {
        node *next = head->next;
        free(head);
        live--;
        head = next;
    }
}
struct wide *wide_shared(void) { static struct wide w = {{1, 2, 3, 4}, 4}; return &w; }

static int32_t ran;
int64_t each_i64(const int64_t *xs, size_t n, int64_t (*visit)(void *ctx, int64_t x), void *ctx) {
    int64_t t = 0;
    for (size_t i = 0; i < n; i++) { t += visit(ctx, xs[i]); ran++; }
    return t;
}
double fold_f64(void *ctx, double (*step)(double acc, int32_t i, void *ctx), int32_t n) {
    double acc = 0;
    for (int32_t i = 0; i < n; i++) acc = step(acc, i, ctx);
    return acc;
}
void words(const char *text, void (*word)(const char *w, bool last, void *ctx), void *ctx) {
    char buffer[32];
    while (*text) {
        size_t n = 0;
        while (text[n] && text[n] != ' ') n++;
        memcpy(buffer, text, n);
        buffer[n] = 0;
        text += n;
        while (*text == ' ') text++;
        word(buffer, !*text, ctx);
    }
}
int32_t maybe_call(int32_t (*f)(void *ctx), void *ctx) { return f ? f(ctx) : ctx ? -2 : -1; }
const char *pick(const char *(*f)(void *a, const char *x, void *ctx), void *ctx, const char *x) { return f(NULL, x, ctx); }
void sort_i64(int64_t *xs, size_t n, int32_t (*order)(int64_t a, int64_t b, void *ctx), void *ctx) {
    for (size_t i = 1; i < n; i++)
        for (size_t j = i; j > 0 && order(xs[j - 1], xs[j], ctx) > 0; j--) { int64_t t = xs[j]; xs[j] = xs[j - 1]; xs[j - 1] = t; }
}
int32_t callbacks_run(void) { return ran; }
