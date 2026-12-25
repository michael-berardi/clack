/* Clack TCP and Unix-domain sockets. Apache-2.0 */
#ifndef _WIN32
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#if defined(__APPLE__) && !defined(_DARWIN_C_SOURCE)
#define _DARWIN_C_SOURCE
#endif
#endif
#include "clack_rt.h"
#define free(p) clack_free(p)  /* what comes from clack_alloc is not always malloc's */

#ifndef CLACK_OS_WINDOWS
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

static bool valid_fd(int64_t fd) { return fd >= 0 && fd <= INT_MAX; }

/* Never change process-wide signal handling for a socket write. */
static int prepare_socket(int fd) {
    if (fd < 0) return -1;
    bool ok = fcntl(fd, F_SETFD, FD_CLOEXEC) == 0;
#ifdef SO_NOSIGPIPE
    int on = 1;
    ok = ok && setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on) == 0;
#endif
    if (!ok) { close(fd); return -1; }
    return fd;
}

static bool connect_timed(int fd, const struct addrinfo *addr, int64_t start, int64_t timeout_ms) {
    if (timeout_ms <= 0 && !clack_stoppable()) {
        if (!connect(fd, addr->ai_addr, addr->ai_addrlen)) return true;
        if (errno != EINTR) return false;
        struct pollfd pfd = {fd, POLLOUT, 0};
        int n;
        do { n = poll(&pfd, 1, -1); } while (n < 0 && errno == EINTR);
        if (n <= 0) return false;
        int error = 0; socklen_t len = sizeof error;
        return !getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &len) && !error;
    }
    int flags = fcntl(fd, F_GETFL);
    if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) return false;
    if (connect(fd, addr->ai_addr, addr->ai_addrlen) < 0) {
        if (errno != EINPROGRESS && errno != EINTR) return false;
        int64_t left = -1;
        if (timeout_ms > 0) {
            left = timeout_ms - (clack_time_monotonic_ns() - start) / 1000000;
            if (left <= 0) return false;
        }
        if (clack_stoppable()) {
            if (!clack_wait_fd(fd, true, left)) return false;
        } else {
            struct pollfd pfd = {fd, POLLOUT, 0};
            int n;
            for (;;) {
                if (timeout_ms > 0) {
                    left = timeout_ms - (clack_time_monotonic_ns() - start) / 1000000;
                    if (left <= 0) return false;
                }
                n = poll(&pfd, 1, left < 0 ? -1 : left > INT_MAX ? INT_MAX : (int)left);
                if (n >= 0 || errno != EINTR) break;
            }
            if (n <= 0) return false;
        }
        int error = 0;
        socklen_t len = sizeof error;
        if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &len) || error) return false;
    }
    return fcntl(fd, F_SETFL, flags) == 0;
}

static int tcp_socket(ClackString host, int64_t port, bool server, int64_t timeout_ms) {
    if (port < 0 || port > 65535 || (!server && !host.len)) return -1;
    ClackCStr host_c;
    if (!clack_cstr_open(&host_c, host)) return -1;
    char service[6];
    snprintf(service, sizeof service, "%u", (unsigned)port);
    struct addrinfo hints = {0}, *list;
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_NUMERICSERV | (server ? AI_PASSIVE : 0);
    int gai = getaddrinfo(host.len ? host_c.p : NULL, service, &hints, &list);
    clack_cstr_close(&host_c);
    if (gai) return -1;
    int fd = -1;
    int64_t start = clack_time_monotonic_ns();
    for (struct addrinfo *a = list; a; a = a->ai_next) {
        fd = prepare_socket(socket(a->ai_family, a->ai_socktype, a->ai_protocol));
        if (fd < 0) continue;
        if (server) {
            int on = 1;
            if (!setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on) &&
                !bind(fd, a->ai_addr, a->ai_addrlen) && !listen(fd, 64)) break;
        } else if (connect_timed(fd, a, start, timeout_ms)) break;
        close(fd);
        fd = -1;
    }
    freeaddrinfo(list);
    return fd;
}

int64_t clack_net_tcp_connect(ClackString host, int64_t port, int64_t timeout_ms) {
    return tcp_socket(host, port, false, timeout_ms);
}

int64_t clack_net_tcp_listen(ClackString host, int64_t port) {
    return tcp_socket(host, port, true, 0);
}

int64_t clack_net_tcp_accept(int64_t listener_fd) {
    if (!valid_fd(listener_fd)) return -1;
    int fd;
    if (!clack_wait_fd((int)listener_fd, false, -1) || !clack_claim()) return -1;
    do { fd = accept((int)listener_fd, NULL, NULL); } while (fd < 0 && errno == EINTR);
    return prepare_socket(fd);
}

static int unix_socket(ClackString path, bool server) {
    struct sockaddr_un addr = {0};
    if (!path.len || !path.data || path.len >= sizeof addr.sun_path ||
        memchr(path.data, 0, path.len)) return -1;
    memcpy(addr.sun_path, path.data, path.len);
    addr.sun_family = AF_UNIX;
#ifdef __APPLE__
    addr.sun_len = sizeof addr;
#endif
    int fd = prepare_socket(socket(AF_UNIX, SOCK_STREAM, 0));
    if (fd < 0) return -1;
    const struct sockaddr *sa = (const struct sockaddr *)&addr;
    if (!server) {
        int r;
        do { r = connect(fd, sa, sizeof addr); } while (r < 0 && errno == EINTR);
        if (!r) return fd;
    } else {
        struct stat st;
        if (!lstat(addr.sun_path, &st) && S_ISSOCK(st.st_mode)) {
            /* Never replace an active listener. Only ECONNREFUSED on the
             * same socket inode identifies an abandoned path. */
            int probe = prepare_socket(socket(AF_UNIX, SOCK_STREAM, 0));
            if (probe < 0) { close(fd); return -1; }
            bool stale = fcntl(probe, F_SETFL, O_NONBLOCK) == 0 &&
                         connect(probe, sa, sizeof addr) < 0 && errno == ECONNREFUSED;
            close(probe);
            struct stat current;
            if (!stale || lstat(addr.sun_path, &current) || !S_ISSOCK(current.st_mode) ||
                current.st_dev != st.st_dev || current.st_ino != st.st_ino || unlink(addr.sun_path)) {
                close(fd);
                return -1;
            }
        }
        if (!bind(fd, sa, sizeof addr)) {
            if (!chmod(addr.sun_path, 0600) && !listen(fd, 64)) return fd;
            unlink(addr.sun_path);
        }
    }
    close(fd);
    return -1;
}

int64_t clack_net_unix_connect(ClackString path) { return unix_socket(path, false); }
int64_t clack_net_unix_listen(ClackString path) { return unix_socket(path, true); }

ClackString clack_net_read(int64_t fd, int64_t max_bytes) {
    if (!valid_fd(fd)) return clack_str_new();
    if (max_bytes < 1) max_bytes = 1;
    if (max_bytes > 16777216) max_bytes = 16777216;
    size_t cap = (size_t)max_bytes;
    ClackString result = {clack_alloc(cap + 1), 0, cap};
    ssize_t n;
    if (!clack_wait_fd((int)fd, false, -1) || !clack_claim()) { result.data[0] = 0; return result; }
    do { n = recv((int)fd, result.data, cap, 0); } while (n < 0 && errno == EINTR);
    if (n > 0) result.len = (size_t)n;
    result.data[result.len] = 0;
    return result;
}

int64_t clack_net_write(int64_t fd, ClackString data) {
    if (!valid_fd(fd)) return -1;
    int flags = 0;
#ifdef MSG_NOSIGNAL
    flags |= MSG_NOSIGNAL;
#endif
    size_t sent = 0;
    bool stoppable = clack_stoppable();
    if (stoppable) flags |= MSG_DONTWAIT;
    while (sent < data.len) {
        if (stoppable && !clack_wait_fd((int)fd, true, -1)) return sent ? (int64_t)sent : -1;
        ssize_t n = send((int)fd, data.data + sent, data.len - sent, flags);
        if (n < 0 && (errno == EINTR || (stoppable && (errno == EAGAIN || errno == EWOULDBLOCK)))) continue;
        if (n <= 0) return sent ? (int64_t)sent : -1;
        sent += (size_t)n;
    }
    return (int64_t)sent;
}

void clack_net_close(int64_t fd) { if (valid_fd(fd)) close((int)fd); }
#else
int64_t clack_net_tcp_connect(ClackString host, int64_t port, int64_t timeout_ms) { return -1; }
int64_t clack_net_tcp_listen(ClackString host, int64_t port) { return -1; }
int64_t clack_net_tcp_accept(int64_t fd) { return -1; }
int64_t clack_net_unix_connect(ClackString path) { return -1; }
int64_t clack_net_unix_listen(ClackString path) { return -1; }
ClackString clack_net_read(int64_t fd, int64_t max_bytes) { return clack_str_new(); }
int64_t clack_net_write(int64_t fd, ClackString data) { return -1; }
void clack_net_close(int64_t fd) {}
#endif
