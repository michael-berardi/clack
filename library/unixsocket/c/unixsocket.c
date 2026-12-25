#define _GNU_SOURCE
#define _DARWIN_C_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include "clack_rt.h"

/* Every descriptor is non-blocking and stays so: poll waits, and nothing else can. A flag that is set for one call and then
 * put back would be seen by another thread that uses the same socket. Errors are -2 - errno. */
static int64_t broken(void) { return -2 - (int64_t)errno; }

static void ready_made(int fd) {
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
#ifdef SO_NOSIGPIPE
    int on = 1;
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#endif
}

static int64_t now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* Waits until the deadline (negative: for ever). 1 ready, 0 time is up, -1 error. */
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

static int64_t deadline_of(int64_t timeout_ms) {
    return timeout_ms < 0 ? -1 : now_ms() + (timeout_ms > INT64_MAX / 4 ? INT64_MAX / 4 : timeout_ms);
}

/* The longest path that fits an address. */
int64_t clk_us_path_max(void) { return (int64_t)sizeof ((struct sockaddr_un *)0)->sun_path - 1; }

ClackString clk_us_reason(int64_t n) { return clack_str_from_cstr(strerror((int)(-2 - n))); }

/* A descriptor, or -1 on timeout. */
int64_t clk_us_connect(const ClackString *path, int64_t timeout_ms) {
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof addr);
    if (path->len >= sizeof addr.sun_path) return -2 - ENAMETOOLONG;
    if (!path->len || memchr(path->data, 0, path->len)) return -2 - EINVAL;
    addr.sun_family = AF_UNIX;
    memcpy(addr.sun_path, path->data, path->len);
    int64_t deadline = deadline_of(timeout_ms);
    for (;;) {
        int fd = socket(AF_UNIX, SOCK_STREAM, 0);
        if (fd < 0) return broken();
        ready_made(fd);
        if (!connect(fd, (struct sockaddr *)&addr, sizeof addr)) return fd;
        int e = errno;
        if (e == EINPROGRESS) {
            int ready = wait_for(fd, POLLOUT, deadline);
            if (ready <= 0) { int we = errno; close(fd); return ready ? -2 - we : -1; }
            int so_err = 0;
            socklen_t len = sizeof so_err;
            if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &so_err, &len)) { int ge = errno; close(fd); return -2 - ge; }
            if (!so_err) return fd;
            e = so_err;
        }
        close(fd);
        if (e != EAGAIN && e != EINTR) return -2 - e;
        if (deadline >= 0 && now_ms() >= deadline) return -1;
        struct timespec pause = {0, 2000000};
        nanosleep(&pause, NULL);
    }
}

int64_t clk_us_accept(int64_t listener, int64_t timeout_ms) {
    int64_t deadline = deadline_of(timeout_ms);
    if (listener < 0) return -2 - EBADF;
    /* Another thread may take the connection, or the client may leave, between poll and accept. */
    int flags = fcntl((int)listener, F_GETFL);
    if (flags < 0 || (!(flags & O_NONBLOCK) && fcntl((int)listener, F_SETFL, flags | O_NONBLOCK))) return broken();
    for (;;) {
        int ready = wait_for((int)listener, POLLIN, deadline);
        if (ready <= 0) return ready ? broken() : -1;
        int fd = accept((int)listener, NULL, NULL);
        if (fd >= 0) { ready_made(fd); return fd; }
        if (errno != EINTR && errno != EAGAIN && errno != ECONNABORTED) return broken();
    }
}

/* What is there, up to max bytes. Count, 0 at the end, -1 on timeout. */
static int64_t receive(int64_t fd, size_t max, int64_t deadline, ClackVec *out) {
    if (fd < 0) return -2 - EBADF;
    for (;;) {
        int ready = wait_for((int)fd, POLLIN, deadline);
        if (ready <= 0) return ready ? broken() : -1;
        ssize_t n = recv((int)fd, out->data + out->len, max, MSG_DONTWAIT);
        if (n >= 0) { out->len += (size_t)n; return n; }
        if (errno != EINTR && errno != EAGAIN) return broken();
    }
}

int64_t clk_us_read(int64_t fd, int64_t max, int64_t timeout_ms, ClackVec *out) {
    if (max < 1) max = 1;
    if (max > 1 << 20) max = 1 << 20;
    clack_vec_reserve(out, (size_t)max);
    return receive(fd, (size_t)max, deadline_of(timeout_ms), out);
}

/* 1 all there, 0 ended early, -1 on timeout. One deadline for the whole. */
int64_t clk_us_read_exact(int64_t fd, int64_t count, int64_t timeout_ms, ClackVec *out) {
    if (count < 0 || count > 1 << 28) return -2 - EMSGSIZE;
    int64_t deadline = deadline_of(timeout_ms);
    clack_vec_reserve(out, (size_t)count);
    while (out->len < (size_t)count) {
        int64_t n = receive(fd, (size_t)count - out->len, deadline, out);
        if (n <= 0) return n;
    }
    return 1;
}

/* 1 sent, -1 on timeout. */
int64_t clk_us_write(int64_t fd, const ClackVec *data, int64_t timeout_ms) {
    int64_t deadline = deadline_of(timeout_ms);
    size_t done = 0;
    int kind = 0;
#ifdef MSG_NOSIGNAL
    kind |= MSG_NOSIGNAL;
#endif
    if (fd < 0) return -2 - EBADF;
    /* macOS can block in send despite MSG_DONTWAIT, so a socket from elsewhere becomes non-blocking too. */
    int flags = fcntl((int)fd, F_GETFL);
    if (flags < 0 || (!(flags & O_NONBLOCK) && fcntl((int)fd, F_SETFL, flags | O_NONBLOCK))) return broken();
    while (done < data->len) {
        int ready = wait_for((int)fd, POLLOUT, deadline);
        if (ready <= 0) return ready ? broken() : -1;
        ssize_t n = send((int)fd, data->data + done, data->len - done, kind);
        if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
        if (n < 0) return broken();
        done += (size_t)n;
    }
    return 1;
}

int64_t clk_us_peer_uid(int64_t fd) {
#ifdef __linux__
    struct ucred c;
    socklen_t len = sizeof c;
    return getsockopt((int)fd, SOL_SOCKET, SO_PEERCRED, &c, &len) ? -1 : (int64_t)c.uid;
#else
    uid_t uid;
    gid_t gid;
    return getpeereid((int)fd, &uid, &gid) ? -1 : (int64_t)uid;
#endif
}

int64_t clk_us_peer_pid(int64_t fd) {
#ifdef __linux__
    struct ucred c;
    socklen_t len = sizeof c;
    return getsockopt((int)fd, SOL_SOCKET, SO_PEERCRED, &c, &len) ? -1 : (int64_t)c.pid;
#else
    pid_t pid;
    socklen_t len = sizeof pid;
    /* SOL_LOCAL and LOCAL_PEERPID from sys/un.h */
    return getsockopt((int)fd, 0, 2, &pid, &len) ? -1 : (int64_t)pid;
#endif
}

int64_t clk_us_user(void) { return (int64_t)geteuid(); }
int64_t clk_us_pid(void) { return (int64_t)getpid(); }

bool clk_us_pair(ClackVec *out) {
    int fd[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, fd)) return false;
    for (int i = 0; i < 2; ++i) {
        ready_made(fd[i]);
        int64_t v = fd[i];
        clack_vec_push_raw(out, &v);
    }
    return true;
}

void clk_us_close(int64_t fd) { if (fd >= 0) close((int)fd); }
