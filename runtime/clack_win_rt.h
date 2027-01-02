/* The part of clack_rt.c that is another one on Windows: the start of a program, the console, and how other programs are run. Apache-2.0 */
unsigned char clack_win_nonblock[WIN_HANDLES];
DWORD clack_win_main;

/* ---- the start ---- */
/* What a console had before: what is printed is UTF-8 with the colors of a terminal, and whoever comes after gets it back as it was. */
static struct { UINT page; DWORD mode[2]; bool has[2]; } console_was;
static void console_back(void) {
    for (int i = 0; i < 2; ++i) if (console_was.has[i]) SetConsoleMode(win_handle(i + 1), console_was.mode[i]);
    if (console_was.page) SetConsoleOutputCP(console_was.page);
}
static void console_begin(void) {
    for (int i = 0; i < 2; ++i) if ((console_was.has[i] = GetConsoleMode(win_handle(i + 1), &console_was.mode[i])))
        SetConsoleMode(win_handle(i + 1), console_was.mode[i] | ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    if (!console_was.has[0] && !console_was.has[1]) return;
    console_was.page = GetConsoleOutputCP();
    SetConsoleOutputCP(CP_UTF8);
    atexit(console_back);
}
/* The arguments in UTF-8: what `main` gets has lost every character that the system's old character set does not have. The rules are those of
 * Microsoft's C: 2n backslashes and a quote are n backslashes and a quote that counts, one more backslash makes it an ordinary one. */
static char **win_arguments(int *count) {
    const wchar_t *s = GetCommandLineW(); size_t n = 0, room = 8;
    wchar_t *one = clack_alloc((wcslen(s) + 1) * sizeof *one);
    char **all = clack_alloc(room * sizeof *all);
    for (bool first = true; first || *s; first = false) {
        size_t len = 0; bool quoted = false;
        for (; *s && (quoted || (*s != ' ' && *s != '\t')); ++s) {
            size_t back = 0;
            while (!first && s[back] == '\\') ++back;
            if (back && s[back] != '"') { while (back--) one[len++] = '\\'; while (s[1] == '\\') ++s; continue; }
            for (size_t i = 0; i < back / 2; ++i) one[len++] = '\\';
            s += back;
            if (*s != '"' || back % 2) one[len++] = *s;
            else if (!first && quoted && s[1] == '"') one[len++] = *s++;
            else quoted = !quoted;
        }
        while (*s == ' ' || *s == '\t') ++s;
        if (n + 1 == room) all = clack_realloc(all, (room *= 2) * sizeof *all);
        all[n++] = win_narrow(one, (int)len, NULL);
    }
    all[n] = NULL; *count = (int)n;
    clack_free(one);
    return all;
}

/* ---- starting a program ---- */
typedef struct { wchar_t *at; size_t len, cap; } Wide;
static void wide_put(Wide *w, const wchar_t *s, size_t n) {
    if (w->len + n + 2 > w->cap) w->at = clack_realloc(w->at, (w->cap = 2 * (w->len + n) + 64) * sizeof *w->at);
    memcpy(w->at + w->len, s, n * sizeof *s); w->len += n; w->at[w->len] = w->at[w->len + 1] = 0;
}
static void wide_text(Wide *w, const wchar_t *s) { wide_put(w, s, wcslen(s)); }
/* One argument, so that the program reads back the same: as Rust writes it, in quotes only where it must be. */
static void put_arg(Wide *w, ClackString s) {
    wchar_t *a = win_wider(s.data, s.len); bool quoted = !*a || wcspbrk(a, L" \t"); size_t back = 0;
    if (quoted) wide_text(w, L"\"");
    for (const wchar_t *c = a; *c; ++c) {
        if (*c == '\\') ++back;
        else { if (*c == '"') for (size_t i = 0; i <= back; ++i) wide_text(w, L"\\"); back = 0; }
        wide_put(w, c, 1);
    }
    if (quoted) { for (size_t i = 0; i < back; ++i) wide_text(w, L"\\"); wide_text(w, L"\""); }
    clack_free(a);
}
/* An argument of a .bat or .cmd, which cmd.exe reads by rules of its own. */
static void put_bat_arg(Wide *w, ClackString s) {
    static const wchar_t *const plain = L"#$*+-./:?@\\_";
    wchar_t *a = win_wider(s.data, s.len); size_t n = wcslen(a), back = 0; bool quoted = !n || a[n - 1] == '\\';
    for (size_t i = 0; i < n && !quoted; ++i) quoted = a[i] < 128 ? !iswalnum(a[i]) && !wcschr(plain, a[i]) : iswcntrl(a[i]) != 0;
    if (quoted) wide_text(w, L"\"");
    for (size_t i = 0; i < n; ++i) {
        if (a[i] == '\\') ++back;
        else {
            if (a[i] == '"') { for (size_t k = 0; k < back; ++k) wide_text(w, L"\\"); wide_text(w, L"\""); }
            else if (a[i] == '%') wide_text(w, L"%%cd:~,");
            back = 0;
        }
        wide_put(w, a + i, 1);
    }
    if (quoted) { for (size_t k = 0; k < back; ++k) wide_text(w, L"\\"); wide_text(w, L"\""); }
    clack_free(a);
}
static bool there_is(const wchar_t *at) { return GetFileAttributesW(at) != INVALID_FILE_ATTRIBUTES; }
static bool ends_in(const wchar_t *s, const wchar_t *end) { size_t n = wcslen(s), m = wcslen(end); return n >= m && !_wcsicmp(s + n - m, end); }
/* The program in the first of these folders that has it. */
static wchar_t *in_folders(const wchar_t *all, const wchar_t *name, const wchar_t *end) {
    while (all && *all) {
        const wchar_t *to = all; bool quote = false;
        Wide w = {0};
        for (; *to && (quote || *to != ';'); ++to) if (*to == '"') quote = !quote; else wide_put(&w, to, 1);
        if (w.len) {
            if (w.at[w.len - 1] != '\\' && w.at[w.len - 1] != '/') wide_text(&w, L"\\");
            wide_text(&w, name); wide_text(&w, end);
            if (there_is(w.at)) return w.at;
        }
        clack_free(w.at);
        all = *to ? to + 1 : to;
    }
    return NULL;
}
/* What the system says of itself, in as many characters as it takes: the folder of this program, one of the system's two, or our PATH. */
static wchar_t *place_of(int what) {
    for (DWORD room = 512;; room *= 2) {
        wchar_t *w = clack_alloc(room * sizeof *w);
        DWORD n = what == 0 ? GetModuleFileNameW(NULL, w, room) : what == 1 ? GetSystemDirectoryW(w, room) : what == 2 ? GetWindowsDirectoryW(w, room) : GetEnvironmentVariableW(L"PATH", w, room);
        if (n < room) {
            w[n] = 0;
            wchar_t *end = what ? NULL : wcsrchr(w, '\\'); if (end) *end = 0;
            return w;
        }
        clack_free(w);
    }
}
/* A batch file, as the system sees it: it drops dots and spaces at the end of a name, so `x.bat. ` is one. NULL: it is none. clack_free() */
static wchar_t *batch_file(const wchar_t *exe) {
    DWORD room = wcsncmp(exe, L"\\\\?\\", 4) ? GetFullPathNameW(exe, 0, NULL, NULL) : 0; size_t n = wcslen(exe) + 1;
    wchar_t *full = clack_alloc((room > n ? room : n) * sizeof *full);
    if (!room || !GetFullPathNameW(exe, room, full, NULL)) memcpy(full, exe, n * sizeof *full);
    if (ends_in(full, L".bat") || ends_in(full, L".cmd")) return full;
    clack_free(full);
    return NULL;
}
/* Which file a name stands for, as Rust looks for it: the PATH that the new program gets, if it gets one of its own; the folder of this program;
 * the folders of the system; our PATH. `.exe` need not be written. NULL: there is none. */
static wchar_t *which(ClackString program, const wchar_t *path) {
    wchar_t *name = win_wider(program.data, program.len), *found = NULL;
    const wchar_t *exe = ends_in(name, L".exe") ? L"" : L".exe";
    if (wcspbrk(name, L"\\/") || (*name && name[1] == ':')) {
        ClackString full = clack_str_concat(program, *exe ? CLACK_STR(".exe", 4) : CLACK_STR("", 0));
        found = win_path(full); clack_str_drop(&full);
        if (!there_is(found)) { clack_free(found); found = win_path(program); }
        clack_free(name);
        return found;
    }
    if (!*name) { clack_free(name); return NULL; }
    if (wcschr(name, '.')) exe = L"";
    found = in_folders(path, name, exe);
    for (int i = 0; i < 4 && !found; ++i) { wchar_t *w = place_of(i); found = in_folders(w, name, exe); clack_free(w); }
    clack_free(name);
    return found;
}
static ClackString at_text(ClackVec *v, size_t i) { return ((ClackString *)v->data)[i]; }
typedef struct { wchar_t *line; } Var;
static int by_name(const void *a, const void *b) {
    const wchar_t *x = ((const Var *)a)->line, *y = ((const Var *)b)->line;
    return CompareStringOrdinal(x, (int)(wcschr(x + 1, '=') - x), y, (int)(wcschr(y + 1, '=') - y), TRUE) - 2;
}
/* The variables of the new program, sorted by name as the system wants them; *path is what it says for PATH, if that was set. */
static wchar_t *variables(ClackVec *envs, bool bare, wchar_t **path) {
    size_t set = envs ? envs->len : 0;
    wchar_t *all = bare ? NULL : GetEnvironmentStringsW(); Var *v = NULL; size_t n = 0, had = 0;
    for (wchar_t *e = all; e && *e; e += wcslen(e) + 1) ++had;
    v = clack_calloc(had + set / 2 + 1, sizeof *v);
    for (wchar_t *e = all; e && *e; e += wcslen(e) + 1) if (wcschr(e + 1, '=')) v[n++].line = _wcsdup(e);
    if (all) FreeEnvironmentStringsW(all);
    for (size_t i = 0; i + 1 < set; i += 2) {
        ClackString k = at_text(envs, i), to = at_text(envs, i + 1);  /* what is set begins with `=`; what is empty is taken away */
        if (!k.len) continue;
        ClackString both = clack_str_concat(k, to.len ? to : CLACK_STR("=", 1));
        Var one = {win_wider(both.data, both.len)}, own; clack_str_drop(&both);
        own.line = _wcsdup(one.line); clack_free(one.line);
        for (size_t j = 0; j < n; ++j) if (!by_name(&v[j], &own)) { free(v[j].line); v[j--] = v[--n]; }
        if (!_wcsnicmp(own.line, L"PATH=", 5)) { clack_free(*path); *path = to.len ? win_wider(to.data + 1, to.len - 1) : NULL; }
        if (to.len) v[n++] = own; else free(own.line);
    }
    qsort(v, n, sizeof *v, by_name);
    Wide w = {0}; wide_text(&w, L"");
    for (size_t i = 0; i < n; ++i) { wide_put(&w, v[i].line, wcslen(v[i].line) + 1); free(v[i].line); }
    if (!n) wide_put(&w, L"\0", 1);
    clack_free(v);
    return w.at;
}
/* A handle that the new program gets: a copy, so that ours stays our own. NULL where there is none. */
HANDLE clack_win_for_child(HANDLE h) {
    HANDLE out = NULL;
    if (!h || h == INVALID_HANDLE_VALUE) return NULL;
    return DuplicateHandle(GetCurrentProcess(), h, GetCurrentProcess(), &out, 0, TRUE, DUPLICATE_SAME_ACCESS) ? out : NULL;
}
/* theirs: its three streams, copies made with for_child, which are closed here. ends: a job in which it and all that it starts end together. */
int64_t clack_win_start(ClackString program, ClackVec *args, ClackVec *envs, bool bare, ClackString dir, DWORD flags, HANDLE theirs[3], HANDLE ends, PROCESS_INFORMATION *made) {
    wchar_t *path = NULL, *block = envs || bare ? variables(envs, bare, &path) : NULL, *exe = NULL, *batch = NULL, *cwd = dir.len ? win_wider(dir.data, dir.len) : NULL;
    bool shell = program.len == sizeof CLACK_WIN_SHELL - 1 && !memcmp(program.data, CLACK_WIN_SHELL, program.len);
    if (!shell) exe = which(program, path);
    Wide line = {0}; int64_t r = exe || shell ? 0 : CLACK_WIN_NO_PROGRAM;
    clack_free(path);
    if (shell) {
        ClackString said = args->len > 1 ? at_text(args, 1) : CLACK_STR("", 0); wchar_t *w = win_wider(said.data, said.len), *system = place_of(1);
        wide_text(&line, L"" CLACK_WIN_SHELL " \""); wide_text(&line, w); wide_text(&line, L"\"");
        Wide cmd = {0};
        wide_text(&cmd, system); wide_text(&cmd, L"\\cmd.exe");
        clack_free(w); clack_free(system); exe = cmd.at;
    } else if (exe && (batch = batch_file(exe))) {
        if (wcschr(batch, '"')) r = CLACK_WIN_BAT_NAME;  /* no file has one, and what follows it would be a command of its own */
        wide_text(&line, L"cmd.exe /e:ON /v:OFF /d /c \"\""); wide_text(&line, !wcsncmp(batch, L"\\\\?\\", 4) ? batch + 4 : batch); wide_text(&line, L"\"");
        for (size_t i = 1; i < args->len; ++i) {
            ClackString a = at_text(args, i);
            if (a.len && (memchr(a.data, '\r', a.len) || memchr(a.data, '\n', a.len))) r = CLACK_WIN_BAT_ARGUMENT;  /* cmd.exe has no way to write one */
            wide_text(&line, L" "); put_bat_arg(&line, a);
        }
        wide_text(&line, L"\"");
        Wide cmd = {0}; wchar_t *system = place_of(1);
        wide_text(&cmd, system); wide_text(&cmd, L"\\cmd.exe");
        clack_free(system); clack_free(exe); clack_free(batch); exe = cmd.at;
    } else if (exe) {
        ClackString name = args->len ? at_text(args, 0) : program; wchar_t *w = win_wider(name.data, name.len);
        wide_text(&line, L"\""); wide_text(&line, w); wide_text(&line, L"\""); clack_free(w);
        for (size_t i = 1; i < args->len; ++i) { wide_text(&line, L" "); put_arg(&line, at_text(args, i)); }
    }
    if (!r) {
        /* Only these three go to the new program, whatever other threads start meanwhile. */
        STARTUPINFOEXW si = {.StartupInfo = {.cb = sizeof si, .dwFlags = STARTF_USESTDHANDLES, .hStdInput = theirs[0], .hStdOutput = theirs[1], .hStdError = theirs[2]}};
        HANDLE give[3]; int n = 0; SIZE_T room = 0;
        for (int i = 0; i < 3; ++i) if (theirs[i]) give[n++] = theirs[i];
        InitializeProcThreadAttributeList(NULL, 1, 0, &room);
        si.lpAttributeList = clack_alloc(room);
        BOOL ok = InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &room), listed = ok;
        if (ok && n) ok = UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, give, (size_t)n * sizeof *give, NULL, NULL);
        if (ok) ok = CreateProcessW(exe, line.at, NULL, NULL, n > 0, flags | CREATE_UNICODE_ENVIRONMENT | EXTENDED_STARTUPINFO_PRESENT | (ends ? CREATE_SUSPENDED : 0), block, cwd, &si.StartupInfo, made);
        if (!ok) r = -(int64_t)GetLastError();
        if (listed) DeleteProcThreadAttributeList(si.lpAttributeList);
        clack_free(si.lpAttributeList);
        if (!r && ends) { AssignProcessToJobObject(ends, made->hProcess); ResumeThread(made->hThread); }
        if (!r) CloseHandle(made->hThread);
    }
    for (int i = 0; i < 3; ++i) if (theirs[i]) CloseHandle(theirs[i]);
    clack_free(line.at); clack_free(exe); clack_free(cwd); clack_free(block);
    return r;
}

/* ---- programs that are run to their end ---- */
/* Three streams: `ours` gets our end of a pipe, where it is not NULL; the others are the ones of this program. */
static int64_t run_with(ClackString program, ClackVec args, ClackString cwd, int *ours[3], HANDLE *job, HANDLE *process) {
    HANDLE theirs[3] = {0}; int64_t r = 0; PROCESS_INFORMATION made;
    ClackString *all = clack_alloc((args.len + 1) * sizeof *all); ClackVec line = {(uint8_t *)all, args.len + 1, args.len + 1, sizeof *all};
    all[0] = program;
    if (args.len) memcpy(all + 1, args.data, args.len * sizeof *all);
    for (int i = 0; i < 3 && !r; ++i) {
        int v[2];
        if (!ours[i]) theirs[i] = clack_win_for_child(win_handle(i));
        else if (win_pipe(v)) r = -(int64_t)errno;
        else { theirs[i] = clack_win_for_child(win_handle(v[i != 0])); win_close(v[i != 0]); *ours[i] = v[i == 0]; }
    }
    *job = CreateJobObjectW(NULL, NULL);
    clack_io_flush();
    if (r) for (int i = 0; i < 3; ++i) if (theirs[i]) CloseHandle(theirs[i]);
    if (!r) r = clack_win_start(program, &line, NULL, false, cwd, 0, theirs, *job, &made);
    if (!r) *process = made.hProcess;
    else {
        for (int i = 0; i < 3; ++i) if (ours[i] && *ours[i] >= 0) { win_close(*ours[i]); *ours[i] = -1; }
        if (*job) CloseHandle(*job);
    }
    clack_free(all);
    return r;
}
static void end_all(HANDLE job, HANDLE process) { if (!job || !TerminateJobObject(job, 1)) TerminateProcess(process, 1); }
/* False: whoever waits is stopped, or the time is up, and the program has been ended. until: monotonic, 0 for no end. */
static bool run_out(HANDLE job, HANDLE process, int64_t until, int64_t *code) {
    DWORD is = 1; bool in_time = true;
    for (DWORD ms = 1;; ms = ms < 16 ? ms * 2 : 20) {
        bool looks = until || clack_stoppable();
        if (WaitForSingleObject(process, !looks ? INFINITE : ms) != WAIT_TIMEOUT) break;
        if ((clack_stoppable() && clack_stop_ops->giving_up()) || (until && clack_time_monotonic_ns() >= until)) { in_time = false; end_all(job, process); WaitForSingleObject(process, INFINITE); break; }
    }
    GetExitCodeProcess(process, &is);
    CloseHandle(process);
    if (job) CloseHandle(job);
    *code = (int32_t)is;
    return in_time;
}
typedef struct { int fd; size_t len; volatile LONG cancel; volatile LONG refs; char data[1]; } WinStdinCtx;
static DWORD WINAPI win_stdin_writer(LPVOID arg) {
    WinStdinCtx *c = (WinStdinCtx *)arg;
    size_t off = 0;
    while (off < c->len && !InterlockedCompareExchange(&c->cancel, 0, 0)) {
        size_t chunk = c->len - off;
        if (chunk > 4096) chunk = 4096;
        ssize_t w = win_write(c->fd, c->data + off, chunk);
        if (w <= 0) break;
        off += (size_t)w;
    }
    win_close(c->fd);
    if (InterlockedDecrement(&c->refs) == 0) clack_free(c);
    return 0;
}
static void run_child(ClackString program, ClackVec args, ClackString cwd, int64_t timeout_ms, const ClackString *stdin_data, ClackCmdOutput *r) {
    int in_fd = -1, fd[2] = {-1, -1}; HANDLE job, process, stdin_thr = NULL; bool stoppable = clack_stoppable(), expired = false, captured = true;
    WinStdinCtx *sctx = NULL;
    int64_t until = timeout_ms > 0 ? clack_time_monotonic_ns() + (timeout_ms > INT64_MAX / 2000000 ? INT64_MAX / 2 : timeout_ms * 1000000) : 0;
    int64_t bad = run_with(program, args, cwd, (int *[]){stdin_data ? &in_fd : NULL, &fd[0], &fd[1]}, &job, &process);
    if (bad) {
        ClackString why = bad == CLACK_WIN_NO_PROGRAM ? clack_str_from_cstr("program not found") : bad == CLACK_WIN_BAT_ARGUMENT ? clack_str_from_cstr("batch file arguments are invalid") :
            bad == CLACK_WIN_BAT_NAME ? clack_str_from_cstr("Windows file names may not contain `\"` or end with `\\`") : win_why((DWORD)-bad);
        clack_str_push_str(&r->stderr_str, why); clack_str_drop(&why);
        return;
    }
    if (stdin_data && in_fd >= 0) {
        if (stdin_data->len > 0) {
            sctx = (WinStdinCtx *)clack_calloc(1, sizeof(WinStdinCtx) + stdin_data->len);
            sctx->fd = in_fd; sctx->len = stdin_data->len; sctx->cancel = 0; sctx->refs = 2;
            memcpy(sctx->data, stdin_data->data, stdin_data->len);
            stdin_thr = CreateThread(NULL, 0, win_stdin_writer, sctx, 0, NULL);
            if (!stdin_thr) { win_close(in_fd); clack_free(sctx); sctx = NULL; captured = false; }
        } else {
            win_close(in_fd);
        }
        in_fd = -1;
    }
    struct win_pollfd p[3] = {{fd[0], POLLIN, 0}, {fd[1], POLLIN, 0}, {stoppable ? clack_stop_ops->wake_fd() : -1, POLLIN, 0}};
    while ((p[0].fd >= 0 || p[1].fd >= 0) && !expired && captured) {
        int64_t left = -1, stop = stoppable ? clack_stop_ops->left_ms() : -1;
        if (until && (left = (until - clack_time_monotonic_ns()) / 1000000) <= 0) { expired = true; break; }
        if (stoppable && clack_stop_ops->giving_up()) { expired = true; break; }
        if (stop >= 0 && (left < 0 || stop < left)) left = stop;
        if (win_poll(p, 3, left) < 0) { captured = false; break; }
        for (int i = 0; i < 2; ++i) {
            char buf[8192];
            if (p[i].fd < 0 || !p[i].revents) continue;
            ssize_t n = win_read(p[i].fd, buf, sizeof buf);
            if (n > 0) { clack_str_push_len(i ? &r->stderr_str : &r->stdout_str, buf, (size_t)n); continue; }
            if (n < 0) captured = false;
            p[i].fd = -1;
        }
    }
    if (expired || !captured) end_all(job, process);
    win_close(fd[0]); win_close(fd[1]);
    expired |= !run_out(job, process, expired ? 0 : until, &r->exit_code);
    if (stdin_thr) {
        typedef BOOL (WINAPI *CancelSyncFn)(HANDLE);
        CancelSyncFn cancel_io = (CancelSyncFn)(void *)GetProcAddress(GetModuleHandleA("kernel32.dll"), "CancelSynchronousIo");
        if (sctx) InterlockedExchange(&sctx->cancel, 1);
        for (int tries = 0; tries < 20 && WaitForSingleObject(stdin_thr, 10) == WAIT_TIMEOUT; ++tries) {
            if (cancel_io) cancel_io(stdin_thr);
            else break;
        }
        CloseHandle(stdin_thr);
        if (sctx && InterlockedDecrement(&sctx->refs) == 0) clack_free(sctx);
    }
    if (expired) { r->exit_code = -1; clack_str_push_cstr(&r->stderr_str, "\nprocess timeout exceeded"); }
    r->ok = captured && !expired && r->exit_code == 0;
}

/* ---- the console as a terminal ---- */
static DWORD raw_was;
static bool raw_on;
void clack_term_raw_exit(void) { if (raw_on) SetConsoleMode(win_handle(0), raw_was); raw_on = false; }
bool clack_term_raw_enter(void) {
    static bool registered;
    if (raw_on) return true;
    if (!GetConsoleMode(win_handle(0), &raw_was)) return false;
    /* Keys come one by one, and arrows and the like as the sequences that a terminal sends. */
    if (!SetConsoleMode(win_handle(0), (raw_was & ~(DWORD)(ENABLE_ECHO_INPUT | ENABLE_LINE_INPUT | ENABLE_PROCESSED_INPUT)) | ENABLE_VIRTUAL_TERMINAL_INPUT)) return false;
    if (!registered) atexit(clack_term_raw_exit);
    return registered = raw_on = true;
}
static int64_t console_size(bool rows, int64_t otherwise) {
    CONSOLE_SCREEN_BUFFER_INFO is;
    if (!GetConsoleScreenBufferInfo(win_handle(1), &is) && !GetConsoleScreenBufferInfo(win_handle(2), &is)) return otherwise;
    int64_t n = rows ? is.srWindow.Bottom - is.srWindow.Top + 1 : is.srWindow.Right - is.srWindow.Left + 1;
    return n > 0 ? n : otherwise;
}
int64_t clack_term_cols(void) { return console_size(false, 80); }
int64_t clack_term_rows(void) { return console_size(true, 24); }
ClackString clack_term_read_key(int64_t timeout_ms) {
    HANDLE h = win_handle(0); DWORD mode, n, have; wchar_t w[16]; int len = 0;
    if (!GetConsoleMode(h, &mode)) {  /* a pipe */
        char buf[16]; struct win_pollfd p = {0, POLLIN, 0};
        ssize_t got = win_poll(&p, 1, timeout_ms < 0 ? -1 : timeout_ms) > 0 ? win_read(0, buf, sizeof buf) : 0;
        return got > 0 ? clack_str_from_len(buf, (size_t)got) : clack_str_new();
    }
    int64_t until = timeout_ms < 0 ? 0 : clack_time_monotonic_ns() + (timeout_ms > 60000 ? 60000 : timeout_ms) * 1000000;
    while (!len) {
        int64_t left = until ? (until - clack_time_monotonic_ns() + 999999) / 1000000 : 0;
        if (WaitForSingleObject(h, !until ? INFINITE : left > 0 ? (DWORD)left : 0) != WAIT_OBJECT_0) break;
        while (len < 16 && GetNumberOfConsoleInputEvents(h, &have) && have) {  /* also a key that is let go, and the mouse */
            INPUT_RECORD in;
            if (!ReadConsoleInputW(h, &in, 1, &n) || !n) break;
            if (in.EventType == KEY_EVENT && in.Event.KeyEvent.bKeyDown && in.Event.KeyEvent.uChar.UnicodeChar) w[len++] = in.Event.KeyEvent.uChar.UnicodeChar;
        }
    }
    return len ? win_text(w, len) : clack_str_new();
}

/* ---- programs that are talked to ---- */
#define CLACK_MAX_PIPE_PROCS 64
typedef struct ClackPipeProc { bool used; HANDLE process, job; int stdin_fd, stdout_fd; char *buf; size_t buf_len, buf_cap; bool eof; } ClackPipeProc;
static ClackPipeProc g_pipe_procs[CLACK_MAX_PIPE_PROCS];
static SRWLOCK pipe_slots = SRWLOCK_INIT;
static ClackPipeProc *pipe_proc_get(int64_t handle) {
    if (handle < 1 || handle > CLACK_MAX_PIPE_PROCS) return NULL;
    return g_pipe_procs[handle - 1].used ? &g_pipe_procs[handle - 1] : NULL;
}
static void pipe_slot_release(ClackPipeProc *p) {
    clack_free(p->buf);
    AcquireSRWLockExclusive(&pipe_slots);
    *p = (ClackPipeProc){.stdin_fd = -1, .stdout_fd = -1};
    ReleaseSRWLockExclusive(&pipe_slots);
}
int64_t clack_proc_pipe_spawn(ClackString program, ClackVec args, ClackString cwd) {
    bool bad = !program.len || !os_string(program) || !os_string(cwd) || (args.len && args.elem_size != sizeof(ClackString));
    for (size_t i = 0; !bad && i < args.len; ++i) bad = !os_string(((ClackString *)args.data)[i]);
    if (bad) return -1;
    int slot = 0;
    AcquireSRWLockExclusive(&pipe_slots);
    while (slot < CLACK_MAX_PIPE_PROCS && g_pipe_procs[slot].used) ++slot;
    if (slot < CLACK_MAX_PIPE_PROCS) g_pipe_procs[slot] = (ClackPipeProc){.used = true, .stdin_fd = -1, .stdout_fd = -1};
    ReleaseSRWLockExclusive(&pipe_slots);
    if (slot == CLACK_MAX_PIPE_PROCS) return -1;
    ClackPipeProc *p = &g_pipe_procs[slot];
    if (run_with(program, args, cwd, (int *[]){&p->stdin_fd, &p->stdout_fd, NULL}, &p->job, &p->process)) { pipe_slot_release(p); return -1; }
    win_nonblock(p->stdout_fd, true);
    return slot + 1;
}
int64_t clack_proc_pipe_wait(int64_t handle) {
    ClackPipeProc *p = pipe_proc_get(handle); int64_t code;
    if (!p) return -1;
    if (p->stdin_fd >= 0) win_close(p->stdin_fd);
    if (p->stdout_fd >= 0) win_close(p->stdout_fd);
    p->stdin_fd = p->stdout_fd = -1;
    bool ended = run_out(p->job, p->process, 0, &code);
    pipe_slot_release(p);
    return ended ? code : -1;
}
void clack_proc_pipe_kill(int64_t handle) {
    ClackPipeProc *p = pipe_proc_get(handle);
    if (!p) return;
    end_all(p->job, p->process);
    (void)clack_proc_pipe_wait(handle);
}
