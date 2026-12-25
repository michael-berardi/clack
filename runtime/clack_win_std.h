/* The part of clack_std.c that is another one on Windows: errors, files by their path, the environment, time and processes.
 * What each function gives is what Rust's std gives there. Apache-2.0 */
#include <winternl.h>
#define LAST (-(int64_t)GetLastError())
#define PATH(name, s) if (has_nul(s)) return HAS_NUL; wchar_t *name = win_path(s)
#define DONE(name) clack_free(name)

/* ---- errors ---- */
ClackString clack_std_pure_errno_text(int64_t code) { return win_why((DWORD)code); }
/* The place of the kind in ErrorKind, as decode_error_kind of Rust's std has it. */
int64_t clack_std_pure_errno_kind(int64_t code) {
    switch ((DWORD)code) {
    case ERROR_FILE_NOT_FOUND: case ERROR_PATH_NOT_FOUND: case ERROR_INVALID_DRIVE: case ERROR_BAD_NETPATH: case ERROR_BAD_NET_NAME: return 0;
    case ERROR_ACCESS_DENIED: case WSAEACCES: return 1;
    case WSAECONNREFUSED: return 2; case WSAECONNRESET: return 3; case WSAEHOSTUNREACH: case ERROR_HOST_UNREACHABLE: return 4;
    case WSAENETUNREACH: case ERROR_NETWORK_UNREACHABLE: return 5; case WSAECONNABORTED: return 6; case WSAENOTCONN: return 7;
    case WSAEADDRINUSE: return 8; case WSAEADDRNOTAVAIL: return 9; case WSAENETDOWN: return 10; case ERROR_BROKEN_PIPE: case ERROR_NO_DATA: return 11;
    case ERROR_ALREADY_EXISTS: case ERROR_FILE_EXISTS: return 12; case WSAEWOULDBLOCK: return 13; case ERROR_DIRECTORY: return 14;
    case ERROR_DIRECTORY_NOT_SUPPORTED: return 15; case ERROR_DIR_NOT_EMPTY: return 16; case ERROR_WRITE_PROTECT: return 17;
    case ERROR_INVALID_PARAMETER: case WSAEINVAL: return 19;
    case ERROR_SEM_TIMEOUT: case WAIT_TIMEOUT: case ERROR_DRIVER_CANCEL_TIMEOUT: case ERROR_OPERATION_ABORTED: case ERROR_SERVICE_REQUEST_TIMEOUT:
    case ERROR_COUNTER_TIMEOUT: case ERROR_TIMEOUT: case ERROR_RESOURCE_CALL_TIMED_OUT: case WSAETIMEDOUT: return 21;
    case ERROR_DISK_FULL: case ERROR_HANDLE_DISK_FULL: return 23; case ERROR_SEEK_ON_DEVICE: return 24;
    case ERROR_DISK_QUOTA_EXCEEDED: case ERROR_NOT_ENOUGH_QUOTA: case WSAEDQUOT: return 25; case ERROR_FILE_TOO_LARGE: return 26; case ERROR_BUSY: return 27;
    case ERROR_POSSIBLE_DEADLOCK: return 29; case ERROR_NOT_SAME_DEVICE: return 30; case ERROR_TOO_MANY_LINKS: return 31;
    case ERROR_FILENAME_EXCED_RANGE: case ERROR_INVALID_NAME: case ERROR_BAD_PATHNAME: return 32; case WSAEINTR: return 34;
    case ERROR_CALL_NOT_IMPLEMENTED: return 35; case ERROR_NOT_ENOUGH_MEMORY: case ERROR_OUTOFMEMORY: return 37;
    default: return 99;
    }
}
ClackString clack_std_pure_status(int32_t raw) { return raw < 0 ? clack_str_fmt("exit code: %#x", (unsigned)raw) : clack_str_fmt("exit code: %d", (int)raw); }
ClackString clack_std_pure_os(int64_t which) { return clack_str_from_cstr(which == 1 ? CLACK_ARCH_NAME : CLACK_OS_NAME); }

/* ---- time ---- */
enum { TICKS = 10000000 };                          /* in a second */
#define TO_1970 INT64_C(116444736000000000)         /* ticks since 1601 */
static int64_t ticks_of(FILETIME t) { return (int64_t)((uint64_t)t.dwHighDateTime << 32 | t.dwLowDateTime) - TO_1970; }
static FILETIME of_ns(int64_t ns) {
    int64_t t = ns / 100 - (ns % 100 < 0) + TO_1970;
    return (FILETIME){(DWORD)(uint64_t)t, (DWORD)((uint64_t)t >> 32)};
}
static void split_ticks(int64_t t, int64_t *secs, int64_t *ns) { *secs = t / TICKS; *ns = t % TICKS; if (*ns < 0) { *ns += TICKS; --*secs; } *ns *= 100; }
static int64_t now_ticks(void) { FILETIME t; GetSystemTimePreciseAsFileTime(&t); return ticks_of(t); }
int64_t clack_std_time_now(int64_t what) { return what ? clack_time_monotonic_ns() : now_ticks() * 100; }
int64_t clack_std_time_wall(uint32_t *nanos) { int64_t s, ns; split_ticks(now_ticks(), &s, &ns); *nanos = (uint32_t)ns; return s; }
/* Sleep() wakes with the clock of the system, up to 16 ms late; this timer does not, where there is one (Windows 10 1803). Either may be early. */
void clack_std_time_sleep(uint64_t secs, uint32_t nanos) {
    if (!secs && !nanos) return;
    int64_t now = clack_time_monotonic_ns(), until = secs > (uint64_t)(INT64_MAX - now) / 1000000000 - 1 ? INT64_MAX : now + (int64_t)secs * 1000000000 + nanos;
    HANDLE timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_MANUAL_RESET | CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    for (int64_t left; (left = until - clack_time_monotonic_ns()) > 0;) {
        if (left > INT64_C(1000000000000000)) left = INT64_C(1000000000000000);
        LARGE_INTEGER t = {.QuadPart = -(left + 99) / 100};
        if (!timer || !SetWaitableTimer(timer, &t, 0, NULL, NULL, FALSE) || WaitForSingleObject(timer, INFINITE) != WAIT_OBJECT_0) Sleep((DWORD)((left + 999999) / 1000000));
    }
    if (timer) CloseHandle(timer);
}
int64_t clack_std_thread_cpus(void) { DWORD n = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS); return n ? n : 1; }
void clack_std_thread_yield(void) { SwitchToThread(); }
void clack_std_thread_name(ClackString name) { wchar_t *w = win_wider(name.data, name.len); SetThreadDescription(GetCurrentThread(), w); clack_free(w); }

/* ---- open files ---- */
static int win_again(int fd) {  /* another handle for the same */
    if (win_is_socket(fd)) {
        WSAPROTOCOL_INFOW w;
        if (WSADuplicateSocketW(win_socket(fd), GetCurrentProcessId(), &w)) return win_failed((DWORD)WSAGetLastError());
        return win_fd((HANDLE)WSASocketW(w.iAddressFamily, w.iSocketType, w.iProtocol, &w, 0, WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT), true);
    }
    HANDLE h;
    return DuplicateHandle(GetCurrentProcess(), win_handle(fd), GetCurrentProcess(), &h, 0, FALSE, DUPLICATE_SAME_ACCESS) ? win_fd(h, false) : win_last();
}
int64_t clack_std_fd_dup(int64_t h) { int fd = win_again(fd_of(h)->fd); return fd < 0 ? FAIL : clack_std_fd_wrap(fd); }
int64_t clack_std_fd_seek(int64_t h, int64_t by, int64_t from) {
    LARGE_INTEGER a = {.QuadPart = by}, b;
    return SetFilePointerEx(win_handle(fd_of(h)->fd), a, &b, from == 0 ? FILE_BEGIN : from == 1 ? FILE_CURRENT : FILE_END) ? b.QuadPart : LAST;
}
int64_t clack_std_fd_sync(int64_t h, int64_t what) { (void)what; return FlushFileBuffers(win_handle(fd_of(h)->fd)) ? 0 : LAST; }
static int64_t set_readonly(HANDLE h, bool on) {
    FILE_BASIC_INFO b;
    if (!GetFileInformationByHandleEx(h, FileBasicInfo, &b, sizeof b)) return LAST;
    DWORD to = on ? b.FileAttributes | FILE_ATTRIBUTE_READONLY : b.FileAttributes & ~(DWORD)FILE_ATTRIBUTE_READONLY;
    b = (FILE_BASIC_INFO){.FileAttributes = to ? to : FILE_ATTRIBUTE_NORMAL};  /* a time of 0 stays as it is */
    return SetFileInformationByHandle(h, FileBasicInfo, &b, sizeof b) ? 0 : LAST;
}

/* what: 0 who may do what, 1 its size, 2 when it was changed, 3 a lock (a: 0 alone, 1 shared, 2 given back), 4 and more: 1 for the time of the
 * change, a, and 2 for that of the last use, b */
int64_t clack_std_fd_set(int64_t handle, int64_t what, int64_t a, int64_t b) {
    HANDLE h = win_handle(fd_of(handle)->fd);
    if (what == 0) return set_readonly(h, !(a & 0222));
    if (what == 1) {
        FILE_END_OF_FILE_INFO to = {.EndOfFile = {.QuadPart = a}};
        return SetFileInformationByHandle(h, FileEndOfFileInfo, &to, sizeof to) ? 0 : LAST;
    }
    if (what == 3) {
        OVERLAPPED all = {0};
        if (a == 2) return UnlockFileEx(h, 0, MAXDWORD, MAXDWORD, &all) ? 0 : LAST;
        return LockFileEx(h, (a ? 0 : LOCKFILE_EXCLUSIVE_LOCK) | (b ? LOCKFILE_FAIL_IMMEDIATELY : 0), 0, MAXDWORD, MAXDWORD, &all) ? 0 : b && GetLastError() == ERROR_LOCK_VIOLATION ? -(int64_t)WSAEWOULDBLOCK : LAST;
    }
    int sets = what == 2 ? 1 : (int)what - 4; FILETIME m = of_ns(a), u = of_ns(b);
    return SetFileTime(h, NULL, sets & 2 ? &u : NULL, sets & 1 ? &m : NULL) ? 0 : LAST;
}

/* ---- files by their path ---- */
/* An open handle for asking about what is there, or for changing it; also of a folder, and of a link itself where it is not followed. */
static HANDLE look_at(const wchar_t *at, DWORD access, bool follow) {
    return CreateFileW(at, access, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | (follow ? 0 : FILE_FLAG_OPEN_REPARSE_POINT), NULL);
}
static bool is_link(DWORD attributes, DWORD tag) { return attributes & FILE_ATTRIBUTE_REPARSE_POINT && (tag == IO_REPARSE_TAG_SYMLINK || tag == IO_REPARSE_TAG_MOUNT_POINT); }
static int64_t mode_of(DWORD attributes, DWORD tag) {
    int64_t may = attributes & FILE_ATTRIBUTE_READONLY ? 0444 : 0666;
    return is_link(attributes, tag) ? 0120000 | may : attributes & FILE_ATTRIBUTE_DIRECTORY ? 0040111 | may : 0100000 | may;
}
static int64_t put_stat(ClackVec *out, int64_t mode, int64_t size, FILETIME m, FILETIME a, FILETIME born, int64_t ino, int64_t dev, int64_t links) {
    int64_t v[18] = {mode, size};
    FILETIME t[] = {m, a, m, born};
    for (int i = 0; i < 4; ++i) split_ticks(ticks_of(t[i]), &v[2 + 2 * i], &v[3 + 2 * i]);
    v[12] = ino; v[13] = dev; v[14] = links; v[15] = (size + 511) / 512; v[16] = 4096;
    out->elem_size = sizeof(int64_t);
    for (size_t i = 0; i < sizeof v / sizeof *v; ++i) clack_vec_push_raw(out, &v[i]);
    return 0;
}
static int64_t stat_handle(HANDLE h, ClackVec *out) {
    BY_HANDLE_FILE_INFORMATION f; FILE_ATTRIBUTE_TAG_INFO tag = {0};
    if (!GetFileInformationByHandle(h, &f)) return LAST;
    if (f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) GetFileInformationByHandleEx(h, FileAttributeTagInfo, &tag, sizeof tag);
    return put_stat(out, mode_of(f.dwFileAttributes, tag.ReparseTag), (int64_t)((uint64_t)f.nFileSizeHigh << 32 | f.nFileSizeLow), f.ftLastWriteTime, f.ftLastAccessTime, f.ftCreationTime,
                    (int64_t)((uint64_t)f.nFileIndexHigh << 32 | f.nFileIndexLow), f.dwVolumeSerialNumber, f.nNumberOfLinks);
}
int64_t clack_std_fs_stat(ClackString p, bool follow, ClackVec *out) {
    PATH(at, p);
    HANDLE h = look_at(at, 0, follow);
    int64_t r;
    if (h != INVALID_HANDLE_VALUE) { r = stat_handle(h, out); CloseHandle(h); }
    else {
        r = LAST;
        WIN32_FIND_DATAW f; HANDLE found;
        /* A file that another program keeps for itself, such as the page file, can still be read about in its folder. */
        if (r == -ERROR_SHARING_VIOLATION && !wcspbrk(at, L"*?") && (found = FindFirstFileW(at, &f)) != INVALID_HANDLE_VALUE) {
            FindClose(found);
            if (!follow || !is_link(f.dwFileAttributes, f.dwReserved0))
                r = put_stat(out, mode_of(f.dwFileAttributes, f.dwReserved0), (int64_t)((uint64_t)f.nFileSizeHigh << 32 | f.nFileSizeLow), f.ftLastWriteTime, f.ftLastAccessTime, f.ftCreationTime, 0, 0, 1);
        }
    }
    DONE(at);
    return r;
}
int64_t clack_std_fs_fstat(int64_t h, ClackVec *out) { return stat_handle(win_handle(fd_of(h)->fd), out); }
/* flags: 1 read, 2 write, 4 append, 8 empty it, 16 make it, 32 make it and it must be new */
static int open_as(const wchar_t *at, int64_t how) {
    DWORD access = (how & 1 ? GENERIC_READ : 0) | (how & 4 ? FILE_GENERIC_WRITE & ~(DWORD)FILE_WRITE_DATA : how & 2 ? GENERIC_WRITE : 0);
    DWORD what = how & 32 ? CREATE_NEW : how & 16 ? OPEN_ALWAYS : how & 8 ? TRUNCATE_EXISTING : OPEN_EXISTING;
    if (what == TRUNCATE_EXISTING && !(access & GENERIC_WRITE)) access |= GENERIC_WRITE;
    HANDLE h = CreateFileW(at, access, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, what, how & 32 ? FILE_FLAG_OPEN_REPARSE_POINT : 0, NULL);  /* new: not where a link points to */
    if (h == INVALID_HANDLE_VALUE) return win_last();
    if (what == OPEN_ALWAYS && how & 8 && GetLastError() == ERROR_ALREADY_EXISTS) {  /* CREATE_ALWAYS would refuse one that is hidden */
        FILE_END_OF_FILE_INFO none = {{{0}}};
        if (!SetFileInformationByHandle(h, FileEndOfFileInfo, &none, sizeof none)) { int r = win_last(), e = errno; CloseHandle(h); errno = e; return r; }
    }
    return win_fd(h, false);
}
int64_t clack_std_fs_open(ClackString p, int64_t how, int64_t mode) {
    (void)mode;
    how &= 63;
    bool w = how & 2, a = how & 4;
    if (!(how & 7) || (!w && !a && how & 56) || (a && how & 8 && !(how & 32))) return how & 7 ? CUT_WITHOUT_WRITE : -(int64_t)ERROR_INVALID_PARAMETER;
    PATH(at, p);
    int fd = open_as(at, how);
    int64_t r = fd < 0 ? FAIL : clack_std_fd_wrap(fd);
    DONE(at);
    return r;
}
int64_t clack_std_fs_read(ClackString p, ClackVec *out) {
    PATH(at, p);
    int fd = open_as(at, 1);
    int64_t r = fd < 0 ? FAIL : 0;
    DONE(at);
    if (r < 0) return r;
    Fd f = {.fd = fd}; r = read_all(&f, out, -1);
    win_close(fd);
    return r;
}
int64_t clack_std_fs_write(ClackString p, ClackVec *b) {
    PATH(at, p);
    int fd = open_as(at, 2 | 8 | 16);
    int64_t r = fd < 0 ? FAIL : 0;
    DONE(at);
    if (r < 0) return r;
    Fd f = {.fd = fd}; r = write_all(&f, (const char *)b->data, b->len);
    win_close(fd);
    return r;
}
static bool is_folder(const wchar_t *at) { DWORD a = GetFileAttributesW(at); return a != INVALID_FILE_ATTRIBUTES && a & FILE_ATTRIBUTE_DIRECTORY; }
static int64_t make_all(ClackString p) {
    if (!p.len) return 0;
    wchar_t *at = win_path(p);
    int64_t r = CreateDirectoryW(at, NULL) ? 0 : LAST;
    if (r == -ERROR_PATH_NOT_FOUND) {
        bool up; ClackString above = clack_std_pure_path_part(p, 0, &up);
        if (up && above.len < p.len) { r = make_all(above); if (!r) r = CreateDirectoryW(at, NULL) ? 0 : LAST; }
        clack_str_drop(&above);
    }
    if (r && is_folder(at)) r = 0;
    DONE(at);
    return r;
}
int64_t clack_std_fs_mkdir(ClackString p, int64_t mode, bool all) {
    (void)mode;
    if (has_nul(p)) return HAS_NUL;
    if (all) return make_all(p);
    PATH(at, p);
    int64_t r = CreateDirectoryW(at, NULL) ? 0 : LAST;
    DONE(at);
    return r;
}
/* It is gone at once, also while somebody has it open, and also when it may only be read; where the disk does not know that, as ever. */
static int64_t let_go(HANDLE h) {
    struct { DWORD flags; } how = {0x1 | 0x2 | 0x10};  /* FILE_DISPOSITION_INFO_EX: delete, as POSIX does, also what may only be read */
    if (SetFileInformationByHandle(h, (FILE_INFO_BY_HANDLE_CLASS)21, &how, sizeof how)) return 0;
    if (GetLastError() == ERROR_DIR_NOT_EMPTY) return LAST;
    FILE_DISPOSITION_INFO gone = {TRUE};
    return SetFileInformationByHandle(h, FileDispositionInfo, &gone, sizeof gone) ? 0 : LAST;
}
static int64_t take_away(const wchar_t *at, bool folder) {
    HANDLE h = look_at(at, DELETE, false);
    if (h != INVALID_HANDLE_VALUE) {
        int64_t r = let_go(h);
        CloseHandle(h);
        if (!r || r == -ERROR_DIR_NOT_EMPTY) return r;
    }
    if (folder ? RemoveDirectoryW(at) : DeleteFileW(at)) return 0;
    return LAST;
}
/* What is called that in an open folder: itself, never what a link points to, also when somebody makes the folder a link meanwhile. */
static int64_t look_in(HANDLE folder, wchar_t *name, DWORD bytes, DWORD access, HANDLE *out) {
    typedef NTSTATUS (NTAPI *Open)(HANDLE *, ACCESS_MASK, OBJECT_ATTRIBUTES *, IO_STATUS_BLOCK *, ULONG, ULONG);
    typedef ULONG (NTAPI *Code)(NTSTATUS);
    HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    Open open = (Open)(void (*)(void))GetProcAddress(nt, "NtOpenFile"); Code code = (Code)(void (*)(void))GetProcAddress(nt, "RtlNtStatusToDosError");
    UNICODE_STRING called = {(USHORT)bytes, (USHORT)bytes, name}; IO_STATUS_BLOCK said;
    OBJECT_ATTRIBUTES what = {.Length = sizeof what, .RootDirectory = folder, .ObjectName = &called, .Attributes = 0x1000 /* OBJ_DONT_REPARSE */};
    for (;;) {
        NTSTATUS s = open(out, access | SYNCHRONIZE, &what, &said, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0x200000 | 0x20 /* the link itself, one call at a time */);
        if (s >= 0) return 0;
        if ((ULONG)s == 0xC000000D && what.Attributes) { what.Attributes = 0; continue; }  /* Windows 10 before 1607 does not know that */
        return (ULONG)s == 0xC0000056 ? -ERROR_FILE_NOT_FOUND : -(int64_t)code(s);          /* it is being deleted already */
    }
}
/* All goes by what is open, not by its path: somebody who puts a link in the place of a folder does not lead this to other files. */
static int64_t remove_all(HANDLE h) {
    enum { ROOM = 16384 };
    FILE_ATTRIBUTE_TAG_INFO is; int64_t r = 0;
    if (!GetFileInformationByHandleEx(h, FileAttributeTagInfo, &is, sizeof is)) return LAST;
    if (is_link(is.FileAttributes, is.ReparseTag)) return let_go(h);
    uint8_t *page = clack_alloc(ROOM);
    for (int again = 0;; ++again) {
        for (FILE_INFO_BY_HANDLE_CLASS next = FileIdBothDirectoryRestartInfo; !r; next = FileIdBothDirectoryInfo) {
            if (!GetFileInformationByHandleEx(h, next, page, ROOM)) {
                if (GetLastError() != ERROR_NO_MORE_FILES && GetLastError() != ERROR_FILE_NOT_FOUND) r = LAST;
                break;
            }
            for (FILE_ID_BOTH_DIR_INFO *f = (void *)page;; f = (void *)((uint8_t *)f + f->NextEntryOffset)) {
                DWORD n = f->FileNameLength / 2; HANDLE one;
                bool folder = f->FileAttributes & FILE_ATTRIBUTE_DIRECTORY;
                if (!(f->FileName[0] == '.' && (n == 1 || (n == 2 && f->FileName[1] == '.'))) &&
                    !(r = look_in(h, f->FileName, f->FileNameLength, DELETE | (folder ? FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES : 0), &one))) {
                    r = folder ? remove_all(one) : let_go(one);
                    CloseHandle(one);
                }
                if (r == -ERROR_FILE_NOT_FOUND) r = 0;
                if (r || !f->NextEntryOffset) break;
            }
        }
        if (r || (r = let_go(h)) != -ERROR_DIR_NOT_EMPTY || again == 4) break;  /* somebody has put something in meanwhile */
        r = 0;
        Sleep((DWORD)again);
    }
    clack_free(page);
    return r;
}
/* what: 0 a file, 1 an empty directory, 2 a directory with all in it */
int64_t clack_std_fs_remove(ClackString p, int64_t what) {
    PATH(at, p);
    DWORD a = GetFileAttributesW(at);
    int64_t r = a == INVALID_FILE_ATTRIBUTES ? LAST : !what && a & FILE_ATTRIBUTE_DIRECTORY && !(a & FILE_ATTRIBUTE_REPARSE_POINT) ? -(int64_t)ERROR_ACCESS_DENIED :
        what && !(a & FILE_ATTRIBUTE_DIRECTORY) ? -(int64_t)ERROR_DIRECTORY : what < 2 ? take_away(at, what == 1) : 0;
    if (!r && what == 2) {
        HANDLE h = look_at(at, DELETE | FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES | SYNCHRONIZE, false);
        if (h == INVALID_HANDLE_VALUE) r = LAST; else { r = remove_all(h); CloseHandle(h); }
    }
    DONE(at);
    return r;
}
/* what: 0 another name, 1 one more name, 2 a link, 3 a link to a folder */
int64_t clack_std_fs_two(ClackString a, ClackString b, int64_t what) {
    if (has_nul(b)) return HAS_NUL;
    PATH(x, a); wchar_t *y = win_path(b);
    int64_t r = 0;
    if (what == 0) {
        if (!MoveFileExW(x, y, MOVEFILE_REPLACE_EXISTING)) {
            r = LAST;
            HANDLE h = r == -ERROR_ACCESS_DENIED ? look_at(x, DELETE | SYNCHRONIZE, false) : INVALID_HANDLE_VALUE;  /* over a file that somebody has open */
            if (h != INVALID_HANDLE_VALUE) {
                size_t n = wcslen(y) * sizeof *y, room = offsetof(FILE_RENAME_INFO, FileName) + n + sizeof *y;
                FILE_RENAME_INFO *to = clack_calloc(1, room);
                *(DWORD *)(void *)to = 0x1 | 0x2;  /* put it in the place of the other, as POSIX does */
                to->FileNameLength = (DWORD)n; memcpy(to->FileName, y, n);
                if (SetFileInformationByHandle(h, (FILE_INFO_BY_HANDLE_CLASS)22, to, (DWORD)room)) r = 0;
                clack_free(to); CloseHandle(h);
            }
        }
    } else if (what == 1) r = CreateHardLinkW(y, x, NULL) ? 0 : LAST;
    else {
        wchar_t *to = win_wider(a.data, a.len);  /* as it was written: it may be from the link's folder */
        DWORD how = what == 3 ? SYMBOLIC_LINK_FLAG_DIRECTORY : 0;
        if (!CreateSymbolicLinkW(y, to, how | SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE)) r = LAST;
        if (r == -ERROR_INVALID_PARAMETER) r = CreateSymbolicLinkW(y, to, how) ? 0 : LAST;
        clack_free(to);
    }
    DONE(x); clack_free(y);
    return r;
}
static DWORD CALLBACK copied_so_far(LARGE_INTEGER all, LARGE_INTEGER done, LARGE_INTEGER a, LARGE_INTEGER b, DWORD stream, DWORD why, HANDLE from, HANDLE to, void *size) {
    (void)all; (void)a; (void)b; (void)why; (void)from; (void)to;
    if (stream == 1) *(int64_t *)size = done.QuadPart;
    return PROGRESS_CONTINUE;
}
int64_t clack_std_fs_copy(ClackString a, ClackString b) {
    if (has_nul(b)) return HAS_NUL;
    PATH(x, a); wchar_t *y = win_path(b);
    int64_t size = 0, r = CopyFileExW(x, y, copied_so_far, &size, NULL, 0) ? 0 : LAST;
    WIN32_FILE_ATTRIBUTE_DATA is;  /* not every system calls back for a small one */
    if (!r) r = size || !GetFileAttributesExW(y, GetFileExInfoStandard, &is) ? size : (int64_t)((uint64_t)is.nFileSizeHigh << 32 | is.nFileSizeLow);
    DONE(x); clack_free(y);
    return r;
}
static int64_t where_it_leads(HANDLE h, ClackString *out) {
    union { struct { DWORD tag; WORD size, none, at, len, print_at, print_len; } head; BYTE b[MAXIMUM_REPARSE_DATA_BUFFER_SIZE]; } *d = clack_alloc(sizeof *d);
    DWORD got; int64_t r = 0;
    if (!DeviceIoControl(h, FSCTL_GET_REPARSE_POINT, NULL, 0, d, sizeof *d, &got, NULL)) r = LAST;
    else if (!is_link(FILE_ATTRIBUTE_REPARSE_POINT, d->head.tag)) r = -(int64_t)ERROR_NOT_A_REPARSE_POINT;
    else {
        bool sym = d->head.tag == IO_REPARSE_TAG_SYMLINK; DWORD flags = 0;
        if (sym) memcpy(&flags, d->b + 16, sizeof flags);
        wchar_t *to = (wchar_t *)(void *)(d->b + (sym ? 20 : 16) + d->head.at); int n = d->head.len / (int)sizeof *to;
        if (!(flags & 1) && n >= 4 && !wcsncmp(to, L"\\??\\", 4)) { if (n >= 6 && to[5] == ':') to += 4, n -= 4; else to[1] = '\\'; }  /* the system's own way to write a whole path */
        *out = win_text(to, n);
    }
    clack_free(d);
    return r;
}
/* what: 0 where a link leads, 1 the real path, which begins with \\?\ */
ClackString clack_std_fs_link_text(ClackString p, int64_t what, int64_t *e) {
    ClackString out = none();
    *e = HAS_NUL;
    if (has_nul(p)) return out;
    wchar_t *at = win_path(p);
    HANDLE h = look_at(at, 0, what != 0);
    clack_free(at);
    *e = h == INVALID_HANDLE_VALUE ? LAST : 0;
    if (*e) return out;
    if (!what) *e = where_it_leads(h, &out);
    else {
        DWORD room = GetFinalPathNameByHandleW(h, NULL, 0, 0);
        wchar_t *w = clack_alloc(((size_t)room + 1) * sizeof *w);
        DWORD n = room ? GetFinalPathNameByHandleW(h, w, room + 1, 0) : 0;
        if (!n || n > room) *e = LAST; else out = win_text(w, (int)n);
        clack_free(w);
    }
    CloseHandle(h);
    return out;
}
int64_t clack_std_fs_chmod(ClackString p, int64_t mode) {
    PATH(at, p);
    HANDLE h = look_at(at, FILE_READ_ATTRIBUTES | FILE_WRITE_ATTRIBUTES, true);
    int64_t r = h == INVALID_HANDLE_VALUE ? LAST : set_readonly(h, !(mode & 0222));
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    DONE(at);
    return r;
}
int64_t clack_std_fs_chown(ClackString p, int64_t uid, int64_t gid, bool follow) { (void)p; (void)uid; (void)gid; (void)follow; return -(int64_t)ERROR_CALL_NOT_IMPLEMENTED; }
static int64_t list(ClackString p, ClackVec *out) {
    if (!p.len) return -(int64_t)ERROR_PATH_NOT_FOUND;
    ClackString all = clack_std_pure_path_join(p, CLACK_STR("*", 1));
    if (has_nul(all)) { clack_str_drop(&all); return HAS_NUL; }
    wchar_t *at = win_path(all); clack_str_drop(&all);
    WIN32_FIND_DATAW f; HANDLE d = FindFirstFileExW(at, FindExInfoBasic, &f, FindExSearchNameMatch, NULL, 0);
    int64_t r = d == INVALID_HANDLE_VALUE ? LAST : 0;
    clack_free(at);
    if (r) { wchar_t *w = win_path(p); if (r == -ERROR_FILE_NOT_FOUND && is_folder(w)) r = 0; clack_free(w); return r; }  /* the root of an empty disk has not even `.` */
    do {
        if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L"..")) continue;
        push_text(out, win_text(f.cFileName, -1));
        push_text(out, clack_str_from_i64(mode_of(f.dwFileAttributes, f.dwReserved0)));
        push_text(out, clack_str_from_i64(0));
    } while (FindNextFileW(d, &f));
    r = GetLastError() == ERROR_NO_MORE_FILES ? 0 : LAST;
    FindClose(d);
    return r;
}
/* For each: its name, its type, its number. */
ClackVec clack_std_fs_list(ClackString p, int64_t *e) { ClackVec out = clack_vec_new(sizeof(ClackString)); *e = list(p, &out); return out; }

/* ---- the environment ---- */
ClackString clack_std_env_get(ClackString k, bool *ok) {
    ClackString out = none();
    *ok = false;
    if (has_nul(k)) return out;
    wchar_t *name = win_wider(k.data, k.len);
    for (DWORD room = 256;;) {
        wchar_t *w = clack_alloc(room * sizeof *w);
        SetLastError(0);
        DWORD n = GetEnvironmentVariableW(name, w, room);
        if (n < room) { *ok = n || !GetLastError(); if (*ok) out = win_text(w, (int)n); clack_free(w); break; }
        clack_free(w); room = n;
    }
    clack_free(name);
    return out;
}
void clack_std_env_put(ClackString k, ClackString v, bool there) {
    bool bad = has_nul(k) || has_nul(v); wchar_t *name = win_wider(k.data, bad ? 0 : k.len), *value = win_wider(v.data, bad ? 0 : v.len);
    if (bad) SetLastError(ERROR_INVALID_PARAMETER);
    if (bad || (!SetEnvironmentVariableW(name, there ? value : NULL) && (there || GetLastError() != ERROR_ENVVAR_NOT_FOUND))) {
        ClackString why = win_why(GetLastError());
        clack_panic_fmt("std/env", 0, "failed to %s environment variable `%.*s`: %.*s", there ? "set" : "remove", (int)k.len, k.data ? k.data : "", (int)why.len, why.data);
    }
    clack_free(name); clack_free(value);
}
ClackVec clack_std_env_all(void) {
    ClackVec out = clack_vec_new(sizeof(ClackString));
    wchar_t *all = GetEnvironmentStringsW();
    for (wchar_t *e = all; e && *e; e += wcslen(e) + 1) {
        const wchar_t *eq = wcschr(e + 1, '=');  /* the system has some whose names begin with one */
        if (!eq) continue;
        push_text(&out, win_text(e, (int)(eq - e)));
        push_text(&out, win_text(eq + 1, -1));
    }
    if (all) FreeEnvironmentStringsW(all);
    return out;
}
/* what: 0 where we are, 1 this program, 2 for temporary files, 3 home */
ClackString clack_std_env_dir(int64_t what, int64_t *e) {
    *e = 0;
    if (what == 3) {
        bool ok; ClackString v = clack_std_env_get(CLACK_STR("USERPROFILE", 11), &ok);
        if (ok && v.len) return v;
        clack_str_drop(&v);
        *e = -1;
        return none();
    }
    for (DWORD room = 512;; room *= 2) {
        wchar_t *w = clack_alloc(room * sizeof *w);
        SetLastError(0);
        DWORD n = what == 0 ? GetCurrentDirectoryW(room, w) : what == 1 ? GetModuleFileNameW(NULL, w, room) : GetTempPathW(room, w);
        if (!n) { *e = LAST; clack_free(w); return none(); }
        ClackString s = n < room ? win_text(w, (int)n) : none();
        clack_free(w);
        if (n < room) return s;
    }
}
int64_t clack_std_env_chdir(ClackString p) { if (has_nul(p)) return HAS_NUL; wchar_t *at = win_wider(p.data, p.len); int64_t r = SetCurrentDirectoryW(at) ? 0 : LAST; clack_free(at); return r; }

/* ---- processes ---- */
int64_t clack_std_proc_id(int64_t what) {
    if (what != 1) return what == 2 ? (int64_t)GetLastError() : (int64_t)GetCurrentProcessId();
    struct { LONG status; void *peb; ULONG_PTR affinity; LONG priority; ULONG_PTR pid, parent; } is = {0}; ULONG n;
    LONG (WINAPI *ask)(HANDLE, int, void *, ULONG, ULONG *) = (LONG (WINAPI *)(HANDLE, int, void *, ULONG, ULONG *))(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationProcess");
    return ask && !ask(GetCurrentProcess(), 0, &is, sizeof is, &n) ? (int64_t)is.parent : 0;
}
void clack_std_proc_exit(int32_t code) { clack_io_flush(); exit(code); }
void clack_std_proc_abort(void) { abort(); }
typedef struct { atomic_long users; HANDLE h; DWORD pid; bool ends; } Proc;
static Proc *proc_of(int64_t h) { return (Proc *)(intptr_t)h; }
int64_t clack_std_proc_keep(int64_t h) { if (h) atomic_fetch_add_explicit(&proc_of(h)->users, 1, memory_order_relaxed); return h; }
void clack_std_proc_drop(int64_t h) {
    if (!h || atomic_fetch_sub_explicit(&proc_of(h)->users, 1, memory_order_acq_rel) != 1) return;
    Proc *p = proc_of(h);
    if (p->ends) { TerminateProcess(p->h, 1); WaitForSingleObject(p->h, INFINITE); }
    CloseHandle(p->h);
    clack_free(p);
}
/* The program ends with the last one who holds it. */
void clack_std_proc_ends(int64_t h) { proc_of(h)->ends = true; }
int64_t clack_std_proc_pid(int64_t h) { return proc_of(h)->pid; }
int64_t clack_std_proc_wait(int64_t h, bool block, int64_t *raw) {
    Proc *p = proc_of(h); DWORD code; bool look = block && clack_stoppable();
    for (int64_t ms = 1;; ms = ms < 16 ? ms * 2 : 20) {
        DWORD r = WaitForSingleObject(p->h, block && !look ? INFINITE : 0);
        if (r == WAIT_FAILED) return LAST;
        if (r == WAIT_OBJECT_0) break;
        if (!look) return 0;
        if (cut_short()) return FAIL;
        clack_stop_ops->nap(ms);
    }
    if (!GetExitCodeProcess(p->h, &code)) return LAST;
    *raw = (int32_t)code;
    return 1;
}
int64_t clack_std_proc_kill(int64_t h) {
    Proc *p = proc_of(h);
    if (TerminateProcess(p->h, 1)) return 0;
    int64_t r = LAST;
    return r == -ERROR_ACCESS_DENIED && WaitForSingleObject(p->h, 0) == WAIT_OBJECT_0 ? 0 : r;  /* it is over */
}

static ClackString at_text(ClackVec *v, size_t i) { return ((ClackString *)v->data)[i]; }
/* how: for each of the three streams 1 ours, 2 none, 3 a pipe, 4 this file; then the group, whether only `envs` is there, and the flags of CreateProcess. */
int64_t clack_std_proc_spawn(ClackString program, ClackVec *args, ClackVec *envs, ClackVec *how, ClackString dir, bool hold, ClackVec *out) {
    const int64_t *h = (const int64_t *)(const void *)how->data; int ours[3] = {-1, -1, -1}; HANDLE theirs[3] = {0};
    bool bad = has_nul(program) || has_nul(dir); int64_t r = 0;
    if (hold) return -(int64_t)ERROR_CALL_NOT_IMPLEMENTED;  /* pre_exec: there is no moment between the two */
    for (size_t i = 0; i < args->len; ++i) bad |= has_nul(at_text(args, i));
    for (size_t i = 0; i < envs->len; ++i) bad |= has_nul(at_text(envs, i));
    if (bad) return HAS_NUL;
    clack_io_flush();
    for (int i = 0; i < 3 && !r; ++i) {
        int64_t kind = h[2 * i];
        if (kind == 1) theirs[i] = clack_win_for_child(win_handle(i));
        if (kind == 2) {
            SECURITY_ATTRIBUTES give = {sizeof give, NULL, TRUE};
            theirs[i] = CreateFileW(L"NUL", i ? GENERIC_WRITE : GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &give, OPEN_EXISTING, 0, NULL);
            if (theirs[i] == INVALID_HANDLE_VALUE) { theirs[i] = NULL; r = LAST; }
        }
        if (kind == 3) {
            int v[2];
            if (win_pipe(v)) { r = FAIL; break; }
            theirs[i] = clack_win_for_child(win_handle(v[i ? 1 : 0])); ours[i] = v[i ? 0 : 1]; win_close(v[i ? 1 : 0]);
        }
        if (kind == 4 && !(theirs[i] = clack_win_for_child(win_handle(fd_of(h[2 * i + 1])->fd)))) r = LAST;
    }
    PROCESS_INFORMATION made;
    if (r) { for (int i = 0; i < 3; ++i) if (theirs[i]) CloseHandle(theirs[i]); }
    else r = clack_win_start(program, args, envs->len ? envs : NULL, h[7] != 0, dir, (h[6] >= 0 ? CREATE_NEW_PROCESS_GROUP : 0) | (h[8] > 0 ? (DWORD)h[8] : 0), theirs, NULL, &made);
    out->elem_size = sizeof(int64_t);
    for (int i = 0; i < 3; ++i) {
        if (r < 0) { if (ours[i] >= 0) win_close(ours[i]); continue; }
        int64_t f = ours[i] >= 0 ? clack_std_fd_wrap(ours[i]) : 0;
        clack_vec_push_raw(out, &f);
    }
    if (r < 0) return r;
    Proc *p = clack_calloc(1, sizeof *p);
    atomic_init(&p->users, 1); p->h = made.hProcess; p->pid = made.dwProcessId;
    return (int64_t)(intptr_t)p;
}
void clack_std_proc_go(int64_t e) { (void)e; }
int64_t clack_std_proc_exec(ClackString program, ClackVec *args, ClackVec *envs, ClackVec *how, ClackString dir) {
    (void)program; (void)args; (void)envs; (void)how; (void)dir;
    return -(int64_t)ERROR_CALL_NOT_IMPLEMENTED;
}
/* Reads both to their ends at the same time, so that neither fills up while the other is waited for. */
typedef struct { Fd *f; ClackVec *to; int64_t r; } Side;
static void *read_side(void *x) { Side *s = x; s->r = read_all(s->f, s->to, -1); return NULL; }
int64_t clack_std_proc_both(int64_t a, ClackVec *x, int64_t b, ClackVec *y) {
    x->elem_size = y->elem_size = 1;
    if (!a || !b) return a ? read_all(fd_of(a), x, -1) : b ? read_all(fd_of(b), y, -1) : 0;
    if (!clack_stoppable()) {
        Side other = {fd_of(b), y, 0}; pthread_t t;
        if (!pthread_create(&t, NULL, read_side, &other)) { int64_t r = read_all(fd_of(a), x, -1); pthread_join(t, NULL); return r < 0 ? r : other.r < 0 ? other.r : 0; }
    }
    struct win_pollfd p[2] = {{fd_of(a)->fd, POLLIN, 0}, {fd_of(b)->fd, POLLIN, 0}};
    ClackVec *to[2] = {x, y};
    while (p[0].fd >= 0 || p[1].fd >= 0) {
        int n = win_poll(p, 2, 20);
        if (cut_short() || n < 0) return FAIL;
        for (int i = 0; i < 2; ++i) {
            if (p[i].fd < 0 || !p[i].revents) continue;
            clack_vec_reserve(to[i], 65536);
            int64_t r = read_some(p[i].fd, (char *)to[i]->data + to[i]->len, 65536);
            if (r < 0) return r;
            if (!r) p[i].fd = -1;
            to[i]->len += (size_t)r;
        }
    }
    return 0;
}
