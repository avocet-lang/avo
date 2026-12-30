/* The operating system interface for Windows. Compiled only there. */
#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include "avo_os.h"

#include <windows.h>
#include <shellapi.h>
#include <stdio.h>

/* --- Errors -------------------------------------------------------------------------------------- */

static const char *kind_of(DWORD code) {
    switch (code) {
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND:
    case ERROR_INVALID_DRIVE:
    case ERROR_BAD_NETPATH:
    case ERROR_BAD_NET_NAME: return "NotFound";
    case ERROR_ACCESS_DENIED: return "PermissionDenied";
    case ERROR_FILE_EXISTS:
    case ERROR_ALREADY_EXISTS: return "AlreadyExists";
    case ERROR_INVALID_PARAMETER: return "InvalidInput";
    case ERROR_FILE_TOO_LARGE: return "FileTooLarge";
    case ERROR_SEM_TIMEOUT:
    case WAIT_TIMEOUT: return "TimedOut";
    case ERROR_BROKEN_PIPE:
    case ERROR_NO_DATA: return "BrokenPipe";
    case ERROR_DIRECTORY: return "NotADirectory";
    case ERROR_DIRECTORY_NOT_SUPPORTED: return "IsADirectory";
    case ERROR_DIR_NOT_EMPTY: return "DirectoryNotEmpty";
    case ERROR_CALL_NOT_IMPLEMENTED: return "Unsupported";
    default: return "Other";
    }
}

static bool fail(avo_os_error *error) {
    DWORD code = GetLastError();
    *error = (avo_os_error){kind_of(code), NULL, (int)code};
    return false;
}

static bool fail_text(avo_os_error *error, const char *kind, const char *text) {
    *error = (avo_os_error){kind, text, 0};
    return false;
}

static bool fail_close(HANDLE file, avo_os_error *error) {
    fail(error);
    CloseHandle(file);
    return false;
}

void avo_os_message(int code, char *out, size_t size) {
    wchar_t text[256];
    DWORD n = FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, (DWORD)code, 0, text, 256, NULL);
    while (n > 0 && (text[n - 1] == L'\r' || text[n - 1] == L'\n' || text[n - 1] == L' ')) n--;
    int length = n == 0 ? 0 : WideCharToMultiByte(CP_UTF8, 0, text, (int)n, out, (int)size - 1, NULL, NULL);
    out[length] = '\0';
    if (length == 0) snprintf(out, size, "OS Error %d", code);
}

/* --- Text ------------------------------------------------------------------------------------------ */

static wchar_t *wide(const char *text) {
    int n = MultiByteToWideChar(CP_UTF8, 0, text, -1, NULL, 0);
    wchar_t *out = avo_mem_alloc((uint64_t)n + 1, sizeof(wchar_t));
    MultiByteToWideChar(CP_UTF8, 0, text, -1, out, n);
    return out;
}

/* Unpaired surrogates become U+FFFD. */
static void add_wide(avo_bytes *out, const wchar_t *text) {
    int n = WideCharToMultiByte(CP_UTF8, 0, text, -1, NULL, 0, NULL, NULL);
    if (n <= 1) return;
    WideCharToMultiByte(CP_UTF8, 0, text, -1, (char *)avo_bytes_room(out, (uint64_t)n), n, NULL, NULL);
    out->length += (uint64_t)n - 1;
}

/* Runs `call` with the wide form `w` of `path`. The error of the call must survive the release of the text. */
#define WITH_WIDE(path, call)                 \
    wchar_t *w = wide(path);                  \
    bool ok = (call);                         \
    if (!ok) fail(error);                     \
    avo_mem_free(w);                          \
    return ok;

/* --- Files ------------------------------------------------------------------------------------------- */

#define SHARE_ALL (FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE)

static bool open_file(const char *path, DWORD access, DWORD how, DWORD flags, HANDLE *file, avo_os_error *error) {
    WITH_WIDE(path, (*file = CreateFileW(w, access, SHARE_ALL, NULL, how, flags, NULL)) != INVALID_HANDLE_VALUE)
}

bool avo_os_read(const char *path, avo_bytes *out, avo_os_error *error) {
    HANDLE file;
    if (!open_file(path, GENERIC_READ, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, &file, error)) return false;
    LARGE_INTEGER size;
    uint64_t room = GetFileSizeEx(file, &size) ? (uint64_t)size.QuadPart + 1 : 0;
    for (;;) {
        if (room < 8192 && out->capacity == out->length) room = 8192;
        uint8_t *to = avo_bytes_room(out, room);
        uint64_t left = out->capacity - out->length;
        DWORD n;
        if (!ReadFile(file, to, left > (1u << 30) ? 1u << 30 : (DWORD)left, &n, NULL)) {
            if (GetLastError() == ERROR_BROKEN_PIPE) break;
            return fail_close(file, error);
        }
        if (n == 0) break;
        out->length += n;
        room = 0;
    }
    CloseHandle(file);
    return true;
}

bool avo_os_write(const char *path, avo_os_mode mode, const void *data, uint64_t length, avo_os_error *error) {
    DWORD access = mode == AVO_OS_APPEND ? FILE_APPEND_DATA : GENERIC_WRITE;
    DWORD how = mode == AVO_OS_REPLACE ? CREATE_ALWAYS : mode == AVO_OS_APPEND ? OPEN_ALWAYS : CREATE_NEW;
    HANDLE file;
    if (!open_file(path, access, how, FILE_ATTRIBUTE_NORMAL, &file, error)) return false;
    for (const uint8_t *p = data; length > 0;) {
        DWORD n;
        if (!WriteFile(file, p, length > (1u << 30) ? 1u << 30 : (DWORD)length, &n, NULL)) return fail_close(file, error);
        p += n;
        length -= n;
    }
    CloseHandle(file);
    return true;
}

/* Milliseconds from 1970 of a time in 100 ns since 1601. */
static int64_t unix_ms(FILETIME t) {
    return (int64_t)(((uint64_t)t.dwHighDateTime << 32 | t.dwLowDateTime) / 10000) - INT64_C(11644473600000);
}

bool avo_os_stat(const char *path, avo_os_info *out, avo_os_error *error) {
    HANDLE file;
    if (!open_file(path, 0, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, &file, error)) return false;
    BY_HANDLE_FILE_INFORMATION info;
    if (!GetFileInformationByHandle(file, &info)) return fail_close(file, error);
    CloseHandle(file);
    bool is_dir = (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    int64_t ms = unix_ms(info.ftLastWriteTime);
    *out = (avo_os_info){!is_dir, is_dir, (int64_t)((uint64_t)info.nFileSizeHigh << 32 | info.nFileSizeLow), ms < 0 ? 0 : ms};
    return true;
}

bool avo_os_make_dir(const char *path, avo_os_error *error) { WITH_WIDE(path, CreateDirectoryW(w, NULL)) }

static bool is_dots(const wchar_t *name) { return name[0] == L'.' && (name[1] == 0 || (name[1] == L'.' && name[2] == 0)); }

/* `folder` and `name` with a separator between them. */
static wchar_t *below(const wchar_t *folder, const wchar_t *name) {
    size_t a = wcslen(folder), b = wcslen(name);
    wchar_t *out = avo_mem_alloc(a + b + 2, sizeof(wchar_t));
    memcpy(out, folder, a * sizeof(wchar_t));
    if (a > 0 && out[a - 1] != L'\\' && out[a - 1] != L'/') out[a++] = L'\\';
    memcpy(out + a, name, b * sizeof(wchar_t));
    return out;
}

static HANDLE first_entry(const wchar_t *folder, WIN32_FIND_DATAW *entry) {
    wchar_t *pattern = below(folder, L"*");
    HANDLE find = FindFirstFileW(pattern, entry);
    DWORD code = GetLastError();
    avo_mem_free(pattern);
    SetLastError(code);
    return find;
}

static bool list_dir(const wchar_t *folder, avo_bytes *names) {
    WIN32_FIND_DATAW entry;
    HANDLE find = first_entry(folder, &entry);
    if (find == INVALID_HANDLE_VALUE) return false;
    do {
        if (is_dots(entry.cFileName)) continue;
        add_wide(names, entry.cFileName);
        avo_bytes_add(names, "", 1);
    } while (FindNextFileW(find, &entry));
    DWORD code = GetLastError();
    FindClose(find);
    SetLastError(code);
    return code == ERROR_NO_MORE_FILES;
}

bool avo_os_list(const char *path, avo_bytes *names, avo_os_error *error) { WITH_WIDE(path, list_dir(w, names)) }

typedef BOOL two_paths(const wchar_t *from, const wchar_t *to);

static bool with_two(two_paths *run, const char *from, const char *to, avo_os_error *error) {
    wchar_t *a = wide(from), *b = wide(to);
    bool ok = run(a, b);
    if (!ok) fail(error);
    avo_mem_free(a);
    avo_mem_free(b);
    return ok;
}

static BOOL copy_file(const wchar_t *from, const wchar_t *to) { return CopyFileW(from, to, FALSE); }
static BOOL move_file(const wchar_t *from, const wchar_t *to) { return MoveFileExW(from, to, MOVEFILE_REPLACE_EXISTING); }
static BOOL move_file_new(const wchar_t *from, const wchar_t *to) { return MoveFileExW(from, to, 0); }

bool avo_os_copy(const char *from, const char *to, int64_t *size, avo_os_error *error) {
    avo_os_info info;
    if (!with_two(copy_file, from, to, error) || !avo_os_stat(to, &info, error)) return false;
    *size = info.size;
    return true;
}

bool avo_os_rename(const char *from, const char *to, avo_os_error *error) { return with_two(move_file, from, to, error); }
bool avo_os_rename_new(const char *from, const char *to, avo_os_error *error) { return with_two(move_file_new, from, to, error); }
bool avo_os_remove_file(const char *path, avo_os_error *error) { WITH_WIDE(path, DeleteFileW(w)) }
bool avo_os_remove_dir(const char *path, avo_os_error *error) { WITH_WIDE(path, RemoveDirectoryW(w)) }

/* Links to folders are removed, not followed. */
static bool remove_tree(const wchar_t *folder) {
    WIN32_FIND_DATAW entry;
    HANDLE find = first_entry(folder, &entry);
    if (find == INVALID_HANDLE_VALUE) return false;
    bool ok = true;
    do {
        if (is_dots(entry.cFileName)) continue;
        wchar_t *path = below(folder, entry.cFileName);
        bool is_dir = (entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        bool is_link = (entry.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
        ok = !is_dir ? DeleteFileW(path) : is_link ? RemoveDirectoryW(path) : remove_tree(path);
        DWORD code = GetLastError();
        avo_mem_free(path);
        SetLastError(code);
    } while (ok && FindNextFileW(find, &entry));
    DWORD code = GetLastError();
    FindClose(find);
    if (ok && code == ERROR_NO_MORE_FILES) return RemoveDirectoryW(folder);
    SetLastError(code);
    return false;
}

static bool remove_root(const wchar_t *path) {
    DWORD attributes = GetFileAttributesW(path);
    if (attributes == INVALID_FILE_ATTRIBUTES) return false;
    if (!(attributes & FILE_ATTRIBUTE_DIRECTORY)) {
        SetLastError(ERROR_DIRECTORY);
        return false;
    }
    return attributes & FILE_ATTRIBUTE_REPARSE_POINT ? RemoveDirectoryW(path) : remove_tree(path);
}

bool avo_os_remove_tree(const char *path, avo_os_error *error) { WITH_WIDE(path, remove_root(w)) }

/* --- Environment ----------------------------------------------------------------------------------------- */

void avo_os_temp_dir(avo_bytes *out) {
    wchar_t text[MAX_PATH + 2];
    DWORD n = GetTempPathW(MAX_PATH + 2, text);
    if (n > 0 && n < MAX_PATH + 2) add_wide(out, text);
}

bool avo_os_current_dir(avo_bytes *out, avo_os_error *error) {
    DWORD n = GetCurrentDirectoryW(0, NULL);
    if (n == 0) return fail(error);
    wchar_t *text = avo_mem_alloc((uint64_t)n + 1, sizeof(wchar_t));
    GetCurrentDirectoryW(n, text);
    add_wide(out, text);
    avo_mem_free(text);
    return true;
}

bool avo_os_variable(const char *name, avo_bytes *out) {
    wchar_t *w = wide(name);
    SetLastError(0);
    DWORD n = GetEnvironmentVariableW(w, NULL, 0);
    bool ok = n > 0 || GetLastError() != ERROR_ENVVAR_NOT_FOUND;
    if (n > 0) {
        wchar_t *text = avo_mem_alloc((uint64_t)n + 1, sizeof(wchar_t));
        GetEnvironmentVariableW(w, text, n);
        add_wide(out, text);
        avo_mem_free(text);
    }
    avo_mem_free(w);
    return ok;
}

/* `main` receives the arguments in the code page of the system, so they are taken from the command line. */
void avo_os_arguments(int count, char **args, avo_bytes *out) {
    (void)count;
    (void)args;
    int n = 0;
    wchar_t **list = CommandLineToArgvW(GetCommandLineW(), &n);
    if (!list) return;
    for (int i = 0; i < n; i++) {
        add_wide(out, list[i]);
        avo_bytes_add(out, "", 1);
    }
    LocalFree(list);
}

/* --- Time -------------------------------------------------------------------------------------------------- */

bool avo_os_stack(uintptr_t *bottom, uint64_t *size) {
    ULONG_PTR low = 0, high = 0;
    GetCurrentThreadStackLimits(&low, &high);
    *bottom = low;
    *size = high - low;
    return true;
}

uint64_t avo_os_monotonic_ns(void) {
    LARGE_INTEGER now, frequency;
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&now);
    uint64_t f = (uint64_t)frequency.QuadPart, t = (uint64_t)now.QuadPart;
    return t / f * 1000000000 + t % f * 1000000000 / f;
}

int64_t avo_os_unix_ms(void) {
    FILETIME t;
    GetSystemTimeAsFileTime(&t);
    return unix_ms(t);
}

/* `Sleep` takes less than 2^32 ms, and a program must not wake up early. */
void avo_os_sleep_ns(uint64_t ns) {
    uint64_t ms = ns / 1000000 + (ns % 1000000 != 0);
    while (ms > 0) {
        DWORD part = ms > 1000000000 ? 1000000000 : (DWORD)ms;
        Sleep(part);
        ms -= part;
    }
}

/* --- Processes ------------------------------------------------------------------------------------------------ */

/* Quotes an argument so that the usual rules of Windows programs give it back unchanged. */
static void add_argument(avo_bytes *line, const char *text, bool force) {
    bool quoted = force || text[0] == '\0' || strpbrk(text, " \t") != NULL;
    if (line->length) avo_bytes_add(line, " ", 1);
    if (quoted) avo_bytes_add(line, "\"", 1);
    uint64_t slashes = 0;
    for (const char *p = text; *p; p++) {
        /* Backslashes count twice in front of a quote. */
        if (*p == '"') for (uint64_t i = 0; i <= slashes; i++) avo_bytes_add(line, "\\", 1);
        slashes = *p == '\\' ? slashes + 1 : 0;
        avo_bytes_add(line, p, 1);
    }
    if (quoted) {
        for (uint64_t i = 0; i < slashes; i++) avo_bytes_add(line, "\\", 1);
        avo_bytes_add(line, "\"", 1);
    }
}

/* Scripts are refused, because cmd.exe reads their arguments by other rules. */
static bool is_executable_name(const char *program) {
    size_t n = strlen(program);
    if (program[n - 1] == '.' || program[n - 1] == ' ') return false;
    const char *name = program + n;
    while (name > program && name[-1] != '/' && name[-1] != '\\' && name[-1] != ':') name--;
    const char *dot = strrchr(name, '.');
    return !dot || dot == name || lstrcmpiA(dot, ".exe") == 0;
}

typedef struct child {
    HANDLE process;
    HANDLE in, out, err; /* our ends of the pipes, NULL when closed */
} child;

static void close_handle(HANDLE *h) {
    if (*h) CloseHandle(*h);
    *h = NULL;
}

static bool start_child(const avo_os_process *p, child *c, avo_os_error *error) {
    SECURITY_ATTRIBUTES shared = {sizeof(shared), NULL, TRUE};
    HANDLE in = NULL, out = NULL, err = NULL;
    bool ok = CreatePipe(&c->out, &out, &shared, 0) && CreatePipe(&c->err, &err, &shared, 0);
    if (ok && p->input_length) {
        ok = CreatePipe(&in, &c->in, &shared, 0);
    } else if (ok) {
        in = CreateFileW(L"NUL", GENERIC_READ, SHARE_ALL, &shared, OPEN_EXISTING, 0, NULL);
        if (in == INVALID_HANDLE_VALUE) {
            in = NULL;
            ok = false;
        }
    }
    /* Our ends stay here. */
    if (ok) {
        ok = SetHandleInformation(c->out, HANDLE_FLAG_INHERIT, 0) && SetHandleInformation(c->err, HANDLE_FLAG_INHERIT, 0);
        if (ok && c->in) {
            DWORD mode = PIPE_NOWAIT;
            ok = SetHandleInformation(c->in, HANDLE_FLAG_INHERIT, 0) && SetNamedPipeHandleState(c->in, &mode, NULL, NULL);
        }
    }
    if (ok) {
        avo_bytes line = {0};
        for (uint64_t i = 0; p->args[i]; i++) add_argument(&line, p->args[i], i == 0);
        avo_bytes_add(&line, "", 1);
        wchar_t *command = wide((const char *)line.data);
        avo_bytes_free(&line);
        STARTUPINFOW start = {.cb = sizeof(start), .dwFlags = STARTF_USESTDHANDLES, .hStdInput = in, .hStdOutput = out, .hStdError = err};
        PROCESS_INFORMATION made;
        ok = CreateProcessW(NULL, command, NULL, NULL, TRUE, 0, NULL, NULL, &start, &made);
        if (ok) {
            CloseHandle(made.hThread);
            c->process = made.hProcess;
        } else {
            fail(error);
        }
        avo_mem_free(command);
    } else {
        fail(error);
    }
    close_handle(&in);
    close_handle(&out);
    close_handle(&err);
    return ok;
}

/* Reads what is there and sets `*moved` if that was anything. */
static bool capture(HANDLE *pipe, avo_bytes *to, uint64_t limit, const char *text, bool *moved, avo_os_error *error) {
    if (!*pipe) return true;
    DWORD ready = 0, n = 0;
    uint8_t buffer[65536];
    bool ok = PeekNamedPipe(*pipe, NULL, 0, NULL, &ready, NULL);
    if (ok && ready == 0) return true;
    ok = ok && ReadFile(*pipe, buffer, ready > sizeof(buffer) ? sizeof(buffer) : ready, &n, NULL);
    if (!ok) {
        if (GetLastError() != ERROR_BROKEN_PIPE) return fail(error);
        close_handle(pipe);
        *moved = true;
        return true;
    }
    if (n > limit - to->length) return fail_text(error, "FileTooLarge", text);
    avo_bytes_add(to, buffer, n);
    *moved = true;
    return true;
}

static bool feed(HANDLE *pipe, const avo_os_process *p, uint64_t *sent, bool *moved, avo_os_error *error) {
    if (!*pipe) return true;
    /* A pipe without waiting takes a block as a whole or nothing. */
    uint64_t left = p->input_length - *sent;
    DWORD n = 0;
    if (!WriteFile(*pipe, p->input + *sent, left > 4096 ? 4096 : (DWORD)left, &n, NULL)) return fail(error);
    *sent += n;
    if (n > 0) *moved = true;
    if (*sent == p->input_length) close_handle(pipe);
    return true;
}

/* Until the child has ended, its outputs are closed and the input is written. Pipes cannot be waited for, so an idle
   round sleeps. */
static bool attend(child *c, avo_os_process *p, avo_os_error *error) {
    uint64_t start = avo_os_monotonic_ns(), sent = 0;
    DWORD pause = 1;
    for (;;) {
        bool moved = false;
        if (!capture(&c->out, &p->out, p->limit, "stdout exceeded its output limit", &moved, error)) return false;
        if (!capture(&c->err, &p->err, p->limit, "stderr exceeded its output limit", &moved, error)) return false;
        if (!feed(&c->in, p, &sent, &moved, error)) return false;
        bool piping = c->in || c->out || c->err;
        if (!piping && WaitForSingleObject(c->process, 0) == WAIT_OBJECT_0) return true;
        uint64_t spent = (avo_os_monotonic_ns() - start) / 1000000;
        if (spent >= p->timeout_ms) return fail_text(error, "TimedOut", "timed out");
        if (moved) {
            pause = 1;
            continue;
        }
        if (piping) Sleep(pause);
        else WaitForSingleObject(c->process, pause);
        if (pause < 16) pause *= 2;
    }
}

bool avo_os_run(avo_os_process *p, avo_os_error *error) {
    if (!is_executable_name(p->args[0])) {
        return fail_text(error, "InvalidInput", "expected a Windows executable with an optional .exe extension");
    }
    child c = {0};
    bool ok = start_child(p, &c, error) && attend(&c, p, error);
    close_handle(&c.in);
    close_handle(&c.out);
    close_handle(&c.err);
    if (c.process) {
        if (!ok) {
            TerminateProcess(c.process, 1);
            WaitForSingleObject(c.process, INFINITE);
        }
        DWORD code = 0;
        GetExitCodeProcess(c.process, &code);
        p->exit_code = (int32_t)code;
        CloseHandle(c.process);
    }
    if (!ok) {
        avo_bytes_free(&p->out);
        avo_bytes_free(&p->err);
    }
    return ok;
}

#else
/* A translation unit must not be empty. */
typedef int avo_os_windows_unused;
#endif
