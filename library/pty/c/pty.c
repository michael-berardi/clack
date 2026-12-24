#define _GNU_SOURCE
#define _DARWIN_C_SOURCE
#include <errno.h>
#include <fcntl.h>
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
    master = posix_openpt(O_RDWR | O_NOCTTY);
    if (master < 0 || fcntl(master, F_SETFD, FD_CLOEXEC) || grantpt(master) || unlockpt(master) ||
        ptsname_r(master, name, sizeof name)) { error = fail("cannot open a terminal"); goto done; }
    slave = open(name, O_RDWR | O_NOCTTY);
    if (slave < 0 || fcntl(slave, F_SETFD, FD_CLOEXEC)) { error = fail("cannot open the terminal"); goto done; }
    struct winsize size = {(unsigned short)rows, (unsigned short)cols, 0, 0};
    if (ioctl(slave, TIOCSWINSZ, &size)) { error = fail("cannot set the size"); goto done; }
    if (pipe(report) || fcntl(report[0], F_SETFD, FD_CLOEXEC) || fcntl(report[1], F_SETFD, FD_CLOEXEC)) {
        error = fail("cannot make a pipe"); goto done;
    }
    struct rlimit limit;
    int top = 65536;
    if (!getrlimit(RLIMIT_NOFILE, &limit) && limit.rlim_cur < (rlim_t)top) top = (int)limit.rlim_cur;
    pid_t pid = fork();
    if (pid < 0) { error = fail("cannot fork"); goto done; }
    if (!pid) {
        sigset_t none;
        sigemptyset(&none);
        sigprocmask(SIG_SETMASK, &none, NULL);
        for (int s = 1; s < NSIG; ++s) signal(s, SIG_DFL);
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

/* Bytes read, 0 when the other side is gone, -1 on timeout, -2 on error. */
int64_t clk_pty_read(int64_t fd, int64_t max, int64_t timeout_ms, ClackVec *out) {
    if (max < 1) max = 1;
    if (max > 1 << 20) max = 1 << 20;
    struct pollfd p = {(int)fd, POLLIN, 0};
    int ready;
    do { ready = poll(&p, 1, timeout_ms < 0 ? -1 : (int)timeout_ms); } while (ready < 0 && errno == EINTR);
    if (!ready) return -1;
    if (ready < 0 || (p.revents & POLLNVAL)) return -2;
    clack_vec_reserve(out, (size_t)max);
    ssize_t n;
    do { n = read((int)fd, out->data + out->len, (size_t)max); } while (n < 0 && errno == EINTR);
    if (n < 0) return errno == EIO ? 0 : -2;
    out->len += (size_t)n;
    return n;
}

ClackString clk_pty_write(int64_t fd, const ClackVec *data) {
    size_t done = 0;
    while (done < data->len) {
        ssize_t n = write((int)fd, data->data + done, data->len - done);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return fail("cannot write to the terminal");
        done += (size_t)n;
    }
    return clack_str_new();
}

bool clk_pty_resize(int64_t fd, int64_t rows, int64_t cols) {
    struct winsize size = {(unsigned short)rows, (unsigned short)cols, 0, 0};
    return !ioctl((int)fd, TIOCSWINSZ, &size);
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

bool clk_pty_signal(int64_t pid, int64_t sig) { return pid > 1 && !kill((pid_t)-pid, (int)sig); }
bool clk_pty_signal_one(int64_t pid, int64_t sig) { return pid > 1 && !kill((pid_t)pid, (int)sig); }
int64_t clk_pty_foreground(int64_t fd) { return tcgetpgrp((int)fd); }
void clk_pty_close(int64_t fd) { if (fd >= 0) close((int)fd); }
void clk_pty_pause(int64_t ms) {
    struct timespec t = {ms / 1000, (ms % 1000) * 1000000};
    nanosleep(&t, NULL);
}
