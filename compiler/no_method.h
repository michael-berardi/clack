/* A method that nothing has: what it was called on, and the nearest name there is. Included by codegen_c.c. */
enum { NAME_ROOM = 64 };
static int letters_apart(Text a, Text b) {
    int row[NAME_ROOM + 1], n = (int)strlen(b);
    if (n >= NAME_ROOM || strlen(a) >= NAME_ROOM) return NAME_ROOM;
    for (int j = 0; j <= n; ++j) row[j] = j;
    for (int i = 1; a[i - 1]; ++i) {
        int corner = row[0]; row[0] = i;
        for (int j = 1; j <= n; ++j) {
            int up = row[j], best = corner + (a[i - 1] != b[j - 1]);
            if (up + 1 < best) best = up + 1;
            if (row[j - 1] + 1 < best) best = row[j - 1] + 1;
            corner = up; row[j] = best;
        }
    }
    return row[n];
}
typedef struct { Text name, best; int apart; } Nearest;
static void nearer(CG *g, Nearest *n, Text name, size_t len) {
    if (len < 2 || len >= NAME_ROOM || (len > 2 && !strncmp(name + len - 2, "__", 2))) return;
    Text s = fmt(g, "%.*s", (int)len, name); int d = letters_apart(n->name, s);
    size_t short_ = strlen(n->name) < len ? strlen(n->name) : len;
    if (d > 1 && short_ > 3 && (!strncmp(s, n->name, short_) || (len > short_ && eq(s + len - short_, n->name)))) d = 2;  /* `length` for `len`: one is the start or the end of the other */
    else if (d > 1 && len == 3 && !strncmp(s, n->name, 3)) d = 2;
    if (d > 1 && strlen(n->name) < 4) return;  /* every short name is near every other one */
    if (d < n->apart) { n->apart = d; n->best = s; }
}
static void nearer_of(CG *g, Nearest *n, Text list) {
    for (Text at = list; at && *at; ) { size_t len = strcspn(at, " :"); nearer(g, n, at, len); at += strcspn(at, " "); at += strspn(at, " "); }
}
static Text type_in_words(CG *g, Text t) {
    if (!starts(t, "Tuple<")) return t;
    return fmt(g, "(%.*s)", (int)strlen(t) - 7, t + 6);
}
/* The methods that closures.c and generic.c write out: they are gone before code is generated, so they are only named here. */
static const char steps_of_lists[] = "iter iter_mut into_iter map filter filter_map flat_map flatten enumerate rev take skip take_while skip_while step_by zip chain peekable fold any all find position "
    "sum product min max min_by max_by min_by_key max_by_key count for_each collect partition unzip cloned copied nth last first windows chunks chunks_exact split_at split_first split_last sort_by sort_by_key "
    "sort_unstable_by sort_unstable_by_key dedup dedup_by_key retain drain splice rotate_left rotate_right starts_with ends_with binary_search binary_search_by first_mut last_mut get_mut iter to_vec fill extend_from_slice concat join split_off";
static const char steps_of_cases[] = "map map_or map_or_else map_err and and_then or or_else ok ok_or ok_or_else filter flatten unwrap_or_else unwrap_or_default unwrap_unchecked is_some_and is_none_or is_ok_and is_err_and as_ref as_mut "
    "as_deref as_deref_mut take replace insert get_or_insert get_or_insert_with cloned copied zip iter transpose inspect";
static const char steps_of_maps[] = "iter iter_mut into_iter values values_mut into_values keys into_keys entry get_mut remove retain extend get_or_insert_with";
static const char steps_of_numbers[] = "checked_add checked_sub checked_mul checked_div saturating_add saturating_sub saturating_mul overflowing_add rem_euclid div_euclid signum count_ones leading_zeros trailing_zeros rotate_left "
    "rotate_right swap_bytes to_le_bytes to_be_bytes to_ne_bytes is_power_of_two next_power_of_two abs_diff isqrt is_positive is_negative cmp partial_cmp total_cmp to_degrees to_radians rem_euclid fract sin_cos to_bits log";
static const char steps_of_letters[] = "is_alphabetic is_numeric is_alphanumeric is_whitespace is_uppercase is_lowercase is_control is_digit is_ascii is_ascii_digit is_ascii_alphabetic is_ascii_alphanumeric is_ascii_punctuation "
    "is_ascii_uppercase is_ascii_lowercase is_ascii_whitespace is_ascii_hexdigit to_digit to_uppercase to_lowercase to_ascii_uppercase to_ascii_lowercase len_utf8 to_string eq_ignore_ascii_case";
static Nearest nearest_method(CG *g, Text type, Text name) {
    Nearest n = {name, NULL, 3}; while (*type == '&') type += starts(type, "&mut ") ? 5 : 1;
    Text base = fmt(g, "%.*s", (int)strcspn(type, "<"), type); bool list = eq(base, "Vec") || *type == '[';
    Text own = string(type) ? "String" : list ? "Vec" : integer(type) ? "number" : floating(type) ? "float" : base;
    for (size_t i = 0; i < sizeof(library_takes) / sizeof(library_takes[0]); i++) if (eq(own, library_takes[i].of)) nearer_of(g, &n, library_takes[i].take);
    if (list) nearer_of(g, &n, steps_of_lists);
    if (eq(base, "Option") || eq(base, "Result")) nearer_of(g, &n, steps_of_cases);
    if (eq(base, "Map")) nearer_of(g, &n, steps_of_maps);
    if (integer(type) || floating(type)) nearer_of(g, &n, steps_of_numbers);
    if (eq(type, "char")) nearer_of(g, &n, steps_of_letters);
    if (eq(type, "bool")) nearer_of(g, &n, "then then_some clone to_string");
    if (starts(base, "dyn ")) base += 4;
    for (int i = 0; i < g->p->impl_count; i++) {
        Item *im = g->p->all_impls[i]; TypeExpr *of = im->target_ref; Text on = im->target_type ? im->target_type : of ? of->name : NULL;
        if (!on || !eq(on, base)) continue;
        for (int k = 0; k < im->method_count; k++) { Item *f = im->methods[k]; Text called = f->source_name ? f->source_name : f->name; if (f->kind == ITEM_FN && called) nearer(g, &n, called, strlen(called)); }
    }
    for (int i = 0; i < g->p->trait_count; i++) if (eq(g->p->all_traits[i]->name, base))
        for (int k = 0; k < g->p->all_traits[i]->method_count; k++) { Item *f = g->p->all_traits[i]->methods[k]; Text called = f->source_name ? f->source_name : f->name; if (f->kind == ITEM_FN && called) nearer(g, &n, called, strlen(called)); }
    return n;
}
/* A method of a `DirEntry` asked of a name, which is what Clack's own read_dir gives; for sema.c, too. */
const char *clack_std_dir_note(const char *name) {
    if (eq(name,"display") || eq(name,"to_string_lossy") || eq(name,"to_path_buf")) return "A path, as std::env::current_dir() or std::fs::read_dir gives it, is a `String` in Clack already: use it as it is";
    return eq(name,"file_name") || eq(name,"path") || eq(name,"metadata") ? "Clack's built-in std::fs::read_dir returns Result<Vec<String>, String>; import std::path::Path or add #![rust_std] for Rust DirEntry" : NULL;
}
/* The nearest method of a text; for sema.c. */
char *clack_near_text_method(Arena *a, const char *name) {
    CG g = {0}; arena_init(&g.mem); Nearest n = {name, NULL, 3}; nearer_of(&g, &n, library_takes[0].take);
    char *is = n.best ? arena_strndup(a, n.best, strlen(n.best)) : NULL; arena_free(&g.mem); return is;
}
/* `println(..)` without its `!`, or a function that a module of the library does not have. */
static void cannot_lower(CG *g, Expr *e, Text full) {
    static const char *const macros[]={"println","print","eprintln","eprint","panic","todo","unreachable","unimplemented","assert","assert_eq","assert_ne","format","vec"};
    static const struct { const char *from,*note; } others[]={  /* what is asked for by the name it has elsewhere */
#define NO_REGEX "Clack has no compiled `Regex`: call `std::regex::is_match(pattern, text)`, `std::regex::find(pattern, text)`, `std::regex::find_all(pattern, text)`, `std::regex::captures(pattern, text)` or `std::regex::replace_all(pattern, text, with)` with the pattern as a text. Each thread keeps what it compiled, so a pattern in a loop costs nothing extra."
        {"regex::Regex::",NO_REGEX},{"Regex::",NO_REGEX},
        {"io::read_all_stdin","All of the standard input is `std::io::read_stdin()`."},{"io::read_all","All of the standard input is `std::io::read_stdin()`."},{"io::stdin_to_string","All of the standard input is `std::io::read_stdin()`."}};
    Text hint=NULL,path=starts(full,"std::")?full+5:full;
    for (size_t i=0;i<sizeof(macros)/sizeof(macros[0]);i++) if (eq(full,macros[i])) {
        const SourceFile *sf=g->ss && e->span.file_id>=0 && e->span.file_id<g->ss->count?&g->ss->files[e->span.file_id]:NULL;
        size_t len=strlen(full); Span at=e->span; at.end=at.start+(uint32_t)len; Text said=fmt(g,"Did you mean `%s!(...)`? `%s` is a macro",full,full);
        g->failed=true; if (!g->diags) return;
        /* The `!` is all that is missing, unless the first argument is no text to print. */
        bool prints=i<5 || eq(full,"format"),plain=!prints || !e->arg_count || (e->args[0] && e->args[0]->kind==EXPR_STR),named=sf && sf->data && at.end<sf->len && !memcmp(sf->data+at.start,full,len) && sf->data[at.end]=='(';
        if (named && plain && !eq(full,"vec")) diag_add_with_fix(g->diags,DIAG_ERROR,"CL6001",e->span,said,NULL,at,fmt(g,"%s!",full),"write");
        else diag_add(g->diags,DIAG_ERROR,"CL6001",e->span,said,prints && e->arg_count==1?fmt(g,"To show a value: `%s!(\"{}\", value)`.",full):NULL);
        return;
    }
    for (size_t i=0;!hint && i<sizeof(library_takes)/sizeof(library_takes[0]);i++) {
        Text of=library_takes[i].of;
        if (!strstr(of,"::") || !starts(path,of) || strstr(path+strlen(of),"::")) continue;
        Nearest n={path+strlen(of),NULL,3}; nearer_of(g,&n,library_takes[i].take);
        if (n.best && !eq(n.best,n.name)) hint=fmt(g,"Did you mean `%s%s`?",of,n.best);
    }
    for (size_t i=0;i<sizeof(others)/sizeof(others[0]);i++) { size_t len=strlen(others[i].from); if (others[i].from[len-1]==':'?starts(path,others[i].from):eq(path,others[i].from)) hint=others[i].note; }
    for (size_t i=0;!hint && i<sizeof(library_takes)/sizeof(library_takes[0]);i++) {  /* nothing is near: what there is */
        Text of=library_takes[i].of;
        if (!strstr(of,"::") || !starts(path,of) || strstr(path+strlen(of),"::")) continue;
        StrBuf all={0}; int n=0;
        for (Text at=library_takes[i].take;at && *at;) {
            size_t len=strcspn(at," :");
            if (len && strncmp(at,"__",2)) { sb_printf(&all,"%s`%.*s`",n?", ":"",(int)len,at); n++; }
            at+=strcspn(at," "); at+=strspn(at," ");
        }
        if (n) hint=fmt(g,"`std::%.*s` has %s.",(int)strlen(of)-2,of,all.data);
        sb_free(&all);
    }
    g->failed=true;
    if (g->diags) diag_add(g->diags,DIAG_ERROR,"CL6001",e->span,strstr(full,"::")?fmt(g,"'%s' is not in Clack's library",full):fmt(g,"'%s' is not known here",full),hint);
}
static void no_method(CG *g, Expr *e, Text type, Text name) {
    if (is_err_type(type)) { g->failed=true; return; }
    Nearest n = nearest_method(g, type, name); g->failed = true; while (*type == '&') type += starts(type, "&mut ") ? 5 : 1;
    Text hint = clack_std_dir_hint(type);
    if (!hint && n.best && !eq(n.best, name)) hint = fmt(g, "Did you mean `%s`?", n.best);
    if (g->diags) diag_add(g->diags, DIAG_ERROR, "CL3009", e->span, fmt(g, "`%s` has no method `%s`", type_in_words(g, type), name), hint);
}
