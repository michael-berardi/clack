#define _GNU_SOURCE
#define _DARWIN_C_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include "clack_rt.h"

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
        int n = poll(&p, 1, (int)left);
        if (n > 0) return p.revents & POLLNVAL ? -1 : 1;
        if (!n) return 0;
        if (errno != EINTR) return -1;
    }
}

static int64_t deadline_of(int64_t timeout_ms) { return timeout_ms < 0 ? -1 : now_ms() + timeout_ms; }

/* A descriptor, -1 on timeout, -2 when it cannot connect. */
int64_t clk_us_connect(const ClackString *path, int64_t timeout_ms) {
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof addr);
    if (!path->len || path->len >= sizeof addr.sun_path || memchr(path->data, 0, path->len)) return -2;
    addr.sun_family = AF_UNIX;
    memcpy(addr.sun_path, path->data, path->len);
    int64_t deadline = deadline_of(timeout_ms);
    for (;;) {
        int fd = socket(AF_UNIX, SOCK_STREAM, 0);
        if (fd < 0) return -2;
        fcntl(fd, F_SETFD, FD_CLOEXEC);
#ifdef SO_NOSIGPIPE
        int on = 1;
        setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#endif
        int flags = fcntl(fd, F_GETFL);
        fcntl(fd, F_SETFL, flags | O_NONBLOCK);
        if (!connect(fd, (struct sockaddr *)&addr, sizeof addr)) { fcntl(fd, F_SETFL, flags); return fd; }
        int e = errno;
        close(fd);
        if (e != EAGAIN && e != EINPROGRESS && e != EINTR) return -2;
        if (deadline >= 0 && now_ms() >= deadline) return -1;
        struct timespec pause = {0, 2000000};
        nanosleep(&pause, NULL);
    }
}

int64_t clk_us_accept(int64_t listener, int64_t timeout_ms) {
    int ready = wait_for((int)listener, POLLIN, deadline_of(timeout_ms));
    if (ready <= 0) return ready ? -2 : -1;
    int fd;
    do { fd = accept((int)listener, NULL, NULL); } while (fd < 0 && errno == EINTR);
    if (fd < 0) return -2;
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) & ~O_NONBLOCK);
#ifdef SO_NOSIGPIPE
    int on = 1;
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#endif
    return fd;
}

/* Appends up to max bytes. Count, 0 at the end, -1 on timeout, -2 on error. */
int64_t clk_us_read(int64_t fd, int64_t max, int64_t timeout_ms, ClackVec *out) {
    if (max < 1) max = 1;
    if (max > 1 << 20) max = 1 << 20;
    int ready = wait_for((int)fd, POLLIN, deadline_of(timeout_ms));
    if (ready <= 0) return ready ? -2 : -1;
    clack_vec_reserve(out, (size_t)max);
    ssize_t n;
    do { n = recv((int)fd, out->data + out->len, (size_t)max, 0); } while (n < 0 && errno == EINTR);
    if (n < 0) return -2;
    out->len += (size_t)n;
    return n;
}

/* 1 all there, 0 ended early, -1 on timeout, -2 on error. One deadline for the whole. */
int64_t clk_us_read_exact(int64_t fd, int64_t count, int64_t timeout_ms, ClackVec *out) {
    if (count < 0 || count > 1 << 28) return -2;
    int64_t deadline = deadline_of(timeout_ms);
    clack_vec_reserve(out, (size_t)count);
    while (out->len < (size_t)count) {
        int ready = wait_for((int)fd, POLLIN, deadline);
        if (ready <= 0) return ready ? -2 : -1;
        ssize_t n = recv((int)fd, out->data + out->len, (size_t)count - out->len, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return n ? -2 : 0;
        out->len += (size_t)n;
    }
    return 1;
}

/* 1 sent, -1 on timeout, -2 on error. */
int64_t clk_us_write(int64_t fd, const ClackVec *data, int64_t timeout_ms) {
    int64_t deadline = deadline_of(timeout_ms);
    size_t done = 0;
    int flags = 0;
#ifdef MSG_NOSIGNAL
    flags |= MSG_NOSIGNAL;
#endif
    /* macOS can block in send despite MSG_DONTWAIT, so the socket is non-blocking meanwhile. */
    int before = fcntl((int)fd, F_GETFL);
    if (before < 0 || fcntl((int)fd, F_SETFL, before | O_NONBLOCK)) return -2;
    int64_t result = 1;
    while (done < data->len) {
        int ready = wait_for((int)fd, POLLOUT, deadline);
        if (ready <= 0) { result = ready ? -2 : -1; break; }
        ssize_t n = send((int)fd, data->data + done, data->len - done, flags);
        if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
        if (n <= 0) { result = -2; break; }
        done += (size_t)n;
    }
    fcntl((int)fd, F_SETFL, before);
    return result;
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
        fcntl(fd[i], F_SETFD, FD_CLOEXEC);
#ifdef SO_NOSIGPIPE
        int on = 1;
        setsockopt(fd[i], SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#endif
        int64_t v = fd[i];
        clack_vec_push_raw(out, &v);
    }
    return true;
}

void clk_us_close(int64_t fd) { if (fd >= 0) close((int)fd); }
