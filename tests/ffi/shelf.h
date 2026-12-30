/* A small C library for the programs in this folder. `shelf_live` and `shelf_log` show what the programs release. */
#ifndef SHELF_H
#define SHELF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SHELF_VERSION 0x0102
#define SHELF_LIMIT (SHELF_VERSION * 2 + 1)
#define SHELF_HUGE 9007199254740993LL
#define SHELF_LOWEST (-2147483647 - 1)
#define SHELF_LETTER 'A'

enum shelf_status { SHELF_OK, SHELF_FULL = 7, SHELF_CLOSED, SHELF_BAD = -3 };
typedef enum { SMALL = 1, LARGE } shelf_size;

/* --- Scalars --- */
int8_t echo_i8(int8_t v);
int16_t echo_i16(int16_t v);
int32_t echo_i32(int32_t v);
int64_t echo_i64(int64_t v);
uint8_t echo_u8(uint8_t v);
uint16_t echo_u16(uint16_t v);
uint32_t echo_u32(uint32_t v);
uint64_t echo_u64(uint64_t v);
float echo_f32(float v);
double echo_f64(double v);
bool echo_bool(bool v);
char echo_char(char v);
short echo_short(short v);
long echo_long(long v);
unsigned long echo_ulong(unsigned long v);
long long echo_longlong(long long v);
size_t echo_size(size_t v);
unsigned echo_unsigned(unsigned v);
int is_odd(int v);
shelf_size flip_size(shelf_size s);
double mix(int8_t a, double b, uint16_t c, float d, int64_t e, bool f, uint32_t g, double h, int16_t i, float j);

/* --- Handles --- */
typedef struct shelf shelf;
shelf *shelf_open(int32_t room); /* NULL if room < 1 */
void shelf_close(shelf *s);
enum shelf_status shelf_put(shelf *s, const char *name, double weight);
int shelf_open_into(int32_t room, shelf **out); /* an enum shelf_status */
const char *shelf_name(const shelf *s, int32_t at); /* NULL past the end; valid until shelf_close */
double shelf_weight(const shelf *s);
int32_t shelf_live(void);
const char *shelf_error(int status); /* NULL if there is no error */
void *shelf_raw(shelf *s);
bool shelf_same(const void *a, const void *b);

/* --- Text and buffers --- */
size_t text_length(const char *s);
int text_last(const char *s); /* the last byte, or -1 */
const char *text_broken(void); /* not UTF-8 */
const char *text_empty(void);
const unsigned char *text_bytes(void);
int32_t text_write(char *to, size_t room, int32_t value);
int64_t sum_bytes(const void *data, size_t n);
int64_t sum_u8(const uint8_t *xs, size_t n);
int64_t sum_i64(const int64_t *xs, size_t n);
double sum_f32(const float *xs, size_t n);
void add_i64(int64_t *xs, size_t n, int64_t v);
void swap_u16(uint16_t *a, uint16_t *b, size_t n);
void negate_bool(bool *xs, size_t n);
void clear_bytes(void *data, size_t n);
void split(double v, int64_t *whole, double *rest);
void count_up(int32_t *n);
void keep(const int64_t *xs, size_t n);
int64_t kept_sum(void);
void kept_add(int64_t v); /* writes into what was kept */

/* --- Structs --- */
typedef struct { double x, y; } point;
struct box { point low, high; const char *label; bool solid; };
typedef struct node { int32_t value; struct node *next; } node;
typedef struct { int8_t a; } one;
typedef struct { float r, g, b, a; } color;
struct wide { int64_t v[4]; int32_t count; };
point point_mid(point a, point b);
struct box box_around(point p, double by, const char *label);
double box_area(struct box b);
one one_next(one v);
color color_mix(color a, color b);
node *node_push(node *head, int32_t value);
void node_free(node *head);
struct wide *wide_shared(void);

/* --- Callbacks --- */
int64_t each_i64(const int64_t *xs, size_t n, int64_t (*visit)(void *ctx, int64_t x), void *ctx);
double fold_f64(void *ctx, double (*step)(double acc, int32_t i, void *ctx), int32_t n);
void words(const char *text, void (*word)(const char *w, bool last, void *ctx), void *ctx);
int32_t maybe_call(int32_t (*f)(void *ctx), void *ctx); /* -1 for NULL */
const char *pick(const char *(*f)(void *a, const char *x, void *ctx), void *ctx, const char *x);
void sort_i64(int64_t *xs, size_t n, int32_t (*order)(int64_t a, int64_t b, void *ctx), void *ctx);
int32_t callbacks_run(void);

#ifdef __cplusplus
}
#endif
#endif
