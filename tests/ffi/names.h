/* Names and declarations that a careless translation would trip over. The functions are defined here. */
#ifndef NAMES_H
#define NAMES_H
#pragma GCC diagnostic ignored "-Wignored-qualifiers"
#ifndef __clang__
#pragma GCC diagnostic ignored "-Wold-style-declaration"
#endif
#include <stdint.h>
#include <stddef.h>

static inline int result(int a0) { return a0 + 1; }
static inline int a0(int result) { return result + 2; }
static inline int f(int (*o)(void *frame, int p1), void *p0) { return o(p0, 3); }
static inline int t1(const int32_t *a1) { return a1 ? *a1 : -1; }
#define data 77
#define frame 78
#define callback(x) x
#define captures broken
static inline int code(int32_t *out) { *out = data; return frame; }

/* A macro in front of a function, and one that renames it. */
static inline int twice(int x) { return 2 * x; }
#define twice(x) (twice)(x)
static inline int old_name(int x) { return x - 1; }
static inline int new_name(int x) { return x + 1000; }
#define old_name new_name

/* Other ways to write a declaration. */
int32_t static inline odd_order(int32_t x) { return x; }
static inline int64_t total(const int64_t xs[], int n) { int64_t t = 0; for (int i = 0; i < n; i++) t += xs[i]; return t; }
static inline int64_t first_two(int64_t xs[static 2]) { return xs[0] * 10 + xs[1]; }
static inline int no_prototype() { return 9; }
static inline const int constant_result(void) { return 4; }
static inline int volatile_target(volatile int32_t *p) { *p = 6; return *p; }
typedef int number, *number_ptr;
static inline number deref(number_ptr p) { return *p; }
typedef int (*visitor)(int, void *);
static inline int visit(visitor v, void *ctx) { return v(1, ctx) + v(2, ctx); }
enum direction { UP, DOWN = 4 };
typedef enum { RED, BLUE = 9 } shade;
struct mark { enum direction way; shade tone; const int fixed; char letter; unsigned char byte; const char *const name; };
static inline struct mark turn(struct mark m) {
    struct mark r = {m.way == UP ? DOWN : UP, BLUE, m.fixed + 1, m.letter, m.byte, m.name};
    return r;
}
static inline int each_direction(int (*g)(enum direction d, shade s, void *ctx), void *ctx) { return g(DOWN, BLUE, ctx) + g(UP, RED, ctx); }
static inline shade ask(shade (*g)(void *ctx), void *ctx) { return g(ctx); }

#endif
