/* Part of driver.c: which tests `clack test` runs, and which it does not run again.
 *
 * testcache.c gives each test a key, a hash of all that its result depends on, or none where it reaches something outside of the program.
 * The keys of the tests that passed are kept in one file for each project, `tst-..` in the cache. Which tests there are is kept, too, in
 * `tsl-..`, for the same source files: when none of them changed and no test is left to run, nothing is read but these. */

typedef struct TestRun {
    Arena arena;
    ClackTests list;
    char passes[PATH_CAP];           /* the file with the keys; "" with --no-cache */
    char **key; int64_t *cases; int key_count;  /* what is in it; cases: -1 for every input there is */
    bool program_wanted;             /* -o: it is built, whatever there is to run */
    bool over; int code;             /* all is said already */
} TestRun;

static ClackTests *tests_fresh(TestRun *t) { t->list = (ClackTests){.arena = &t->arena}; return &t->list; }
static char *passes_path(Build *b, const char *kind, const char *hash) {
    char root[PATH_CAP];
    clack_cas_root(root, sizeof(root));
    return *root ? join(&b->arena, root, concat(&b->arena, kind, hash)) : "";
}
static void read_passes(Build *b, TestRun *t) {
    t->key_count = 0; *t->passes = 0;
    if (b->req->no_cache) return;
    StrBuf q = {0}; char hash[65], cwd[PATH_CAP];
    key_part(&q, clack_cwd(cwd, sizeof(cwd)) ? cwd : ""); key_part(&q, b->project.entry); key_part(&q, b->target); sb_printf(&q, "%d%d", b->req->contracts, b->req->release);
    clack_sha256_hex_buf((const uint8_t *)q.data, q.len, hash);
    sb_free(&q);
    const char *path = passes_path(b, "tst-", hash);
    if (strlen(path) >= sizeof(t->passes)) return;
    strcpy(t->passes, path);
    size_t len; char *text = clack_read_file_all(path, &len);
    if (text) clack_cas_used(path);
    int lines = 0;
    for (char *s = text; s && *s; ++s) lines += *s == '\n';
    t->key = arena_alloc(&t->arena, sizeof(*t->key) * (size_t)(lines + 1)); t->cases = arena_alloc(&t->arena, sizeof(*t->cases) * (size_t)(lines + 1));
    for (char *s = text, *end; s && *s && (end = strchr(s, '\n')); s = end + 1) {
        if (end - s < 66 || s[64] != ' ') continue;
        t->key[t->key_count] = arena_strndup(&t->arena, s, 64); t->cases[t->key_count++] = strtoll(s + 65, NULL, 10);
    }
    free(text);
}

/* The list of tests, after the source files that it was made from: `+HASH FILE`, `-0 FILE` for one that is not there, then for each test
 * `=KEY FLAGS NAME`, `!WHY` when it cannot be run, `w NUMBER` and `t HEX` for what is in its code. */
static bool same_sources(char **at) {
    char sha[65];
    while (**at == '+' || **at == '-') {
        char *line = *at, *end = strchr(line, '\n');
        if (!end || end - line < 66) return false;
        *end = 0; *at = end + 1;
        if (*line == '-' ? clack_file_exists(line + 66) : !clack_sha256_file_hex(line + 66, sha) || strncmp(sha, line + 1, 64)) return false;
    }
    return true;
}
static bool tests_known(Build *b, TestRun *t) {
    size_t len;
    const char *list_path = *b->question ? passes_path(b, "tsl-", b->question) : "";
    char *text = *list_path ? clack_read_file_all(list_path, &len) : NULL, *at = text;
    bool ok = text && same_sources(&at);
    ClackTests *all = tests_fresh(t); ClackTest *test = NULL;
    Arena *a = &t->arena;
    int count = 0;
    for (char *s = at; ok && *s; ++s) count += *s == '\n';
    if (ok) all->v = arena_alloc(a, sizeof(*all->v) * (size_t)(count + 1));
    for (char *line = at, *end; ok && *line; line = end + 1) {
        if (!(end = strchr(line, '\n'))) { ok = false; break; }
        *end = 0;
        if (*line == '=' && end - line > 70) {
            test = &all->v[all->n++]; *test = (ClackTest){.name = arena_strdup(a, line + 71)};
            if (line[1] != '-') { memcpy(test->key, line + 1, 64); test->key[64] = 0; }
            test->ignored = line[66] == '1'; test->given = line[67] == '1'; test->proved = line[68] == '1'; test->alone = line[69] == '1';
            test->words = arena_alloc(a, sizeof(*test->words) * 64); test->texts = arena_alloc(a, sizeof(*test->texts) * 32);
        } else if (*line == '!' && test) test->skip = arena_strdup(a, line + 1);
        else if (*line == 'w' && test && test->word_count < 64) test->words[test->word_count++] = strtoll(line + 2, NULL, 10);
        else if (*line == 't' && test && test->text_count < 32) test->texts[test->text_count++] = arena_strdup(a, line + 2);
        else ok = false;
    }
    free(text);
    if (ok) { clack_cas_used(list_path); read_passes(b, t); }
    return ok;
}
static void keep_list(Build *b, const TestRun *t) {
    if (!*b->question || b->diags.count || clack_cfg.read_outside) return;  /* as for remember() */
    StrBuf s = {0};
    for (int i = 0; i < b->ss.count; ++i) if (!b->ss.files[i].in_memory) sb_printf(&s, "+%s %s\n", b->ss.files[i].sha256, b->ss.files[i].path);
    for (int i = 0; i < b->ss.missing_count; ++i) sb_printf(&s, "-%064d %s\n", 0, b->ss.missing[i]);
    for (int i = 0; i < t->list.n; ++i) {
        const ClackTest *x = &t->list.v[i];
        if (strchr(x->name, '\n')) { sb_free(&s); return; }
        sb_printf(&s, "=%-64s %d%d%d%d %s\n", *x->key ? x->key : "-", x->ignored, x->given, x->proved, x->alone, x->name);
        if (x->skip) sb_printf(&s, "!%s\n", x->skip);
        for (int k = 0; k < x->word_count; ++k) sb_printf(&s, "w %lld\n", (long long)x->words[k]);
        for (int k = 0; k < x->text_count; ++k) sb_printf(&s, "t %s\n", x->texts[k]);
    }
    clack_write_file_atomic(passes_path(b, "tsl-", b->question), s.data ? s.data : "", s.len);
    sb_free(&s);
}

/* Whether `clack verify` showed all there is to show of a function: each obligation in it is proved, and nothing in it is anything that has
 * none, such as a call, which could panic in there, or a loop, which could go on for ever. */
static bool all_proved(const Build *b, const Item *fn) {
    if (b->proofs.analysis_incomplete || fn->is_unsafe) return false;
    const MirFunc *f = NULL;
    for (int i = 0; i < b->mir.func_count; ++i) if (b->mir.funcs[i].ast_item == fn) { if (f) return false; f = &b->mir.funcs[i]; }
    if (!f || !f->block_count) return false;
    static const char *const plain[] = {"i8", "i16", "i32", "i64", "isize", "u8", "u16", "u32", "u64", "usize", "bool", "()", "void", "unit", "!"};
    for (int i = 0; i < f->local_count; ++i) {  /* nothing that has code of its own, as a `Drop` */
        bool known = !f->locals[i].type_name;
        for (size_t k = 0; !known && k < COUNT(plain); ++k) known = eq(f->locals[i].type_name, plain[k]);
        if (!known) return false;
    }
    for (int i = 0; i < b->mir.func_count; ++i) if (&b->mir.funcs[i] != f && eq(b->mir.funcs[i].name, f->name)) return false;  /* obligations go by the name */
    int shown = 0;
    for (int i = 0; i < b->proofs.count; ++i) if (eq(b->proofs.obligations[i].func_name, f->name)) {
        if (b->proofs.obligations[i].status != OBLIG_PROVED) return false;
        ++shown;
    }
    for (int i = 0; i < f->block_count; ++i) {
        const MirBlock *k = &f->blocks[i];
        if (k->term == TERM_PANIC) return false;
        for (int j = 0; j < k->inst_count; ++j) {
            const MirInst *in = &k->insts[j];
            switch (in->op) {
            case MIR_CONST_INT: case MIR_CONST_BOOL: case MIR_ASSIGN: case MIR_MOVE: case MIR_BINOP: case MIR_UNOP: case MIR_INDEX:
            case MIR_REQUIRE: case MIR_ENSURE: case MIR_PROVE: case MIR_INVARIANT: case MIR_DROP: break;
            case MIR_NOP: {
                const Expr *e = in->expr_ref;
                if (in->str_val && (eq(in->str_val, "loop_head") || eq(in->str_val, "next") || eq(in->str_val, "has_next") || eq(in->str_val, "stopped") || eq(in->str_val, "failed"))) return false;
                if (e && (e->kind == EXPR_CALL || e->kind == EXPR_METHOD_CALL || e->kind == EXPR_CAST || e->kind == EXPR_INDEX)) return false;
                break; }
            default: return false;
            }
        }
    }
    return shown > 0 && fn->ensures_count > 0;
}
/* The generated C is there: which tests, and what the result of each depends on. */
static void tests_found(Build *b, TestRun *t) {
    const BuildRequest *r = b->req;
    const Project *p = &b->project;
    StrBuf salt = {0}; char sha[65];
    const char *parts[] = {b->compiler_sha, b->target, b->cc, b->version, b->quick ? b->quick : "", b->quick_version, p->name, r->features ? r->features : ""};
    for (size_t i = 0; i < COUNT(parts); ++i) key_part(&salt, parts[i]);
    clack_cc_env_key(&salt);
    clack_runtime_key(&salt, b->target);
    sb_printf(&salt, "%d%d%d:", r->contracts, r->release, r->verify_strict);
    const char *root = getenv("CLACK_ROOT_DIR");
    if (root && *root) for (int i = -2; i < CLACK_RT_MOD_COUNT; ++i) {  /* a runtime that is not the one in the compiler */
        char leaf[64]; snprintf(leaf, sizeof(leaf), "clack_%s.%c", i < 0 ? "rt" : clack_runtime_mod_name(i), i == -2 ? 'h' : 'c');
        key_part(&salt, clack_sha256_file_hex(join(&b->arena, join(&b->arena, root, "runtime"), leaf), sha) ? sha : "");
    }
    const Strings *lists[] = {&p->flags, &p->libs, &p->frameworks, &p->packages, &p->sources};
    for (size_t k = 0; k < COUNT(lists); ++k) { sb_printf(&salt, "%d:", lists[k]->n); for (int i = 0; i < lists[k]->n; ++i) key_part(&salt, lists[k]->v[i]); }
    for (int i = 0; i < p->sources.n; ++i) key_part(&salt, clack_sha256_file_hex(join(&b->arena, p->root, p->sources.v[i]), sha) ? sha : "");
    for (int i = 0; r->contracts && i < t->list.n; ++i) t->list.v[i].proved = all_proved(b, t->list.v[i].fn);
    clack_test_keys(&t->arena, b->c.data, b->c.len, &t->list, &b->ss, salt.data);
    sb_free(&salt);
    read_passes(b, t);
    keep_list(b, t);
    for (int i = 0; r->verbose && i < t->list.n; ++i) if (t->list.v[i].reaches) fprintf(stderr, "clack: %s runs every time: it reaches %s\n", t->list.v[i].name, t->list.v[i].reaches);
}

/* The arguments of a test program (clack_test_args), as far as they say which tests are asked for. */
typedef struct { const BuildRequest *r; bool reuse, record, exact, json, only_ignored, also_ignored; int64_t cases; } Asked;
static char next_asked(const BuildRequest *r, int *at, const char **value) {
    static const char *const with_value[] = {"--test-threads", "--color", "--format", "--logfile", "--shuffle-seed", "-Z", "--cases", "--seed", "--fuzz", "--replay"};
    if (*at >= r->run_argc) return 0;
    const char *a = *value = r->run_argv[(*at)++];
    if (!strncmp(a, "--skip=", 7)) { *value = a + 7; return 's'; }
    if (eq(a, "--skip") && *at < r->run_argc) { *value = r->run_argv[(*at)++]; return 's'; }
    if (*a != '-') return 'n';
    for (size_t i = 0; i < COUNT(with_value); ++i) if (eq(a, with_value[i]) && *at < r->run_argc) { ++*at; break; }
    return 'o';
}
static Asked asked_of(const BuildRequest *r) {
    const char *mode = getenv("CLACK_TEST_JSON"), *a;
    Asked q = {.r = r, .reuse = !r->no_cache, .record = !r->no_cache, .json = r->json_diag || (mode && eq(mode, "1")), .cases = 256};
    int at = 0;
    for (char kind; (kind = next_asked(r, &at, &a));) {
        if (kind != 'o') continue;
        if (eq(a, "--exact")) q.exact = true;
        else if (eq(a, "--json")) q.json = true;
        else if (eq(a, "--ignored")) q.only_ignored = true;
        else if (eq(a, "--include-ignored")) q.also_ignored = true;
        else if (!strncmp(a, "--test-threads", 14) || eq(a, "--quiet") || eq(a, "-q")) {}
        else if (eq(a, "--nocapture") || eq(a, "--no-capture") || eq(a, "--show-output")) q.reuse = false;  /* what it prints is wanted */
        else if (!strncmp(a, "--cases", 7) && (!a[7] || a[7] == '=')) {
            char *end; const char *v = a[7] ? a + 8 : at <= r->run_argc && r->run_argv[at - 1] != a ? r->run_argv[at - 1] : "";
            q.cases = strtoll(v, &end, 10);
            if (!*v || *end || q.cases <= 0) q.reuse = q.record = false;
        } else q.reuse = q.record = false;
    }
    return q;
}
static bool asked_for(const Asked *q, const ClackTest *t) {
    const char *a;
    int at = 0;
    bool named = false, found = false;
    for (char kind; (kind = next_asked(q->r, &at, &a));) {
        if (kind == 'o') continue;
        bool same = q->exact ? eq(t->name, a) : strstr(t->name, a) != NULL;
        if (kind == 's' && same) return false;
        if (kind == 'n') { named = true; found |= same; }
    }
    return (!named || found) && (!q->only_ignored || t->ignored);
}
/* With how many inputs it passed already, as it is; -1 when it has to be run. */
static int64_t passed_before(const Asked *q, const TestRun *t, const ClackTest *x) {
    if (!q->reuse || !*x->key) return -1;
    for (int i = 0; i < t->key_count; ++i) if (eq(t->key[i], x->key)) return !x->given || t->cases[i] < 0 || t->cases[i] >= q->cases ? t->cases[i] < 0 ? 0 : t->cases[i] : -1;
    return -1;
}
/* Nothing is left to run: then this says what the test program would have said, and there is no need of one. */
static bool tests_over(const BuildRequest *r, TestRun *t) {
    Asked q = asked_of(r);
    if (!q.reuse || t->program_wanted || r->evidence_path || r->antt_out_dir || r->header_out_path) return false;
    int same = 0, ignored = 0, proved = 0, skipped = 0, shown = 0;
    for (int i = 0; i < t->list.n; ++i) {
        const ClackTest *x = &t->list.v[i];
        if (!asked_for(&q, x) || (x->ignored && !q.only_ignored && !q.also_ignored) || x->proved || x->skip) continue;
        if (passed_before(&q, t, x) < 0) return false;
    }
    if (q.json) printf("{\"schema_version\":\"" CLACK_SCHEMA_VERSION "\",\"tests\":[");
    for (int i = 0; i < t->list.n; ++i) {
        const ClackTest *x = &t->list.v[i];
        if (!asked_for(&q, x)) continue;
        const char *word = x->ignored && !q.only_ignored && !q.also_ignored ? "IGNORED" : x->proved ? "PROVED" : x->skip ? "SKIPPED" : "PASS";
        ignored += *word == 'I'; proved += word[1] == 'R'; skipped += *word == 'S'; same += word[1] == 'A';
        if (q.json) {
            StrBuf s = {0};
            sb_push_str(&s, shown++ ? ",{\"name\":" : "{\"name\":"); sb_push_json_str(&s, x->name);
            sb_printf(&s, ",\"status\":\"%s\",\"duration_ns\":0%s", word, word[1] == 'A' ? ",\"unchanged\":true" : "");
            if (*word == 'S') { sb_push_str(&s, ",\"why\":"); sb_push_json_str(&s, x->skip); }
            printf("%s}", s.data);
            sb_free(&s);
        } else if (*word == 'S') printf("SKIPPED %s: %s\n", x->name, x->skip);
        else if (word[1] != 'A') printf("%s %s\n", word, x->name);
    }
    if (q.json) printf("],\"passed\":%d,\"failed\":0,\"unchanged\":%d}\n", same, same);
    else {
        printf("%d passed; 0 failed", same);
        if (ignored) printf("; %d ignored", ignored);
        if (proved) printf("; %d proved", proved);
        if (skipped) printf("; %d skipped", skipped);
        if (same) printf(" (%d unchanged, not run again)", same);
        putchar('\n');
    }
    fflush(stdout);
    return t->over = true;
}

/* Which tests are left to run; NULL when the options do not say, and then the program has to have all of them. `question` becomes that of
 * the program with only these. */
static bool *tests_left(Build *b, TestRun *t) {
    Asked q = asked_of(b->req);
    if (!q.reuse || t->program_wanted || b->req->contracts) return NULL;
    bool *run = arena_alloc(&t->arena, (size_t)t->list.n + 1);
    int left = 0;
    StrBuf s = {0};
    key_part(&s, b->question);
    for (int i = 0; i < t->list.n; ++i) {
        const ClackTest *x = &t->list.v[i];
        run[i] = asked_for(&q, x) && !(x->ignored && !q.only_ignored && !q.also_ignored) && !x->proved && !x->skip && passed_before(&q, t, x) < 0;
        left += run[i];
        sb_push_char(&s, run[i] ? '1' : '0');
    }
    bool some = left && left < t->list.n;
    if (some && *b->question) clack_sha256_hex_buf((const uint8_t *)s.data, s.len, b->question);
    sb_free(&s);
    return some ? run : NULL;
}
/* A program that has these tests and more will do as well: the plan says what is not to be run. */
static bool answered_for_the_rest(Build *b, TestRun *t) {
    char whole[65];
    memcpy(whole, b->question, sizeof(whole));
    if (tests_left(b, t) && answered(b)) return true;
    memcpy(b->question, whole, sizeof(whole));
    return answered(b);
}
static bool compile_the_rest(Build *b, TestRun *t) {
    const bool *run = tests_left(b, t);
    StrBuf c = b->c, few = {0};
    int units = b->units.n;
    if (run && (b->sliced = clack_test_slice(&t->list, run, b->project.sources.n || b->project.libs.n, &few))) {
        b->c = few; b->units.n = 0;
        if (b->req->verbose) fprintf(stderr, "clack: compiling only what these tests reach: %zu of %zu KB\n", few.len >> 10, c.len >> 10);
    }
    bool ok = compile_artifact(b);
    if (!ok && b->sliced) {  /* nothing was said about it yet */
        if (b->req->verbose) fputs("clack: that is not all they need; compiling everything\n", stderr);
        b->sliced = false; b->c = c; b->units.n = units; c = few;
        ok = compile_artifact(b);
    }
    if (c.data != b->c.data) sb_free(&c);
    if (b->sliced) for (int i = 0; i < units; ++i) sb_free(&b->units.v[i]);
    return ok;
}

static void as_word(StrBuf *s, const char *word) {
    if (*word && !word[strspn(word, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-./,:=+@%")]) { sb_push_str(s, word); return; }
    sb_push_char(s, '\'');
    for (; *word; ++word) if (*word == '\'') sb_push_str(s, "'\\''"); else sb_push_char(s, *word);
    sb_push_char(s, '\'');
}
/* What the test program is told, in a file beside it (read_plan in clack_check.c). */
static const char *tests_plan(const BuildRequest *r, TestRun *t, const char *program) {
    Asked q = asked_of(r);
    StrBuf s = {0};
    sb_push_str(&s, "again clack test ");
    if (r->input_path && !eq(r->input_path, ".")) { as_word(&s, r->input_path); sb_push_char(&s, ' '); }
    if (r->contracts) sb_push_str(&s, "--contracts ");
    if (r->release) sb_push_str(&s, "--release ");
    if (r->features) { sb_push_str(&s, "--features "); as_word(&s, r->features); sb_push_char(&s, ' '); }
    sb_push_str(&s, "-- \n");
    for (int i = 0; i < t->list.n; ++i) {
        const ClackTest *x = &t->list.v[i];
        int64_t before = passed_before(&q, t, x);
        if (before >= 0) sb_printf(&s, "same %d %lld\n", i, (long long)before);
        if (x->skip) sb_printf(&s, "skip %d %s\n", i, x->skip);
        if (x->proved) sb_printf(&s, "proved %d\n", i);
        for (int k = 0; before < 0 && k < x->word_count; ++k) sb_printf(&s, "word %d %lld\n", i, (long long)x->words[k]);
        for (int k = 0; before < 0 && k < x->text_count; ++k) sb_printf(&s, "text %d %s\n", i, x->texts[k]);
    }
    const char *path = concat(&t->arena, program, ".plan");
    bool ok = clack_write_file_atomic(path, s.data, s.len);
    sb_free(&s);
    if (!ok) complain("cannot write", path);
    return ok ? path : NULL;
}
/* What passed goes into the file of the project, what ran and did not is taken out of it. */
static void tests_done(const BuildRequest *r, TestRun *t, const char *plan) {
    Asked q = asked_of(r);
    const char *path = concat(&t->arena, plan, ".done");
    size_t len; char *text = clack_read_file_all(path, &len);
    remove(plan); remove(path);
    if (!text || !q.record || !*t->passes) { free(text); return; }
    int64_t *now = arena_alloc(&t->arena, sizeof(*now) * (size_t)(t->list.n + 1));
    for (int i = 0; i < t->list.n; ++i) now[i] = passed_before(&q, t, &t->list.v[i]) >= 0 ? -3 : asked_for(&q, &t->list.v[i]) ? -2 : -3;  /* -3: did not run; -2: ran, and failed so far */
    for (char *s = text, *end; *s && (end = strchr(s, '\n')); s = end + 1) {
        char *rest; long i = strtol(s, &rest, 10);
        if (i < 0 || i >= t->list.n) continue;
        *end = 0; now[i] = strstr(rest, " all") ? -1 : strtoll(rest, NULL, 10);
    }
    free(text);
    StrBuf s = {0}; int lines = 0;
    for (int i = 0; i < t->list.n; ++i) if (*t->list.v[i].key && now[i] >= -1) { sb_printf(&s, "%s %lld\n", t->list.v[i].key, (long long)now[i]); ++lines; }
    for (int k = 0; k < t->key_count && lines < 1000 + 4 * t->list.n; ++k) {
        bool again = false;
        for (int i = 0; i < t->list.n && !again; ++i) again = now[i] > -3 && eq(t->list.v[i].key, t->key[k]);
        if (!again) { sb_printf(&s, "%s %lld\n", t->key[k], (long long)t->cases[k]); ++lines; }
    }
    clack_write_file_atomic(t->passes, s.data ? s.data : "", s.len);
    sb_free(&s);
}
