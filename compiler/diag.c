#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "clack.h"
#include <ctype.h>
#include <inttypes.h>
#include <limits.h>
#ifdef _WIN32
#include <io.h>
#define isatty _isatty
#define fileno _fileno
#else
#include <unistd.h>
#endif

void diag_init(DiagList *dl) { *dl = (DiagList){0}; }

void diag_free(DiagList *dl) {
    for (int i = 0; i < dl->count; ++i) {
        Diag *d = &dl->items[i];
        free(d->message);
        free(d->note);
        free(d->fix.replacement);
        free(d->fix.message);
    }
    free(dl->items);
    diag_init(dl);
}

/* Diagnostics may outlive the parser arena and caller's formatting buffers. */
static char *copy_str(const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s) + 1;
    char *copy = malloc(n);
    if (!copy) abort();
    return memcpy(copy, s, n);
}

/* An item inside a function is `name__3_1` in the compiler, and `name` in the program; a name in a closure is `name'7`. */
static char *as_written(char *s) {
    char *to = s;
    for (char *at = s; at && *at;) {
        char *end = at;
        if (at > s && isalnum((unsigned char)at[-1]) && at[0] == '_' && at[1] == '_' && isdigit((unsigned char)at[2])) {
            for (end += 2; isdigit((unsigned char)*end); ++end) {}
            char *second = *end == '_' ? end + 1 : end;
            for (end = second; isdigit((unsigned char)*end); ++end) {}
            if (end == second || second[-1] != '_' || isalnum((unsigned char)*end) || *end == '_') end = at;
        }
        if (at > s && at[0] == '\'' && (isalnum((unsigned char)at[-1]) || at[-1] == '_') && isdigit((unsigned char)at[1]))
            for (end = at + 1; isdigit((unsigned char)*end); ++end) {}
        if (end != at) at = end;
        else *to++ = *at++;
    }
    if (to) *to = 0;
    return s;
}
void diag_add(DiagList *dl, DiagLevel level, const char *code, Span span,
              const char *message, const char *note) {
    if (dl->count == dl->cap) {
        if (dl->cap > INT_MAX / 2) abort();
        dl->cap = dl->cap ? dl->cap * 2 : 8;
        if ((size_t)dl->cap > SIZE_MAX / sizeof(Diag)) abort();
        dl->items = realloc(dl->items, (size_t)dl->cap * sizeof(Diag));
        if (!dl->items) abort();
    }
    Diag *d = &dl->items[dl->count++];
    *d = (Diag){.level = level, .span = span, .message = as_written(copy_str(message ? message : "")),
                .note = as_written(copy_str(note))};
    snprintf(d->code, sizeof(d->code), "%s", code ? code : "");
    if (level == DIAG_ERROR) ++dl->error_count;
    if (level == DIAG_WARNING) ++dl->warning_count;
}

void diag_add_with_fix(DiagList *dl, DiagLevel level, const char *code, Span span,
                       const char *message, const char *note,
                       Span fix_span, const char *replacement, const char *fix_msg) {
    diag_add(dl, level, code, span, message, note);
    dl->items[dl->count-1].fix = (DiagFix){true, true, fix_span, copy_str(replacement ? replacement : ""),
                                         copy_str(fix_msg)};
}

void diag_add_with_suggestion(DiagList *dl, DiagLevel level, const char *code, Span span,
                              const char *message, const char *note,
                              Span fix_span, const char *replacement, const char *fix_msg) {
    diag_add(dl, level, code, span, message, note);
    dl->items[dl->count-1].fix = (DiagFix){true, false, fix_span, copy_str(replacement ? replacement : ""),
                                         copy_str(fix_msg)};
}

bool clack_not_mut(DiagList *d, const SourceSet *ss, Arena *a, Span at, const char *message, const char *name, Span made) {
    if (!ss || !name || made.file_id < 0 || made.file_id >= ss->count) return false;
    const SourceFile *sf = &ss->files[made.file_id];
    size_t len = strcspn(name, "'"), from = made.start, before = from;  /* what stands there says whether it is a `let`: a parameter has its span, too */
    if (!len || !sf->data || from > sf->len || len > sf->len - from || memcmp(sf->data + from, name, len)) return false;
    while (before && isspace((unsigned char)sf->data[before-1])) --before;
    if (before == from || before < 3 || memcmp(sf->data + before - 3, "let", 3) || (before > 3 && (isalnum((unsigned char)sf->data[before-4]) || sf->data[before-4] == '_'))) return false;
    char *note = arena_alloc(a, len + 96), *with = arena_alloc(a, len + 5);
    snprintf(note, len + 96, "The `let` in line %" PRIu32 ", column %" PRIu32 " makes `%.*s` without `mut`.", made.line, made.col, (int)len, name);
    snprintf(with, len + 5, "mut %.*s", (int)len, name);
    made.end = made.start + (uint32_t)len;
    diag_add_with_fix(d, DIAG_ERROR, "CL3008", at, message, note, made, with, "write `let mut` there");
    return true;
}

static const char *level_name(DiagLevel level) {
    return level == DIAG_ERROR ? "error" : level == DIAG_WARNING ? "warning" : "note";
}

static const SourceFile *source(const SourceSet *ss, Span sp) {
    return ss && sp.file_id >= 0 && sp.file_id < ss->count ? &ss->files[sp.file_id] : NULL;
}

static void excerpt(FILE *out, const SourceFile *sf, Span sp, const char *color, const char *reset) {
    if (!sf || !sf->data || sp.start > sf->len || !sp.line) return;
    size_t start = sp.start, end = sp.start;
    const char *s = sf->data;
    while (start && s[start-1] != '\n') --start;
    while (end < sf->len && s[end] != '\n' && s[end] != '\r') ++end;
    int width = fprintf(out, " %" PRIu32, sp.line);
    fputs(" | ", out);
    fwrite(s + start, 1, end - start, out);
    fprintf(out, "\n%*s | ", width, "");
    for (size_t i = start; i < sp.start; ++i) {
        if (((unsigned char)s[i] & 0xc0) != 0x80) fputc(s[i] == '\t' ? '\t' : ' ', out);
    }
    fprintf(out, "%s^", color);
    for (size_t i = (size_t)sp.start + 1; i < end && i < sp.end; ++i)
        if (((unsigned char)s[i] & 0xc0) != 0x80) fputc('~', out);
    fprintf(out, "%s\n", reset);
}

void diag_print_human(const DiagList *dl, const SourceSet *ss, FILE *out) {
    bool color = !getenv("NO_COLOR") && isatty(fileno(out));
    const char *reset = color ? "\033[0m" : "";
    for (int i = 0; i < dl->count; ++i) {
        const Diag *d = &dl->items[i];
        const SourceFile *sf = source(ss, d->span);
        const char *fg = !color ? "" : d->level == DIAG_ERROR ? "\033[1;31m" :
                         d->level == DIAG_WARNING ? "\033[1;33m" : "\033[1;36m";
        fprintf(out, "%s%s[%s]%s: %s\n", fg, level_name(d->level), d->code, reset, d->message);
        if (sf) fprintf(out, " --> %s:%" PRIu32 ":%" PRIu32 "\n", sf->shown ? sf->shown : sf->path, d->span.line, d->span.col);
        excerpt(out, sf, d->span, fg, reset);
        if (d->note) fprintf(out, "  = note: %s\n", d->note);
        if (d->level == DIAG_ERROR && sf && sf->from_eval_arg && (!strcmp(d->code, "CL1001") || !strcmp(d->code, "CL2001") || !strcmp(d->code, "CL3005") || !strcmp(d->code, "CL3009")) && (!d->note || (!strstr(d->note, "clack -e -") && !strstr(d->note, "did you mean") && !strstr(d->note, "call it with `!`"))))
            fprintf(out, "  = note: If the shell stripped quotes or escapes from `clack -e '...'`, pass the script on stdin instead: `clack -e - <<'CL'`.\n");
        if (d->fix.present) fprintf(out, "  = help: %s: `%s`\n",
                                    d->fix.message ? d->fix.message : "replace with", d->fix.replacement);
    }
}

static void span_json(StrBuf *sb, const SourceSet *ss, Span sp) {
    const SourceFile *sf = source(ss, sp);
    sb_push_str(sb, "\"file\":");
    sb_push_json_str(sb, !sf ? "<unknown>" : sf->shown ? sf->shown : sf->path);
    sb_printf(sb, ",\"line\":%" PRIu32 ",\"col\":%" PRIu32 ",\"byte_start\":%" PRIu32
              ",\"byte_end\":%" PRIu32, sp.line, sp.col, sp.start, sp.end);
}

void diag_print_json(const DiagList *dl, const SourceSet *ss, FILE *out) {
    StrBuf sb = {0};
    sb_push_str(&sb, "{\"schema_version\":\"" CLACK_SCHEMA_VERSION "\",\"diagnostics\":[");
    for (int i = 0; i < dl->count; ++i) {
        const Diag *d = &dl->items[i];
        if (i) sb_push_char(&sb, ',');
        sb_push_str(&sb, "{\"code\":");
        sb_push_json_str(&sb, d->code);
        sb_push_str(&sb, ",\"level\":");
        sb_push_json_str(&sb, level_name(d->level));
        sb_push_char(&sb, ',');
        span_json(&sb, ss, d->span);
        sb_push_str(&sb, ",\"message\":");
        sb_push_json_str(&sb, d->message);
        sb_push_str(&sb, ",\"note\":");
        if (d->note) sb_push_json_str(&sb, d->note);
        else sb_push_str(&sb, "null");
        if (d->fix.present) {
            sb_push_str(&sb, ",\"fix\":{");
            span_json(&sb, ss, d->fix.span);
            sb_push_str(&sb, ",\"replacement\":");
            sb_push_json_str(&sb, d->fix.replacement);
            sb_push_str(&sb, ",\"message\":");
            sb_push_json_str(&sb, d->fix.message);
            sb_push_str(&sb, d->fix.applies ? ",\"applies\":true" : ",\"applies\":false");
            sb_push_char(&sb, '}');
        }
        sb_push_char(&sb, '}');
    }
    sb_printf(&sb, "],\"error_count\":%d,\"warning_count\":%d}\n", dl->error_count, dl->warning_count);
    fwrite(sb.data, 1, sb.len, out);
    sb_free(&sb);
}
