#define _GNU_SOURCE
#define _DARWIN_C_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include "clack_rt.h"

extern char **environ;

static ClackString fail(const char *what) {
    return clack_str_fmt("%s: %s", what, strerror(errno));
}

static int64_t now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* When the time is up; negative is never. */
static int64_t deadline_of(int64_t timeout_ms) {
    return timeout_ms < 0 ? -1 : now_ms() + (timeout_ms > INT64_MAX / 4 ? INT64_MAX / 4 : timeout_ms);
}

/* 1 ready, 0 time is up, -1 error. */
static int wait_for(int fd, short events, int64_t deadline) {
    for (;;) {
        int64_t left = deadline < 0 ? -1 : deadline - now_ms();
        if (deadline >= 0 && left < 0) left = 0;
        struct pollfd p = {fd, events, 0};
        int n = poll(&p, 1, left > INT_MAX ? INT_MAX : (int)left);
        if (n > 0) {
            if (!(p.revents & POLLNVAL)) return 1;
            errno = EBADF;
            return -1;
        }
        if (n < 0 && errno != EINTR) return -1;
        if (!n && left <= INT_MAX) return 0;
    }
}

/* The descriptor itself or a copy above 2: when this program was started without standard streams, a new descriptor
 * would take their place, and dup2 in the child would overwrite it or leave it close-on-exec. */
static int above(int fd) {
    if (fd < 0 || fd > 2) return fd;
    int copy = fcntl(fd, F_DUPFD_CLOEXEC, 3), e = errno;
    close(fd);
    errno = e;
    return copy;
}

/* One more than the highest open descriptor, and some for those that other threads open meanwhile. */
static int past_open(void) {
    struct rlimit limit;
    int top = 65536;
    if (!getrlimit(RLIMIT_NOFILE, &limit) && limit.rlim_cur < (rlim_t)top) top = (int)limit.rlim_cur;
    DIR *d = opendir("/dev/fd");
    if (!d) return top;
    int high = 0;
    for (struct dirent *e; (e = readdir(d));) if (atoi(e->d_name) > high) high = atoi(e->d_name);
    closedir(d);
    return high ? high + 256 : top;
}

static bool has_zero(const ClackVec *v) {
    const ClackString *s = (const ClackString *)v->data;
    for (size_t i = 0; i < v->len; ++i) if (s[i].len && memchr(s[i].data, 0, s[i].len)) return true;
    return false;
}

static bool good_size(int64_t rows, int64_t cols) { return rows >= 0 && rows <= 65535 && cols >= 0 && cols <= 65535; }

static bool same_key(const char *entry, const char *key, size_t n) {
    return !strncmp(entry, key, n) && entry[n] == '=';
}

/* Inherited environment (unless cleared) without the removed and the replaced names, then the new ones. */
static char **make_env(const ClackVec *set, const ClackVec *remove, bool clear) {
    const ClackString *s = (const ClackString *)set->data, *r = (const ClackString *)remove->data;
    size_t have = 0;
    while (!clear && environ[have]) ++have;
    char **out = calloc(have + set->len + 1, sizeof *out);
    if (!out) return NULL;
    size_t n = 0;
    for (size_t i = 0; i < have; ++i) {
        const char *eq = strchr(environ[i], '=');
        size_t len = eq ? (size_t)(eq - environ[i]) : strlen(environ[i]);
        bool drop = false;
        for (size_t k = 0; k < remove->len && !drop; ++k)
            drop = r[k].len == len && !memcmp(r[k].data, environ[i], len);
        for (size_t k = 0; k < set->len && !drop; ++k)
            drop = s[k].len > len && same_key(s[k].data, environ[i], len);
        if (!drop) out[n++] = environ[i];
    }
    for (size_t i = 0; i < set->len; ++i) {
        const char *eq = strchr(s[i].data, '=');
        bool later = false;
        for (size_t k = i + 1; eq && k < set->len; ++k)
            later |= same_key(s[k].data, s[i].data, (size_t)(eq - s[i].data));
        if (!later) out[n++] = s[i].data;
    }
    return out;
}

/* The path to run, found before fork: the child may only make simple system calls. */
static char *find_program(const char *program, char **env, const char *cwd) {
    if (strchr(program, '/')) return strdup(program);
    const char *path = "/usr/bin:/bin";
    for (char **e = env; *e; ++e) if (same_key(*e, "PATH", 4)) path = *e + 5;
    size_t plen = strlen(program);
    for (const char *p = path;;) {
        size_t n = strcspn(p, ":");
        char *full = malloc(n + plen + 3);
        if (!full) return NULL;
        memcpy(full, n ? p : ".", n ? n : 1);
        size_t at = n ? n : 1;
        full[at++] = '/';
        memcpy(full + at, program, plen + 1);
        struct stat st;
        char *probe = full;
        if (full[0] != '/' && *cwd) {
            probe = malloc(strlen(cwd) + strlen(full) + 2);
            if (!probe) { free(full); return NULL; }
            strcpy(probe, cwd); strcat(probe, "/"); strcat(probe, full);
        }
        bool ok = !stat(probe, &st) && S_ISREG(st.st_mode) && !access(probe, X_OK);
        if (probe != full) free(probe);
        if (ok) return full;
        free(full);
        if (!p[n]) break;
        p += n + 1;
    }
    errno = ENOENT;
    return NULL;
}

/* out receives the master descriptor and the process id. Returns "" or what went wrong. */
ClackString clk_pty_spawn(const ClackString *program, const ClackVec *args, const ClackVec *set,
                          const ClackVec *remove, bool clear, const ClackString *cwd,
                          int64_t rows, int64_t cols, ClackVec *out) {
    const ClackString *a = (const ClackString *)args->data;
    const char *dir = cwd->len ? cwd->data : "";
    if (!program->len || memchr(program->data, 0, program->len)) return clack_str_from_cstr("no program");
    if (has_zero(args) || has_zero(set) || has_zero(remove) || (cwd->len && memchr(cwd->data, 0, cwd->len)))
        return clack_str_from_cstr("an argument, a variable or the folder has a zero byte");
    if (!good_size(rows, cols)) return clack_str_from_cstr("the size must be 0 to 65535 rows and columns");
    char **argv = calloc(args->len + 2, sizeof *argv);
    char **env = make_env(set, remove, clear);
    if (!argv || !env) { free(argv); free(env); return clack_str_from_cstr("out of memory"); }
    argv[0] = program->data;
    for (size_t i = 0; i < args->len; ++i) argv[i + 1] = a[i].len ? a[i].data : "";
    char *path = find_program(program->data, env, dir);
    ClackString error = clack_str_new();
    int master = -1, slave = -1, report[2] = {-1, -1};
    char name[128];
    if (!path) { error = clack_str_fmt("cannot find program '%s'", program->data); goto done; }
    /* Non-blocking, so that no read or write can outlast its time limit when two threads use the terminal. */
    master = above(posix_openpt(O_RDWR | O_NOCTTY | O_CLOEXEC | O_NONBLOCK));
    if (master < 0 || grantpt(master) || unlockpt(master) ||
        ptsname_r(master, name, sizeof name)) { error = fail("cannot open a terminal"); goto done; }
    slave = above(open(name, O_RDWR | O_NOCTTY | O_CLOEXEC));
    if (slave < 0) { error = fail("cannot open the terminal"); goto done; }
    struct winsize size = {(unsigned short)rows, (unsigned short)cols, 0, 0};
    if (ioctl(slave, TIOCSWINSZ, &size)) { error = fail("cannot set the size"); goto done; }
    if (pipe(report)) { error = fail("cannot make a pipe"); goto done; }
    for (int i = 0; i < 2; ++i) report[i] = above(report[i]);
    if (report[0] < 0 || report[1] < 0 || fcntl(report[0], F_SETFD, FD_CLOEXEC) || fcntl(report[1], F_SETFD, FD_CLOEXEC)) {
        error = fail("cannot make a pipe"); goto done;
    }
    int top = past_open();
    /* No signal may run a handler of this program in the child: they are blocked until the child has none. */
    sigset_t all, before;
    sigfillset(&all);
    pthread_sigmask(SIG_SETMASK, &all, &before);
    pid_t pid = fork();
    if (pid) {
        int e = errno;
        pthread_sigmask(SIG_SETMASK, &before, NULL);
        errno = e;
    }
    if (pid < 0) { error = fail("cannot fork"); goto done; }
    if (!pid) {
        for (int s = 1; s < NSIG; ++s) signal(s, SIG_DFL);
        sigset_t none;
        sigemptyset(&none);
        sigprocmask(SIG_SETMASK, &none, NULL);
        if (setsid() >= 0 && !ioctl(slave, TIOCSCTTY, 0) &&
            dup2(slave, 0) >= 0 && dup2(slave, 1) >= 0 && dup2(slave, 2) >= 0 &&
            (!*dir || !chdir(dir))) {
            for (int fd = 3; fd < top; ++fd) if (fd != report[1]) close(fd);
            execve(path, argv, env);
        }
        int e = errno;
        while (write(report[1], &e, sizeof e) < 0 && errno == EINTR) {}
        _exit(127);
    }
    close(report[1]);
    report[1] = -1;
    int code = 0;
    ssize_t n;
    do { n = read(report[0], &code, sizeof code); } while (n < 0 && errno == EINTR);
    if (n > 0) {
        while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {}
        error = clack_str_fmt("cannot run '%s' in '%s': %s", program->data, *dir ? dir : ".", strerror(code));
    } else {
        int64_t fd = master, child = pid;
        clack_vec_push_raw(out, &fd);
        clack_vec_push_raw(out, &child);
        master = -1;
    }
done:
    if (master >= 0) close(master);
    if (slave >= 0) close(slave);
    if (report[0] >= 0) close(report[0]);
    if (report[1] >= 0) close(report[1]);
    free(path);
    free(argv);
    free(env);
    return error;
}

/* Bytes read, 0 when the other side is gone, -1 on timeout, -2 - errno on error. */
int64_t clk_pty_read(int64_t fd, int64_t max, int64_t timeout_ms, ClackVec *out) {
    if (max < 1) max = 1;
    if (max > 1 << 20) max = 1 << 20;
    int64_t deadline = deadline_of(timeout_ms);
    if (fd < 0) return -2 - EBADF;
    for (;;) {
        int ready = wait_for((int)fd, POLLIN, deadline);
        if (ready <= 0) return ready ? -2 - errno : -1;
        clack_vec_reserve(out, (size_t)max);
        ssize_t n = read((int)fd, out->data + out->len, (size_t)max);
        if (n >= 0) { out->len += (size_t)n; return n; }
        if (errno == EIO) return 0;
        if (errno != EINTR && errno != EAGAIN) return -2 - errno;
    }
}

/* Bytes the terminal took, all of them unless the time was up; -2 - errno on error. */
int64_t clk_pty_write(int64_t fd, const ClackVec *data, int64_t timeout_ms) {
    int64_t deadline = deadline_of(timeout_ms);
    size_t done = 0;
    if (fd < 0) return -2 - EBADF;
    while (done < data->len) {
        int ready = wait_for((int)fd, POLLOUT, deadline);
        if (ready < 0) return -2 - errno;
        if (!ready) break;
        ssize_t n = write((int)fd, data->data + done, data->len - done);
        if (n > 0) done += (size_t)n;
        else if (!n) return -2 - EIO;
        else if (errno != EINTR && errno != EAGAIN) return -2 - errno;
    }
    return (int64_t)done;
}

ClackString clk_pty_reason(int64_t n) { return clack_str_from_cstr(strerror((int)(-2 - n))); }

bool clk_pty_resize(int64_t fd, int64_t rows, int64_t cols) {
    struct winsize size = {(unsigned short)rows, (unsigned short)cols, 0, 0};
    return good_size(rows, cols) && !ioctl((int)fd, TIOCSWINSZ, &size);
}

/* rows * 65536 + cols, or -1. */
int64_t clk_pty_size(int64_t fd) {
    struct winsize size;
    return ioctl((int)fd, TIOCGWINSZ, &size) ? -1 : (int64_t)size.ws_row * 65536 + size.ws_col;
}

/* -1 still running, 0..255 exit code, 256 + signal, -2 error. */
int64_t clk_pty_wait(int64_t pid, bool block) {
    int status;
    pid_t got;
    do { got = waitpid((pid_t)pid, &status, block ? 0 : WNOHANG); } while (got < 0 && errno == EINTR);
    if (!got) return -1;
    if (got < 0) return -2;
    return WIFSIGNALED(status) ? 256 + WTERMSIG(status) : WEXITSTATUS(status);
}

/* True when the program has ended. It is not reaped, so its number still belongs to it and to its group. */
bool clk_pty_ended(int64_t pid) {
    siginfo_t info;
    memset(&info, 0, sizeof info);
    return pid > 1 && !waitid(P_PID, (id_t)pid, &info, WEXITED | WNOHANG | WNOWAIT) && info.si_pid == (pid_t)pid;
}

bool clk_pty_signal(int64_t pid, int64_t sig) { return pid > 1 && !kill((pid_t)-pid, (int)sig); }
bool clk_pty_signal_one(int64_t pid, int64_t sig) { return pid > 1 && !kill((pid_t)pid, (int)sig); }
int64_t clk_pty_foreground(int64_t fd) { return tcgetpgrp((int)fd); }
void clk_pty_close(int64_t fd) { if (fd >= 0) close((int)fd); }
void clk_pty_pause(int64_t ms) {
    struct timespec t = {ms / 1000, (ms % 1000) * 1000000};
    nanosleep(&t, NULL);
}

/* Opens a master/slave pair with initial pixel dimensions; out receives [master, slave]. Returns 0 or -2 - errno. */
int64_t clk_pty_open(int64_t rows, int64_t cols, int64_t xpixel, int64_t ypixel, ClackVec *out) {
    if (!good_size(rows, cols) || !good_size(xpixel, ypixel)) return -2 - EINVAL;
    int master = -1, slave = -1;
    char name[128];
    master = above(posix_openpt(O_RDWR | O_NOCTTY | O_CLOEXEC | O_NONBLOCK));
    if (master < 0 || grantpt(master) || unlockpt(master) || ptsname_r(master, name, sizeof name)) {
        int e = errno;
        if (master >= 0) close(master);
        return -2 - (e ? e : EIO);
    }
    slave = above(open(name, O_RDWR | O_NOCTTY | O_CLOEXEC));
    if (slave < 0) {
        int e = errno;
        close(master);
        return -2 - (e ? e : EIO);
    }
    struct winsize size = {(unsigned short)rows, (unsigned short)cols, (unsigned short)xpixel, (unsigned short)ypixel};
    if (ioctl(slave, TIOCSWINSZ, &size)) {
        int e = errno;
        close(slave);
        close(master);
        return -2 - (e ? e : EIO);
    }
    int64_t m = master, s = slave;
    clack_vec_push_raw(out, &m);
    clack_vec_push_raw(out, &s);
    return 0;
}

/* Spawns a program on an existing slave descriptor without closing slave_fd in the parent.
 * out receives [pid] on success, or [-2 - errno] on error when an OS errno is known. */
ClackString clk_pty_spawn_on(int64_t slave_fd, const ClackString *program, const ClackString *arg0,
                             const ClackVec *args, const ClackVec *set, const ClackVec *remove,
                             bool clear, const ClackString *cwd, ClackVec *out) {
    const ClackString *a = (const ClackString *)args->data;
    const char *dir = cwd->len ? cwd->data : "";
    if (slave_fd < 0) { int64_t code = -2 - EBADF; clack_vec_push_raw(out, &code); return clack_str_from_cstr("terminal is closed"); }
    if (!program->len || memchr(program->data, 0, program->len)) {
        int64_t code = -2 - EINVAL; clack_vec_push_raw(out, &code);
        return clack_str_from_cstr("no program");
    }
    if ((arg0->len && memchr(arg0->data, 0, arg0->len)) || has_zero(args) || has_zero(set) ||
        has_zero(remove) || (cwd->len && memchr(cwd->data, 0, cwd->len))) {
        int64_t code = -2 - EINVAL; clack_vec_push_raw(out, &code);
        return clack_str_from_cstr("an argument, a variable or the folder has a zero byte");
    }
    char **argv = calloc(args->len + 2, sizeof *argv);
    char **env = make_env(set, remove, clear);
    if (!argv || !env) {
        free(argv); free(env);
        int64_t code = -2 - ENOMEM; clack_vec_push_raw(out, &code);
        return clack_str_from_cstr("out of memory");
    }
    argv[0] = arg0->len ? arg0->data : program->data;
    for (size_t i = 0; i < args->len; ++i) argv[i + 1] = a[i].len ? a[i].data : "";
    char *path = find_program(program->data, env, dir);
    ClackString error = clack_str_new();
    int report[2] = {-1, -1};
    int err_code = 0;
    if (!path) { err_code = errno ? errno : ENOENT; error = clack_str_fmt("cannot find program '%s'", program->data); goto done; }
    if (pipe(report)) { err_code = errno; error = fail("cannot make a pipe"); goto done; }
    for (int i = 0; i < 2; ++i) report[i] = above(report[i]);
    if (report[0] < 0 || report[1] < 0 || fcntl(report[0], F_SETFD, FD_CLOEXEC) || fcntl(report[1], F_SETFD, FD_CLOEXEC)) {
        err_code = errno; error = fail("cannot make a pipe"); goto done;
    }
    int top = past_open();
    sigset_t all, before;
    sigfillset(&all);
    pthread_sigmask(SIG_SETMASK, &all, &before);
    pid_t pid = fork();
    if (pid) {
        int e = errno;
        pthread_sigmask(SIG_SETMASK, &before, NULL);
        errno = e;
    }
    if (pid < 0) { err_code = errno; error = fail("cannot fork"); goto done; }
    if (!pid) {
        for (int s = 1; s < NSIG; ++s) signal(s, SIG_DFL);
        sigset_t none;
        sigemptyset(&none);
        sigprocmask(SIG_SETMASK, &none, NULL);
        if (setsid() >= 0 && !ioctl((int)slave_fd, TIOCSCTTY, 0) &&
            dup2((int)slave_fd, 0) >= 0 && dup2((int)slave_fd, 1) >= 0 && dup2((int)slave_fd, 2) >= 0 &&
            (!*dir || !chdir(dir))) {
            for (int fd = 3; fd < top; ++fd) if (fd != report[1]) close(fd);
            execve(path, argv, env);
        }
        int e = errno;
        while (write(report[1], &e, sizeof e) < 0 && errno == EINTR) {}
        _exit(127);
    }
    close(report[1]);
    report[1] = -1;
    int code = 0;
    ssize_t n;
    do { n = read(report[0], &code, sizeof code); } while (n < 0 && errno == EINTR);
    if (n > 0) {
        while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {}
        err_code = code;
        error = clack_str_fmt("cannot run '%s' in '%s': %s", program->data, *dir ? dir : ".", strerror(code));
    } else {
        int64_t child = pid;
        clack_vec_push_raw(out, &child);
    }
done:
    if (error.len && err_code) {
        int64_t neg = -2 - (int64_t)err_code;
        clack_vec_push_raw(out, &neg);
    }
    if (report[0] >= 0) close(report[0]);
    if (report[1] >= 0) close(report[1]);
    free(path);
    free(argv);
    free(env);
    return error;
}

int64_t clk_pty_resize_px(int64_t fd, int64_t rows, int64_t cols, int64_t xpixel, int64_t ypixel) {
    if (!good_size(rows, cols) || !good_size(xpixel, ypixel)) return -2 - EINVAL;
    if (fd < 0) return -2 - EBADF;
    struct winsize size = {(unsigned short)rows, (unsigned short)cols, (unsigned short)xpixel, (unsigned short)ypixel};
    return ioctl((int)fd, TIOCSWINSZ, &size) ? -2 - (int64_t)errno : 0;
}

int64_t clk_pty_size_px(int64_t fd, ClackVec *out) {
    if (fd < 0) return -2 - EBADF;
    struct winsize size;
    if (ioctl((int)fd, TIOCGWINSZ, &size)) return -2 - (int64_t)errno;
    int64_t vals[4] = {size.ws_row, size.ws_col, size.ws_xpixel, size.ws_ypixel};
    for (int i = 0; i < 4; ++i) clack_vec_push_raw(out, &vals[i]);
    return 0;
}

/* -1 still running, 0..255 exit code, 256 + signal, -2 - errno on error. */
int64_t clk_pty_wait_raw(int64_t pid, bool block) {
    int status;
    pid_t got;
    do { got = waitpid((pid_t)pid, &status, block ? 0 : WNOHANG); } while (got < 0 && errno == EINTR);
    if (!got) return -1;
    if (got < 0) return -2 - (int64_t)errno;
    return WIFSIGNALED(status) ? 256 + WTERMSIG(status) : WEXITSTATUS(status);
}
