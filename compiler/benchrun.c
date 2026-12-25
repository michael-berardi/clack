/* Clack Stage 0: `clack bench`.
 *
 * What a benchmark takes differs from one process to the next more than from one run to the next: where the memory lies, which core it is on,
 * what else the machine does. So each benchmark runs in several processes, and the median of each of them is one observation. To compare two
 * programs they take turns, and an observation is how much longer one took than the other just before or after it: a machine that gets slower
 * meanwhile makes both slower.
 *
 * The confidence is that of Wilcoxon's signed ranks, which asks nothing of how the times are spread, and does not mind a few wild ones. */
#define _DARWIN_C_SOURCE
#define _DEFAULT_SOURCE
#include "clack.h"
#include <ctype.h>
#include <math.h>
#ifndef _WIN32
#include <errno.h>
#include <fcntl.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

int clack_spawn(const char *const *, StrBuf *, int, bool);
bool clack_install_artifact(const char *, const char *, bool);

enum { ROUNDS = 10, TURNS = 24, MOST_ROUNDS = 40, SAMPLES = 12 };  /* TURNS: to compare benchmarks */
#define SURE 0.99
#define LEAST 0.01  /* a smaller difference than this is none: it comes and goes with where the code lies in memory */

static bool eq(const char *a, const char *b) { return !strcmp(a, b); }
static int up(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return (x > y) - (x < y); }
static double middle(double *v, int n) { qsort(v, (size_t)n, sizeof *v, up); return n % 2 ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2; }

typedef struct { double at, lo, hi; } Range;
/* What the n observations are around, and between what it lies with a confidence of SURE: the means of all pairs of them, in order, without
 * as many at each end as chance would seldom leave there.. */
static Range around(const double *v, int n) {
    Range r = {0};
    int pairs = n * (n + 1) / 2, out = -1;
    double *mean = malloc(sizeof *mean * (size_t)(pairs + 1)), *ways = calloc((size_t)pairs + 1, sizeof *ways);
    if (!mean || !ways) { fputs("clack: out of memory\n", stderr); exit(1); }
    int k = 0;
    for (int i = 0; i < n; ++i) for (int j = i; j < n; ++j) mean[k++] = (v[i] + v[j]) / 2;
    ways[0] = 1;  /* in how many of the 2^n ways to give out signs the ranks of the minuses add up to this */
    for (int rank = 1; rank <= n; ++rank) for (int s = pairs; s >= rank; --s) ways[s] += ways[s - rank];
    double all = ldexp(1, n), sum = 0;
    for (int s = 0; s <= pairs; ++s) { sum += ways[s]; if (2 * sum / all > 1 - SURE) break; out = s; }
    r.at = middle(mean, pairs);
    r.lo = out < 0 ? -INFINITY : mean[out]; r.hi = out < 0 ? INFINITY : mean[pairs - 1 - out];
    free(mean); free(ways);
    return r;
}

/* ---- Words ---- */
static const char *time_text(double ns, char out[32]) {
    const char *unit = ns < 1e3 ? "ns" : ns < 1e6 ? "us" : ns < 1e9 ? "ms" : "s";
    double v = ns < 1e3 ? ns : ns < 1e6 ? ns / 1e3 : ns < 1e9 ? ns / 1e6 : ns / 1e9;
    snprintf(out, 32, "%.*f %s", v < 10 ? 2 : v < 100 ? 1 : 0, v, unit);
    return out;
}
static const char *size_text(double bytes, char out[32]) {
    if (bytes < 1000) snprintf(out, 32, "%.0f bytes", bytes);
    else snprintf(out, 32, bytes < 1e6 ? "%.1f kB" : "%.1f MB", bytes < 1e6 ? bytes / 1e3 : bytes / 1e6);
    return out;
}
typedef enum { NO_DIFFERENCE, SLOWER, FASTER } Verdict;
static Verdict verdict(Range r) { return r.lo > log(1 + LEAST) ? SLOWER : r.hi < -log(1 + LEAST) ? FASTER : NO_DIFFERENCE; }
static double percent(double x) { return 100 * (exp(x) - 1); }
/* `r` is of the logarithms of new / old. */
static void say_verdict(Range r, const char *than) {
    Verdict v = verdict(r);
    if (v == SLOWER) printf("%.1f%% slower than %s (%.1f%% to %.1f%% at %.0f%% confidence)", percent(r.at), than, percent(r.lo), percent(r.hi), 100 * SURE);
    else if (v == FASTER) printf("%.1f%% less time than %s (%.1f%% to %.1f%% at %.0f%% confidence): faster", -percent(r.at), than, -percent(r.hi), -percent(r.lo), 100 * SURE);
    else if (isinf(r.lo) || isinf(r.hi)) printf("no difference shown from %s: too few measurements", than);
    else printf("no difference shown from %s (%+.1f%% to %+.1f%% at %.0f%% confidence)", than, percent(r.lo), percent(r.hi), 100 * SURE);
}
static void json_verdict(StrBuf *s, Range r, const char *than, double old) {
    static const char *const word[] = {"no_difference", "slower", "faster"};
    sb_push_str(s, "{\"with\":"); sb_push_json_str(s, than);
    sb_printf(s, ",\"old_median_ns\":%.3f,\"verdict\":\"%s\",\"confidence\":%.2f,\"change\":%.5f", old, word[verdict(r)], SURE, percent(r.at) / 100);
    if (!isinf(r.lo) && !isinf(r.hi)) sb_printf(s, ",\"change_low\":%.5f,\"change_high\":%.5f", percent(r.lo) / 100, percent(r.hi) / 100);
    sb_push_char(s, '}');
}

/* ---- Benchmarks in a program ---- */
typedef struct { char **v; int n; } Names;
static bool names_of(Arena *a, const char *program, Names *out) {
    const char *args[] = {program, "--list", NULL};
    StrBuf text = {0};
    int rc = clack_spawn(args, &text, 0, false);
    if (rc) { fprintf(stderr, "clack: %s cannot be run here (status %d)\n", program, rc); sb_free(&text); return false; }
    int lines = 0;
    for (size_t i = 0; i < text.len; ++i) lines += text.data[i] == '\n';
    out->v = arena_alloc(a, sizeof(*out->v) * (size_t)(lines + 1)); out->n = 0;
    for (char *s = text.data, *end; s && *s && (end = strchr(s, '\n')); s = end + 1) out->v[out->n++] = arena_strndup(a, s, (size_t)(end - s));
    sb_free(&text);
    return true;
}
static bool chosen(const BuildRequest *r, const char *name) {
    bool exact = false, named = false, found = false;
    for (int i = 0; i < r->run_argc; ++i) exact |= eq(r->run_argv[i], "--exact");
    for (int i = 0; i < r->run_argc; ++i) if (*r->run_argv[i] != '-') { named = true; found |= exact ? eq(name, r->run_argv[i]) : strstr(name, r->run_argv[i]) != NULL; }
    return !named || found;
}
typedef struct { double ns[MOST_ROUNDS * SAMPLES]; int n; double times, bytes; bool counted; } Taken;
/* One process. Its samples go to `all`, the median of them is returned; below 0 when it did not end well. `quiet`: the lower quarter of them,
 * which is what two programs are compared by: another program on the machine only ever makes a sample longer. */
static double take(const char *program, int id, const char *name, int64_t warm, int64_t sample, int count, Taken *all, double *quiet) {
    char text[4][32];
    snprintf(text[0], 32, "%d", id); snprintf(text[1], 32, "%lld", (long long)warm); snprintf(text[2], 32, "%lld", (long long)sample); snprintf(text[3], 32, "%d", count);
    const char *args[] = {program, "--clack-bench", text[0], text[1], text[2], text[3], NULL};
    StrBuf out = {0}; double mine[SAMPLES]; int n = 0;
#ifndef _WIN32
    if (!count) setenv("CLACK_SYSTEM_MALLOC", "1", 1);  /* memory is counted where the system hands it out, so all of it comes from there */
#endif
    int rc = clack_spawn(args, &out, 0, false);
#ifndef _WIN32
    if (!count) unsetenv("CLACK_SYSTEM_MALLOC");
#endif
    for (char *s = out.data, *end; s && *s && (end = strchr(s, '\n')); s = end + 1) {  /* what the benchmark itself prints is passed over */
        unsigned long long runs, x; long long ns; int used = 0;
        *end = 0;
        if (sscanf(s, "memory %llu %llu%n", &runs, &x, &used) == 2 && !s[used]) { all->times = (double)runs; all->bytes = (double)x; all->counted = true; }
        else if (sscanf(s, "%llu %lld%n", &runs, &ns, &used) == 2 && !s[used] && runs && n < SAMPLES) mine[n++] = (double)ns / (double)runs;
    }
    sb_free(&out);
    if (rc || !n) { fprintf(stderr, "clack: benchmark %s ended with status %d\n", name, rc); return -1; }
    for (int i = 0; i < n && count; ++i) if (all->n < MOST_ROUNDS * SAMPLES) all->ns[all->n++] = mine[i];
    double at = middle(mine, n);
    *quiet = mine[n / 4];
    return at;
}
static char *in_folder(Arena *a, const char *dir, const char *leaf) {
    size_t n = strlen(dir); char *p = arena_alloc(a, n + strlen(leaf) + 2);
    memcpy(p, dir, n);
    if (n && dir[n - 1] != '/' && dir[n - 1] != '\\') p[n++] = '/';
    strcpy(p + n, leaf);
    return p;
}
/* Where the program kept under this name is: with the other things that are built of the project. */
static char *kept_path(Arena *a, const BuildRequest *r, const char *name) {
    const char *in = r->input_path && *r->input_path ? r->input_path : ".", *leaf = "project";
    const char *dir = in;
    if (!name[0] || name[0] == '.' || name[0] == '-' || name[strspn(name, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-")]) {
        fprintf(stderr, "clack: a kept program is named with letters, digits, `.`, `_` and `-`: %s\n", name); return NULL;
    }
    if (!clack_is_dir(in)) {
        const char *slash = NULL; for (const char *s = in; *s; ++s) if (*s == '/' || *s == '\\') slash = s;
        dir = slash ? arena_strndup(a, in, (size_t)(slash - in) + 1) : "."; leaf = slash ? slash + 1 : in;
    }
    dir = in_folder(a, in_folder(a, in_folder(a, dir, ".clack-out"), "bench"), name);
    return in_folder(a, dir, clack_is_dir(in) ? "project" : leaf);
}
static bool same_file(const char *a, const char *b) { char x[65], y[65]; return clack_sha256_file_hex(a, x) && clack_sha256_file_hex(b, y) && eq(x, y); }

static int benchmarks(Arena *a, const BuildRequest *r, const char *program) {
    const char *old = NULL; Names now = {0}, was = {0}; StrBuf json = {0};
    int shown = 0, worse = 0, wrong = 0, width = 0;
    for (int i = 0; i < r->run_argc; ++i) if (*r->run_argv[i] == '-' && !eq(r->run_argv[i], "--exact")) { fprintf(stderr, "clack: after `--` go names of benchmarks, and --exact: %s\n", r->run_argv[i]); return 2; }
    if (r->compare) {
        if (!(old = kept_path(a, r, r->compare))) return 2;
        if (!clack_is_file(old)) { fprintf(stderr, "clack: there is no kept program %s; `clack bench --save %s` keeps the one that is built now\n", r->compare, r->compare); return 2; }
        if (!names_of(a, old, &was)) return 1;
    }
    if (r->save && !kept_path(a, r, r->save)) return 2;
    if (!names_of(a, program, &now)) return 1;
    bool same = old && same_file(old, program);
    Taken *mine = malloc(sizeof *mine), *theirs = malloc(sizeof *theirs);
    if (!mine || !theirs) { fputs("clack: out of memory\n", stderr); exit(1); }
    for (int i = 0; i < now.n; ++i) if (chosen(r, now.v[i]) && (int)strlen(now.v[i]) > width) width = (int)strlen(now.v[i]);
    if (width > 40) width = 40;
    for (int i = 0; i < now.n; ++i) {
        const char *name = now.v[i];
        if (!chosen(r, name)) continue;
        int before = -1;
        for (int k = 0; old && k < was.n; ++k) if (eq(was.v[k], name)) before = k;
        memset(mine, 0, sizeof *mine); memset(theirs, 0, sizeof *theirs);
        double low[2] = {0}, first = take(program, i, name, 0, 1, 0, mine, low);
        if (first < 0) { ++wrong; continue; }
        /* About a third of a second for one that is short; one that is long runs once in each process. */
        int count = first > 2e7 ? 1 : first > 2e6 ? 3 : SAMPLES;
        int64_t warm = first > 2e7 ? 0 : 10000000, sample = first > 2e7 ? 1 : 2000000;
        double at[MOST_ROUNDS], ratio[MOST_ROUNDS], olds[MOST_ROUNDS]; int n = 0, rounds = before < 0 || same ? ROUNDS : first > 2e8 ? 12 : TURNS;
        if (rounds == TURNS && count == SAMPLES) count = 8;
        if (same) before = -1;
        for (; n < rounds; ++n) {
            double x = 0, y = 0;
            if (before >= 0 && n % 2) y = take(old, before, name, warm, sample, count, theirs, &low[1]);
            x = take(program, i, name, warm, sample, count, mine, &low[0]);
            if (before >= 0 && n % 2 == 0) y = take(old, before, name, warm, sample, count, theirs, &low[1]);
            if (x < 0 || y < 0) break;
            at[n] = x; olds[n] = y; ratio[n] = log((low[0] > 0 ? low[0] : 1e-3) / (low[1] > 0 ? low[1] : 1e-3));
        }
        if (n < rounds) { ++wrong; continue; }
        Range me = around(at, n), change = before >= 0 ? around(ratio, n) : (Range){0};
        double was_at = before >= 0 ? middle(olds, n) : 0;
        qsort(mine->ns, (size_t)mine->n, sizeof(double), up);
        double p10 = mine->ns[mine->n / 10], p90 = mine->ns[mine->n - 1 - mine->n / 10];
        if (before >= 0 && verdict(change) == SLOWER) ++worse;
        if (r->json_diag) {
            sb_push_str(&json, shown++ ? ",{\"name\":" : "{\"name\":"); sb_push_json_str(&json, name);
            sb_printf(&json, ",\"median_ns\":%.3f,\"low_ns\":%.3f,\"high_ns\":%.3f,\"confidence\":%.2f,\"p10_ns\":%.3f,\"p90_ns\":%.3f,\"processes\":%d,\"samples\":%d", me.at, me.lo, me.hi, SURE, p10, p90, n, mine->n);
            if (mine->counted) sb_printf(&json, ",\"allocations\":%.0f,\"allocated_bytes\":%.0f", mine->times, mine->bytes);
            if (before >= 0 || same) { sb_push_str(&json, ",\"compared\":"); json_verdict(&json, change, r->compare, same ? me.at : was_at); }
            sb_push_char(&json, '}');
        } else {
            char t[5][32];
            printf("%-*s  median %s (%s to %s at %.0f%% confidence), 8 in 10 runs %s to %s", width, name, time_text(me.at, t[0]), time_text(me.lo, t[1]), time_text(me.hi, t[2]), 100 * SURE, time_text(p10, t[3]), time_text(p90, t[4]));
            if (mine->counted && !mine->times) printf(", no allocations");
            else if (mine->counted) printf(", %.0f allocation%s of %s", mine->times, mine->times == 1 ? "" : "s", size_text(mine->bytes, t[0]));
            putchar('\n');
            if (same) printf("%-*s  the program is the one kept as %s, byte for byte\n", width, "", r->compare);
            else if (before >= 0) { printf("%-*s  ", width, ""); say_verdict(change, r->compare); putchar('\n'); }
            else if (old) printf("%-*s  not in %s\n", width, "", r->compare);
            ++shown;
        }
        fflush(stdout);
    }
    free(mine); free(theirs);
    if (r->json_diag) printf("{\"schema_version\":\"" CLACK_SCHEMA_VERSION "\",\"benchmarks\":[%s],\"regressions\":%d,\"failed\":%d}\n", json.data ? json.data : "", worse, wrong);
    else if (!shown && !wrong) printf(now.n ? "no benchmark has such a name\n" : "no benchmarks: mark a function without parameters with #[bench]\n");
    sb_free(&json);
    if (r->save && !wrong) {
        char *to = kept_path(a, r, r->save), *slash = strrchr(to, '/');
        *slash = 0; bool ok = clack_mkdir_p(to); *slash = '/';
        if (!ok || !clack_install_artifact(program, to, true)) { fprintf(stderr, "clack: cannot keep the program as %s\n", to); return 1; }
        if (!r->json_diag) printf("kept as %s; `clack bench --compare %s` measures against it\n", r->save, r->save);
    }
    if (wrong) return 1;
    if (r->fail_on_regression && worse) { fprintf(stderr, "clack: %d benchmark%s slower than %s\n", worse, worse == 1 ? " is" : "s are", r->compare); return 1; }
    return 0;
}

/* ---- Whole programs ---- */
/* A command as a shell would take it apart, without anything that needs one. */
static const char **words_of(Arena *a, const char *s) {
    const char **v = arena_alloc(a, sizeof(*v) * (strlen(s) + 2)); int n = 0;
    while (*s) {
        while (isspace((unsigned char)*s)) ++s;
        if (!*s) break;
        StrBuf w = {0}; char quote = 0;
        for (; *s && (quote || !isspace((unsigned char)*s)); ++s) {
            if (*s == quote) { quote = 0; continue; }
            if (!quote && (*s == '"' || *s == '\'')) { quote = *s; continue; }
#ifndef _WIN32
            if (*s == '\\' && quote != '\'' && s[1]) ++s;
#endif
            sb_push_char(&w, *s);
        }
        v[n++] = arena_strdup(a, w.data ? w.data : "");
        sb_free(&w);
        if (quote) return NULL;
    }
    v[n] = NULL;
    return n ? v : NULL;
}
typedef struct { double wall, cpu, memory; int status; } Run;
static Run run_whole(const char *const *args) {
    Run r = {.cpu = -1, .memory = -1};
    fflush(NULL);
#ifdef _WIN32
    StrBuf out = {0}; int64_t t = clack_now_ns();
    r.status = clack_spawn(args, &out, 0, false); r.wall = (double)(clack_now_ns() - t);
    sb_free(&out);
#else
    int64_t t = clack_now_ns();
    pid_t pid = fork();
    if (!pid) {
        int none = open("/dev/null", O_RDWR);
        if (none >= 0) { dup2(none, 0); dup2(none, 1); if (none > 2) close(none); }
        execvp(args[0], (char *const *)args); _exit(errno == ENOENT ? 127 : 126);
    }
    int how = 127 << 8; struct rusage use = {0};
    while (pid > 0 && wait4(pid, &how, 0, &use) < 0) if (errno != EINTR) break;
    r.wall = (double)(clack_now_ns() - t);
    r.cpu = (double)(use.ru_utime.tv_sec + use.ru_stime.tv_sec) * 1e9 + (double)(use.ru_utime.tv_usec + use.ru_stime.tv_usec) * 1e3;
#ifdef __APPLE__
    r.memory = (double)use.ru_maxrss;
#else
    r.memory = (double)use.ru_maxrss * 1024;
#endif
    r.status = WIFEXITED(how) ? WEXITSTATUS(how) : 128 + WTERMSIG(how);
#endif
    return r;
}
static int programs(Arena *a, const BuildRequest *r, const char *program) {
    const char **other = words_of(a, r->against), **own = arena_alloc(a, sizeof(*own) * (size_t)(r->run_argc + 2));
    if (!other) { fprintf(stderr, "clack: --against wants a command: %s\n", r->against); return 2; }
    int n = 0; own[n++] = program;
    for (int i = 0; i < r->run_argc; ++i) own[n++] = r->run_argv[i];
    own[n] = NULL;
    const char *const *both[] = {own, other};
    StrBuf said[2] = {{0}, {0}};
    for (int k = 0; k < 2; ++k) {  /* once, not counted: files get into memory, and both have to work */
        int rc = clack_spawn(both[k], &said[k], 0, false);
        if (rc) { fprintf(stderr, "clack: %s ended with status %d\n", k ? r->against : "the program", rc); sb_free(&said[0]); sb_free(&said[1]); return 1; }
    }
    bool alike = said[0].len == said[1].len && (!said[0].len || !memcmp(said[0].data, said[1].data, said[0].len));
    sb_free(&said[0]); sb_free(&said[1]);
    double wall[2][MOST_ROUNDS], cpu[2][MOST_ROUNDS], memory[2] = {0}, ratio[2][MOST_ROUNDS]; int64_t start = clack_now_ns();
    for (n = 0; n < MOST_ROUNDS && (n < ROUNDS || clack_now_ns() - start < 5000000000); ++n) {
        for (int k = 0; k < 2; ++k) {
            int who = (n + k) % 2; Run x = run_whole(both[who]);
            if (x.status) { fprintf(stderr, "clack: %s ended with status %d\n", who ? r->against : "the program", x.status); return 1; }
            wall[who][n] = x.wall; cpu[who][n] = x.cpu; if (x.memory > memory[who]) memory[who] = x.memory;
        }
        ratio[0][n] = log(wall[0][n] / wall[1][n]); ratio[1][n] = cpu[0][n] > 0 && cpu[1][n] > 0 ? log(cpu[0][n] / cpu[1][n]) : 0;
    }
    Range w = around(ratio[0], n), c = around(ratio[1], n);
    double m[4] = {middle(wall[0], n), middle(wall[1], n), middle(cpu[0], n), middle(cpu[1], n)}; bool has_cpu = m[2] > 0 && m[3] > 0;
    if (r->json_diag) {
        StrBuf s = {0};
        sb_printf(&s, "{\"schema_version\":\"" CLACK_SCHEMA_VERSION "\",\"rounds\":%d,\"same_output\":%s,\"time\":{\"median_ns\":%.0f,\"compared\":", n, alike ? "true" : "false", m[0]);
        json_verdict(&s, w, r->against, m[1]); sb_push_char(&s, '}');
        if (has_cpu) { sb_printf(&s, ",\"cpu\":{\"median_ns\":%.0f,\"compared\":", m[2]); json_verdict(&s, c, r->against, m[3]); sb_printf(&s, "},\"peak_memory_bytes\":%.0f,\"old_peak_memory_bytes\":%.0f", memory[0], memory[1]); }
        sb_printf(&s, ",\"regressions\":%d}", verdict(w) == SLOWER);
        puts(s.data); sb_free(&s);
    } else {
        char t[2][32];
        printf("time    %s against %s: ", time_text(m[0], t[0]), time_text(m[1], t[1])); say_verdict(w, "the other"); putchar('\n');
        if (has_cpu) {
            printf("cpu     %s against %s: ", time_text(m[2], t[0]), time_text(m[3], t[1])); say_verdict(c, "the other"); putchar('\n');
            printf("memory  %s against %s at most\n", size_text(memory[0], t[0]), size_text(memory[1], t[1]));
        }
        printf("%d runs of each, in turns%s\n", n, alike ? "; both print the same" : "; they do NOT print the same");
    }
    if (r->fail_on_regression && verdict(w) == SLOWER) { fprintf(stderr, "clack: the program is slower than %s\n", r->against); return 1; }
    return 0;
}

int clack_bench_run(const BuildRequest *req, const char *program) {
    Arena a; arena_init(&a);
    if (!strchr(program, '/') && !strchr(program, '\\')) program = in_folder(&a, ".", program);
    int rc = req->against ? programs(&a, req, program) : benchmarks(&a, req, program);
    arena_free(&a);
    return rc;
}
