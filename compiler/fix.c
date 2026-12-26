/* Clack Stage 0: automatic application of unambiguous diagnostic fixes (`clack check --fix`). */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#define _XOPEN_SOURCE 700
#include <limits.h>
#include <sys/stat.h>
#else
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#include "clack.h"
#include <stdlib.h>
#include <string.h>

typedef struct FixEdit {
    uint32_t start, end;
    char *replacement;
    char *code;
    char *message;
} FixEdit;

typedef struct FixFile {
    char *path;
    char *orig;
    size_t orig_len;
    FixEdit *edits;
    int count, cap;
} FixFile;

typedef struct FixCollect {
    FixFile *files;
    int file_count, file_cap;
    int skipped_non_applicable;
    int skipped_external;
    int skipped_conflicts;
    int diag_errors;
    int diag_warnings;
    bool had_diags;
} FixCollect;

static char *fix_strdup(const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s) + 1;
    char *p = malloc(n);
    if (!p) abort();
    return memcpy(p, s, n);
}

static bool editable_path(const char *path) {
    if (!path || !*path || path[0] == '<') return false;
    if (strstr(path, "/.clack-packages/") || strstr(path, "\\.clack-packages\\")) return false;
    return clack_is_file(path);
}

static FixFile *find_or_add_file(FixCollect *c, const SourceFile *sf) {
    for (int i = 0; i < c->file_count; ++i)
        if (!strcmp(c->files[i].path, sf->path)) return &c->files[i];
    if (c->file_count == c->file_cap) {
        c->file_cap = c->file_cap ? c->file_cap * 2 : 4;
        c->files = realloc(c->files, (size_t)c->file_cap * sizeof(FixFile));
        if (!c->files) abort();
    }
    FixFile *f = &c->files[c->file_count++];
    *f = (FixFile){
        .path = fix_strdup(sf->path),
        .orig = malloc(sf->len + 1),
        .orig_len = sf->len
    };
    if (!f->orig) abort();
    if (sf->len) memcpy(f->orig, sf->data, sf->len);
    f->orig[sf->len] = 0;
    return f;
}

static void add_edit(FixFile *f, uint32_t start, uint32_t end, const char *rep, const char *code, const char *msg) {
    for (int i = 0; i < f->count; ++i) {
        if (f->edits[i].start == start && f->edits[i].end == end &&
            !strcmp(f->edits[i].replacement, rep)) return;
    }
    if (f->count == f->cap) {
        f->cap = f->cap ? f->cap * 2 : 8;
        f->edits = realloc(f->edits, (size_t)f->cap * sizeof(FixEdit));
        if (!f->edits) abort();
    }
    f->edits[f->count++] = (FixEdit){
        .start = start, .end = end,
        .replacement = fix_strdup(rep),
        .code = fix_strdup(code ? code : ""),
        .message = fix_strdup(msg ? msg : "")
    };
}

static void free_collect(FixCollect *c) {
    for (int i = 0; i < c->file_count; ++i) {
        FixFile *f = &c->files[i];
        for (int j = 0; j < f->count; ++j) {
            free(f->edits[j].replacement);
            free(f->edits[j].code);
            free(f->edits[j].message);
        }
        free(f->edits);
        free(f->path);
        free(f->orig);
    }
    free(c->files);
    *c = (FixCollect){0};
}

static void on_seen(void *at, const ClackSeen *seen) {
    FixCollect *c = at;
    if (!seen) { free_collect(c); return; }
    if (!seen->diags || !seen->ss) return;
    c->diag_errors = seen->diags->error_count;
    c->diag_warnings = seen->diags->warning_count;
    c->had_diags = seen->diags->count > 0;
    for (int i = 0; i < seen->diags->count; ++i) {
        const Diag *d = &seen->diags->items[i];
        if (!d->fix.present) continue;
        if (!d->fix.applies) { ++c->skipped_non_applicable; continue; }
        Span sp = d->fix.span;
        if (sp.file_id < 0 || sp.file_id >= seen->ss->count) { ++c->skipped_external; continue; }
        const SourceFile *sf = &seen->ss->files[sp.file_id];
        if (!sf->data || sp.start > sp.end || sp.end > sf->len || !editable_path(sf->path)) {
            ++c->skipped_external;
            continue;
        }
        FixFile *f = find_or_add_file(c, sf);
        add_edit(f, sp.start, sp.end, d->fix.replacement ? d->fix.replacement : "", d->code, d->fix.message);
    }
}

static int cmp_edit_desc(const void *pa, const void *pb) {
    const FixEdit *a = pa, *b = pb;
    if (a->start != b->start) return a->start > b->start ? -1 : 1;
    if (a->end != b->end) return a->end > b->end ? -1 : 1;
    return strcmp(a->replacement, b->replacement);
}

static void print_simple_diff(const char *path, const char *old_s, size_t old_len,
                              const char *new_s, size_t new_len) {
    fprintf(stdout, "--- a/%s\n+++ b/%s\n", path, path);
    size_t oi = 0, ni = 0, line = 1;
    while (oi < old_len || ni < new_len) {
        size_t oend = oi, nend = ni;
        while (oend < old_len && old_s[oend] != '\n') ++oend;
        while (nend < new_len && new_s[nend] != '\n') ++nend;
        size_t olen = oend - oi, nlen = nend - ni;
        bool same = olen == nlen && (!olen || !memcmp(old_s + oi, new_s + ni, olen));
        if (!same) {
            fprintf(stdout, "@@ -%zu,1 +%zu,1 @@\n", line, line);
            if (oi < old_len) { fputc('-', stdout); fwrite(old_s + oi, 1, olen, stdout); fputc('\n', stdout); }
            if (ni < new_len) { fputc('+', stdout); fwrite(new_s + ni, 1, nlen, stdout); fputc('\n', stdout); }
        }
        oi = oend < old_len ? oend + 1 : old_len;
        ni = nend < new_len ? nend + 1 : new_len;
        ++line;
    }
}

int clack_cmd_check_fix(const BuildRequest *req) {
    FixCollect col = {0};
    BuildRequest r = *req;
    r.check_only = true;
    r.no_cache = true;
    r.seen = on_seen;
    r.seen_at = &col;
    r.seen_parts = false;
    r.json_diag = false;
    r.fix = false;
    r.dry_run = false;

    int rc = clack_cmd_check(&r);
    int total_applied = 0;
    int files_changed = 0;

    StrBuf json = {0};
    if (req->json_diag) {
        sb_push_str(&json, "{\"schema_version\":\"" CLACK_SCHEMA_VERSION "\",\"dry_run\":");
        sb_push_str(&json, req->dry_run ? "true" : "false");
        sb_push_str(&json, ",\"files\":[");
    }

    for (int i = 0; i < col.file_count; ++i) {
        FixFile *f = &col.files[i];
        if (!f->count) continue;
        qsort(f->edits, (size_t)f->count, sizeof(FixEdit), cmp_edit_desc);

        /* Verify current disk contents still match snapshot before applying. */
        size_t disk_len = 0;
        char *disk = clack_read_file_all(f->path, &disk_len);
        if (!disk || disk_len != f->orig_len || (disk_len && memcmp(disk, f->orig, disk_len))) {
            free(disk);
            col.skipped_conflicts += f->count;
            continue;
        }
        free(disk);

        /* Select non-overlapping edits from end to start. */
        bool *keep = calloc((size_t)f->count, sizeof(bool));
        if (!keep) abort();
        uint32_t floor_pos = (uint32_t)f->orig_len;
        int file_applied = 0;
        for (int j = 0; j < f->count; ++j) {
            FixEdit *e = &f->edits[j];
            if (e->end > floor_pos) { ++col.skipped_conflicts; continue; }
            keep[j] = true;
            floor_pos = e->start;
            ++file_applied;
        }
        if (!file_applied) { free(keep); continue; }

        /* Rebuild file in ascending order (kept edits are in reverse index order). */
        StrBuf out = {0};
        uint32_t cursor = 0;
        for (int j = f->count - 1; j >= 0; --j) {
            if (!keep[j]) continue;
            FixEdit *e = &f->edits[j];
            if (e->start > cursor) sb_push_len(&out, f->orig + cursor, e->start - cursor);
            sb_push_str(&out, e->replacement);
            cursor = e->end;
        }
        if (cursor < f->orig_len) sb_push_len(&out, f->orig + cursor, f->orig_len - cursor);
        free(keep);

        if (req->dry_run) {
            if (!req->json_diag) print_simple_diff(f->path, f->orig, f->orig_len, out.data, out.len);
        } else {
            const char *write_path = f->path;
#ifndef _WIN32
            char resolved[PATH_MAX];
            struct stat lst;
            if (lstat(f->path, &lst) != 0) {
                col.skipped_conflicts += file_applied;
                sb_free(&out);
                continue;
            }
            if (S_ISLNK(lst.st_mode)) {
                if (!realpath(f->path, resolved)) {
                    col.skipped_conflicts += file_applied;
                    sb_free(&out);
                    continue;
                }
                write_path = resolved;
            }
            struct stat st;
            bool have_mode = stat(write_path, &st) == 0;
#else
            char resolved[4096];
            DWORD attr = GetFileAttributesA(f->path);
            if (attr == INVALID_FILE_ATTRIBUTES) {
                col.skipped_conflicts += file_applied;
                sb_free(&out);
                continue;
            }
            if (attr & FILE_ATTRIBUTE_REPARSE_POINT) {
                HANDLE h = CreateFileA(f->path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
                DWORD n = (h != INVALID_HANDLE_VALUE) ? GetFinalPathNameByHandleA(h, resolved, (DWORD)sizeof(resolved), FILE_NAME_NORMALIZED) : 0;
                if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
                if (!n || n >= sizeof(resolved)) {
                    col.skipped_conflicts += file_applied;
                    sb_free(&out);
                    continue;
                }
                write_path = (!strncmp(resolved, "\\\\?\\UNC\\", 8)) ? resolved : (!strncmp(resolved, "\\\\?\\", 4) ? resolved + 4 : resolved);
            }
#endif
            if (!clack_write_file_atomic(write_path, out.data, out.len)) {
                fprintf(stderr, "clack: cannot write fixed file %s\n", write_path);
                sb_free(&out);
                free_collect(&col);
                sb_free(&json);
                return 1;
            }
#ifndef _WIN32
            if (have_mode) chmod(write_path, st.st_mode & 07777);
#endif
        }
        sb_free(&out);

        if (req->json_diag) {
            if (files_changed) sb_push_char(&json, ',');
            sb_push_str(&json, "{\"file\":");
            sb_push_json_str(&json, f->path);
            sb_printf(&json, ",\"applied\":%d}", file_applied);
        }
        ++files_changed;
        total_applied += file_applied;
    }

    int final_rc = rc;
    int rem_errors = col.diag_errors, rem_warnings = col.diag_warnings;
    if (!req->dry_run && total_applied > 0) {
        FixCollect after = {0};
        BuildRequest recheck = *req;
        recheck.check_only = true;
        recheck.no_cache = true;
        recheck.fix = false;
        recheck.dry_run = false;
        recheck.seen = on_seen;
        recheck.seen_at = &after;
        recheck.seen_parts = false;
        recheck.json_diag = false;
        final_rc = clack_cmd_check(&recheck);
        rem_errors = after.diag_errors;
        rem_warnings = after.diag_warnings;
        free_collect(&after);
    }

    if (final_rc != 0 && rem_errors == 0) rem_errors = 1;
    if (req->json_diag) {
        sb_printf(&json, "],\"applied\":%d,\"files_changed\":%d,\"skipped_suggestions\":%d,\"skipped_conflicts\":%d,\"skipped_external\":%d,\"remaining_errors\":%d,\"remaining_warnings\":%d}\n",
                  total_applied, files_changed, col.skipped_non_applicable, col.skipped_conflicts,
                  col.skipped_external, rem_errors, rem_warnings);
        fwrite(json.data, 1, json.len, stdout);
        sb_free(&json);
    } else {
        if (req->dry_run) {
            fprintf(stderr, "clack: %d fix(es) would be applied across %d file(s)", total_applied, files_changed);
        } else {
            fprintf(stderr, "clack: applied %d fix(es) across %d file(s)", total_applied, files_changed);
        }
        if (col.skipped_non_applicable)
            fprintf(stderr, " (%d manual suggestion(s) skipped)", col.skipped_non_applicable);
        if (col.skipped_conflicts)
            fprintf(stderr, " (%d conflicting edit(s) skipped)", col.skipped_conflicts);
        fputc('\n', stderr);
        if (!req->dry_run && total_applied > 0 && final_rc != 0) {
            BuildRequest show = *req;
            show.fix = false;
            show.dry_run = false;
            show.no_cache = true;
            clack_cmd_check(&show);
        } else if (total_applied == 0 && col.had_diags) {
            BuildRequest show = *req;
            show.fix = false;
            show.dry_run = false;
            show.no_cache = true;
            clack_cmd_check(&show);
        }
    }

    free_collect(&col);
    return req->dry_run ? (total_applied > 0 || final_rc == 0 ? 0 : final_rc) : final_rc;
}
