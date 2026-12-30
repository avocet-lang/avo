/* Minimal test support. Every test must leave no live allocation behind. */
#ifndef AVO_TEST_H
#define AVO_TEST_H

#include "../avo_rt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int test_failures;
static int test_count;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            printf("%s:%d: check failed: %s\n", __FILE__, __LINE__, #cond); \
            test_failures++;                                                 \
        }                                                                    \
    } while (0)

/* Runs `stmt` and requires that it traps with `text`. */
#define EXPECT_TRAP(text, stmt)                                                                          \
    do {                                                                                                 \
        jmp_buf env;                                                                                     \
        avo_test_trap = &env;                                                                            \
        if (setjmp(env) == 0) {                                                                          \
            stmt;                                                                                        \
            avo_test_trap = NULL;                                                                        \
            printf("%s:%d: no trap '%s' from: %s\n", __FILE__, __LINE__, text, #stmt);                  \
            test_failures++;                                                                             \
        } else {                                                                                         \
            avo_test_trap = NULL;                                                                        \
            CHECK(strcmp(avo_test_trap_text, text) == 0);                                                \
        }                                                                                                \
        avo_test_fail_alloc(UINT64_MAX);                                                                 \
    } while (0)

#define RUN(test)                                                                                             \
    do {                                                                                                      \
        uint64_t before = avo_mem_live();                                                                     \
        test();                                                                                               \
        test_count++;                                                                                         \
        if (avo_mem_live() != before) {                                                                       \
            printf("%s: %lld allocations left\n", #test, (long long)avo_mem_live() - (long long)before); \
            test_failures++;                                                                                  \
        }                                                                                                     \
    } while (0)

static inline int test_report(void) {
    printf("%d tests, %d failures\n", test_count, test_failures);
    return test_failures ? 1 : 0;
}

#endif
