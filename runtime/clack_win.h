/* What the runtime's other files ask of the system by the names POSIX has for it, on Windows. Apache-2.0
 *
 * A file, a pipe or a socket is a number here as there: the handle, which is a multiple of 4, plus 1 for a socket. 0, 1 and 2 are the
 * standard streams. What fails leaves the system's own number in errno, as Rust's raw_os_error has it, and the names below are those numbers. */
#ifndef CLACK_WIN_H
#define CLACK_WIN_H
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#include <winsock2.h>
#include <ws2tcpip.h>
#include <afunix.h>
#include <windows.h>
#include <winioctl.h>
#include <bcrypt.h>
#include <errno.h>
#include <fcntl.h>
#include <io.h>
#include <limits.h>
#include <stdarg.h>
#include <sys/types.h>

/* Which handles say that they would wait instead of waiting, by handle: Windows cannot be asked. In clack_rt.c. */
enum { WIN_HANDLES = 1 << 20 };
extern unsigned char clack_win_nonblock[WIN_HANDLES];
extern DWORD clack_win_main;  /* the thread that `main` runs in */

/* ---- text ---- */
static inline char *win_narrow(const wchar_t *s, int n, size_t *len) {  /* n < 0: it ends in a 0; free() */
    if (n < 0) n = (int)wcslen(s);
    int m = n ? WideCharToMultiByte(CP_UTF8, 0, s, n, NULL, 0, NULL, NULL) : 0;
    char *out = clack_alloc((size_t)m + 1);
    if (m) WideCharToMultiByte(CP_UTF8, 0, s, n, out, m, NULL, NULL);
    out[m] = 0; if (len) *len = (size_t)m;
    return out;
}
static inline ClackString win_text(const wchar_t *s, int n) { size_t len; char *t = win_narrow(s, n, &len); return (ClackString){t, len, len}; }
static inline wchar_t *win_wider(const char *s, size_t n) {  /* clack_free() */
    int m = n ? MultiByteToWideChar(CP_UTF8, 0, s, (int)n, NULL, 0) : 0;
    wchar_t *out = clack_alloc(((size_t)m + 1) * sizeof *out);
    if (m) MultiByteToWideChar(CP_UTF8, 0, s, (int)n, out, m);
    out[m] = 0;
    return out;
}
/* A path for the system. A whole one of 248 characters and more is made one that begins with \\?\, which has no limit. A short one that is meant
 * from the current folder counts with that folder. */
static inline wchar_t *win_path(ClackString p) {  /* clack_free() */
    wchar_t *w = win_wider(p.data, p.len);
    bool whole = (w[0] && w[1] == ':' && (!w[2] || w[2] == '\\' || w[2] == '/')) || ((w[0] == '\\' || w[0] == '/') && (w[1] == '\\' || w[1] == '/'));
    if (!*w || (whole && wcslen(w) < 248) || !wcsncmp(w, L"\\\\?\\", 4)) return w;
    DWORD room = GetFullPathNameW(w, 0, NULL, NULL);
    if (room <= 248) return w;
    wchar_t *full = clack_alloc((room + 8) * sizeof *full), *at = full + 8;
    DWORD got = GetFullPathNameW(w, room, at, NULL);
    if (!got || got >= room) { clack_free(full); return w; }
    clack_free(w);
    const wchar_t *head = L"\\\\?\\";
    if (!wcsncmp(at, L"\\\\.\\", 4) || !wcsncmp(at, L"\\\\?\\", 4)) head = L"";
    else if (at[0] == '\\' && at[1] == '\\') { head = L"\\\\?\\UNC\\"; at += 2; }
    size_t h = wcslen(head), rest = wcslen(at);
    wchar_t *out = clack_alloc((h + rest + 1) * sizeof *out);
    memcpy(out, head, h * sizeof *out); memcpy(out + h, at, (rest + 1) * sizeof *out);
    clack_free(full);
    return out;
}
/* What the system says of a number of its own, on one line. */
static inline ClackString win_why(DWORD code) {
    wchar_t w[1024];
    DWORD n = FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, code, 0, w, 1023, NULL);
    while (n && (w[n - 1] == '\r' || w[n - 1] == '\n' || w[n - 1] == ' ')) --n;
    return n ? win_text(w, (int)n) : clack_str_fmt("OS Error %lu (FormatMessageW() returned error %lu)", (unsigned long)code, (unsigned long)GetLastError());
}

/* ---- files, pipes and sockets as numbers ---- */
static inline int win_failed(DWORD code) { errno = (int)code; return -1; }
static inline int win_last(void) { return win_failed(GetLastError()); }
static inline HANDLE win_handle(int fd) {
    return fd >= 0 && fd < 3 ? GetStdHandle(fd == 0 ? STD_INPUT_HANDLE : fd == 1 ? STD_OUTPUT_HANDLE : STD_ERROR_HANDLE) : (HANDLE)(intptr_t)(fd & ~3);
}
static inline bool win_is_socket(int fd) { return fd > 2 && fd & 1; }
static inline SOCKET win_socket(int fd) { return (SOCKET)(fd & ~3); }
static inline int win_fd(HANDLE h, bool socket) {
    if (h == INVALID_HANDLE_VALUE || !h) return socket ? win_failed((DWORD)WSAGetLastError()) : win_last();
    size_t at = (size_t)(uintptr_t)h >> 2;
    if (at < WIN_HANDLES) clack_win_nonblock[at] = 0;
    SetHandleInformation(h, HANDLE_FLAG_INHERIT, 0);
    return (int)(intptr_t)h | socket;
}
static inline bool win_waits(int fd) { size_t at = (unsigned)fd >> 2; return fd < 3 || at >= WIN_HANDLES || !clack_win_nonblock[at]; }
static inline int win_nonblock(int fd, bool on) {
    size_t at = (unsigned)fd >> 2;
    if (win_is_socket(fd)) { u_long v = on; if (ioctlsocket(win_socket(fd), FIONBIO, &v)) return win_failed((DWORD)WSAGetLastError()); }
    if (fd < 3 || at >= WIN_HANDLES) return on && !win_is_socket(fd) ? win_failed(ERROR_NOT_SUPPORTED) : 0;
    clack_win_nonblock[at] = on;
    return 0;
}
static inline int win_close(int fd) {
    if (fd < 3) return 0;
    if (win_is_socket(fd)) return closesocket(win_socket(fd)) ? win_failed((DWORD)WSAGetLastError()) : 0;
    return CloseHandle(win_handle(fd)) ? 0 : win_last();
}
static inline bool win_ready(int fd, bool *over) {  /* whether a pipe or a console has something to read */
    DWORD n = 0;
    HANDLE h = win_handle(fd);
    *over = false;
    if (GetFileType(h) == FILE_TYPE_CHAR) return WaitForSingleObject(h, 0) != WAIT_TIMEOUT;
    if (GetFileType(h) != FILE_TYPE_PIPE) return true;
    if (PeekNamedPipe(h, NULL, 0, NULL, &n, NULL)) return n > 0;
    *over = true;
    return true;
}
/* What is typed comes as UTF-16; a character that does not fit is kept for the next time. */
static inline int64_t win_read_console(HANDLE h, char *to, size_t n) {
    static char left[4]; static int kept; static wchar_t high;
    if (kept) { size_t k = (size_t)kept < n ? (size_t)kept : n; memcpy(to, left, k); memmove(left, left + k, (size_t)kept - k); kept -= (int)k; return (int64_t)k; }
    wchar_t w[1024]; DWORD got = 0, room = n < 4 ? 1 : n / 3 < 1000 ? (DWORD)(n / 3) : 1000;
    DWORD had = high != 0; if (had) w[0] = high;
    high = 0;
    if (!ReadConsoleW(h, w + had, room, &got, NULL)) return win_last();
    if (!got || w[had] == 0x1A) return 0;  /* Ctrl-Z ends the input */
    got += had;
    if (w[got - 1] >= 0xD800 && w[got - 1] < 0xDC00 && got > 1) high = w[--got];
    if (n >= 3 * (size_t)got) { int m = WideCharToMultiByte(CP_UTF8, 0, w, (int)got, to, (int)n, NULL, NULL); return m; }
    kept = WideCharToMultiByte(CP_UTF8, 0, w, (int)got, left, 4, NULL, NULL);
    return win_read_console(h, to, n);
}
static inline ssize_t win_read(int fd, void *to, size_t n) {
    if (n > INT_MAX) n = INT_MAX;
    if (win_is_socket(fd)) {
        int r = recv(win_socket(fd), to, (int)n, 0);
        if (r >= 0) return r;
        int e = WSAGetLastError();
        return e == WSAESHUTDOWN ? 0 : win_failed((DWORD)e);
    }
    HANDLE h = win_handle(fd); DWORD got = 0, mode; bool over;
    if (fd < 3 && !h) return 0;  /* a program without a console */
    if (fd < 3 && GetConsoleMode(h, &mode)) return win_read_console(h, to, n);
    if (!win_waits(fd) && !win_ready(fd, &over)) return win_failed(WSAEWOULDBLOCK);
    if (ReadFile(h, to, (DWORD)n, &got, NULL)) return got;
    DWORD e = GetLastError();
    return e == ERROR_BROKEN_PIPE || e == ERROR_HANDLE_EOF || e == ERROR_NO_DATA ? 0 : win_failed(e);
}
/* `at` >= 0: there in the file, and not where it stands. */
static inline ssize_t win_write(int fd, const void *from, size_t n) {
    if (n > INT_MAX) n = INT_MAX;
    if (win_is_socket(fd)) { int r = send(win_socket(fd), from, (int)n, 0); return r < 0 ? win_failed((DWORD)WSAGetLastError()) : r; }
    HANDLE h = win_handle(fd); DWORD put = 0;
    if (fd < 3 && !h) return (ssize_t)n;
    return WriteFile(h, from, (DWORD)n, &put, NULL) ? (ssize_t)put : win_last();
}
static inline ssize_t win_at(int fd, void *b, size_t n, int64_t at, bool write) {
    OVERLAPPED o = {0}; DWORD done = 0; LARGE_INTEGER here, zero = {0}; HANDLE h = win_handle(fd);
    o.Offset = (DWORD)at; o.OffsetHigh = (DWORD)((uint64_t)at >> 32);
    if (n > INT_MAX) n = INT_MAX;
    bool stood = SetFilePointerEx(h, zero, &here, FILE_CURRENT);
    BOOL ok = write ? WriteFile(h, b, (DWORD)n, &done, &o) : ReadFile(h, b, (DWORD)n, &done, &o);
    DWORD e = GetLastError();
    if (stood) SetFilePointerEx(h, here, NULL, FILE_BEGIN);
    return ok ? (ssize_t)done : !write && e == ERROR_HANDLE_EOF ? 0 : win_failed(e);
}
static inline int win_pipe(int v[2]) {
    HANDLE r, w;
    if (!CreatePipe(&r, &w, NULL, 65536)) return win_last();
    v[0] = win_fd(r, false); v[1] = win_fd(w, false);
    return 0;
}

/* ---- programs: clack_win_rt.h ---- */
#define CLACK_WIN_SHELL "cmd.exe /d /s /c"  /* as the program: its one argument is a line for the system's shell */
enum { CLACK_WIN_NO_PROGRAM = -100010, CLACK_WIN_BAT_ARGUMENT = -100011, CLACK_WIN_BAT_NAME = -100012 };
int64_t clack_win_start(ClackString program, ClackVec *args, ClackVec *envs, bool bare, ClackString dir, DWORD flags, HANDLE theirs[3], HANDLE ends, PROCESS_INFORMATION *made);
HANDLE clack_win_for_child(HANDLE h);

/* ---- sockets ---- */
static inline void win_net(void) {
    static LONG begun;
    WSADATA d;
    if (InterlockedCompareExchange(&begun, 2, 2) == 2) return;
    WSAStartup(MAKEWORD(2, 2), &d);  /* as often as one likes */
    InterlockedExchange(&begun, 2);
}
static inline int win_net_result(int r) { return r == SOCKET_ERROR ? win_failed((DWORD)WSAGetLastError()) : r; }
static inline int win_socket_new(int family, int type, int protocol) {
    win_net();
    return win_fd((HANDLE)WSASocketW(family, type, protocol, NULL, 0, WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT), true);
}
static inline int win_accept(int fd, struct sockaddr *a, socklen_t *n) {
    int s = win_fd((HANDLE)accept(win_socket(fd), a, n), true);
    if (s >= 0) win_nonblock(s, false);  /* it takes that over from the listener */
    return s;
}
static inline int win_connect(int fd, const struct sockaddr *a, socklen_t n) { return win_net_result(connect(win_socket(fd), a, n)); }
static inline int win_bind(int fd, const struct sockaddr *a, socklen_t n) { return win_net_result(bind(win_socket(fd), a, n)); }
static inline int win_listen(int fd, int n) { return win_net_result(listen(win_socket(fd), n)); }
static inline int win_getsockname(int fd, struct sockaddr *a, socklen_t *n) { return win_net_result(getsockname(win_socket(fd), a, n)); }
static inline int win_getpeername(int fd, struct sockaddr *a, socklen_t *n) { return win_net_result(getpeername(win_socket(fd), a, n)); }
static inline int win_shutdown(int fd, int how) { return win_net_result(shutdown(win_socket(fd), how)); }
static inline ssize_t win_recv(int fd, void *b, size_t n, int flags) { return win_net_result(recv(win_socket(fd), b, n > INT_MAX ? INT_MAX : (int)n, flags)); }
static inline ssize_t win_send(int fd, const void *b, size_t n, int flags) { return win_net_result(send(win_socket(fd), b, n > INT_MAX ? INT_MAX : (int)n, flags)); }
static inline int win_getsockopt(int fd, int level, int name, void *to, socklen_t *n) { return win_net_result(getsockopt(win_socket(fd), level, name, to, n)); }
/* SO_REUSEADDR lets two programs have one port here, and one is free again at once without it. */
static inline int win_setsockopt(int fd, int level, int name, const void *from, socklen_t n) {
    return level == SOL_SOCKET && name == SO_REUSEADDR ? 0 : win_net_result(setsockopt(win_socket(fd), level, name, from, n));
}
static inline int win_find(const char *host, const char *port, const struct addrinfo *want, struct addrinfo **all) { win_net(); return getaddrinfo(host, port, want, all); }
/* Two sockets that are connected, over the loopback address: a wait for a socket can be woken by one, and not by a pipe. */
static inline int win_pair(int v[2]) {
    struct sockaddr_in a = {.sin_family = AF_INET}, b; socklen_t n = sizeof a, m = sizeof b;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int l = win_socket_new(AF_INET, SOCK_STREAM, 0), on = 1;
    v[0] = v[1] = -1;
    if (l < 0) return -1;
    if (!win_bind(l, (struct sockaddr *)&a, n) && !win_listen(l, 1) && !win_getsockname(l, (struct sockaddr *)&a, &n) &&
        (v[1] = win_socket_new(AF_INET, SOCK_STREAM, 0)) >= 0 && !win_connect(v[1], (struct sockaddr *)&a, n) &&
        !win_getsockname(v[1], (struct sockaddr *)&a, &n)) {
        /* Somebody else on this machine may have been first. */
        while ((v[0] = win_accept(l, (struct sockaddr *)&b, &m)) >= 0 && (b.sin_port != a.sin_port || b.sin_addr.s_addr != a.sin_addr.s_addr)) { win_close(v[0]); m = sizeof b; }
    }
    int e = errno;
    win_close(l);
    if (v[0] >= 0) { win_setsockopt(v[1], IPPROTO_TCP, TCP_NODELAY, &on, sizeof on); return 0; }
    if (v[1] >= 0) win_close(v[1]);
    errno = e;
    return -1;
}

/* ---- waiting for several ---- */
struct win_pollfd { int fd; short events, revents; };
/* A pipe cannot be waited for: it is looked at again and again, at first at once and then every few milliseconds. */
static inline int win_poll(struct win_pollfd *p, unsigned long n, int64_t ms) {
    enum { MOST = 64 };
    struct { u_int n; SOCKET s[MOST]; } r, w, x;
    ULONGLONG until = ms > 0 ? GetTickCount64() + (ULONGLONG)ms : 0;
    if (n > MOST) return win_failed(ERROR_INVALID_PARAMETER);
    for (int turn = 0;; ++turn) {
        int found = 0; bool looks = false;
        r.n = w.n = x.n = 0;
        for (unsigned long i = 0; i < n; ++i) {
            p[i].revents = 0;
            if (p[i].fd < 0) continue;
            if (win_is_socket(p[i].fd)) {
                if (p[i].events & POLLIN) r.s[r.n++] = win_socket(p[i].fd);
                if (p[i].events & POLLOUT) { w.s[w.n++] = win_socket(p[i].fd); x.s[x.n++] = win_socket(p[i].fd); }  /* x: connect() has failed */
                continue;
            }
            bool over = false;
            if (p[i].events & POLLOUT) p[i].revents |= POLLOUT;
            if (p[i].events & POLLIN && win_ready(p[i].fd, &over)) p[i].revents |= over ? POLLIN | POLLHUP : POLLIN;
            looks = true; found += p[i].revents != 0;
        }
        ULONGLONG now = until ? GetTickCount64() : 0;
        int64_t left = found || !ms ? 0 : ms < 0 ? -1 : now >= until ? 0 : (int64_t)(until - now), nap = looks ? (turn < 20 ? 0 : turn < 60 ? 1 : 5) : -1;
        int64_t wait = left < 0 ? nap : nap >= 0 && nap < left ? nap : left;
        if (r.n || w.n) {
            struct timeval t = {(long)(wait / 1000), (long)(wait % 1000 * 1000)};
            int k = select(0, r.n ? (fd_set *)&r : NULL, w.n ? (fd_set *)&w : NULL, x.n ? (fd_set *)&x : NULL, wait < 0 ? NULL : &t);
            if (k < 0) return win_failed((DWORD)WSAGetLastError());
            for (unsigned long i = 0; k > 0 && i < n; ++i) {
                if (!win_is_socket(p[i].fd)) continue;
                SOCKET s = win_socket(p[i].fd);
                for (u_int j = 0; j < r.n; ++j) if (r.s[j] == s) p[i].revents |= POLLIN;
                for (u_int j = 0; j < w.n; ++j) if (w.s[j] == s) p[i].revents |= POLLOUT;
                for (u_int j = 0; j < x.n; ++j) if (x.s[j] == s) p[i].revents |= POLLOUT | POLLERR;
                found += p[i].revents != 0;
            }
        } else if (!found && wait) Sleep(wait < 0 ? INFINITE : (DWORD)wait);
        else if (!found && left && turn) SwitchToThread();
        if (found || !left) return found;
    }
}

#endif
#endif

#if defined(_WIN32) && defined(CLACK_WIN_POSIX) && !defined(CLACK_WIN_NAMES)
#define CLACK_WIN_NAMES
/* The names themselves. */
#undef EINTR
#undef EAGAIN
#undef EWOULDBLOCK
#undef EINPROGRESS
#undef ETIMEDOUT
#undef EINVAL
#undef ENOENT
#undef ENOTDIR
#undef ECONNREFUSED
#define EINTR WSAEINTR
#define EAGAIN WSAEWOULDBLOCK
#define EWOULDBLOCK WSAEWOULDBLOCK
#define EINPROGRESS WSAEWOULDBLOCK
#define ETIMEDOUT WSAETIMEDOUT
#define EINVAL ERROR_INVALID_PARAMETER
#define ENOENT ERROR_FILE_NOT_FOUND
#define ENOTDIR ERROR_DIRECTORY
#define ECONNREFUSED WSAECONNREFUSED
enum { LATE_THREADS = 138 };  /* what pthread_cond_timedwait gives: C's own ETIMEDOUT */
#define pollfd win_pollfd
#define poll(p, n, ms) win_poll(p, n, ms)
#define pipe(v) win_pair(v)
#define read(fd, b, n) win_read(fd, b, n)
#define write(fd, b, n) win_write(fd, b, n)
#define close(fd) win_close(fd)
#define socket(a, b, c) win_socket_new(a, b, c)
#define accept(s, a, n) win_accept(s, a, n)
#define connect(s, a, n) win_connect(s, a, n)
#define bind(s, a, n) win_bind(s, a, n)
#define listen(s, n) win_listen(s, n)
#define getsockname(s, a, n) win_getsockname(s, a, n)
#define getpeername(s, a, n) win_getpeername(s, a, n)
#define shutdown(s, how) win_shutdown(s, how)
#define recv(s, b, n, f) win_recv(s, b, n, f)
#define send(s, b, n, f) win_send(s, b, n, f)
#define getsockopt(s, l, o, b, n) win_getsockopt(s, l, o, b, n)
#define setsockopt(s, l, o, b, n) win_setsockopt(s, l, o, b, n)
#define getaddrinfo(h, p, w, a) win_find(h, p, w, a)
#define SHUT_RD SD_RECEIVE
#define SHUT_WR SD_SEND
#define SHUT_RDWR SD_BOTH
#define MSG_DONTWAIT 0  /* once there is room for something, there is room for all */
#define nfds_t unsigned long
enum { F_SETFD = 1, F_GETFL, F_SETFL, FD_CLOEXEC = 1, O_NONBLOCK = 0x4000 };
/* No handle is given to another program unless it is meant for it, so there is nothing to do for FD_CLOEXEC. */
static inline int fcntl(int fd, int what, ...) {
    if (what == F_GETFL) return win_waits(fd) ? 0 : O_NONBLOCK;
    if (what != F_SETFL) return 0;
    va_list v; va_start(v, what); int flags = va_arg(v, int); va_end(v);
    return win_nonblock(fd, flags & O_NONBLOCK);
}
#endif
