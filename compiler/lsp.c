/* The language server: what is open, which project it belongs to, and when that is checked.
 *
 * One thread and one poll loop. An answer comes from the trees and from what the last check said; a check runs in a child (lsp_look.c), and an
 * edit stops the one that runs for the same project, since what it would say is about a text that is no more. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#define _DEFAULT_SOURCE
#endif
#include "lsp.h"
#include "slice.h"
#include <ctype.h>
#include <errno.h>
#ifdef _WIN32
int clack_cmd_lsp(int argc, char **argv) { (void)argc; (void)argv; fputs("clack: the language server does not run on Windows yet; it runs in WSL\n", stderr); return 1; }
#else
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

Server lsp;
char lsp_library_path[PATH_CAP];
static char lsp_dir[PATH_CAP];   /* where the texts go that no folder of the user has */
static int to_editor = 1;
enum { SLOTS = 4096, AT_ONCE = 2, LONGEST = 120000, SOONEST = 40, LATEST = 400 };

/* ---- files ---- */
static LspFile *files[SLOTS];
static uint32_t epoch = 1;       /* goes up when files on the disk may have changed */
static int64_t epoch_at;
static uint32_t path_hash(const char *s) { uint32_t h = 2166136261u; while (*s) h = (h ^ (unsigned char)*s++) * 16777619u; return (h ^ h >> 13) % SLOTS; }
static char *copied(const char *s, size_t n) { char *p = malloc(n + 1); if (!p) abort(); memcpy(p, s, n); p[n] = 0; return p; }
static LspFile *slot(const char *path) {
    uint32_t at = path_hash(path);
    for (LspFile *f = files[at]; f; f = f->next) if (!strcmp(f->path, path)) return f;
    LspFile *f = calloc(1, sizeof(*f)); if (!f) abort();
    f->path = copied(path, strlen(path)); size_t n = strlen(path); f->rust = n > 3 && !strcmp(path + n - 3, ".rs"); f->missing = true;
    f->next = files[at]; files[at] = f; return f;
}
bool in_project(const Project *p, const LspFile *f) { for (int i = 0; i < p->w.file_count; ++i) if (p->w.files[i] == f) return true; return false; }
static void forget_told(LspFile *f) { f->told_all = false; arena_free(&f->told); arena_init(&f->told); f->facts = NULL; f->calls = NULL; f->proofs = NULL; f->fact_count = f->call_count = f->proof_count = f->hole_count = 0; }
static void has_changed(LspFile *f) {
    f->dirty = f->lines_stale = true;
    for (Project *p = lsp.projects; p; p = p->next) if (in_project(p, f)) p->w.stale = true;
}
static void take_text(LspFile *f, char *text, size_t len) { free(f->text); f->text = text; f->len = (uint32_t)len; has_changed(f); }
static int64_t time_of(const struct stat *st) {
#ifdef __APPLE__
    return (int64_t)st->st_mtimespec.tv_sec * 1000000000 + st->st_mtimespec.tv_nsec;
#else
    return (int64_t)st->st_mtim.tv_sec * 1000000000 + st->st_mtim.tv_nsec;
#endif
}
static void refresh(LspFile *f) {
    if (f->open || f->bundled || f->looked == epoch) return;
    struct stat st; f->looked = epoch;
    if (stat(f->path, &st) || !S_ISREG(st.st_mode) || st.st_size > 1 << 28) { if (!f->missing) { f->missing = true; forget_told(f); has_changed(f); } return; }
    if (!f->missing && f->text && st.st_size == f->size && time_of(&st) == f->time) return;
    size_t n = 0; char *text = clack_read_file_all(f->path, &n); if (!text) { f->missing = true; return; }
    f->missing = false; f->size = st.st_size; f->time = time_of(&st); forget_told(f); take_text(f, text, n);
}
static LspFile *known_file(char *path) { LspFile *f = slot(path_plain(path)); refresh(f); return f->missing ? NULL : f; }
LspFile *file_named(const char *path) { char room[4096]; if (snprintf(room, sizeof(room), "%s", path) >= (int)sizeof(room)) return NULL; return known_file(room); }
static const char *unsaved(const char *path, size_t *len) {
    char room[4096]; if (snprintf(room, sizeof(room), "%s", path) >= (int)sizeof(room)) return NULL;
    path_plain(room);
    for (LspFile *f = files[path_hash(room)]; f; f = f->next) if (f->open && !strcmp(f->path, room)) { *len = f->len; return f->text; }
    return NULL;
}
static void new_epoch(void) { ++epoch; epoch_at = clack_now_ns(); for (Project *p = lsp.projects; p; p = p->next) p->w.stale = true; }

/* ---- places in a text ---- */
static void lines_of(LspFile *f) {
    if (!f->lines_stale && f->lines) return;
    int n = 1; for (const char *s = f->text, *e = s + f->len; s < e && (s = memchr(s, '\n', (size_t)(e - s))); ++s) ++n;
    f->lines = realloc(f->lines, sizeof(uint32_t) * (size_t)n); if (!f->lines) abort();
    f->line_count = 0; f->lines[f->line_count++] = 0;
    for (const char *s = f->text, *e = s + f->len; s < e && (s = memchr(s, '\n', (size_t)(e - s))); ++s) f->lines[f->line_count++] = (uint32_t)(s - f->text) + 1;
    f->lines_stale = false;
}
static size_t char_len(const char *s, const char *end) {
    unsigned char c = (unsigned char)*s; size_t n = c < 0xc2 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : c < 0xf5 ? 4 : 1, k = 1;
    while (k < n && s + k < end && ((unsigned char)s[k] & 0xc0) == 0x80) ++k;
    return k == n ? n : 1;
}
uint32_t offset_at(LspFile *f, int64_t line, int64_t character) {
    lines_of(f);
    if (line < 0) return 0;
    if (line >= f->line_count) return f->len;
    uint32_t at = f->lines[line], end = line + 1 < f->line_count ? f->lines[line + 1] - 1 : f->len;
    if (end > at && f->text[end - 1] == '\r') --end;
    if (lsp.utf8) { uint32_t to = character < 0 ? at : character > end - at ? end : at + (uint32_t)character; while (to > at && to < f->len && ((unsigned char)f->text[to] & 0xc0) == 0x80) --to; return to; }
    while (character > 0 && at < end) { size_t n = char_len(f->text + at, f->text + end); character -= n == 4 ? 2 : 1; if (character < 0) break; at += (uint32_t)n; }
    return at;
}
static void place_of(LspFile *f, uint32_t at, int *line, uint32_t *character) {
    lines_of(f); if (at > f->len) at = f->len;
    int lo = 0, hi = f->line_count; while (hi - lo > 1) { int mid = (lo + hi) / 2; if (f->lines[mid] <= at) lo = mid; else hi = mid; }
    *line = lo; uint32_t n = 0;
    if (lsp.utf8) n = at - f->lines[lo]; else for (uint32_t i = f->lines[lo]; i < at; ) { size_t k = char_len(f->text + i, f->text + f->len); i += (uint32_t)k; n += k == 4 ? 2 : 1; }
    *character = n;
}
void put_position(StrBuf *b, LspFile *f, uint32_t at) { int line; uint32_t c; place_of(f, at, &line, &c); sb_printf(b, "{\"line\":%d,\"character\":%u}", line, c); }
void put_range(StrBuf *b, LspFile *f, uint32_t from, uint32_t to) { sb_push_str(b, "{\"start\":"); put_position(b, f, from); sb_push_str(b, ",\"end\":"); put_position(b, f, to < from ? from : to); sb_push_char(b, '}'); }

/* ---- names of files ---- */
static int hex_digit(int c) { return isdigit(c) ? c - '0' : isxdigit(c) ? (c | 32) - 'a' + 10 : -1; }
static char *path_of_uri(const char *uri) {
    bool real = !strncmp(uri, "file:", 5); const char *s = uri;
    if (real) { s += 5; if (!strncmp(s, "//", 2)) { s += 2; while (*s && *s != '/') ++s; } }
    StrBuf b = {0}; if (!real) sb_push_str(&b, "/unsaved/");
    for (; *s; ++s) {
        int hi = *s == '%' ? hex_digit((unsigned char)s[1]) : -1, lo = hi >= 0 ? hex_digit((unsigned char)s[2]) : -1;
        if (lo >= 0 && hi * 16 + lo) { sb_push_char(&b, (char)(hi * 16 + lo)); s += 2; } else sb_push_char(&b, real || isalnum((unsigned char)*s) || *s == '.' || *s == '-' ? *s : '_');
    }
    if (!real) { const char *dot = b.data ? strrchr(b.data, '.') : NULL; if (!dot || (strcmp(dot, ".cl") && strcmp(dot, ".clack") && strcmp(dot, ".rs") && strcmp(dot, ".rt"))) sb_push_str(&b, ".cl"); }
    if (!b.data) return copied("/", 1);
    return path_plain(b.data);
}
void put_uri(StrBuf *b, const char *path) {
    for (LspFile *f = files[path_hash(path)]; f; f = f->next) if (f->open && f->uri && !strcmp(f->path, path)) { js_str(b, f->uri); return; }
    StrBuf u = {0}; sb_push_str(&u, "file://");
    for (const char *s = path; *s; ++s) if (isalnum((unsigned char)*s) || strchr("/-._~", *s)) sb_push_char(&u, *s); else sb_printf(&u, "%%%02X", (unsigned char)*s);
    js_str(b, u.data); sb_free(&u);
}
/* The library and the packages that came as one file have no file for each source: it is written when an editor wants to show it. */
static bool lsp_target_path(const LspFile *f, char *room, size_t cap) {
    if (f->library) {
        if (!*lsp_library_path) return false;
        return (size_t)snprintf(room, cap, "%s", lsp_library_path) < cap && *room;
    }
    if (!*lsp_dir) return false;
    char pkg_root[PATH_CAP];
    if ((size_t)snprintf(pkg_root, sizeof(pkg_root), "%s/packages", lsp_dir) >= sizeof(pkg_root)) return false;
    path_plain(pkg_root);
    size_t pkg_len = strlen(pkg_root);
    if (!pkg_len || (size_t)snprintf(room, cap, "%s/packages/%s", lsp_dir, f->path) >= cap) return false;
    path_plain(room);
    return !strncmp(room, pkg_root, pkg_len) && room[pkg_len] == '/';
}
const char *file_place(LspFile *f) {
    if (!f->library && !f->bundled) return f->path;
    static char room[PATH_CAP]; struct stat st;
    if (!lsp_target_path(f, room, sizeof(room))) return f->path;
    if (!stat(room, &st) && st.st_size == (off_t)f->len) return room;
    char dir[PATH_CAP], part[PATH_CAP + 32]; clack_dirname(room, dir, sizeof(dir));
    if (!*dir || !strcmp(dir, ".") || (size_t)snprintf(part, sizeof(part), "%s.%d", room, (int)getpid()) >= sizeof(part)) return f->path;
    if (!clack_mkdir_p(dir)) return f->path;
    FILE *out = fopen(part, "wb"); if (!out) return f->path;
    bool ok = fwrite(f->text, 1, f->len, out) == f->len; ok = !fclose(out) && ok;
    if (!ok || chmod(part, 0444) || rename(part, room)) { remove(part); return f->path; }
    return room;
}
void put_location(StrBuf *b, const Node *n) {
    bool own = n->name < n->name_end; sb_push_str(b, "{\"uri\":"); put_uri(b, file_place(n->file)); sb_push_str(b, ",\"range\":"); put_range(b, n->file, own ? n->name : n->start, own ? n->name_end : n->kind >= N_PATH ? n->end : n->start); sb_push_char(b, '}');
}

/* ---- to the editor ---- */
static void send_text(StrBuf *b) { rpc_send(to_editor, b->data, b->len); sb_free(b); *b = (StrBuf){0}; }
void lsp_note(int level, const char *text) {
    if (!lsp.ready) return;
    StrBuf b = {0}; sb_printf(&b, "{\"jsonrpc\":\"2.0\",\"method\":\"window/logMessage\",\"params\":{\"type\":%d,\"message\":", level); js_str(&b, text); sb_push_str(&b, "}}"); send_text(&b);
}
static bool clash_of_two(const Said *a, const Said *b) { return a->start == b->start && a->end == b->end && a->level == b->level && !strcmp(a->message, b->message) && !strcmp(a->note, b->note); }
static void publish_file(const char *path) {
    LspFile *f = file_named(path); StrBuf b = {0}; int count = 0;
    sb_push_str(&b, "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/publishDiagnostics\",\"params\":{\"uri\":"); put_uri(&b, path);
    if (f && f->open) sb_printf(&b, ",\"version\":%lld", (long long)f->version);
    sb_push_str(&b, ",\"diagnostics\":[");
    for (Project *p = lsp.projects; p; p = p->next) for (int i = 0; i < p->said_count; ++i) {
        const Said *d = &p->said[i]; if (strcmp(d->path, path)) continue;
        bool twice = false; for (Project *q = lsp.projects; q && !twice; q = q->next) { for (int k = 0; k < (q == p ? i : q->said_count) && !twice; ++k) twice = !strcmp(q->said[k].path, path) && clash_of_two(&q->said[k], d); if (q == p) break; }
        if (twice) continue;
        if (count++) sb_push_char(&b, ',');
        sb_push_str(&b, "{\"range\":"); if (f) put_range(&b, f, d->start, d->end); else sb_push_str(&b, "{\"start\":{\"line\":0,\"character\":0},\"end\":{\"line\":0,\"character\":0}}");
        sb_printf(&b, ",\"severity\":%d,\"code\":", d->level < 3 ? d->level + 1 : 4); js_str(&b, d->code); sb_push_str(&b, ",\"source\":\"clack\",\"message\":");
        StrBuf m = {0}; sb_push_str(&m, d->message);
        if (*d->note) { bool words = strchr(d->note, ' ') && isupper((unsigned char)*d->note); sb_push_str(&m, words ? "\n" : ": "); sb_push_str(&m, d->note); }
        js_put(&b, m.data, m.len); sb_free(&m); sb_push_char(&b, '}');
    }
    sb_push_str(&b, "]}}"); send_text(&b);
}
static bool among(char **v, int n, const char *s) { for (int i = 0; i < n; ++i) if (!strcmp(v[i], s)) return true; return false; }
static void publish(Project *p) {
    char **was = p->shown; int was_count = p->shown_count; p->shown = NULL; p->shown_count = 0;
    char **now = calloc((size_t)p->said_count + 1, sizeof(char *)); int n = 0; if (!now) abort();
    for (int i = 0; i < p->said_count; ++i) if (!(i && !strcmp(p->said[i].path, p->said[i - 1].path)) && !among(now, n, p->said[i].path)) now[n++] = copied(p->said[i].path, strlen(p->said[i].path));
    for (int i = 0; i < n; ++i) publish_file(now[i]);
    for (int i = 0; i < p->w.file_count; ++i) if (p->w.files[i]->open && !among(now, n, p->w.files[i]->path)) publish_file(p->w.files[i]->path);
    for (int i = 0; i < was_count; ++i) { if (!among(now, n, was[i])) { LspFile *f = slot(was[i]); if (!(f->open && in_project(p, f))) publish_file(was[i]); } free(was[i]); }
    free(was); p->shown = now; p->shown_count = n;
}
static void ask_again(const char *what) {  /* the editor may have asked for hints before the types were there */
    static int nr; StrBuf b = {0}; sb_printf(&b, "{\"jsonrpc\":\"2.0\",\"id\":\"clack-%d\",\"method\":\"workspace/%s/refresh\"}", ++nr, what); send_text(&b);
}
static bool hints_again, colors_again;

/* ---- projects ---- */
static LspFile *load(void *at, World *w, const char *path) {
    (void)at; LspFile *f = file_named(path); if (!f) return NULL;
    if (f->dirty || !f->root) { lsp_read_file(f); f->dirty = f->lines_stale = false; }
    for (int i = 0; i < w->file_count; ++i) if (w->files[i] == f) return f;
    if (w->file_count == w->file_cap) { w->file_cap = w->file_cap ? 2 * w->file_cap : 16; w->files = realloc(w->files, sizeof(*w->files) * (size_t)w->file_cap); if (!w->files) abort(); }
    return w->files[w->file_count++] = f;
}
static void settle(Project *p) { if (p->w.stale || !p->w.mods) world_modules(&p->w, load, p); }
void world_refresh(Project *p) { settle(p); }
static Project *project_at(const char *root, const char *entry) {  /* `root` NULL: of one file */
    for (Project *p = lsp.projects; p; p = p->next) if (root ? p->w.root && !strcmp(p->w.root, root) : !p->w.root && !strcmp(p->w.entry, entry)) return p;
    Project *p = calloc(1, sizeof(*p)); if (!p) abort();
    p->w.root = root ? copied(root, strlen(root)) : NULL; p->w.entry = path_plain(copied(entry, strlen(entry))); p->w.stale = true; p->look = (Look){.pid = -1, .out = -1, .err = -1};
    p->next = lsp.projects; lsp.projects = p; return p;
}
static bool still(const Project *p) { size_t n = strlen(lsp_dir); return n && !strncmp(p->w.entry, lsp_dir, n); }  /* the library, opened to be read */
static void plan(Project *p, int64_t ms) {
    if (still(p)) return;
    if (p->looking) { look_stop(&p->look); p->looking = false; }
    p->waits = true; p->due = clack_now_ns() + ms * 1000000;
}
static void drop_packages(World *w) { for (int i = 0; i < w->package_count; ++i) { free(w->packages[i].alias); free(w->packages[i].entry); } free(w->packages); w->packages = NULL; w->package_count = 0; }
static void drop(Project *p) {
    for (Project **at = &lsp.projects; *at; at = &(*at)->next) if (*at == p) { *at = p->next; break; }
    if (p->looking) look_stop(&p->look);
    p->said_count = 0; for (int i = 0; i < p->shown_count; ++i) { publish_file(p->shown[i]); free(p->shown[i]); }
    for (int i = 0; i < SLOTS; ++i) for (LspFile *f = files[i]; f; f = f->next) if (f->home == p) f->home = NULL;
    for (int i = 0; i < p->name_count; ++i) free(p->names[i]);
    drop_packages(&p->w); free(p->names); free(p->shown); arena_free(&p->said_mem); arena_free(&p->w.mem); free(p->w.files); free(p->w.root); free(p->w.entry); free(p);
}
/* The project of a folder, made anew where its clack.toml names another entry. */
static Project *project_in(const char *root) {
    Arena a; arena_init(&a); const char *entry = clack_entry_of(&a, root); Project *p = NULL;
    if (entry) {
        char *plain = path_plain(arena_strdup(&a, entry));
        for (p = lsp.projects; p; p = p->next) if (p->w.root && !strcmp(p->w.root, root)) break;
        if (p && strcmp(p->w.entry, plain)) { free(p->w.entry); p->w.entry = copied(plain, strlen(plain)); p->w.stale = true; }
        if (!p) p = project_at(root, plain);
    } else for (p = lsp.projects; p; p = p->next) if (p->w.root && !strcmp(p->w.root, root)) break;  /* what is wrong with it is said by a check */
    arena_free(&a); return p;
}
static Project *home_of(LspFile *f) {
    char dir[4096], room[4200]; clack_dirname(f->path, dir, sizeof(dir)); struct stat st;
    for (char at[4096]; *dir; ) {
        snprintf(room, sizeof(room), "%s/clack.toml", strcmp(dir, "/") ? dir : ""); size_t n;
        if (unsaved(room, &n) || !stat(room, &st)) { Project *p = project_in(dir); if (p) { settle(p); if (in_project(p, f)) return p; } break; }
        if (!strcmp(dir, "/") || !strcmp(dir, ".")) break;
        snprintf(at, sizeof(at), "%s", dir); clack_dirname(at, dir, sizeof(dir));
    }
    for (Project *p = lsp.projects; p; p = p->next) if (strcmp(p->w.entry, f->path)) { settle(p); if (in_project(p, f)) return p; }
    /* a folder without a clack.toml: the program next to this file, or above it, that has it as a module */
    static const char *const names[] = {"main.clack", "main.cl", "main.rs", "main.rt", "lib.clack", "lib.cl", "lib.rs", NULL};
    clack_dirname(f->path, dir, sizeof(dir));
    for (int up = 0; up < 2 && !still(&(Project){.w.entry = f->path}); ++up) {
        for (int i = 0; names[i]; ++i) {
            snprintf(room, sizeof(room), "%s/%s", dir, names[i]); if (!strcmp(room, f->path) || !file_named(room)) continue;
            Project *p = project_at(NULL, room); bool before = p->w.mods != NULL; settle(p); if (in_project(p, f)) return p;
            if (!before) drop(p);
        }
        char at[4096]; snprintf(at, sizeof(at), "%s", dir); clack_dirname(at, dir, sizeof(dir));
    }
    Project *p = project_at(NULL, f->path); settle(p); return p;
}
Project *project_of(LspFile *f) {
    if (f->home) { settle(f->home); if (in_project(f->home, f)) return f->home; }
    return f->home = home_of(f);
}
static void tidy(void) {  /* files on their own that a project has by now, and programs that nobody has open */
    for (int i = 0; i < SLOTS; ++i) for (LspFile *f = files[i]; f; f = f->next) if (f->open && (!f->home || !f->home->w.root)) {
        Project *was = f->home; f->home = NULL; Project *p = home_of(f); f->home = p; if (p != was) plan(p, 0);
    }
    for (Project *p = lsp.projects, *next; p; p = next) {
        next = p->next; if (p->w.root) continue;
        bool used = false; for (int i = 0; i < SLOTS && !used; ++i) for (LspFile *f = files[i]; f; f = f->next) used |= f->open && f->home == p;
        if (!used) drop(p);
    }
}

/* ---- checks ---- */
static bool is_open(void *at, const char *path) { (void)at; size_t n; return unsaved(path, &n) != NULL; }
static void start(Project *p) {
    if (clack_now_ns() - epoch_at > 2000000000) new_epoch();
    settle(p); p->waits = false; p->got_diags = p->got_types = p->got_part = false;
    bool complete = true; ClackWish *wishes = NULL; int n = 0;
    for (int i = 0; i < SLOTS; ++i) for (LspFile *f = files[i]; f; f = f->next) if (f->open && f->home == p) {
        complete &= f->told_all; if (!f->hole_count) continue;
        wishes = realloc(wishes, sizeof(*wishes) * (size_t)(n + f->hole_count)); if (!wishes) abort();
        for (int k = 0; k < f->hole_count; ++k) wishes[n++] = (ClackWish){f->path, f->holes[k].start, f->holes[k].end};
    }
    LookAsk ask = {p->w.root ? p->w.root : p->w.entry, true, is_open, NULL, p->large || !p->last_ms, wishes, n, complete};
    p->looking = look_start(&p->look, &ask); free(wishes);
    if (!p->looking) { lsp_note(1, "clack: cannot start a check: no process or no pipe to be had"); p->waits = true; p->due = clack_now_ns() + 1000000000; }
}
static const char *plain_in(Arena *a, const char *path) { return path_plain(arena_strdup(a, path)); }
/* What went wrong without a place in a source: on the manifest, or where the program begins. */
static void say_at_root(Project *p, int level, const char *code, const char *message) {
    char room[4200]; if (p->w.root) snprintf(room, sizeof(room), "%s/clack.toml", p->w.root); else snprintf(room, sizeof(room), "%s", p->w.entry);
    Said *v = arena_alloc(&p->said_mem, sizeof(Said) * (size_t)(p->said_count + 1)); if (p->said_count) memcpy(v, p->said, sizeof(Said) * (size_t)p->said_count);
    v[p->said_count++] = (Said){.level = level, .code = code, .path = plain_in(&p->said_mem, room), .message = arena_strdup(&p->said_mem, message), .note = ""}; p->said = v;
}
static void take_diags(Project *p, Reader *r) {
    arena_free(&p->said_mem); arena_init(&p->said_mem); Arena *a = &p->said_mem; p->ok = get_num(r) != 0; uint32_t n = get_num(r); if (n > 100000) n = 100000;
    p->said = arena_alloc(a, sizeof(Said) * (size_t)(n + 1)); p->said_count = 0;
    for (uint32_t i = 0; i < n && !r->bad; ++i) {
        Said d = {0}; d.level = (int)get_num(r); d.code = arena_strdup(a, get_text(r)); d.path = plain_in(a, get_text(r)); d.start = get_num(r); d.end = get_num(r); d.message = arena_strdup(a, get_text(r)); d.note = arena_strdup(a, get_text(r));
        if (get_num(r)) { d.fix_path = plain_in(a, get_text(r)); d.fix_start = get_num(r); d.fix_end = get_num(r); d.fix_text = arena_strdup(a, get_text(r)); d.fix_message = arena_strdup(a, get_text(r)); d.fix_applies = get_num(r) != 0; }
        if (!r->bad && *d.path) p->said[p->said_count++] = d; else if (!r->bad) { StrBuf m = {0}; sb_printf(&m, "%s%s%s", d.message, *d.note ? ": " : "", d.note); say_at_root(p, d.level, d.code, m.data); sb_free(&m); }
    }
}
static void take_files(Project *p, Reader *r) {
    uint32_t n = get_num(r);
    for (uint32_t i = 0; i < n && !r->bad; ++i) {
        const char *path = get_text(r); if (!get_num(r)) continue;
        const char *text = get_text(r); if (r->bad) return;
        char room[4096]; if (snprintf(room, sizeof(room), "%s", path) >= (int)sizeof(room)) continue;
        LspFile *f = slot(path_plain(room)); if (f->open) continue;
        size_t len = strlen(text); if (f->bundled && f->len == len && !memcmp(f->text, text, len)) continue;
        f->bundled = true; f->missing = false; take_text(f, copied(text, len), len);
    }
    n = get_num(r); for (uint32_t i = 0; i < n && !r->bad; ++i) { get_text(r); get_text(r); }
    n = get_num(r); if (n > 10000 || r->bad) return;
    Reader again = *r; bool same = (int)n == p->w.package_count;
    for (uint32_t i = 0; i < n && !r->bad; ++i) { const char *alias = get_text(r), *entry = get_text(r); char room[4096]; snprintf(room, sizeof(room), "%s", entry); path_plain(room); same = same && !strcmp(alias, p->w.packages[i].alias) && !strcmp(room, p->w.packages[i].entry); }
    if (same || r->bad) return;
    drop_packages(&p->w); p->w.packages = calloc(n + 1, sizeof(*p->w.packages)); if (!p->w.packages) abort();
    for (uint32_t i = 0; i < n; ++i) { const char *alias = get_text(&again), *entry = get_text(&again); p->w.packages[i].alias = copied(alias, strlen(alias)); p->w.packages[i].entry = path_plain(copied(entry, strlen(entry))); }
    p->w.package_count = (int)n; p->w.stale = true;
}
static void add_unproved(Project *p, const char *path, uint32_t from, uint32_t to, const char *kind, const char *fn) {
    for (int i = 0; i < p->said_count; ++i) if (p->said[i].start == from && p->said[i].end == to && !strcmp(p->said[i].path, path)) return;
    if (!(p->said_count & (p->said_count + 1))) { Said *v = arena_alloc(&p->said_mem, sizeof(Said) * (size_t)(2 * p->said_count + 2)); if (p->said_count) memcpy(v, p->said, sizeof(Said) * (size_t)p->said_count); p->said = v; }
    StrBuf m = {0};
    if (!strcmp(kind, "requires")) sb_push_str(&m, "it is not proved that this call keeps what the function requires"); else sb_push_str(&m, "it is not proved that this function keeps what it promises");
    (void)fn; p->said[p->said_count++] = (Said){.level = 1, .code = "CL5010", .path = arena_strdup(&p->said_mem, path), .message = arena_strdup(&p->said_mem, m.data), .note = "The program checks it when it runs, and stops if it is broken.", .start = from, .end = to}; sb_free(&m);
}
static void take_proofs(Project *p, Reader *r) {
    bool ok = get_num(r) != 0; uint32_t n = get_num(r); (void)ok;
    for (int i = 0; i < p->w.file_count; ++i) p->w.files[i]->proof_count = 0;
    if (n > 10000000) return;
    struct One { LspFile *f; Proof p; } *v = calloc((size_t)n + 1, sizeof(*v)); uint32_t count = 0; if (!v) return;
    const char *was = NULL; LspFile *f = NULL;
    for (uint32_t i = 0; i < n && !r->bad; ++i) {
        const char *path = get_text(r); uint32_t s = get_num(r), e = get_num(r); const char *kind = get_text(r), *status = get_text(r), *reason = get_text(r), *fn = get_text(r);
        if (r->bad || !strncmp(path, "clack/", 6) || !*path) continue;
        if (!was || strcmp(was, path)) { char room[4096]; snprintf(room, sizeof(room), "%s", path); f = slot(path_plain(room)); was = path; }
        if (f->missing || f->bundled) continue;
        v[count].f = f; v[count++].p = (Proof){s, e, kind, status, reason, fn}; ++f->proof_count;
        if (!strcmp(status, "not proved") && (!strcmp(kind, "requires") || !strcmp(kind, "ensures"))) add_unproved(p, f->path, s, e, kind, fn);
    }
    for (uint32_t i = 0; i < count; ++i) if (v[i].f->proof_count > 0) { v[i].f->proofs = arena_alloc(&v[i].f->told, sizeof(Proof) * (size_t)v[i].f->proof_count); v[i].f->proof_count = -v[i].f->proof_count; }
    for (uint32_t i = 0; i < count; ++i) if (v[i].f->proof_count < 0) v[i].f->proof_count = 0;
    for (uint32_t i = 0; i < count; ++i) { Proof *q = &v[i].p; Arena *a = &v[i].f->told; v[i].f->proofs[v[i].f->proof_count++] = (Proof){q->start, q->end, arena_strdup(a, q->kind), arena_strdup(a, q->status), arena_strdup(a, q->reason), arena_strdup(a, q->fn)}; }
    free(v);
}
static StrBuf types_in, calls_in;   /* of the check that ended first; every project's parts come in one go, see `finish` */
/* `Point@3:44` with the number of a file: with its path. */
static const char *with_paths(Arena *a, Project *p, const char *t) {
    if (!strchr(t, '@')) return arena_strdup(a, t);
    StrBuf b = {0};
    while (*t) {
        if (*t != '@') { sb_push_char(&b, *t++); continue; }
        char *end; unsigned long f = strtoul(t + 1, &end, 10); t = end; if (f < (unsigned long)p->name_count) { sb_push_char(&b, '@'); sb_push_str(&b, p->names[f]); sb_push_char(&b, '\x01'); if (*t == ':') ++t; } else { if (*t == ':') ++t; while (isdigit((unsigned char)*t)) ++t; }
    }
    char *r = arena_strndup(a, b.data ? b.data : "", b.len); sb_free(&b); return r;
}
static int by_start(const void *x, const void *y) { const Fact *a = x, *b = y; return a->start != b->start ? (a->start < b->start ? -1 : 1) : a->end != b->end ? (a->end < b->end ? -1 : 1) : 0; }
static int call_by_start(const void *x, const void *y) { const Call_ *a = x, *b = y; return a->start != b->start ? (a->start < b->start ? -1 : 1) : a->end != b->end ? (a->end < b->end ? -1 : 1) : 0; }
/* The types of a file, new ones before old ones. Old ones stay only where the check stopped before it came there. */
static void take_types(Project *p, bool ok) {
    for (int which = 0; which < p->name_count; ++which) {
        LspFile *f = slot(p->names[which]); if (!f->open) continue;
        Arena mem; arena_init(&mem); int n = 0, c = 0;
        for (Reader r = {types_in.data, types_in.data + types_in.len, false}; r.at < r.end && !r.bad; ) { n += get_num(&r) == (uint32_t)which; get_num(&r); get_num(&r); get_num(&r); get_text(&r); }
        for (Reader r = {calls_in.data, calls_in.data + calls_in.len, false}; r.at < r.end && !r.bad; ) { c += get_num(&r) == (uint32_t)which; get_num(&r); get_num(&r); get_num(&r); get_num(&r); get_text(&r); }
        if (!n && !c && !ok) continue;
        int old = ok ? 0 : f->fact_count, old_calls = ok ? 0 : f->call_count;
        Fact *facts = arena_alloc(&mem, sizeof(Fact) * (size_t)(n + old + 1)); Call_ *calls = arena_alloc(&mem, sizeof(Call_) * (size_t)(c + old_calls + 1)); n = c = 0;
        for (Reader r = {types_in.data, types_in.data + types_in.len, false}; r.at < r.end && !r.bad; ) { uint32_t i = get_num(&r), s = get_num(&r), e = get_num(&r), named = get_num(&r); const char *t = get_text(&r); if (i == (uint32_t)which && !r.bad && e <= f->len) facts[n++] = (Fact){s, e, with_paths(&mem, p, t), named != 0}; }
        for (Reader r = {calls_in.data, calls_in.data + calls_in.len, false}; r.at < r.end && !r.bad; ) { uint32_t i = get_num(&r), s = get_num(&r), e = get_num(&r), g = get_num(&r), at = get_num(&r); get_text(&r); if (i == (uint32_t)which && !r.bad && g < (uint32_t)p->name_count) calls[c++] = (Call_){s, e, arena_strdup(&mem, p->names[g]), at}; }
        qsort(facts, (size_t)n, sizeof(Fact), by_start); qsort(calls, (size_t)c, sizeof(Call_), call_by_start);
        int fresh = n, fresh_calls = c;
        for (int i = 0; i < old; ++i) if (!bsearch(&f->facts[i], facts, (size_t)fresh, sizeof(Fact), by_start)) { facts[n] = f->facts[i]; facts[n].type = arena_strdup(&mem, facts[n].type); ++n; }
        for (int i = 0; i < old_calls; ++i) if (!bsearch(&f->calls[i], calls, (size_t)fresh_calls, sizeof(Call_), call_by_start)) { calls[c] = f->calls[i]; calls[c].path = arena_strdup(&mem, calls[c].path); ++c; }
        if (n > fresh) qsort(facts, (size_t)n, sizeof(Fact), by_start);
        if (c > fresh_calls) qsort(calls, (size_t)c, sizeof(Call_), call_by_start);
        Proof *proofs = arena_alloc(&mem, sizeof(Proof) * (size_t)(f->proof_count + 1));
        for (int i = 0; i < f->proof_count; ++i) { Proof q = f->proofs[i]; proofs[i] = (Proof){q.start, q.end, arena_strdup(&mem, q.kind), arena_strdup(&mem, q.status), arena_strdup(&mem, q.reason), arena_strdup(&mem, q.fn)}; }
        arena_free(&f->told); f->told = mem; f->facts = facts; f->fact_count = n; f->calls = calls; f->call_count = c; f->proofs = proofs;
    }
}
/* The parts of the answer that are all there. The types come last, and are kept till the end: `T` and `C` stay in the buffer. */
static void take_parts(Project *p, size_t *seen, bool early) {
    while (p->look.in.len - *seen >= 5) {
        Reader r = {p->look.in.data + *seen + 1, p->look.in.data + p->look.in.len, false}; uint32_t n = get_num(&r); if ((size_t)(r.end - r.at) < n) return;
        char kind = p->look.in.data[*seen]; if (early && kind != 'D' && kind != 'F' && kind != 'P' && kind != 'Q') return;
        Reader b = {r.at, r.at + n, false}; *seen += 5 + (size_t)n;
        if (kind == 'D') { take_diags(p, &b); p->got_diags = true; }
        else if (kind == 'F') take_files(p, &b);
        else if (kind == 'P') { take_proofs(p, &b); p->known = true; publish(p); }
        else if (kind == 'Q') { p->got_part = p->known = true; p->last_ms = (clack_now_ns() - p->look.started) / 1000000 + 1; publish(p); }
        else if (kind == 'N') {
            for (int i = 0; i < p->name_count; ++i) free(p->names[i]);
            p->name_count = (int)get_num(&b); if (p->name_count > 1000000) p->name_count = 0;
            free(p->names); p->names = calloc((size_t)p->name_count + 1, sizeof(char *)); if (!p->names) abort();
            for (int i = 0; i < p->name_count; ++i) { const char *s = get_text(&b); p->names[i] = strncmp(s, "clack/", 6) ? path_plain(copied(s, strlen(s))) : copied(s, strlen(s)); }
        } else if (kind == 'E') { uint32_t how = get_num(&b); p->got_types = true; p->ok = p->ok && how; p->got_all = how != 2; }
    }
}
static void read_look(int fd, StrBuf *to, size_t most, bool *ended) {
    char room[65536];
    for (int i = 0; i < 64; ++i) {
        ssize_t n = read(fd, room, sizeof(room));
        if (n > 0) { if (to->len < most) sb_push_len(to, room, (size_t)n); continue; }
        if (n < 0 && errno == EINTR) continue;
        if (!n || (errno != EAGAIN && errno != EWOULDBLOCK)) *ended = true;
        return;
    }
}
static void broke(Project *p, const char *what) {
    if (!p->got_diags) {
        StrBuf m = {0}; sb_printf(&m, "the check of this program did not come to its end: %s", what);
        p->said_count = 0; arena_free(&p->said_mem); arena_init(&p->said_mem); say_at_root(p, 1, "E0001", m.data); lsp_note(1, m.data); sb_free(&m); p->known = false; publish(p);
    } else lsp_note(2, "clack: the types were not all found; the diagnostics are complete");
}
/* From how many ms on a check of all of a program is too long to wait for after each edit; a test can ask for another number. */
static int64_t large_ms(void) { const char *s = getenv("CLACK_LSP_LARGE"); return s && *s ? strtoll(s, NULL, 10) : 150; }
static void finish(Project *p) {
    int status = 0; bool none; read_look(p->look.err, &p->look.said, 1 << 20, &none);
    while (waitpid(p->look.pid, &status, 0) < 0 && errno == EINTR) {}
    p->look.pid = -1; p->looking = false;
    if (!p->got_part) { p->last_ms = (clack_now_ns() - p->look.started) / 1000000 + 1; p->large |= p->last_ms > large_ms(); }
    size_t at = 0; take_parts(p, &at, false);
    if (!WIFEXITED(status) || WEXITSTATUS(status)) { char room[96]; int sig = WIFSIGNALED(status) ? WTERMSIG(status) : WEXITSTATUS(status) > 64 ? WEXITSTATUS(status) - 64 : 0; if (sig) snprintf(room, sizeof(room), "the compiler stopped with signal %d (%s)", sig, strsignal(sig)); else snprintf(room, sizeof(room), "the compiler ended with code %d", WEXITSTATUS(status)); broke(p, room); }
    else if (p->got_types) {
        types_in.len = calls_in.len = 0; const char *s = p->look.in.data; size_t len = p->look.in.len;
        for (size_t i = 0; i + 5 <= len; ) { uint32_t n; memcpy(&n, s + i + 1, 4); if (len - i - 5 < n) break; if (s[i] == 'T') sb_push_len(&types_in, s + i + 5, n); else if (s[i] == 'C') sb_push_len(&calls_in, s + i + 5, n); i += 5 + (size_t)n; }
        if (p->got_all && p->ok) for (int i = 0; i < SLOTS; ++i) for (LspFile *f = files[i]; f; f = f->next) if (f->open && f->home == p) f->told_all = true;
        if (p->ok && p->known) for (int i = 0; i < SLOTS; ++i) for (LspFile *f = files[i]; f; f = f->next) if (f->home == p) f->hole_count = 0;
        take_types(p, p->got_all && p->ok); sb_free(&types_in); sb_free(&calls_in); types_in = calls_in = (StrBuf){0};
        if (hints_again) ask_again("inlayHint");
        if (colors_again) ask_again("semanticTokens");
    }
    if (p->got_diags && !p->ok && !p->said_count) {  /* the driver said what is wrong, not the compiler */
        const char *s = p->look.said.data ? p->look.said.data : "the program could not be checked"; if (!strncmp(s, "clack: ", 7)) s += 7;
        Arena a; arena_init(&a); char *line = arena_strndup(&a, s, strcspn(s, "\n")); say_at_root(p, 0, "E0001", line); arena_free(&a); publish(p);
    }
    look_stop(&p->look);
}
static int64_t memory_most(void) {
    int64_t all = (int64_t)sysconf(_SC_PHYS_PAGES) * sysconf(_SC_PAGESIZE) / 2, least = (int64_t)2 << 30, most = (int64_t)16 << 30;
    return all < least ? least : all > most ? most : all;
}
static void watch_look(Project *p) {
    int64_t ms = (clack_now_ns() - p->look.started) / 1000000, most = p->last_ms * 10 > LONGEST ? p->last_ms * 10 : LONGEST; bool long_ = ms > most, big = look_memory(p->look.pid) > memory_most();
    if (!long_ && !big) return;
    look_stop(&p->look); p->looking = false; char room[96]; if (big) snprintf(room, sizeof(room), "it needed more than half of the memory"); else snprintf(room, sizeof(room), "it was stopped after %lld seconds", (long long)(ms / 1000));
    broke(p, room);
}

/* ---- documents ---- */
static void part_of_edit(uint32_t a, uint32_t b, uint32_t n, bool word_before, bool word_behind, uint32_t *s, uint32_t *e, bool *gone) {
    if (*e < a || (*e == a && !word_before)) return;
    if (*s > b || (*s == b && !word_behind)) { *s = *s - (b - a) + n; *e = *e - (b - a) + n; return; }
    *gone = true;
}
/* Something was lost between a and what is now b. */
static void has_hole(LspFile *f, uint32_t a, uint32_t b) {
    if (f->hole_count == 64) { for (int i = 1; i < 64; ++i) { if (f->holes[i].start < f->holes->start) f->holes->start = f->holes[i].start; if (f->holes[i].end > f->holes->end) f->holes->end = f->holes[i].end; } f->hole_count = 1; }
    if (!f->holes && !(f->holes = malloc(64 * sizeof(Hole)))) abort();
    f->holes[f->hole_count++] = (Hole){a, b};
}
static void edit(LspFile *f, uint32_t a, uint32_t b, const char *text, size_t n) {
    while (n && a < b && f->text[a] == *text && (unsigned char)*text < 128) { ++a; ++text; --n; }  /* what stays as it is keeps what is known of it */
    while (n && a < b && f->text[b - 1] == text[n - 1] && (unsigned char)text[n - 1] < 128) { --b; --n; }
    char *now = malloc(f->len - (b - a) + n + 1); if (!now) abort();
    bool before = (n && (isalnum((unsigned char)*text) || *text == '_')) || b > a, behind = (n && (isalnum((unsigned char)text[n - 1]) || text[n - 1] == '_')) || b > a;
    memcpy(now, f->text, a); memcpy(now + a, text, n); memcpy(now + a + n, f->text + b, f->len - b + 1); size_t len = f->len - (b - a) + n;
    int k = 0, had = f->fact_count + f->call_count;
    for (int i = 0; i < f->hole_count; ++i) { Hole *h = &f->holes[i]; if (h->start > a) h->start = h->start < b ? a : h->start - (b - a) + (uint32_t)n; if (h->end >= a) h->end = h->end <= b ? a + (uint32_t)n : h->end - (b - a) + (uint32_t)n; }
#define MOVE(v, count) k = 0; for (int i = 0; i < count; ++i) { bool gone = false; part_of_edit(a, b, (uint32_t)n, before, behind, &v[i].start, &v[i].end, &gone); if (!gone) v[k++] = v[i]; } count = k
    MOVE(f->facts, f->fact_count); MOVE(f->calls, f->call_count); MOVE(f->proofs, f->proof_count);
    if (f->fact_count + f->call_count < had) has_hole(f, a, a + (uint32_t)n);
    for (Project *p = lsp.projects; p; p = p->next) {  /* a fix must not go where its text is no more */
        k = 0; for (int i = 0; i < p->said_count; ++i) { Said d = p->said[i]; bool gone = false; if (!strcmp(d.path, f->path)) part_of_edit(a, b, (uint32_t)n, before, behind, &d.start, &d.end, &gone); if (!gone && d.fix_path && !strcmp(d.fix_path, f->path)) part_of_edit(a, b, (uint32_t)n, before, behind, &d.fix_start, &d.fix_end, &gone); if (!gone) p->said[k++] = d; }
        p->said_count = k;
    }
#undef MOVE
    take_text(f, now, len);
}
/* The first edit after a pause is checked at once, the ones that follow it closely when they pause. */
static int64_t soon(Project *p) { int64_t now = clack_now_ns(), was = p->edited; p->edited = now; if (now - was > 300000000 && p->last_ms < 1000) return 0; int64_t ms = p->last_ms / 4; return ms < SOONEST ? SOONEST : ms > LATEST ? LATEST : ms; }
static void check_users(LspFile *f, int64_t ms) {  /* `ms` < 0: as long as fits the project */
    Project *home = f->open ? project_of(f) : NULL;
    for (Project *p = lsp.projects; p; p = p->next) if (p == home || in_project(p, f)) { p->known = false; plan(p, ms < 0 ? soon(p) : ms); }
}
static bool is_manifest(const char *path) { const char *s = strrchr(path, '/'); return s && (!strcmp(s, "/clack.toml") || !strcmp(s, "/clack.lock")); }
static void check_folder(const char *manifest) {
    char dir[4096]; clack_dirname(manifest, dir, sizeof(dir)); Project *p = project_in(dir); new_epoch(); if (p) { p->known = false; plan(p, SOONEST); }
}
static LspFile *document(const Js *params) { const char *uri = js_text(params, "textDocument.uri"); if (!uri) return NULL; char *path = path_of_uri(uri); LspFile *f = slot(path); free(path); if (!f->open) refresh(f); return f; }
LspFile *lsp_document(const Js *params) { LspFile *f = document(params); return f && !f->missing ? f : NULL; }

static void did_open(const Js *params) {
    LspFile *f = document(params); const Js *text = js_get(params, "textDocument.text"); if (!f || !text || text->kind != JS_STRING) return;
    free(f->uri); f->uri = copied(js_text(params, "textDocument.uri"), strlen(js_text(params, "textDocument.uri"))); f->version = js_int(params, "textDocument.version", 0);
    bool same = f->text && !f->missing && f->len == text->len && !memcmp(f->text, text->text, text->len); f->open = true; f->missing = f->bundled = f->told_all = false;
    if (!same) { forget_told(f); take_text(f, copied(text->text, text->len), text->len); }
    if (is_manifest(f->path)) { check_folder(f->path); return; }
    f->home = NULL; check_users(f, 0); tidy();
}
static void did_change(const Js *params) {
    LspFile *f = document(params); const Js *all = js_get(params, "contentChanges"); if (!f || !f->open || !all || all->kind != JS_ARRAY) { lsp_note(2, "clack: a change of a text that is not open"); return; }
    for (const Js *c = all->first; c; c = c->next) {
        const Js *text = js_get(c, "text"), *range = js_get(c, "range"); if (!text || text->kind != JS_STRING) continue;
        uint32_t a = 0, b = f->len;
        if (range && range->kind == JS_OBJECT) { a = offset_at(f, js_int(range, "start.line", 0), js_int(range, "start.character", 0)); b = offset_at(f, js_int(range, "end.line", 0), js_int(range, "end.character", 0)); if (b < a) { uint32_t t = a; a = b; b = t; } }
        else {  /* the whole text: only what is different is an edit */
            uint32_t n = (uint32_t)text->len; while (a < f->len && a < n && f->text[a] == text->text[a]) ++a;
            uint32_t end = n; while (b > a && end > a && f->text[b - 1] == text->text[end - 1]) { --b; --end; }
            edit(f, a, b, text->text + a, end - a); continue;
        }
        edit(f, a, b, text->text, text->len);
    }
    f->version = js_int(params, "textDocument.version", f->version);
    if (is_manifest(f->path)) check_folder(f->path); else check_users(f, -1);
}
static void did_close(const Js *params) {
    LspFile *f = document(params); if (!f || !f->open) return;
    size_t n = f->len; char *was = copied(f->text, n); f->open = false; f->looked = 0; f->size = -1; f->home = NULL; free(f->uri); f->uri = NULL; refresh(f);
    bool same = !f->missing && f->len == n && !memcmp(f->text, was, n); free(was);
    if (is_manifest(f->path)) { check_folder(f->path); return; }
    if (!same) { new_epoch(); check_users(f, SOONEST); }
    tidy();
}
static void did_save(const Js *params) { LspFile *f = document(params); if (!f) return; new_epoch(); if (is_manifest(f->path)) check_folder(f->path); }
static void did_watch(const Js *params) {
    const Js *all = js_get(params, "changes"); bool any = false;
    for (const Js *c = all ? all->first : NULL; c; c = c->next) {
        const char *uri = js_text(c, "uri"); if (!uri) continue;
        char *path = path_of_uri(uri); LspFile *f = slot(path);
        if (is_manifest(path)) check_folder(path); else if (!f->open) any = true;
        free(path);
    }
    if (!any) return;
    new_epoch();
    for (Project *p = lsp.projects; p; p = p->next) {  /* only where something is different */
        for (const Js *c = all->first; c; c = c->next) { const char *uri = js_text(c, "uri"); if (!uri) continue; char *path = path_of_uri(uri); LspFile *f = slot(path); bool had = in_project(p, f); uint64_t was = f->serial; settle(p); if (!f->open && (had != in_project(p, f) || was != f->serial)) { p->known = false; plan(p, SOONEST); } free(path); }
    }
    tidy();
}
static void add_root(const char *uri) {
    char *path = path_of_uri(uri); size_t n = strlen(path); if (n > 1 && path[n - 1] == '/') path[n - 1] = 0;
    if (lsp.root_count < 16) lsp.roots[lsp.root_count++] = path; else free(path);
}
static void start_roots(void) {
    for (int i = 0; i < lsp.root_count; ++i) { char room[4200]; snprintf(room, sizeof(room), "%s/clack.toml", lsp.roots[i]); if (clack_file_exists(room)) { Project *p = project_in(lsp.roots[i]); if (p && !p->looking && !p->waits) plan(p, 0); } }
}

/* ---- the protocol ---- */
typedef struct Message { char *text; size_t len; Arena a; Js *v; const char *method; const Js *id; struct Message *next; } Message;
static Message *queue, **queue_end = &queue;
static void answer(const Js *id, StrBuf *result, int code, const char *why) {
    StrBuf b = {0}; sb_push_str(&b, "{\"jsonrpc\":\"2.0\",\"id\":"); js_write(&b, id);
    if (why) { sb_printf(&b, ",\"error\":{\"code\":%d,\"message\":", code); js_str(&b, why); sb_push_char(&b, '}'); }
    else { sb_push_str(&b, ",\"result\":"); if (result && result->len) sb_push_len(&b, result->data, result->len); else sb_push_str(&b, "null"); }
    sb_push_char(&b, '}'); send_text(&b);
}
static void initialize(const Js *p, StrBuf *b) {
    const Js *codes = js_get(p, "capabilities.general.positionEncodings"); for (const Js *c = codes ? codes->first : NULL; c; c = c->next) if (c->kind == JS_STRING && !strcmp(c->text, "utf-8")) lsp.utf8 = true;
    lsp.snippets = js_yes(p, "capabilities.textDocument.completion.completionItem.snippetSupport"); lsp.tree_symbols = js_yes(p, "capabilities.textDocument.documentSymbol.hierarchicalDocumentSymbolSupport");
    lsp.watches = js_yes(p, "capabilities.workspace.didChangeWatchedFiles.dynamicRegistration"); hints_again = js_yes(p, "capabilities.workspace.inlayHint.refreshSupport"); colors_again = js_yes(p, "capabilities.workspace.semanticTokens.refreshSupport");
    const Js *all = js_get(p, "workspaceFolders"); if (all && all->kind == JS_ARRAY) for (const Js *f = all->first; f; f = f->next) { const char *uri = js_text(f, "uri"); if (uri) add_root(uri); } else if (js_text(p, "rootUri")) add_root(js_text(p, "rootUri"));
    sb_printf(b, "{\"serverInfo\":{\"name\":\"clack\",\"version\":\"%s\"},\"capabilities\":{\"positionEncoding\":\"%s\",", CLACK_VERSION, lsp.utf8 ? "utf-8" : "utf-16"); lsp_abilities(b); sb_push_str(b, "}}");
}
static void initialized(void) {
    if (lsp.watches) { StrBuf b = {0}; sb_push_str(&b, "{\"jsonrpc\":\"2.0\",\"id\":\"clack-watch\",\"method\":\"client/registerCapability\",\"params\":{\"registrations\":[{\"id\":\"clack-files\",\"method\":\"workspace/didChangeWatchedFiles\",\"registerOptions\":{\"watchers\":[{\"globPattern\":\"**/*.{cl,clack,rt,rs}\"},{\"globPattern\":\"**/clack.{toml,lock}\"}]}}]}}"); send_text(&b); }
    start_roots();
}
static bool same_id(const Js *a, const Js *b) { return a && b && a->kind == b->kind && (a->kind == JS_NUMBER ? a->number == b->number : a->kind == JS_STRING && a->len == b->len && !memcmp(a->text, b->text, a->len)); }
static int leave = -1;
static void handle(Message *m) {
    const Js *params = js_get(m->v, "params"); const char *k = m->method;
    if (!m->id) {
        if (!strcmp(k, "exit")) { leave = lsp.ending ? 0 : 1; return; }
        if (!lsp.ready || lsp.ending) return;
        if (!strcmp(k, "initialized")) initialized();
        else if (!strcmp(k, "textDocument/didOpen")) did_open(params);
        else if (!strcmp(k, "textDocument/didChange")) did_change(params);
        else if (!strcmp(k, "textDocument/didClose")) did_close(params);
        else if (!strcmp(k, "textDocument/didSave")) did_save(params);
        else if (!strcmp(k, "workspace/didChangeWatchedFiles")) did_watch(params);
        else if (!strcmp(k, "workspace/didChangeWorkspaceFolders")) { const Js *all = js_get(params, "event.added"); for (const Js *f = all ? all->first : NULL; f; f = f->next) { const char *uri = js_text(f, "uri"); if (uri) add_root(uri); } start_roots(); }
        return;  /* others need no answer */
    }
    if (!strcmp(k, "initialize")) { if (lsp.ready) { answer(m->id, NULL, -32600, "initialize came twice"); return; } StrBuf b = {0}; initialize(params, &b); lsp.ready = true; answer(m->id, &b, 0, NULL); sb_free(&b); return; }
    if (!lsp.ready) { answer(m->id, NULL, -32002, "initialize has to come first"); return; }
    if (lsp.ending) { answer(m->id, NULL, -32600, "the server is shutting down"); return; }
    if (!strcmp(k, "shutdown")) { lsp.ending = true; for (Project *p = lsp.projects; p; p = p->next) { if (p->looking) look_stop(&p->look); p->looking = p->waits = false; } answer(m->id, NULL, 0, NULL); return; }
    for (Message *n = m->next; n; n = n->next) if (!n->id && !strcmp(n->method, "$/cancelRequest") && same_id(js_get(n->v, "params.id"), m->id)) { answer(m->id, NULL, -32800, "cancelled"); return; }
    StrBuf b = {0}; int code = -32603; const char *why = NULL; Arena a; arena_init(&a);
    if (lsp_ask(k, params, &a, &b, &code, &why)) answer(m->id, &b, 0, NULL);
    else { StrBuf t = {0}; if (!why) { code = -32601; sb_printf(&t, "no such method: %s", k); } answer(m->id, NULL, code, why ? why : t.data); sb_free(&t); }
    arena_free(&a); sb_free(&b);
}
static void take_message(char *text, size_t len) {
    Message *m = calloc(1, sizeof(*m)); if (!m) abort();
    arena_init(&m->a); m->text = text; m->len = len; m->v = js_read(&m->a, text, len);
    m->method = js_text(m->v, "method"); m->id = js_get(m->v, "id");
    if (!m->v || m->v->kind != JS_OBJECT || !m->method) {
        static const Js none = {.kind = JS_NULL}; bool reply = m->v && m->v->kind == JS_OBJECT && (js_get(m->v, "result") || js_get(m->v, "error"));
        if (!reply) answer(m->id ? m->id : &none, NULL, m->v ? -32600 : -32700, m->v ? "this is no request" : "this is no JSON");
        arena_free(&m->a); free(text); free(m); return;
    }
    *queue_end = m; queue_end = &m->next;
}
static bool too_slow(const Project *p) { return p->looking && clack_now_ns() - p->look.started > 1000000000; }

int clack_cmd_lsp(int argc, char **argv) {
    for (int i = 0; i < argc; ++i) if (strcmp(argv[i], "--stdio")) { fprintf(stderr, "clack: lsp takes no `%s`: an editor starts it, and talks to it over standard input and output\n", argv[i]); return 1; }
    signal(SIGPIPE, SIG_IGN);
    to_editor = fcntl(1, F_DUPFD_CLOEXEC, 3); if (to_editor < 0) { fprintf(stderr, "clack: lsp has no standard output\n"); return 1; }
    dup2(2, 1);  /* nothing else may write between the messages */
    lsp_dir[0] = 0;
    lsp_library_path[0] = 0;
    char root[PATH_CAP]; clack_cas_root(root, sizeof(root));
    if (*root && clack_cas_ensure_dir(root)) {
        if ((size_t)snprintf(lsp_dir, sizeof(lsp_dir), "%s/lsp", root) >= sizeof(lsp_dir)) lsp_dir[0] = 0;
    }
    if (*lsp_dir && (size_t)snprintf(lsp_library_path, sizeof(lsp_library_path), "%s/library-%s.cl", lsp_dir, CLACK_VERSION) >= sizeof(lsp_library_path)) lsp_library_path[0] = 0;
    clack_unsaved = unsaved; StrBuf in = {0}; bool open_ = true; int64_t looked_at = 0;
    while (leave < 0 && open_) {
        int64_t now = clack_now_ns(), until = -1; int running = 0;
        for (Project *p = lsp.projects; p; p = p->next) running += p->looking;
        for (Project *p = lsp.projects; p && !lsp.ending; p = p->next) if (p->waits && p->due <= now && running < AT_ONCE) { start(p); running += p->looking; }
        for (Project *p = lsp.projects; p; p = p->next) { if (p->waits && (running < AT_ONCE || p->due > now) && (until < 0 || p->due < until)) until = p->due; if (p->looking && (until < 0 || until > now + 1000000000)) until = now + 1000000000; }
        struct pollfd v[64]; Project *of[64]; int n = 1; v[0] = (struct pollfd){0, POLLIN, 0};
        for (Project *p = lsp.projects; p && n + 2 < 64; p = p->next) if (p->looking) { v[n] = (struct pollfd){p->look.out, POLLIN, 0}; of[n++] = p; v[n] = (struct pollfd){p->look.err, POLLIN, 0}; of[n++] = p; }
        int64_t wait = until < 0 ? -1 : until <= now ? 0 : (until - now) / 1000000 + 1;
        int got = poll(v, (nfds_t)n, wait > 60000 ? 60000 : (int)wait);
        if (got < 0 && errno != EINTR) break;
        if (got > 0) for (int i = 1; i < n; i += 2) {
            Project *p = of[i]; bool ended = false, none = false; if (!p->looking) continue;
            if (v[i + 1].revents) read_look(p->look.err, &p->look.said, 1 << 20, &none);
            if (!v[i].revents) continue;
            read_look(p->look.out, &p->look.in, (size_t)1 << 30, &ended);
            size_t seen = 0; take_parts(p, &seen, true);  /* the diagnostics do not wait for the types */
            if (seen) { p->look.in.len -= seen; memmove(p->look.in.data, p->look.in.data + seen, p->look.in.len); }
            if (ended) finish(p);
        }
        if (looked_at + 1000000000 < now) { looked_at = now; for (Project *p = lsp.projects; p; p = p->next) if (too_slow(p)) watch_look(p); }
        if (got > 0 && v[0].revents) {
            char room[65536]; ssize_t k = read(0, room, sizeof(room));
            if (k > 0) sb_push_len(&in, room, (size_t)k); else if (!k || errno != EINTR) open_ = false;
            for (;;) { bool broken = false; size_t len = 0; char *text = rpc_take(&in, &len, &broken); if (broken) { fprintf(stderr, "clack: lsp got something that is no message\n"); open_ = false; } if (!text) break; take_message(text, len); }
            while (queue && leave < 0) { Message *m = queue; handle(m); queue = m->next; if (!queue) queue_end = &queue; arena_free(&m->a); free(m->text); free(m); }
        }
    }
    for (Project *p = lsp.projects; p; p = p->next) if (p->looking) look_stop(&p->look);
    return leave < 0 ? 1 : leave;
}
#endif
