/* The operating system interface for Linux and other POSIX systems. */
#ifndef _WIN32

#define _GNU_SOURCE
#include "avo_os.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/auxv.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

/* --- Errors -------------------------------------------------------------------------------------- */

static const char *kind_of(int code) {
    switch (code) {
    case ENOENT: return "NotFound";
    case EACCES:
    case EPERM: return "PermissionDenied";
    case EEXIST: return "AlreadyExists";
    case EINVAL: return "InvalidInput";
    case EFBIG: return "FileTooLarge";
    case EINTR: return "Interrupted";
    case ETIMEDOUT: return "TimedOut";
    case EPIPE: return "BrokenPipe";
    case ENOTDIR: return "NotADirectory";
    case EISDIR: return "IsADirectory";
    case ENOTEMPTY: return "DirectoryNotEmpty";
    case ENOSYS:
    case EOPNOTSUPP: return "Unsupported";
    default: return "Other";
    }
}

static bool fail_with(avo_os_error *error, int code) {
    *error = (avo_os_error){kind_of(code), NULL, code};
    return false;
}

static bool fail(avo_os_error *error) { return fail_with(error, errno); }

static bool fail_text(avo_os_error *error, const char *kind, const char *text) {
    *error = (avo_os_error){kind, text, 0};
    return false;
}

void avo_os_message(int code, char *out, size_t size) { snprintf(out, size, "%s", strerror(code)); }

/* --- Files ------------------------------------------------------------------------------------------ */

static int open_file(const char *path, int flags, mode_t mode) {
    int fd;
    do fd = open(path, flags | O_CLOEXEC, mode); while (fd < 0 && errno == EINTR);
    return fd;
}

/* Closes a file after an operation that failed, and keeps the error of the operation. */
static bool fail_close(int fd, avo_os_error *error) {
    fail(error);
    close(fd);
    return false;
}

static ssize_t read_some(int fd, void *to, size_t size) {
    ssize_t n;
    do n = read(fd, to, size); while (n < 0 && errno == EINTR);
    return n;
}

static bool write_all(int fd, const uint8_t *data, uint64_t length) {
    while (length > 0) {
        size_t part = length > (1u << 30) ? 1u << 30 : (size_t)length;
        ssize_t n = write(fd, data, part);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) return false;
        data += n;
        length -= (uint64_t)n;
    }
    return true;
}

bool avo_os_read(const char *path, avo_bytes *out, avo_os_error *error) {
    int fd = open_file(path, O_RDONLY, 0);
    if (fd < 0) return fail(error);
    /* The size is only a hint: files such as those in /proc report 0. One more byte finds the end. */
    struct stat st;
    uint64_t room = fstat(fd, &st) == 0 && S_ISREG(st.st_mode) ? (uint64_t)st.st_size + 1 : 0;
    for (;;) {
        if (room < 8192 && out->capacity == out->length) room = 8192;
        uint8_t *to = avo_bytes_room(out, room);
        ssize_t n = read_some(fd, to, (size_t)(out->capacity - out->length));
        if (n < 0) return fail_close(fd, error);
        if (n == 0) break;
        out->length += (uint64_t)n;
        room = 0;
    }
    close(fd);
    return true;
}

bool avo_os_write(const char *path, avo_os_mode mode, const void *data, uint64_t length, avo_os_error *error) {
    int how = mode == AVO_OS_REPLACE ? O_TRUNC : mode == AVO_OS_APPEND ? O_APPEND : O_EXCL;
    int fd = open_file(path, O_WRONLY | O_CREAT | how, 0666);
    if (fd < 0) return fail(error);
    if (!write_all(fd, data, length)) return fail_close(fd, error);
    close(fd);
    return true;
}

bool avo_os_stat(const char *path, avo_os_info *out, avo_os_error *error) {
    struct stat st;
    if (stat(path, &st) != 0) return fail(error);
    int64_t ms = (int64_t)st.st_mtim.tv_sec * 1000 + st.st_mtim.tv_nsec / 1000000;
    *out = (avo_os_info){S_ISREG(st.st_mode), S_ISDIR(st.st_mode), (int64_t)st.st_size, ms < 0 ? 0 : ms};
    return true;
}

bool avo_os_make_dir(const char *path, avo_os_error *error) { return mkdir(path, 0777) == 0 || fail(error); }

static bool is_dots(const char *name) { return name[0] == '.' && (name[1] == '\0' || (name[1] == '.' && name[2] == '\0')); }

bool avo_os_list(const char *path, avo_bytes *names, avo_os_error *error) {
    DIR *dir = opendir(path);
    if (!dir) return fail(error);
    for (;;) {
        errno = 0;
        const struct dirent *entry = readdir(dir);
        if (!entry) break;
        if (!is_dots(entry->d_name)) avo_bytes_add(names, entry->d_name, strlen(entry->d_name) + 1);
    }
    bool ok = errno == 0 || fail(error);
    closedir(dir);
    return ok;
}

/* The target gets the permissions of the source. */
bool avo_os_copy(const char *from, const char *to, int64_t *size, avo_os_error *error) {
    int in = open_file(from, O_RDONLY, 0);
    if (in < 0) return fail(error);
    struct stat st;
    if (fstat(in, &st) != 0) return fail_close(in, error);
    if (!S_ISREG(st.st_mode)) {
        close(in);
        return fail_text(error, "InvalidInput", "the source path is neither a regular file nor a symlink to a regular file");
    }
    int out = open_file(to, O_WRONLY | O_CREAT | O_TRUNC, st.st_mode & 0777);
    if (out < 0) return fail_close(in, error);
    struct stat target;
    bool ok = fstat(out, &target) == 0 && (!S_ISREG(target.st_mode) || fchmod(out, st.st_mode & 07777) == 0);
    *size = 0;
    uint8_t buffer[65536];
    while (ok) {
        ssize_t n = read_some(in, buffer, sizeof(buffer));
        if (n == 0) break;
        ok = n > 0 && write_all(out, buffer, (uint64_t)n);
        if (ok) *size += n;
    }
    if (!ok) fail(error);
    close(in);
    close(out);
    return ok;
}

bool avo_os_rename(const char *from, const char *to, avo_os_error *error) { return rename(from, to) == 0 || fail(error); }

/* A hard link fails if the target exists, and it cannot name a folder. */
bool avo_os_rename_new(const char *from, const char *to, avo_os_error *error) {
    struct stat st;
    if (stat(from, &st) != 0) return fail(error);
    if (S_ISDIR(st.st_mode)) return fail_text(error, "Unsupported", "rename_new moves files only on this platform");
    return (link(from, to) == 0 && unlink(from) == 0) || fail(error);
}

bool avo_os_remove_file(const char *path, avo_os_error *error) { return unlink(path) == 0 || fail(error); }

bool avo_os_remove_dir(const char *path, avo_os_error *error) { return rmdir(path) == 0 || fail(error); }

/* Removes what is in the folder `name` of `parent` and the folder itself. Links are removed, not followed: every
   folder is opened below the one that was opened before, so no link can lead out of the tree. The depth is limited by
   the number of files that a process can open. What disappears meanwhile was to be removed anyway. */
static bool remove_tree_at(int parent, const char *name) {
    int fd = openat(parent, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) return false;
    DIR *dir = fdopendir(fd);
    if (!dir) {
        int code = errno;
        close(fd);
        errno = code;
        return false;
    }
    bool ok = true;
    int code = 0;
    while (ok) {
        errno = 0;
        const struct dirent *entry = readdir(dir);
        if (!entry) {
            ok = errno == 0;
            break;
        }
        if (is_dots(entry->d_name)) continue;
        /* Whether unlink of a folder says EISDIR or EPERM depends on the system. */
        ok = unlinkat(fd, entry->d_name, 0) == 0 || errno == ENOENT;
        if (!ok && (errno == EISDIR || errno == EPERM)) {
            int first = errno;
            ok = remove_tree_at(fd, entry->d_name) || errno == ENOENT;
            if (!ok && errno == ENOTDIR) errno = first;
        }
    }
    code = errno;
    closedir(dir);
    if (ok) return unlinkat(parent, name, AT_REMOVEDIR) == 0;
    errno = code;
    return false;
}

bool avo_os_remove_tree(const char *path, avo_os_error *error) {
    struct stat st;
    if (lstat(path, &st) != 0) return fail(error);
    if (S_ISLNK(st.st_mode)) return avo_os_remove_file(path, error);
    return remove_tree_at(AT_FDCWD, path) || fail(error);
}

/* --- Environment --------------------------------------------------------------------------------------- */

void avo_os_temp_dir(avo_bytes *out) {
    if (!avo_os_variable("TMPDIR", out)) avo_bytes_add(out, "/tmp", 4);
}

bool avo_os_current_dir(avo_bytes *out, avo_os_error *error) {
    char *path = getcwd(NULL, 0);
    if (!path) return fail(error);
    avo_bytes_add(out, path, strlen(path));
    free(path);
    return true;
}

bool avo_os_variable(const char *name, avo_bytes *out) {
    const char *value = getenv(name);
    if (value) avo_bytes_add(out, value, strlen(value));
    return value != NULL;
}

void avo_os_arguments(int count, char **args, avo_bytes *out) {
    for (int i = 0; i < count; i++) avo_bytes_add(out, args[i], strlen(args[i]) + 1);
}

/* --- Time ------------------------------------------------------------------------------------------------ */

bool avo_os_stack(uintptr_t *bottom, uint64_t *size) {
    struct rlimit limit;
    if (getrlimit(RLIMIT_STACK, &limit) != 0 || limit.rlim_cur == RLIM_INFINITY) return false;
    /* The kernel puts the path of the program at the upper end of the stack, above the arguments and the environment. */
    const char *path = (const char *)getauxval(AT_EXECFN);
    if (!path) return false;
    uintptr_t page = (uintptr_t)sysconf(_SC_PAGESIZE);
    uintptr_t top = ((uintptr_t)path + strlen(path) + page) / page * page;
    if (top <= limit.rlim_cur) return false;
    *bottom = top - (uintptr_t)limit.rlim_cur;
    *size = limit.rlim_cur;
    return true;
}

uint64_t avo_os_monotonic_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000 + (uint64_t)t.tv_nsec;
}

int64_t avo_os_unix_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

void avo_os_sleep_ns(uint64_t ns) {
    struct timespec t = {(time_t)(ns / 1000000000), (long)(ns % 1000000000)};
    while (nanosleep(&t, &t) != 0 && errno == EINTR) {}
}

/* --- Processes ---------------------------------------------------------------------------------------------- */

typedef struct child {
    pid_t pid;
    bool ended;
    int status;
    int in, out, err; /* our ends of the pipes, -1 when closed */
} child;

static void close_pipe(int *fd) {
    if (*fd >= 0) close(*fd);
    *fd = -1;
}

/* Both ends are above the standard streams, so that the child can move them there in any order. */
static bool make_pipe(int ends[2]) {
    int made[2];
    if (pipe2(made, O_CLOEXEC) != 0) return false;
    for (int i = 0; i < 2; i++) {
        ends[i] = made[i] > 2 ? made[i] : fcntl(made[i], F_DUPFD_CLOEXEC, 3);
        if (ends[i] != made[i]) {
            int code = errno;
            close(made[i]);
            errno = code;
        }
    }
    return ends[0] >= 0 && ends[1] >= 0;
}

static bool start_child(const avo_os_process *p, child *c, avo_os_error *error) {
    int in[2] = {-1, -1}, out[2] = {-1, -1}, err[2] = {-1, -1};
    bool has_input = p->input_length > 0;
    int code = 0;
    if ((has_input && !make_pipe(in)) || !make_pipe(out) || !make_pipe(err)) code = errno;
    if (!code) {
        posix_spawn_file_actions_t actions;
        posix_spawnattr_t attributes;
        posix_spawn_file_actions_init(&actions);
        posix_spawnattr_init(&attributes);
        if (has_input) posix_spawn_file_actions_adddup2(&actions, in[0], 0);
        else posix_spawn_file_actions_addopen(&actions, 0, "/dev/null", O_RDONLY, 0);
        posix_spawn_file_actions_adddup2(&actions, out[1], 1);
        posix_spawn_file_actions_adddup2(&actions, err[1], 2);
        /* The child starts with the default handling of SIGPIPE, which this process ignores meanwhile. */
        sigset_t none, pipe_only;
        sigemptyset(&none);
        sigemptyset(&pipe_only);
        sigaddset(&pipe_only, SIGPIPE);
        posix_spawnattr_setsigmask(&attributes, &none);
        posix_spawnattr_setsigdefault(&attributes, &pipe_only);
        posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);
        code = posix_spawnp(&c->pid, p->args[0], &actions, &attributes, (char *const *)(uintptr_t)p->args, environ);
        posix_spawnattr_destroy(&attributes);
        posix_spawn_file_actions_destroy(&actions);
    }
    close_pipe(&in[0]);
    close_pipe(&out[1]);
    close_pipe(&err[1]);
    c->in = in[1];
    c->out = out[0];
    c->err = err[0];
    if (code) return fail_with(error, code);
    return !has_input || fcntl(c->in, F_SETFL, O_NONBLOCK) == 0 || fail(error);
}

/* Reads what is there. */
static bool capture(int *fd, avo_bytes *to, uint64_t limit, const char *text, avo_os_error *error) {
    uint8_t buffer[65536];
    ssize_t n = read_some(*fd, buffer, sizeof(buffer));
    if (n < 0) return fail(error);
    if (n == 0) close_pipe(fd);
    if ((uint64_t)n > limit - to->length) return fail_text(error, "FileTooLarge", text);
    avo_bytes_add(to, buffer, (uint64_t)n);
    return true;
}

static bool feed(int *fd, const avo_os_process *p, uint64_t *sent, avo_os_error *error) {
    uint64_t left = p->input_length - *sent;
    ssize_t n = write(*fd, p->input + *sent, left > 65536 ? 65536 : (size_t)left);
    if (n < 0) return errno == EAGAIN || errno == EINTR || fail(error);
    *sent += (uint64_t)n;
    if (*sent == p->input_length) close_pipe(fd);
    return true;
}

static bool wait_child(child *c, int options, avo_os_error *error) {
    if (c->ended) return true;
    pid_t got;
    do got = waitpid(c->pid, &c->status, options); while (got < 0 && errno == EINTR);
    if (got < 0) return fail(error);
    c->ended = got == c->pid;
    return true;
}

/* Until the child has ended, its outputs are closed and the input is written. */
static bool attend(child *c, avo_os_process *p, avo_os_error *error) {
    uint64_t start = avo_os_monotonic_ns(), sent = 0;
    int pause = 1;
    for (;;) {
        if (!wait_child(c, WNOHANG, error)) return false;
        bool piping = c->in >= 0 || c->out >= 0 || c->err >= 0;
        if (c->ended && !piping) return true;
        uint64_t spent = (avo_os_monotonic_ns() - start) / 1000000;
        if (spent >= p->timeout_ms) return fail_text(error, "TimedOut", "timed out");
        uint64_t left = p->timeout_ms - spent;
        /* With open pipes, their end tells when to look at the child again. Without, only waiting helps. */
        int timeout = left > 1000000 ? 1000000 : (int)left;
        if (!piping) {
            timeout = pause < timeout ? pause : timeout;
            if (pause < 16) pause *= 2;
        }
        struct pollfd fds[3] = {{c->in, POLLOUT, 0}, {c->out, POLLIN, 0}, {c->err, POLLIN, 0}};
        if (poll(fds, 3, timeout) < 0) {
            if (errno == EINTR) continue;
            return fail(error);
        }
        if (fds[1].revents && !capture(&c->out, &p->out, p->limit, "stdout exceeded its output limit", error)) return false;
        if (fds[2].revents && !capture(&c->err, &p->err, p->limit, "stderr exceeded its output limit", error)) return false;
        if (fds[0].revents && !feed(&c->in, p, &sent, error)) return false;
    }
}

bool avo_os_run(avo_os_process *p, avo_os_error *error) {
    child c = {.pid = -1, .in = -1, .out = -1, .err = -1};
    struct sigaction ignore = {.sa_handler = SIG_IGN}, before;
    sigaction(SIGPIPE, &ignore, &before);
    bool ok = start_child(p, &c, error) && attend(&c, p, error);
    close_pipe(&c.in);
    close_pipe(&c.out);
    close_pipe(&c.err);
    if (!ok && c.pid > 0 && !c.ended) {
        avo_os_error ignored;
        kill(c.pid, SIGKILL);
        wait_child(&c, 0, &ignored);
    }
    sigaction(SIGPIPE, &before, NULL);
    if (!ok) {
        avo_bytes_free(&p->out);
        avo_bytes_free(&p->err);
        return false;
    }
    p->exit_code = WIFEXITED(c.status) ? WEXITSTATUS(c.status) : 0;
    p->signal = WIFSIGNALED(c.status) ? WTERMSIG(c.status) : 0;
    return true;
}

#else
/* A translation unit must not be empty. */
typedef int avo_os_posix_unused;
#endif
