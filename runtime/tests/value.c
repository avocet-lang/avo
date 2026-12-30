/* Contracts of docs/rfcs/0004-value-descriptors.md that do not depend on a particular program. The tables of real
   programs are tested by scripts/check-release.mjs. */
#include "test.h"

typedef struct node {
    avo_obj h;
    avo_obj *left;
    avo_obj *right;
} node;

enum { NODE = AVO_T_FIRST, NODES, STALE, TABLE_SIZE };

static const avo_field fields[] = {{offsetof(node, left), NODE}, {offsetof(node, right), NODE}, {0, NODE}};
static const uint32_t no_variants[] = {0};
static avo_desc table[TABLE_SIZE];

static node *node_new(void *left, void *right) {
    node *n = avo_obj_new(NODE, AVO_C_RECORD, sizeof(node));
    n->left = left;
    n->right = right;
    return n;
}

static void only_the_last_owner_releases(void) {
    node *shared = node_new(avo_str_new("text", 4), NULL);
    shared->h.rc = 3;
    node *top = node_new(shared, shared);
    uint64_t live = avo_mem_live();
    avo_drop(top);
    CHECK(avo_mem_live() == live - 1 && shared->h.rc == 1);
    avo_drop(shared);
    avo_drop(NULL);
}

static void static_values_are_never_released(void) {
    static avo_str fixed = {{1, AVO_T_STR, AVO_C_STR | AVO_F_IMMORTAL}, 2, 2, (const uint8_t *)"ab"};
    avo_drop(node_new(&fixed, &fixed));
    avo_drop(&fixed);
    CHECK(fixed.h.rc == 1);
}

static void long_chains_need_no_stack(void) {
    node *chain = NULL;
    for (int i = 0; i < 1000000; i++) chain = node_new(chain, NULL);
    avo_drop(chain);
}

static void wide_values_are_released(void) {
    avo_list *l = avo_list_new(NODES, 0, sizeof(void *));
    for (int i = 0; i < 1000; i++) {
        avo_list_reserve(l, 1, sizeof(void *));
        ((void **)l->data)[l->length++] = node_new(node_new(NULL, NULL), avo_list_new(NODES, 4, sizeof(void *)));
    }
    avo_drop(l);
}

/* A missing increment is reported instead of freeing the object twice. */
static void a_missing_reference_is_reported(void) {
    node *child = node_new(NULL, NULL);
    node *parent = node_new(child, child);
    EXPECT_TRAP("internal", avo_drop(parent));
    avo_mem_free(child);
    avo_mem_free(parent);
}

static void wrong_descriptors_are_reported(void) {
    avo_obj *unknown = avo_obj_new(TABLE_SIZE, AVO_C_RECORD, sizeof(avo_obj));
    EXPECT_TRAP("internal", avo_drop(unknown));
    avo_mem_free(unknown);
    avo_obj *stale = avo_obj_new(STALE, AVO_C_RECORD, sizeof(avo_obj));
    EXPECT_TRAP("internal", avo_drop(stale));
    avo_mem_free(stale);
}

int main(void) {
    table[AVO_T_STR] = (avo_desc){"str", fields, no_variants, 0, 0, 0, AVO_S_OBJ, AVO_C_STR, 0, 0};
    table[NODE] = (avo_desc){"Node", fields, no_variants, 2, 0, sizeof(node), AVO_S_OBJ, AVO_C_RECORD, 1, 0};
    table[NODES] = (avo_desc){"[Node]", fields + 2, no_variants, 1, 0, sizeof(void *), AVO_S_OBJ, AVO_C_LIST, 1, 0};
    table[STALE] = (avo_desc){"E", fields, no_variants, 0, 0, sizeof(avo_tagged), AVO_S_OBJ, AVO_C_TAGGED, 0, 0};
    avo_rt_start(AVO_ABI_VERSION, table, TABLE_SIZE);
    RUN(only_the_last_owner_releases);
    RUN(static_values_are_never_released);
    RUN(long_chains_need_no_stack);
    RUN(wide_values_are_released);
    RUN(a_missing_reference_is_reported);
    RUN(wrong_descriptors_are_reported);
    return test_report();
}
