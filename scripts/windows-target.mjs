// Runs code that clang compiled for Windows x64 on a Linux host. Clang writes assembler code for
// x86_64-pc-windows-gnu; only its directives are changed to those of ELF. The instructions stay what Windows would run:
// the Windows calling convention, and 32 bits for `long`. Functions of the host are called through a bridge that
// translates the convention. The operating system is not Windows, so runtime/avo_os_windows.c is not covered.
import { mkdirSync, readFileSync, writeFileSync } from "node:fs";
import path from "node:path";
import { runBatch } from "./lib.mjs";

// The C library as the runtime uses it. FILE and jmp_buf have no layout that both sides must know.
const HEADERS = {
  "string.h": `#include <stddef.h>
void *memcpy(void *to, const void *from, size_t n);
void *memmove(void *to, const void *from, size_t n);
void *memset(void *to, int c, size_t n);
void *memchr(const void *at, int c, size_t n);
int memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
int strcmp(const char *a, const char *b);
int strncmp(const char *a, const char *b, size_t n);
char *strchr(const char *s, int c);
`,
  "math.h": `double floor(double x);
double sqrt(double x);
float sqrtf(float x);
#define fabs(x) __builtin_fabs(x)
#define fabsf(x) __builtin_fabsf(x)
#define signbit(x) __builtin_signbit(x)
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
#define isfinite(x) __builtin_isfinite(x)
#define NAN __builtin_nanf("")
#define INFINITY __builtin_inff()
#define HUGE_VAL __builtin_huge_val()
`,
  "stdlib.h": `#include <stddef.h>
void *malloc(size_t n);
void *calloc(size_t count, size_t size);
void *realloc(void *old, size_t n);
void free(void *p);
_Noreturn void abort(void);
_Noreturn void exit(int code);
double strtod(const char *text, char **end);
void qsort(void *base, size_t count, size_t size, int (*order)(const void *, const void *));
`,
  "stdio.h": `#include <stddef.h>
typedef struct FILE FILE;
extern FILE *host_stdin, *host_stdout, *host_stderr;
#define stdin host_stdin
#define stdout host_stdout
#define stderr host_stderr
#define EOF (-1)
int fflush(FILE *f);
int ferror(FILE *f);
void clearerr(FILE *f);
int getc(FILE *f);
int putc(int c, FILE *f);
int putchar(int c);
int puts(const char *text);
size_t fwrite(const void *from, size_t size, size_t count, FILE *f);
int printf(const char *format, ...);
int fprintf(FILE *f, const char *format, ...);
int snprintf(char *to, size_t size, const char *format, ...);
`,
  "errno.h": `int *host_errno(void);
#define errno (*host_errno())
#define EINTR 4
#define EBADF 9
#define EISDIR 21
`,
  "inttypes.h": `#include <stdint.h>
#define PRId64 "lld"
#define PRIu64 "llu"
#define PRIx64 "llx"
#define PRIu32 "u"
`,
  "setjmp.h": `#pragma once
typedef struct { _Alignas(16) unsigned char kept[240]; } jmp_buf[1];
__attribute__((returns_twice)) int setjmp(jmp_buf place);
_Noreturn void longjmp(jmp_buf place, int value);
`,
};

// Functions whose types differ on both sides. Every variadic argument takes 8 bytes of the Windows argument area. The
// host passes floating-point arguments apart from the others, so they are separated by the conversions of the format.
const SPECIAL = `
#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
FILE *host_stdin, *host_stdout, *host_stderr;
__attribute__((constructor)) static void host_files(void) { host_stdin = stdin; host_stdout = stdout; host_stderr = stderr; }
__attribute__((ms_abi)) int *win_host_errno(void) { return &errno; }
static void separate(const char *format, __builtin_ms_va_list list, unsigned long *a, double *d) {
    for (const char *f = format; *f; f++) {
        if (*f != '%') continue;
        for (f++; *f == '.' || *f == '-' || *f == '*' || *f == 'l' || *f == 'z' || (*f >= '0' && *f <= '9'); f++)
            if (*f == '*') *a++ = __builtin_va_arg(list, unsigned long);
        if (*f == '%') continue;
        unsigned long value = __builtin_va_arg(list, unsigned long);
        if (*f == 'e' || *f == 'f' || *f == 'g') memcpy(d++, &value, 8); else *a++ = value;
    }
}
#define ARGUMENTS(last) unsigned long a[8] = {0}; double d[8] = {0}; __builtin_ms_va_list list; __builtin_ms_va_start(list, last); \\
    separate(last, list, a, d); __builtin_ms_va_end(list)
#define EACH a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], d[0], d[1], d[2], d[3], d[4], d[5], d[6], d[7]
__attribute__((ms_abi)) int win_printf(const char *format, ...) { ARGUMENTS(format); return printf(format, EACH); }
__attribute__((ms_abi)) int win_fprintf(FILE *f, const char *format, ...) { ARGUMENTS(format); return fprintf(f, format, EACH); }
__attribute__((ms_abi)) int win_snprintf(char *to, size_t size, const char *format, ...) { ARGUMENTS(format); return snprintf(to, size, format, EACH); }
static __attribute__((ms_abi)) int (*order_of)(const void *, const void *);
static int order(const void *a, const void *b) { return order_of(a, b); }
__attribute__((ms_abi)) void win_qsort(void *base, size_t count, size_t size, __attribute__((ms_abi)) int (*f)(const void *, const void *)) { order_of = f; qsort(base, count, size, order); }
/* Clang calls this for large frames, with the size in rax and all registers preserved. The host needs no probe. */
__asm__(".globl ___chkstk_ms\\n___chkstk_ms: ret\\n");
/* setjmp and longjmp keep the registers that the Windows convention preserves. */
__asm__(".globl win_setjmp, win_longjmp\\n"
    "win_setjmp:\\n"
    "mov %rbx, 0(%rcx); mov %rbp, 8(%rcx); mov %rdi, 16(%rcx); mov %rsi, 24(%rcx)\\n"
    "mov %r12, 32(%rcx); mov %r13, 40(%rcx); mov %r14, 48(%rcx); mov %r15, 56(%rcx)\\n"
    "lea 8(%rsp), %rax; mov %rax, 64(%rcx); mov (%rsp), %rax; mov %rax, 72(%rcx)\\n"
    "movaps %xmm6, 80(%rcx); movaps %xmm7, 96(%rcx); movaps %xmm8, 112(%rcx)\\n"
    "movaps %xmm9, 128(%rcx); movaps %xmm10, 144(%rcx); movaps %xmm11, 160(%rcx)\\n"
    "movaps %xmm12, 176(%rcx); movaps %xmm13, 192(%rcx); movaps %xmm14, 208(%rcx)\\n"
    "movaps %xmm15, 224(%rcx); xor %eax, %eax; ret\\n"
    "win_longjmp:\\n"
    "mov 0(%rcx), %rbx; mov 8(%rcx), %rbp; mov 16(%rcx), %rdi; mov 24(%rcx), %rsi\\n"
    "mov 32(%rcx), %r12; mov 40(%rcx), %r13; mov 48(%rcx), %r14; mov 56(%rcx), %r15\\n"
    "movaps 80(%rcx), %xmm6; movaps 96(%rcx), %xmm7; movaps 112(%rcx), %xmm8\\n"
    "movaps 128(%rcx), %xmm9; movaps 144(%rcx), %xmm10; movaps 160(%rcx), %xmm11\\n"
    "movaps 176(%rcx), %xmm12; movaps 192(%rcx), %xmm13; movaps 208(%rcx), %xmm14\\n"
    "movaps 224(%rcx), %xmm15; mov 64(%rcx), %rsp; mov %edx, %eax; jmp *72(%rcx)\\n");
`;
const SPECIAL_NAMES = ["host_errno", "printf", "fprintf", "snprintf", "qsort", "setjmp", "longjmp"];

function prototypes(text) {
  return text.replace(/\/\*[^]*?\*\//g, "").replace(/\b(AVO_MOVES|AVO_CHANGES|AVO_SHARES|AVO_WITHIN)\s+/g, "").replace(/,\s*\n\s*/g, ", ").split("\n")
    .map((l) => /^(_Noreturn )?((?:const )?\w+ \*?)(\w+)\((.*)\);$/.exec(l.trim())).filter((m) => m && !/\(\*|\.\.\./.test(m[4]) && !m[3].startsWith("avo_test_"));
}

function wrapper([, noreturn = "", type, name, params], symbol, convention) {
  const args = params === "void" ? "" : params.split(",").map((p) => /(\w+)(\[\])?$/.exec(p.trim())[1]).join(", ");
  const call = `${name}(${args});`;
  return `${noreturn}${convention}${type}${symbol}(${params}) { ${type === "void " ? call : `return ${call}`} }`;
}

// Functions of the host for code of the Windows target: `win_f` has the Windows convention and calls `f`.
// `backwards` holds the prototypes of functions of the Windows target that the host calls as `host_f`.
export function hostBridge(headers, backwards) {
  const list = prototypes([...headers, HEADERS["string.h"], HEADERS["math.h"], HEADERS["stdlib.h"], HEADERS["stdio.h"]].join("\n"));
  const back = prototypes(backwards);
  const code = [
    ...back.map((m) => `${m[1] || ""}__attribute__((ms_abi)) ${m[2]}${m[3]}(${m[4]});\n${wrapper(m, `host_${m[3]}`, "")}`),
    SPECIAL,
    ...headers.join("\n").includes("test_note") ? ["void test_note(const char *text, int a, int b) { printf(\"%s: %d calls, %d failures\\n\", text, a, b); }"] : [],
    ...list.map((m) => wrapper(m, `win_${m[3]}`, "__attribute__((ms_abi)) ")),
  ].join("\n");
  return { names: [...new Set([...list.map((m) => m[3]), ...SPECIAL_NAMES])], code: `${code}\n` };
}

// The instructions are the same in both object formats; only directives differ.
function elfAssembly(text, names) {
  return text.split("\n")
    .filter((l) => !/^\s*\.(def|scl|type|endef|seh_|addrsig|file|globl\s+\.refptr)/.test(l))
    .map((l) => l.replace(/^\s*\.lcomm\s+([^,]+),(\d+),(\d+).*$/, "\t.local $1\n\t.comm $1,$2,$3")
      .replace(/^\s*\.section\s+\.rdata\S*,"dr".*$/, "\t.section .rodata")
      .replace(/^\s*\.section\s+(\.text\S*),"xr".*$/, '\t.section $1,"ax"'))
    .map((l) => (/^\s*\.(ascii|asciz|string)/.test(l) ? l : l.replace(/(?<![\w.$])[A-Za-z_]\w*/g, (w) => (names.has(w) ? `win_${w}` : w))))
    .join("\n");
}

// Compiles files of `dir`. `at` turns a name into a path for the compiler.
export function createWindowsTarget(dir, at) {
  mkdirSync(path.join(dir, "windows"), { recursive: true });
  for (const [name, text] of Object.entries(HEADERS)) writeFileSync(path.join(dir, "windows", name), text);
  return {
    // units: { source: file or absolute path, object: name without extension, flags }. Returns the first problem or "".
    async compile(ctx, units, names) {
      const known = new Set(names);
      const translated = await runBatch(ctx, units.map((u) => ({
        bin: "clang",
        args: ["--target=x86_64-pc-windows-gnu", ...u.flags, "-ffreestanding", "-fno-asynchronous-unwind-tables", `-I${at("windows")}`, "-S", path.isAbsolute(u.source) ? u.source : at(u.source), "-o", at(`${u.object}.win.s`)],
        timeoutMs: 300000,
      })));
      const bad = translated.find((r) => r.code !== 0);
      if (bad) return bad.stderr || "clang failed";
      for (const u of units) writeFileSync(path.join(dir, `${u.object}.s`), elfAssembly(readFileSync(path.join(dir, `${u.object}.win.s`), "utf8"), known));
      const built = await runBatch(ctx, units.map((u) => ({ bin: "clang", args: ["-c", at(`${u.object}.s`), "-o", at(`${u.object}.o`)], timeoutMs: 300000 })));
      return (built.find((r) => r.code !== 0) || { stderr: "" }).stderr;
    },
  };
}
