/* Resources and system behaviour behind std.fs, std.io and std.process that Avocet programs cannot observe or create:
   open files, children, links, permissions, and bytes that are not UTF-8. tests/run/135 to 141 cover the values. */
#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include "test.h"

#include <stddef.h>

typedef struct tagged_word { avo_tagged t; int64_t value; } tagged_word;
typedef struct io_error { avo_obj h; avo_str *message; } io_error;
typedef struct process_output { avo_obj h; int64_t exit_code, signal; avo_list *out, *err; } process_output;

enum { L_STR = AVO_T_FIRST, L_U8, O_STR, O_L_U8, IO_ERROR, OUTPUT, R_UNIT, R_I64, R_STR, R_L_STR, R_L_U8, R_OUTPUT, R_LINE, TABLE_SIZE };

#define V offsetof(tagged_word, value)
static const avo_field f[] = {
    {0, AVO_T_STR}, {0, 8}, {V, AVO_T_STR}, {V, L_U8}, {offsetof(io_error, message), AVO_T_STR},
    /* 5 */ {offsetof(process_output, exit_code), 7}, {offsetof(process_output, signal), 7}, {offsetof(process_output, out), L_U8}, {offsetof(process_output, err), L_U8},
    /* 9 */ {V, 1}, {V, AVO_T_STR}, {V, 7}, {V, AVO_T_STR}, {V, AVO_T_STR}, {V, AVO_T_STR}, {V, L_STR}, {V, AVO_T_STR},
    /* 17 */ {V, L_U8}, {V, AVO_T_STR}, {V, OUTPUT}, {V, AVO_T_STR}, {V, O_STR}, {V, IO_ERROR},
};
static const uint32_t option[] = {0, 0, 1}, result[] = {0, 1, 2};
#define TAGGED(name, first, variants, count) {name, f + first, variants, count, 2, sizeof(tagged_word), AVO_S_OBJ, AVO_C_TAGGED, 1, 0}
static const avo_desc table[TABLE_SIZE] = {
    [1] = {"()", f, option, 0, 0, 0, AVO_S_UNIT, 0, 0, 0},
    [7] = {"i64", f, option, 0, 0, 0, AVO_S_I64, 0, 0, 0},
    [8] = {"u8", f, option, 0, 0, 0, AVO_S_U8, 0, 0, 0},
    [AVO_T_STR] = {"str", f, option, 0, 0, 0, AVO_S_OBJ, AVO_C_STR, 0, 0},
    [L_STR] = {"[str]", f, option, 1, 0, sizeof(void *), AVO_S_OBJ, AVO_C_LIST, 1, 0},
    [L_U8] = {"[u8]", f + 1, option, 1, 0, 1, AVO_S_OBJ, AVO_C_LIST, 0, 0},
    [O_STR] = TAGGED("str?", 2, option, 1),
    [O_L_U8] = TAGGED("[u8]?", 3, option, 1),
    [IO_ERROR] = {"IoError", f + 4, option, 1, 0, sizeof(io_error), AVO_S_OBJ, AVO_C_RECORD, 1, 0},
    [OUTPUT] = {"ProcessOutput", f + 5, option, 4, 0, sizeof(process_output), AVO_S_OBJ, AVO_C_RECORD, 1, 0},
    [R_UNIT] = TAGGED("Result<(), str>", 9, result, 2),
    [R_I64] = TAGGED("Result<i64, str>", 11, result, 2),
    [R_STR] = TAGGED("Result<str, str>", 13, result, 2),
    [R_L_STR] = TAGGED("Result<[str], str>", 15, result, 2),
    [R_L_U8] = TAGGED("Result<[u8], str>", 17, result, 2),
    [R_OUTPUT] = TAGGED("Result<ProcessOutput, str>", 19, result, 2),
    [R_LINE] = TAGGED("Result<str?, IoError>", 21, result, 2),
};

static avo_str *str(const char *text) { return avo_str_new(text, strlen(text)); }
static void *value_of(const avo_tagged *t) { return *(void *const *)((const char *)t + V); }

static bool is(avo_str *s, const char *want) {
    bool same = s->length == strlen(want) && memcmp(s->data, want, s->length) == 0;
    if (!same) printf("got \"%.*s\", want \"%s\"\n", (int)s->length, (const char *)s->data, want);
    return same;
}

/* Whether the result has this tag. Takes it over. */
static bool took(avo_tagged *t, uint32_t tag) {
    bool same = t->tag == tag;
    if (!same && t->tag == 1) printf("error: %.*s\n", (int)((avo_str *)value_of(t))->length, (const char *)((avo_str *)value_of(t))->data);
    avo_drop(t);
    return same;
}

static bool line_is(const char *want) {
    avo_tagged *r = avo_io_read_line(R_LINE);
    bool ok;
    if (r->tag == 1) {
        ok = is(((io_error *)value_of(r))->message, want);
    } else {
        avo_tagged *line = value_of(r);
        ok = line->tag == AVO_NONE ? want == NULL : want && is(value_of(line), want);
    }
    avo_drop(r);
    return ok;
}

static void lines_of_the_input(void) {
    FILE *file = fopen("input.txt", "wb");
    fputs("one\ntwo\r\n\n\r\nba\xff" "d\n\xc3", file);
    fclose(file);
    CHECK(freopen("input.txt", "rb", stdin) != NULL);
    CHECK(line_is("one"));
    CHECK(line_is("two"));
    CHECK(line_is(""));
    CHECK(line_is(""));
    CHECK(line_is("InvalidData: stdin: stream did not contain valid UTF-8"));
    CHECK(line_is("InvalidData: stdin: stream did not contain valid UTF-8"));
    CHECK(line_is(NULL));
    CHECK(line_is(NULL));
    file = fopen("input.txt", "wb");
    for (int i = 0; i < 100000; i++) fputc('x', file);
    fclose(file);
    CHECK(freopen("input.txt", "rb", stdin) != NULL);
    avo_tagged *r = avo_io_read_line(R_LINE);
    CHECK(r->tag == 0 && ((avo_str *)value_of(value_of(r)))->length == 100000);
    avo_drop(r);
    remove("input.txt");
}

#define BAD "\xef\xbf\xbd"

static void arguments_become_text(void) {
    char good[] = "a \xc3\xa9", bad[] = "\xff" "b\xe2\x82" "c\xf0\x9f\x98", empty[] = "";
    char overlong[] = "\xe0\x80\x80", surrogate[] = "\xed\xa0\x80", beyond[] = "\xf4\x90\x80\x80" "x";
    char *args[] = {good, bad, empty, overlong, surrogate, beyond, NULL};
    avo_rt_args(6, args);
#ifndef _WIN32
    avo_list *l = avo_env_args(L_STR);
    avo_str **items = l->data;
    CHECK(l->length == 6 && is(items[0], "a \xc3\xa9") && is(items[2], ""));
    CHECK(is(items[1], BAD "b" BAD "c" BAD));
    CHECK(is(items[3], BAD BAD BAD) && is(items[4], BAD BAD BAD) && is(items[5], BAD BAD BAD BAD "x"));
    avo_drop(l);
#endif
    avo_rt_args_fixed("test.avo");
    avo_list *fixed = avo_env_args(L_STR);
    CHECK(fixed->length == 1 && is(((avo_str **)fixed->data)[0], "test.avo"));
    avo_drop(fixed);
}

#ifndef _WIN32

#include <dirent.h>
#include <errno.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static int open_files(void) {
    int count = 0;
    DIR *dir = opendir("/proc/self/fd");
    while (dir && readdir(dir)) count++;
    if (dir) closedir(dir);
    return count;
}

static avo_tagged *run(const char *script, const char *input, int64_t timeout, int64_t limit) {
    avo_str *sh = str("sh"), *flag = str("-c"), *text = str(script);
    avo_list *args = avo_list_new(L_STR, 2, sizeof(void *));
    avo_list_push(args, &flag);
    avo_list_push(args, &text);
    avo_tagged *in = avo_none(O_L_U8);
    if (input) {
        avo_drop(in);
        avo_list *bytes = avo_list_new(L_U8, strlen(input), 1);
        memcpy(bytes->data, input, strlen(input));
        bytes->length = strlen(input);
        in = avo_some(O_L_U8, &bytes);
    }
    avo_tagged *r = avo_process_run(sh, args, in, timeout, limit, R_OUTPUT);
    avo_drop(in);
    avo_drop(args);
    avo_drop(sh);
    return r;
}

/* Every call gives back its files, after a success and after each error. */
static void files_are_closed(void) {
    avo_str *file = str("f"), *dir = str("d"), *none = str("none/x"), *text = str("text"), *bad = str("bad"), *new = str("g");
    avo_list *bytes = avo_list_new(L_U8, 2, 1);
    avo_list_push(bytes, &(uint8_t){255});
    int before = open_files();
    for (int i = 0; i < 3; i++) {
        CHECK(took(avo_fs_create_dir(dir, R_UNIT), 0));
        CHECK(took(avo_fs_write_text(file, text, R_UNIT), 0) && took(avo_fs_write_text(none, text, R_UNIT), 1));
        CHECK(took(avo_fs_append_text(file, text, R_UNIT), 0) && took(avo_fs_write_new(file, text, R_UNIT), 1));
        CHECK(took(avo_fs_write_bytes(bad, bytes, R_UNIT), 0) && took(avo_fs_read_text(bad, R_STR), 1));
        CHECK(took(avo_fs_read_text(file, R_STR), 0) && took(avo_fs_read_text(dir, R_STR), 1) && took(avo_fs_read_lines(bad, R_L_STR), 1));
        CHECK(took(avo_fs_read_bytes(bad, R_L_U8), 0) && took(avo_fs_read_bytes(dir, R_L_U8), 1));
        CHECK(took(avo_fs_copy(file, new, R_I64), 0) && took(avo_fs_copy(dir, new, R_I64), 1) && took(avo_fs_copy(file, none, R_I64), 1));
        CHECK(took(avo_fs_list_dir(dir, R_L_STR), 0) && took(avo_fs_list_dir(file, R_L_STR), 1));
        CHECK(took(avo_fs_remove_dir_all(dir, R_UNIT), 0) && took(avo_fs_remove_dir_all(file, R_UNIT), 1));
        CHECK(took(run("echo x; cat", "input", 20000, 100), 0) && took(run("echo xyz", NULL, 20000, 2), 1));
        CHECK(took(run("exec sleep 30", "input", 50, 100), 1) && took(run("exec cat < f; exit 3", NULL, 20000, 100), 0));
    }
    CHECK(open_files() == before);
    CHECK(waitpid(-1, NULL, WNOHANG) == -1 && errno == ECHILD);
    CHECK(remove("f") == 0 && remove("g") == 0 && remove("bad") == 0);
    avo_str *all[] = {file, dir, none, text, bad, new};
    for (int i = 0; i < 6; i++) avo_drop(all[i]);
    avo_drop(bytes);
}

static void links_are_not_followed(void) {
    CHECK(mkdir("outside", 0755) == 0 && mkdir("tree", 0755) == 0 && mkdir("tree/deep", 0755) == 0);
    fclose(fopen("outside/kept", "wb"));
    CHECK(symlink("../../outside", "tree/deep/link") == 0 && symlink("nowhere", "tree/broken") == 0 && symlink("outside", "root") == 0);
    avo_str *tree = str("tree"), *root = str("root"), *broken = str("tree/broken"), *kept = str("outside/kept");
    CHECK(!avo_fs_exists(broken) && avo_fs_is_dir(root));
    CHECK(took(avo_fs_remove_dir_all(tree, R_UNIT), 0) && took(avo_fs_remove_dir_all(root, R_UNIT), 0));
    CHECK(avo_fs_exists(kept) && !avo_fs_exists(tree) && !avo_fs_exists(root));
    CHECK(remove("outside/kept") == 0 && remove("outside") == 0);
    avo_drop(tree);
    avo_drop(root);
    avo_drop(broken);
    avo_drop(kept);
}

static void deep_and_wide_trees(void) {
    char path[4096] = "tree";
    size_t n = 4;
    avo_str *top = str("tree"), *names = NULL;
    for (int i = 0; i < 100; i++) n += (size_t)snprintf(path + n, sizeof(path) - n, "/level%d", i);
    names = str(path);
    CHECK(took(avo_fs_create_dir(names, R_UNIT), 0) && avo_fs_is_dir(names));
    for (int i = 0; i < 300; i++) {
        char file[32];
        snprintf(file, sizeof(file), "tree/%c%d", i % 2 ? 'a' : 'Z', 299 - i);
        fclose(fopen(file, "wb"));
    }
    avo_tagged *r = avo_fs_list_dir(top, R_L_STR);
    avo_list *l = value_of(r);
    CHECK(r->tag == 0 && l->length == 301);
    for (uint64_t i = 1; i < l->length; i++) CHECK(avo_str_compare(((avo_str **)l->data)[i - 1], ((avo_str **)l->data)[i]) < 0);
    avo_drop(r);
    CHECK(took(avo_fs_remove_dir_all(top, R_UNIT), 0) && !avo_fs_exists(top));
    avo_drop(top);
    avo_drop(names);
}

static void permissions_and_odd_names(void) {
    fclose(fopen("script", "wb"));
    CHECK(chmod("script", 0766) == 0 && mkdir("odd", 0755) == 0);
    fclose(fopen("odd/\xff" "x", "wb"));
    avo_str *from = str("script"), *to = str("copy"), *odd = str("odd");
    CHECK(took(avo_fs_copy(from, to, R_I64), 0));
    struct stat st;
    CHECK(stat("copy", &st) == 0 && (st.st_mode & 07777) == 0766);
    avo_tagged *r = avo_fs_list_dir(odd, R_L_STR);
    CHECK(r->tag == 0 && is(((avo_str **)((avo_list *)value_of(r))->data)[0], BAD "x"));
    avo_drop(r);
    CHECK(took(avo_fs_remove_dir_all(odd, R_UNIT), 0) && remove("script") == 0 && remove("copy") == 0);
    setenv("AVO_ODD", "\xff", 1);
    setenv("AVO_EMPTY", "", 1);
    avo_str *name = str("AVO_ODD"), *empty = str("AVO_EMPTY");
    avo_tagged *a = avo_env_var(name, O_STR), *b = avo_env_var(empty, O_STR);
    CHECK(a->tag == AVO_NONE && b->tag == AVO_SOME && is(value_of(b), ""));
    setenv("TMPDIR", "/tmp/folder//", 1);
    avo_str *temp = avo_fs_temp_dir();
    CHECK(is(temp, "/tmp/folder"));
    avo_str *drops[] = {from, to, odd, name, empty, temp};
    for (int i = 0; i < 6; i++) avo_drop(drops[i]);
    avo_drop(a);
    avo_drop(b);
}

static avo_str *output(avo_tagged *r) {
    process_output *o = value_of(r);
    avo_str *s = r->tag == 0 ? avo_str_new(o->out->data, o->out->length) : avo_dup(value_of(r));
    avo_drop(r);
    return s;
}

/* The child gets three streams, default signals and nothing else. This process keeps its handling of SIGPIPE. */
static void children_start_clean(void) {
    avo_str *files = output(run("ls /proc/self/fd | wc -l", NULL, 20000, 100));
    CHECK(is(files, "4\n")); /* the fourth is the folder that `ls` reads */
    avo_str *piped = output(run("yes | head -n 1; kill -PIPE $$; echo alive", NULL, 20000, 100));
    CHECK(is(piped, "y\n"));
    struct sigaction now;
    CHECK(sigaction(SIGPIPE, NULL, &now) == 0 && now.sa_handler == SIG_DFL);
    char *big = malloc(300001);
    memset(big, 'x', 300000);
    big[300000] = '\0';
    avo_tagged *r = run("exec 0<&-; sleep 0.05", big, 20000, 100);
    CHECK(r->tag == 1 && is(value_of(r), "BrokenPipe: subprocess: Broken pipe (os error 32)"));
    avo_drop(r);
    free(big);
    avo_drop(files);
    avo_drop(piped);
}

/* A program that is started without standard streams must not mix up its pipes with them. */
static void missing_standard_streams(void) {
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        close(0);
        close(1);
        close(2);
        avo_tagged *r = run("cat; echo b; echo ccc >&2", "a", 20000, 100);
        process_output *o = value_of(r);
        bool ok = r->tag == 0 && o->out->length == 3 && memcmp(o->out->data, "ab\n", 3) == 0 && o->err->length == 4;
        ok = ok && line_is(NULL);
        _exit(ok ? 0 : 1);
    }
    int status = -1;
    CHECK(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

#endif

int main(void) {
    avo_rt_start(AVO_ABI_VERSION, table, TABLE_SIZE);
#ifndef _WIN32
    char folder[] = "/tmp/avo-system-XXXXXX";
    if (!mkdtemp(folder) || chdir(folder) != 0) return 1;
#endif
    RUN(lines_of_the_input);
    RUN(arguments_become_text);
#ifndef _WIN32
    RUN(files_are_closed);
    RUN(links_are_not_followed);
    RUN(deep_and_wide_trees);
    RUN(permissions_and_odd_names);
    RUN(children_start_clean);
    RUN(missing_standard_streams);
    CHECK(rmdir(folder) == 0);
#endif
    return test_report();
}
