/* What the standard library needs from the operating system. avo_os_posix.c and avo_os_windows.c implement it, and
   avo_sys.c builds the operations of `std` on it. Paths and texts are UTF-8 and end with a zero byte.

   A function that opens a file, a folder or a process closes it before it returns, also after an error (RFC-0005).
   Failed functions return false and fill `error`. */
#ifndef AVO_OS_H
#define AVO_OS_H

#include "avo_internal.h"

/* `kind` is the stable name of the error. `text` is the message, or NULL for the message of the system error `code`. */
typedef struct avo_os_error {
    const char *kind;
    const char *text;
    int code;
} avo_os_error;

/* Bytes that grow. The memory comes from avo_mem_alloc, so exhausted memory ends the process. */
typedef struct avo_bytes {
    uint8_t *data;
    uint64_t length, capacity;
} avo_bytes;

/* Room for `extra` more bytes behind `length`. */
uint8_t *avo_bytes_room(avo_bytes *b, uint64_t extra);
void avo_bytes_add(avo_bytes *b, const void *data, uint64_t length);
void avo_bytes_free(avo_bytes *b);

typedef struct avo_os_info {
    bool is_file, is_dir;
    int64_t size;
    int64_t modified_ms; /* since the Unix epoch, not below 0 */
} avo_os_info;

typedef enum avo_os_mode { AVO_OS_REPLACE, AVO_OS_APPEND, AVO_OS_NEW } avo_os_mode;

/* Writes the message of a system error without the number. */
void avo_os_message(int code, char *out, size_t size);

bool avo_os_read(const char *path, avo_bytes *out, avo_os_error *error);
bool avo_os_write(const char *path, avo_os_mode mode, const void *data, uint64_t length, avo_os_error *error);
bool avo_os_stat(const char *path, avo_os_info *out, avo_os_error *error); /* follows links */
bool avo_os_make_dir(const char *path, avo_os_error *error);
/* The names in a folder in any order, each followed by a zero byte. They need not be valid UTF-8. */
bool avo_os_list(const char *path, avo_bytes *names, avo_os_error *error);
bool avo_os_copy(const char *from, const char *to, int64_t *size, avo_os_error *error);
bool avo_os_rename(const char *from, const char *to, avo_os_error *error);
bool avo_os_rename_new(const char *from, const char *to, avo_os_error *error);
bool avo_os_remove_file(const char *path, avo_os_error *error);
bool avo_os_remove_dir(const char *path, avo_os_error *error);
bool avo_os_remove_tree(const char *path, avo_os_error *error);

/* Text that the system owns or that is not valid UTF-8 is appended as it is. */
void avo_os_temp_dir(avo_bytes *out);
bool avo_os_current_dir(avo_bytes *out, avo_os_error *error);
bool avo_os_variable(const char *name, avo_bytes *out); /* false if it does not exist */
/* The arguments of the process, each followed by a zero byte. */
void avo_os_arguments(int count, char **args, avo_bytes *out);

/* The lowest address and the size of the stack of this thread. False if the system does not limit it. */
bool avo_os_stack(uintptr_t *bottom, uint64_t *size);

uint64_t avo_os_monotonic_ns(void);
int64_t avo_os_unix_ms(void);
void avo_os_sleep_ns(uint64_t ns);

typedef struct avo_os_process {
    const char *const *args; /* the program, its arguments and NULL */
    const uint8_t *input;
    uint64_t input_length; /* without input, the process reads an empty stream */
    uint64_t timeout_ms;
    uint64_t limit; /* of each output */
    avo_bytes out, err;
    int64_t exit_code, signal;
} avo_os_process;

/* Runs a program to its end. After an error the program does not run any more, and `out` and `err` are freed. */
bool avo_os_run(avo_os_process *p, avo_os_error *error);

#endif
