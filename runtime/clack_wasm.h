/* Clack for WebAssembly: the part of the C library that the runtime uses, declared in one place. clack_wasm.c has it.
 *
 * There is no sysroot and no wasi-sdk: every standard header that the runtime includes is a file of one line that includes this one
 * (compiler/wasm.c writes them). Two things differ from what C has on a machine with 32-bit addresses:
 *   - size_t and intptr_t are 64 bits wide, as Clack's usize and isize are everywhere. What was proved about a program holds in
 *     WebAssembly, too, and it counts and overflows as it does on every other machine. Only addresses are 32 bits long.
 *   - so what the C compiler knows by name and takes a size (memcpy and its like) goes through the macros below. */
#ifndef CLACK_WASM_H
#define CLACK_WASM_H

typedef signed char int8_t; typedef short int16_t; typedef int int32_t; typedef long long int64_t;
typedef unsigned char uint8_t; typedef unsigned short uint16_t; typedef unsigned int uint32_t; typedef unsigned long long uint64_t;
typedef int64_t intptr_t; typedef uint64_t uintptr_t; typedef int64_t intmax_t; typedef uint64_t uintmax_t;
typedef uint64_t size_t; typedef int64_t ssize_t; typedef int64_t ptrdiff_t; typedef int wchar_t; typedef unsigned wint_t;
typedef int32_t int_least32_t; typedef uint32_t uint_least32_t; typedef uint64_t uint_least64_t; typedef int64_t int_least64_t;
typedef uint16_t uint_least16_t, char16_t; typedef uint32_t char32_t; typedef int16_t int_least16_t; typedef uint8_t uint_least8_t; typedef int8_t int_least8_t;
typedef int32_t int_fast16_t, int_fast32_t; typedef uint32_t uint_fast16_t, uint_fast32_t; typedef int8_t int_fast8_t; typedef uint8_t uint_fast8_t;
typedef int64_t int_fast64_t; typedef uint64_t uint_fast64_t;
#define __stdint_h 1
#define __CLANG_STDINT_H
#define NULL ((void *)0)
#define offsetof(t, m) __builtin_offsetof(t, m)
#define bool _Bool
#define true 1
#define false 0
#define INT8_MAX 127
#define INT8_MIN (-128)
#define INT16_MAX 32767
#define INT16_MIN (-32768)
#define INT32_MAX 2147483647
#define INT32_MIN (-INT32_MAX - 1)
#define INT64_MAX 9223372036854775807LL
#define INT64_MIN (-INT64_MAX - 1)
#define UINT8_MAX 255
#define UINT16_MAX 65535
#define UINT32_MAX 4294967295U
#define UINT64_MAX 18446744073709551615ULL
#define SIZE_MAX UINT64_MAX
#define PTRDIFF_MAX INT64_MAX
#define INTPTR_MAX INT64_MAX
#define UINTMAX_MAX UINT64_MAX
#define INTMAX_MAX INT64_MAX
#define INT64_C(n) n##LL
#define UINT64_C(n) n##ULL
#define INT32_C(n) n
#define UINT32_C(n) n##U
#define CHAR_BIT 8
#define INT_MAX INT32_MAX
#define INT_MIN INT32_MIN
#define UINT_MAX UINT32_MAX
#define LONG_MAX 2147483647L
#define LONG_MIN (-LONG_MAX - 1L)
#define LLONG_MAX INT64_MAX
#define LLONG_MIN INT64_MIN
#define PATH_MAX 4096
#define PRId64 "lld"
#define PRIi64 "lld"
#define PRIu64 "llu"
#define PRIx64 "llx"
#define PRId32 "d"
#define PRIu32 "u"

/* A product of 64 bits that may overflow: the C compiler would call a function that works with 128 for each of them. */
static inline __attribute__((always_inline)) bool clack_w_mul_u(uint64_t a, uint64_t b, uint64_t *r) {
    *r = a * b;
    return __builtin_expect(((a | b) >> 32) != 0, 0) && a && *r / a != b;
}
static inline __attribute__((always_inline)) bool clack_w_mul_i(int64_t a, int64_t b, int64_t *r) {
    *r = (int64_t)((uint64_t)a * (uint64_t)b);
    if (__builtin_expect(a == (int32_t)a && b == (int32_t)b, 1)) return false;
    return a && ((a == -1 && b == INT64_MIN) || (b == -1 && a == INT64_MIN) || (a != -1 && *r / a != b));
}
static inline bool clack_w_mul_big_i(__int128 a, __int128 b, __int128 *r) { return (__builtin_mul_overflow)(a, b, r); }
static inline bool clack_w_mul_big_u(unsigned __int128 a, unsigned __int128 b, unsigned __int128 *r) { return (__builtin_mul_overflow)(a, b, r); }
#define __builtin_mul_overflow(a, b, r) _Generic((r), int64_t *: clack_w_mul_i, uint64_t *: clack_w_mul_u, __int128 *: clack_w_mul_big_i, unsigned __int128 *: clack_w_mul_big_u)(a, b, r)

/* ---- memory and text ---- */
void *clack_w_copy(void *to, const void *from, unsigned long n);
void *clack_w_move(void *to, const void *from, unsigned long n);
void *clack_w_fill(void *to, int c, unsigned long n);
int clack_w_compare(const void *a, const void *b, unsigned long n);
void *clack_w_find(const void *s, int c, unsigned long n);
#define CLACK_W_SMALL(n) (__builtin_constant_p(n) && (n) <= 64)
#define memcpy(d, s, n) (CLACK_W_SMALL(n) ? __builtin_memcpy(d, s, (unsigned long)(n)) : clack_w_copy(d, s, (unsigned long)(n)))
#define memmove(d, s, n) (CLACK_W_SMALL(n) ? __builtin_memmove(d, s, (unsigned long)(n)) : clack_w_move(d, s, (unsigned long)(n)))
#define memset(d, c, n) (__builtin_constant_p(n) ? __builtin_memset(d, c, (unsigned long)(n)) : clack_w_fill(d, c, (unsigned long)(n)))
#define memcmp(a, b, n) clack_w_compare(a, b, (unsigned long)(n))
#define memchr(s, c, n) clack_w_find(s, c, (unsigned long)(n))
#define bzero(d, n) ((void)memset(d, 0, n))
size_t clack_w_length(const char *s);
#define strlen(s) clack_w_length(s)
size_t clack_w_span(const char *s, const char *of, bool in);
#define strspn(s, of) clack_w_span(s, of, true)
#define strcspn(s, of) clack_w_span(s, of, false)
int clack_w_ncompare(const char *a, const char *b, size_t n);
int clack_w_ncompare_any_case(const char *a, const char *b, size_t n);
#define strncmp(a, b, n) clack_w_ncompare(a, b, n)
#define strncasecmp(a, b, n) clack_w_ncompare_any_case(a, b, n)
#define strcmp(a, b) clack_w_ncompare(a, b, SIZE_MAX)
size_t clack_w_nlength(const char *s, size_t n);
#define strnlen(s, n) clack_w_nlength(s, n)
char *strchr(const char *s, int c);
char *strrchr(const char *s, int c);
char *strstr(const char *s, const char *of);
char *strpbrk(const char *s, const char *of);
char *strerror(int e);
int strerror_r(int e, char *to, size_t n);

/* Reached by their address, size and all: what the program calls is the macro. */
void *clack_w_malloc(size_t n);
void *clack_w_calloc(size_t count, size_t size);
void *clack_w_realloc(void *p, size_t n);
void clack_w_free(void *p);
#define malloc(n) clack_w_malloc(n)
#define calloc(c, n) clack_w_calloc(c, n)
#define realloc(p, n) clack_w_realloc(p, n)
#define free clack_w_free
void clack_w_sort(void *v, size_t n, size_t width, int (*order)(const void *, const void *));
#define qsort clack_w_sort

extern int errno;
/* The numbers are those of WASI, as with Rust. */
enum { E2BIG = 1, EACCES, EADDRINUSE, EADDRNOTAVAIL, EAFNOSUPPORT, EAGAIN, EALREADY, EBADF, EBADMSG, EBUSY, ECANCELED, ECHILD, ECONNABORTED, ECONNREFUSED,
    ECONNRESET, EDEADLK, EDESTADDRREQ, EDOM, EDQUOT, EEXIST, EFAULT, EFBIG, EHOSTUNREACH, EIDRM, EILSEQ, EINPROGRESS, EINTR, EINVAL, EIO, EISCONN, EISDIR, ELOOP,
    EMFILE, EMLINK, EMSGSIZE, EMULTIHOP, ENAMETOOLONG, ENETDOWN, ENETRESET, ENETUNREACH, ENFILE, ENOBUFS, ENODEV, ENOENT, ENOEXEC, ENOLCK, ENOLINK, ENOMEM, ENOMSG,
    ENOPROTOOPT, ENOSPC, ENOSYS, ENOTCONN, ENOTDIR, ENOTEMPTY, ENOTRECOVERABLE, ENOTSOCK, ENOTSUP, ENOTTY, ENXIO, EOVERFLOW, EOWNERDEAD, EPERM, EPIPE, EPROTO,
    EPROTONOSUPPORT, EPROTOTYPE, ERANGE, EROFS, ESPIPE, ESRCH, ESTALE, ETIMEDOUT, ETXTBSY, EXDEV, ENOTCAPABLE };
#define EWOULDBLOCK EAGAIN
#define EOPNOTSUPP ENOTSUP

_Noreturn void abort(void);
_Noreturn void exit(int code);
_Noreturn void _exit(int code);
int atexit(void (*f)(void));
int atoi(const char *s);
long long atoll(const char *s);
long strtol(const char *s, char **end, int base);
unsigned long long strtoull(const char *s, char **end, int base);
double strtod(const char *s, char **end);
float strtof(const char *s, char **end);
extern char **environ;
char *getenv(const char *name);
int setenv(const char *name, const char *value, int over);
int unsetenv(const char *name);
#define EXIT_FAILURE 1
#define EXIT_SUCCESS 0

/* ---- output with a format ----
 * What writes a double is ten times as long as all the rest, so it is only there where a call has one among its arguments. */
typedef __builtin_va_list va_list;
#define __GNUC_VA_LIST 1
typedef va_list __gnuc_va_list;
#define va_start(a, last) __builtin_va_start(a, last)
#define va_end(a) __builtin_va_end(a)
#define va_arg(a, t) __builtin_va_arg(a, t)
#define va_copy(to, from) __builtin_va_copy(to, from)
typedef struct ClackFile { int fd; bool failed, ended, writes, mine; char *data; unsigned long at, to, room; } FILE;
extern FILE clack_w_in, clack_w_out, clack_w_err;
#define stdin (&clack_w_in)
#define stdout (&clack_w_out)
#define stderr (&clack_w_err)
#define EOF (-1)
#define BUFSIZ 4096
int clack_w_vsnprintf(char *to, size_t room, const char *how, va_list args);
int clack_w_snprintf(char *to, size_t room, const char *how, ...) __attribute__((format(printf, 3, 4)));
int clack_w_snprintf_double(char *to, size_t room, const char *how, ...) __attribute__((format(printf, 3, 4)));
int clack_w_vfprintf(FILE *f, const char *how, va_list args);
int clack_w_fprintf(FILE *f, const char *how, ...) __attribute__((format(printf, 2, 3)));
#define CLACK_W_D(x) _Generic((x), float: 1, double: 1, default: 0)
#define CLACK_W_D1(a) CLACK_W_D(a)
#define CLACK_W_D2(a, ...) CLACK_W_D(a) + CLACK_W_D1(__VA_ARGS__)
#define CLACK_W_D3(a, ...) CLACK_W_D(a) + CLACK_W_D2(__VA_ARGS__)
#define CLACK_W_D4(a, ...) CLACK_W_D(a) + CLACK_W_D3(__VA_ARGS__)
#define CLACK_W_D5(a, ...) CLACK_W_D(a) + CLACK_W_D4(__VA_ARGS__)
#define CLACK_W_D6(a, ...) CLACK_W_D(a) + CLACK_W_D5(__VA_ARGS__)
#define CLACK_W_PICK(a, b, c, d, e, f, n, ...) n
#define CLACK_W_DOUBLES(...) CLACK_W_PICK(__VA_ARGS__, CLACK_W_D6, CLACK_W_D5, CLACK_W_D4, CLACK_W_D3, CLACK_W_D2, CLACK_W_D1, 0)(__VA_ARGS__)
#define snprintf(to, room, how, ...) (CLACK_W_DOUBLES(__VA_ARGS__) ? clack_w_snprintf_double(to, room, how, __VA_ARGS__) : clack_w_snprintf(to, room, how, __VA_ARGS__))
#define vsnprintf clack_w_vsnprintf
void clack_w_doubles(void);  /* from now on vsnprintf can write them */
#define vfprintf clack_w_vfprintf
#define fprintf clack_w_fprintf
#define printf(...) clack_w_fprintf(stdout, __VA_ARGS__)
size_t clack_w_fwrite(const void *from, size_t size, size_t n, FILE *f);
size_t clack_w_fread(void *to, size_t size, size_t n, FILE *f);
int clack_w_fputs(const char *s, FILE *f);
int clack_w_fputc(int c, FILE *f);
int clack_w_fgetc(FILE *f);
#define fwrite clack_w_fwrite
#define fread clack_w_fread
#define fputs clack_w_fputs
#define fputc clack_w_fputc
#define fgetc clack_w_fgetc
#define putchar(c) clack_w_fputc(c, stdout)
#define puts(s) (clack_w_fputs(s, stdout), clack_w_fputc('\n', stdout))
FILE *fopen(const char *path, const char *how);
FILE *fdopen(int fd, const char *how);
int fclose(FILE *f);
int fflush(FILE *f);
int feof(FILE *f);
int ferror(FILE *f);
void clearerr(FILE *f);
int fileno(FILE *f);

/* ---- numbers ---- */
#define NAN __builtin_nanf("")
#define INFINITY __builtin_inff()
#define HUGE_VAL __builtin_inf()
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
#define isfinite(x) __builtin_isfinite(x)
#define signbit(x) __builtin_signbit(x)
#define M_PI 3.14159265358979323846
#define FLT_EVAL_METHOD 0
#define DBL_MAX __DBL_MAX__
#define DBL_MIN __DBL_MIN__
#define DBL_EPSILON __DBL_EPSILON__
#define FLT_MAX __FLT_MAX__
#define FLT_MIN __FLT_MIN__
#define FLT_EPSILON __FLT_EPSILON__
#define CLACK_W_1(n) double n(double); float n##f(float);
#define CLACK_W_2(n) double n(double, double); float n##f(float, float);
CLACK_W_1(sin) CLACK_W_1(cos) CLACK_W_1(tan) CLACK_W_1(asin) CLACK_W_1(acos) CLACK_W_1(atan) CLACK_W_1(sinh) CLACK_W_1(cosh) CLACK_W_1(tanh)
CLACK_W_1(exp) CLACK_W_1(exp2) CLACK_W_1(expm1) CLACK_W_1(log) CLACK_W_1(log2) CLACK_W_1(log10) CLACK_W_1(log1p) CLACK_W_1(erf) CLACK_W_1(erfc)
CLACK_W_1(sqrt) CLACK_W_1(cbrt) CLACK_W_1(floor) CLACK_W_1(ceil) CLACK_W_1(round) CLACK_W_1(trunc) CLACK_W_1(fabs) CLACK_W_1(rint) CLACK_W_1(nearbyint)
CLACK_W_2(nextafter) CLACK_W_2(atan2) CLACK_W_2(pow) CLACK_W_2(hypot) CLACK_W_2(copysign) CLACK_W_2(fmin) CLACK_W_2(fmax) CLACK_W_2(fmod)
static inline long lroundf(float x) { return (long)roundf(x); }
double fma(double, double, double); float fmaf(float, float, float); double ldexp(double, int); float ldexpf(float, int); double frexp(double, int *);

/* ---- the system: files, clocks and the like, by WASI; an error where there is none ---- */
typedef int64_t off_t, time_t, blkcnt_t; typedef uint32_t mode_t, uid_t, gid_t, blksize_t; typedef int pid_t; typedef uint64_t dev_t, ino_t, nlink_t; typedef int clockid_t;
struct timespec { time_t tv_sec; long tv_nsec; };
struct timeval { time_t tv_sec; long tv_usec; };
struct stat { dev_t st_dev, st_rdev; ino_t st_ino; nlink_t st_nlink; mode_t st_mode; uid_t st_uid; gid_t st_gid; off_t st_size; blkcnt_t st_blocks; blksize_t st_blksize; struct timespec st_atim, st_mtim, st_ctim; };
enum { CLOCK_REALTIME, CLOCK_MONOTONIC };
#define UTIME_OMIT 1073741822L
int clock_gettime(clockid_t which, struct timespec *t);
extern int64_t clack_w_ahead;  /* what the clock that never goes back is ahead of that of the host */
void clack_w_test_begins(const char *id);
int nanosleep(const struct timespec *t, struct timespec *left);
time_t time(time_t *t);
enum { O_RDONLY = 0, O_WRONLY = 1, O_RDWR = 2, O_ACCMODE = 3, O_CREAT = 0100, O_EXCL = 0200, O_TRUNC = 01000, O_APPEND = 02000, O_NONBLOCK = 04000, O_SYNC = 010000, O_DIRECTORY = 0200000, O_NOFOLLOW = 0400000, O_CLOEXEC = 02000000 };
enum { SEEK_SET, SEEK_CUR, SEEK_END };
enum { S_IFMT = 0170000, S_IFIFO = 0010000, S_IFCHR = 0020000, S_IFDIR = 0040000, S_IFBLK = 0060000, S_IFREG = 0100000, S_IFLNK = 0120000, S_IFSOCK = 0140000 };
#define S_ISREG(m) (((m) & S_IFMT) == S_IFREG)
#define S_ISDIR(m) (((m) & S_IFMT) == S_IFDIR)
#define S_ISLNK(m) (((m) & S_IFMT) == S_IFLNK)
#define S_ISFIFO(m) (((m) & S_IFMT) == S_IFIFO)
#define S_ISSOCK(m) (((m) & S_IFMT) == S_IFSOCK)
enum { STDIN_FILENO, STDOUT_FILENO, STDERR_FILENO, AT_FDCWD = -100, AT_SYMLINK_NOFOLLOW = 0x100, AT_REMOVEDIR = 0x200 };
int open(const char *path, int flags, ...);
int openat(int dir, const char *path, int flags, ...);
int close(int fd);
ssize_t read(int fd, void *to, size_t n);
ssize_t write(int fd, const void *from, size_t n);
ssize_t pread(int fd, void *to, size_t n, off_t at);
ssize_t pwrite(int fd, const void *from, size_t n, off_t at);
off_t lseek(int fd, off_t by, int from);
int fsync(int fd);
int fdatasync(int fd);
int ftruncate(int fd, off_t n);
int stat(const char *path, struct stat *st);
int lstat(const char *path, struct stat *st);
int fstat(int fd, struct stat *st);
int fstatat(int dir, const char *path, struct stat *st, int how);
int futimens(int fd, const struct timespec t[2]);
int mkdir(const char *path, mode_t mode);
int rmdir(const char *path);
int unlink(const char *path);
int unlinkat(int dir, const char *path, int how);
int rename(const char *from, const char *to);
int linkat(int a, const char *from, int b, const char *to, int how);
int symlink(const char *to, const char *path);
ssize_t readlink(const char *path, char *to, size_t n);
char *realpath(const char *path, char *to);
char *getcwd(char *to, size_t n);
int chdir(const char *path);
int isatty(int fd);
int mkostemp(char *path, int flags);
ssize_t getrandom(void *to, size_t n, unsigned how);
struct dirent { ino_t d_ino; unsigned char d_type; char d_name[256]; };
typedef struct ClackDir DIR;
enum { DT_UNKNOWN = 0, DT_FIFO = 1, DT_CHR = 2, DT_DIR = 4, DT_BLK = 6, DT_REG = 8, DT_LNK = 10, DT_SOCK = 12 };
#define DTTOIF(t) ((t) << 12)
DIR *opendir(const char *path);
DIR *fdopendir(int fd);
struct dirent *readdir(DIR *d);
void rewinddir(DIR *d);
int closedir(DIR *d);
int sched_yield(void);
struct lconv { char *decimal_point; };
static inline struct lconv *localeconv(void) { static struct lconv point = {(char *)"."}; return &point; }

/* ---- one thread ----
 * A lock is taken at once or never: who has it is this very thread. So waiting for one that is held, or for a signal, ends the program and
 * says so; a program that starts a thread is refused by the compiler. */
typedef struct { int held, again, by; } pthread_mutex_t; typedef struct { int readers, writer; } pthread_rwlock_t; typedef char pthread_cond_t; typedef char pthread_condattr_t; typedef char pthread_attr_t;
typedef int pthread_mutexattr_t; typedef int pthread_once_t; typedef int pthread_t; typedef int pthread_key_t;
#define PTHREAD_MUTEX_INITIALIZER {0, 0}
#define PTHREAD_RWLOCK_INITIALIZER {0, 0}
#define PTHREAD_COND_INITIALIZER 0
#define PTHREAD_ONCE_INIT 0
enum { PTHREAD_MUTEX_NORMAL, PTHREAD_MUTEX_RECURSIVE, PTHREAD_MUTEX_ERRORCHECK, PTHREAD_CREATE_DETACHED = 1, PTHREAD_CREATE_JOINABLE = 0, PTHREAD_STACK_MIN = 16384 };
/* A module has one thread. A thread that the program starts waits in a line; it runs, to its end, when somebody waits for something, sleeps or
 * yields. So a program works whose threads need not go on side by side. When nobody is in the line any more, it would wait for ever, and says so.
 * What each thread has of its own is all in one section, which clack_wasm.c puts away meanwhile; it starts as zeros. */
#define _Thread_local __attribute__((section("clack_own")))
extern _Thread_local void *clack_w_values[8];
extern int clack_w_self;
bool clack_w_others(void);            /* lets the next one in the line run; false when there is none */
bool clack_w_queued(void);            /* there is one that has not started */
void clack_w_wait(void);              /* the same, and it ends the program when there is none */
typedef struct ClackWasmUntil { int64_t until; struct ClackWasmUntil *up; } ClackWasmUntil;
extern ClackWasmUntil *clack_w_limits;    /* when those want to go on that wait now, which are the threads under this one */
_Noreturn void clack_w_side_by_side(void);
void clack_w_in_time(int64_t until);  /* ends the program when one of them would have to go on before that */
_Noreturn void clack_w_panicked(const char *message);
static inline int pthread_mutexattr_init(pthread_mutexattr_t *a) { *a = 0; return 0; }
static inline int pthread_mutexattr_settype(pthread_mutexattr_t *a, int type) { *a = type; return 0; }
static inline int pthread_mutexattr_destroy(pthread_mutexattr_t *a) { (void)a; return 0; }
static inline int pthread_mutex_init(pthread_mutex_t *m, const pthread_mutexattr_t *a) { m->held = 0; m->again = a ? *a : 0; return 0; }
static inline int pthread_mutex_destroy(pthread_mutex_t *m) { (void)m; return 0; }
static inline int pthread_mutex_trylock(pthread_mutex_t *m) { if (m->held && (m->again != PTHREAD_MUTEX_RECURSIVE || m->by != clack_w_self)) return EBUSY; ++m->held; m->by = clack_w_self; return 0; }
static inline int pthread_mutex_lock(pthread_mutex_t *m) { while (pthread_mutex_trylock(m)) { if (m->again == PTHREAD_MUTEX_ERRORCHECK && m->by == clack_w_self) return EDEADLK; clack_w_wait(); } return 0; }
static inline int pthread_mutex_unlock(pthread_mutex_t *m) { if (!m->held) return EPERM; --m->held; return 0; }
static inline int pthread_rwlock_init(pthread_rwlock_t *l, const void *a) { (void)a; l->readers = l->writer = 0; return 0; }
static inline int pthread_rwlock_destroy(pthread_rwlock_t *l) { (void)l; return 0; }
static inline int pthread_rwlock_tryrdlock(pthread_rwlock_t *l) { if (l->writer) return EBUSY; ++l->readers; return 0; }
static inline int pthread_rwlock_trywrlock(pthread_rwlock_t *l) { if (l->writer || l->readers) return EBUSY; l->writer = 1; return 0; }
static inline int pthread_rwlock_rdlock(pthread_rwlock_t *l) { while (pthread_rwlock_tryrdlock(l)) clack_w_wait(); return 0; }
static inline int pthread_rwlock_wrlock(pthread_rwlock_t *l) { while (pthread_rwlock_trywrlock(l)) clack_w_wait(); return 0; }
static inline int pthread_rwlock_unlock(pthread_rwlock_t *l) { if (l->writer) l->writer = 0; else --l->readers; return 0; }
static inline int pthread_condattr_init(pthread_condattr_t *a) { *a = 0; return 0; }
static inline int pthread_condattr_setclock(pthread_condattr_t *a, clockid_t c) { (void)a; (void)c; return 0; }
static inline int pthread_condattr_destroy(pthread_condattr_t *a) { (void)a; return 0; }
static inline int pthread_cond_init(pthread_cond_t *c, const pthread_condattr_t *a) { (void)a; *c = 0; return 0; }
static inline int pthread_cond_destroy(pthread_cond_t *c) { (void)c; return 0; }
static inline int pthread_cond_signal(pthread_cond_t *c) { (void)c; return 0; }
static inline int pthread_cond_broadcast(pthread_cond_t *c) { (void)c; return 0; }
static inline int pthread_cond_wait(pthread_cond_t *c, pthread_mutex_t *m) { (void)c; pthread_mutex_unlock(m); clack_w_wait(); return pthread_mutex_lock(m); }
int pthread_cond_timedwait(pthread_cond_t *c, pthread_mutex_t *m, const struct timespec *until);
int clack_w_timedwait(pthread_cond_t *c, pthread_mutex_t *m, const struct timespec *until);
static inline int pthread_once(pthread_once_t *o, void (*f)(void)) { if (!*o) { *o = 1; f(); } return 0; }
int pthread_key_create(pthread_key_t *k, void (*end)(void *));
#define pthread_getspecific(k) (clack_w_values[k])
#define pthread_setspecific(k, v) (clack_w_values[k] = (void *)(v), 0)
static inline pthread_t pthread_self(void) { return clack_w_self; }
static inline int pthread_equal(pthread_t a, pthread_t b) { return a == b; }
static inline int pthread_setname_np(pthread_t t, const char *n) { (void)t; (void)n; return 0; }
static inline int pthread_attr_init(pthread_attr_t *a) { *a = 0; return 0; }
static inline int pthread_attr_setdetachstate(pthread_attr_t *a, int s) { *a = (pthread_attr_t)(s == PTHREAD_CREATE_DETACHED); return 0; }
static inline int pthread_attr_setstacksize(pthread_attr_t *a, size_t n) { (void)a; (void)n; return 0; }
static inline int pthread_attr_destroy(pthread_attr_t *a) { (void)a; return 0; }
typedef int jmp_buf[1];
#define _setjmp(b) ((void)(b), 0)
#define setjmp(b) ((void)(b), 0)
#define _longjmp(b, n) clack_w_panicked(message)  /* in clack_thread.c, where a task ends */
#define longjmp(b, n) abort()

/* ---- what WebAssembly has not: the runtime names it, and a program that comes to it is refused by the compiler (compiler/wasm.c) ---- */
#define CLACK_W_NONE(ret, name, args) static inline ret name args { errno = ENOSYS; return (ret)-1; }
typedef uint64_t sigset_t; typedef void (*sighandler_t)(int);
struct sigaction { sighandler_t sa_handler; sigset_t sa_mask; int sa_flags; };
#define SIG_DFL ((sighandler_t)0)
#define SIG_IGN ((sighandler_t)1)
enum { SIGHUP = 1, SIGINT, SIGQUIT, SIGILL, SIGTRAP, SIGABRT, SIGBUS, SIGFPE, SIGKILL, SIGUSR1, SIGSEGV, SIGUSR2, SIGPIPE, SIGALRM, SIGTERM, SIGCHLD = 17, SIGCONT, SIGSTOP, SIGTSTP, SIGTTIN, SIGTTOU,
    SIGXCPU = 24, SIGXFSZ, SIGWINCH = 28, SIGSYS = 31, NSIG = 65, SIG_BLOCK = 0, SIG_UNBLOCK, SIG_SETMASK, SA_RESTART = 0x10000000 };
static inline int sigaction(int s, const struct sigaction *how, struct sigaction *was) { (void)s; (void)how; if (was) *was = (struct sigaction){SIG_IGN, 0, 0}; return 0; }
static inline sighandler_t signal(int s, sighandler_t f) { (void)s; (void)f; return SIG_DFL; }
static inline int raise(int s) { (void)s; abort(); }
static inline int sigemptyset(sigset_t *s) { *s = 0; return 0; }
static inline int sigfillset(sigset_t *s) { *s = UINT64_MAX; return 0; }
static inline int sigaddset(sigset_t *s, int n) { *s |= 1ull << n; return 0; }
static inline int sigprocmask(int how, const sigset_t *s, sigset_t *was) { (void)how; (void)s; if (was) *was = 0; return 0; }
#define pthread_sigmask sigprocmask
#define WIFEXITED(s) (((s) & 0x7f) == 0)
#define WEXITSTATUS(s) (((s) & 0xff00) >> 8)
#define WTERMSIG(s) ((s) & 0x7f)
#define WIFSIGNALED(s) (((s) & 0x7f) && ((s) & 0x7f) != 0x7f)
enum { WNOHANG = 1, WUNTRACED = 2, F_DUPFD = 0, F_GETFD, F_SETFD, F_GETFL, F_SETFL, F_DUPFD_CLOEXEC = 1030, FD_CLOEXEC = 1, LOCK_SH = 1, LOCK_EX = 2, LOCK_NB = 4, LOCK_UN = 8, _SC_NPROCESSORS_ONLN = 84, _SC_OPEN_MAX = 4, _SC_PAGESIZE = 30 };
int fcntl(int fd, int what, ...);
static inline long sysconf(int what) { return what == _SC_NPROCESSORS_ONLN ? 1 : -1; }
static inline pid_t getpid(void) { return 1; }
static inline pid_t getppid(void) { return 0; }
static inline uid_t getuid(void) { return 0; }
CLACK_W_NONE(pid_t, fork, (void)) CLACK_W_NONE(int, execvp, (const char *f, char *const a[])) CLACK_W_NONE(int, execv, (const char *f, char *const a[]))
CLACK_W_NONE(int, execl, (const char *f, const char *a, ...)) CLACK_W_NONE(pid_t, waitpid, (pid_t p, int *s, int how)) CLACK_W_NONE(int, kill, (pid_t p, int s))
CLACK_W_NONE(int, pipe, (int fd[2])) CLACK_W_NONE(int, pipe2, (int fd[2], int how)) CLACK_W_NONE(int, dup2, (int a, int b)) CLACK_W_NONE(int, setpgid, (pid_t a, pid_t b)) CLACK_W_NONE(pid_t, getpgid, (pid_t a))
CLACK_W_NONE(int, setuid, (uid_t u)) CLACK_W_NONE(int, setgid, (gid_t g)) CLACK_W_NONE(int, setgroups, (size_t n, const gid_t *g)) CLACK_W_NONE(int, flock, (int fd, int how))
CLACK_W_NONE(int, chmod, (const char *p, mode_t m)) CLACK_W_NONE(int, fchmod, (int fd, mode_t m)) CLACK_W_NONE(int, chown, (const char *p, uid_t u, gid_t g)) CLACK_W_NONE(int, lchown, (const char *p, uid_t u, gid_t g))
int pthread_create(pthread_t *t, const pthread_attr_t *a, void *(*f)(void *), void *of);
int pthread_join(pthread_t t, void **r);
int pthread_detach(pthread_t t);
struct pollfd { int fd; short events, revents; };
enum { POLLIN = 1, POLLPRI = 2, POLLOUT = 4, POLLERR = 8, POLLHUP = 16, POLLNVAL = 32 };
int poll(struct pollfd *p, size_t n, int ms);
struct passwd { char *pw_name, *pw_dir; uid_t pw_uid; gid_t pw_gid; };
static inline int getpwuid_r(uid_t u, struct passwd *p, char *b, size_t n, struct passwd **out) { (void)u; (void)p; (void)b; (void)n; *out = NULL; return ENOSYS; }
typedef unsigned tcflag_t; typedef unsigned char cc_t;
struct termios { tcflag_t c_iflag, c_oflag, c_cflag, c_lflag; cc_t c_cc[32]; };
struct winsize { unsigned short ws_row, ws_col, ws_xpixel, ws_ypixel; };
enum { BRKINT = 2, ICRNL = 0400, INPCK = 020, ISTRIP = 040, IXON = 02000, CS8 = 060, ECHO = 010, ICANON = 2, IEXTEN = 0100000, ISIG = 1, VTIME = 5, VMIN = 6, TCSAFLUSH = 2, TIOCGWINSZ = 0x5413 };
CLACK_W_NONE(int, tcgetattr, (int fd, struct termios *t)) CLACK_W_NONE(int, tcsetattr, (int fd, int how, const struct termios *t)) CLACK_W_NONE(int, ioctl, (int fd, unsigned long what, ...))
#define PIPE_BUF 4096
typedef long suseconds_t;
CLACK_W_NONE(int, getpeereid, (int fd, uid_t *u, gid_t *g))
typedef unsigned socklen_t; typedef unsigned short sa_family_t, in_port_t; typedef uint32_t in_addr_t;
struct in_addr { in_addr_t s_addr; }; struct in6_addr { uint8_t s6_addr[16]; };
struct sockaddr { sa_family_t sa_family; char sa_data[14]; };
struct sockaddr_in { sa_family_t sin_family; in_port_t sin_port; struct in_addr sin_addr; char sin_zero[8]; };
struct sockaddr_in6 { sa_family_t sin6_family; in_port_t sin6_port; uint32_t sin6_flowinfo; struct in6_addr sin6_addr; uint32_t sin6_scope_id; };
struct sockaddr_un { sa_family_t sun_family; char sun_path[108]; };
struct sockaddr_storage { sa_family_t ss_family; char ss_rest[126]; };
struct addrinfo { int ai_flags, ai_family, ai_socktype, ai_protocol; socklen_t ai_addrlen; struct sockaddr *ai_addr; char *ai_canonname; struct addrinfo *ai_next; };
struct linger { int l_onoff, l_linger; };
struct ucred { pid_t pid; uid_t uid; gid_t gid; };
enum { AF_UNSPEC = 0, AF_UNIX = 1, AF_INET = 2, AF_INET6 = 10, SOCK_STREAM = 1, SOCK_DGRAM = 2, SOCK_CLOEXEC = 02000000, SOCK_NONBLOCK = 04000, SOL_SOCKET = 1, SO_REUSEADDR = 2, SO_ERROR = 4, SO_BROADCAST = 6, SO_KEEPALIVE = 9, SO_LINGER = 13,
    SO_REUSEPORT = 15, SO_PEERCRED = 17, SO_RCVTIMEO = 20, SO_SNDTIMEO = 21, SOMAXCONN = 128, IPPROTO_IP = 0, IPPROTO_TCP = 6, IPPROTO_UDP = 17, IPPROTO_IPV6 = 41, TCP_NODELAY = 1, IPV6_V6ONLY = 26, IP_TTL = 2, SHUT_RD = 0, SHUT_WR, SHUT_RDWR,
    MSG_PEEK = 2, MSG_DONTWAIT = 0x40, MSG_NOSIGNAL = 0x4000, AI_PASSIVE = 1, AI_CANONNAME = 2, AI_NUMERICHOST = 4, AI_ADDRCONFIG = 0x20, AI_NUMERICSERV = 0x400, EAI_NONAME = -2, EAI_AGAIN = -3, EAI_SYSTEM = -11, NI_MAXHOST = 1025 };
#define htons __builtin_bswap16
#define ntohs __builtin_bswap16
#define htonl __builtin_bswap32
#define ntohl __builtin_bswap32
CLACK_W_NONE(int, socket, (int d, int t, int p)) CLACK_W_NONE(int, socketpair, (int d, int t, int p, int fd[2])) CLACK_W_NONE(int, bind, (int fd, const struct sockaddr *a, socklen_t n))
CLACK_W_NONE(int, listen, (int fd, int n)) CLACK_W_NONE(int, connect, (int fd, const struct sockaddr *a, socklen_t n)) CLACK_W_NONE(int, accept, (int fd, struct sockaddr *a, socklen_t *n))
CLACK_W_NONE(int, accept4, (int fd, struct sockaddr *a, socklen_t *n, int how)) CLACK_W_NONE(ssize_t, send, (int fd, const void *b, size_t n, int how)) CLACK_W_NONE(ssize_t, recv, (int fd, void *b, size_t n, int how))
CLACK_W_NONE(ssize_t, sendto, (int fd, const void *b, size_t n, int how, const struct sockaddr *a, socklen_t l)) CLACK_W_NONE(ssize_t, recvfrom, (int fd, void *b, size_t n, int how, struct sockaddr *a, socklen_t *l))
CLACK_W_NONE(int, shutdown, (int fd, int how)) CLACK_W_NONE(int, getsockopt, (int fd, int l, int o, void *v, socklen_t *n)) CLACK_W_NONE(int, setsockopt, (int fd, int l, int o, const void *v, socklen_t n))
CLACK_W_NONE(int, getsockname, (int fd, struct sockaddr *a, socklen_t *n)) CLACK_W_NONE(int, getpeername, (int fd, struct sockaddr *a, socklen_t *n)) CLACK_W_NONE(int, getaddrinfo, (const char *h, const char *s, const struct addrinfo *how, struct addrinfo **out))
static inline void freeaddrinfo(struct addrinfo *a) { (void)a; }
static inline const char *gai_strerror(int e) { (void)e; return "no network in WebAssembly"; }
enum { PROT_READ = 1, PROT_WRITE = 2, MAP_SHARED = 1, MAP_PRIVATE = 2, MADV_NORMAL = 0, MADV_RANDOM, MADV_SEQUENTIAL, MADV_WILLNEED, MADV_DONTNEED };
#define MAP_FAILED ((void *)-1)
static inline void *mmap(void *at, size_t n, int prot, int how, int fd, off_t from) { (void)at; (void)n; (void)prot; (void)how; (void)fd; (void)from; errno = ENOSYS; return MAP_FAILED; }
CLACK_W_NONE(int, munmap, (void *p, size_t n)) CLACK_W_NONE(int, madvise, (void *p, size_t n, int how)) CLACK_W_NONE(int, mlock, (const void *p, size_t n)) CLACK_W_NONE(int, shm_open, (const char *n, int f, mode_t m)) CLACK_W_NONE(int, shm_unlink, (const char *n))
#define posix_madvise madvise
#define syscall(...) (-1)
#define SYS_gettid 178
#endif
