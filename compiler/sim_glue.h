/* Simulated tests: `#[test(simulated)]` and `#[tokio::test(start_paused = true)]`. Part of codegen_c.c.
 *
 * Only a test program that has one of them gets what is here: marks around the operations that other tasks can see, and the line of
 * the program that runs. runtime/clack_sim.c is the scheduler they speak to. */
enum { SIM_YES=1, SIM_FILES=2, SIM_FAULTS=4 };
static bool attr_word(Text arg,Text word,Text *value) {
    for (Text p=arg;p && *p;p=strchr(p,',')?strchr(p,',')+1:NULL) {
        while (*p==' ') p++;
        size_t n=strcspn(p,",= "),len=strcspn(p,",");
        if (n!=strlen(word) || strncmp(p,word,n)) continue;
        if (value) { Text at=memchr(p,'=',len); *value=at?at+1+strspn(at+1," "):""; }
        return true;
    }
    return false;
}
/* What the test asks for, 0 for an ordinary one. */
static int simulation(CG *g,Item *fn,int *schedules) {
    int how=0;
    if (schedules) *schedules=1;
    for (int i=0;i<fn->attr_count;i++) {
        Text n=fn->attrs[i].name,arg=fn->attrs[i].arg,value;
        if (!arg) continue;
        if (eq(n,"tokio::test") && attr_word(arg,"start_paused",&value) && starts(value,"true")) how|=SIM_YES;
        if (!eq(n,"test")) continue;
        if (attr_word(arg,"simulated",NULL)) how|=SIM_YES;
        if (attr_word(arg,"files",NULL)) how|=SIM_FILES;
        if (attr_word(arg,"faults",NULL)) how|=SIM_FILES|SIM_FAULTS;
        if (attr_word(arg,"schedules",&value) && schedules) *schedules=(int)strtol(value,NULL,10);
        for (Text p=arg;g && p && *p;p=strchr(p,',')?strchr(p,',')+1:NULL) {
            while (*p==' ') p++;
            size_t len=strcspn(p,",= ");
            static Text const known_[]={"simulated","files","faults","schedules"}; bool ok=!len;
            for (int k=0;k<4;k++) ok|=strlen(known_[k])==len && !strncmp(p,known_[k],len);
            if (!ok || !(how&SIM_YES)) { error(g,fn->attrs[i].span,ok?"write `simulated` first: `#[test(simulated, files)]`":"a test can be `#[test(simulated)]`, with `files`, `faults` and `schedules = N` after it"); break; }
        }
    }
    return how&SIM_YES?how:0;
}
static const char *const sim_glue=
    "extern const char *clack_sim_at;\n"
    "void clack_sim_begin(const char *does); void clack_sim_end(void); void clack_sim_make(int kind); void clack_sim_made(void);\n"
    "void clack_sim_refuse(const char *what); void clack_sim_c_call(const char *name);\n"
    "int64_t clack_sim_atom_new(int64_t n); int64_t clack_sim_atom_do(int64_t a, int64_t what, int64_t x, int64_t bits);\n"
    "int64_t clack_sim_atom_swap_if(int64_t a, int64_t x, int64_t y, bool *ok);\n"
    "void clack_sim_share_new(void *at); void clack_sim_share(void *at, const char *does, int mode);\n"
    "bool clack_sim_once_first(int64_t *once); void clack_sim_once_over(int64_t *once);\n"
    "int64_t clack_sim_lock_new(bool shared); bool clack_sim_lock_take(int64_t m, int64_t alone, bool wait); bool clack_sim_lock_bad(int64_t m, bool forget);\n"
    "ClackTask clack_sim_task_spawn(ClackTaskRun does, const ClackOps *ops, void *env);\n"
    "void clack_sim_task_seen(ClackTaskState *t, bool done, bool writes); void clack_sim_task_name(int64_t task, ClackString name);\n"
    "bool clack_sim_args(int *argc, char **argv); bool clack_sim_takes(const char *name); int clack_sim_over(int code);\n"
    "int clack_sim_test(const char *name, int how, int schedules, const char *panics);\n"
    /* a call that gives something, and one that gives nothing; a name in its own expansion is left as it is */
    "#define CL_SIM(does, call) __extension__({ clack_sim_begin(does); __typeof__(call) cl_sim_ = call; clack_sim_end(); cl_sim_; })\n"
    "#define CL_SIM_(does, call) __extension__({ clack_sim_begin(does); call; clack_sim_end(); })\n"
    "#define CL_SIM_NEW(kind, call) __extension__({ clack_sim_make(kind); __typeof__(call) cl_sim_ = call; clack_sim_made(); cl_sim_; })\n"
    "#define CL_SIM_T(does, t, writes, call) __extension__({ clack_sim_begin(does); clack_sim_task_seen(t, true, writes); __typeof__(call) cl_sim_ = call; clack_sim_end(); cl_sim_; })\n"
    "#define clack_std_atom_new(...) clack_sim_atom_new(__VA_ARGS__)\n"
    "#define clack_std_atom_do(...) clack_sim_atom_do(__VA_ARGS__)\n"
    "#define clack_std_atom_swap_if(...) clack_sim_atom_swap_if(__VA_ARGS__)\n"
    "#define clack_atomic_load(...) CL_SIM(\"loads\", clack_atomic_load(__VA_ARGS__))\n"
    "#define clack_atomic_store(...) CL_SIM_(\"stores\", clack_atomic_store(__VA_ARGS__))\n"
    "#define clack_atomic_fetch_add(...) CL_SIM(\"adds\", clack_atomic_fetch_add(__VA_ARGS__))\n"
    "#define clack_atomic_cas(...) CL_SIM(\"compares and swaps\", clack_atomic_cas(__VA_ARGS__))\n"
    "#define clack_once_first(...) clack_sim_once_first(__VA_ARGS__)\n"
    "#define clack_once_done(o) (clack_once_done(o), clack_sim_once_over(o))\n"
    "#define clack_once_reset(o) (clack_once_reset(o), clack_sim_once_over(o))\n"
    "static void clack_sim_once_poison(void *o) { clack_once_poison(o); clack_sim_once_over((int64_t *)o); }\n"
    "#define clack_once_poison clack_sim_once_poison\n"
    "#define clack_std_lock_new(...) clack_sim_lock_new(__VA_ARGS__)\n"
    "#define clack_std_lock_take(...) clack_sim_lock_take(__VA_ARGS__)\n"
    "#define clack_std_lock_bad(...) clack_sim_lock_bad(__VA_ARGS__)\n"
    "#define clack_std_gate_new(...) CL_SIM_NEW(8, clack_std_gate_new(__VA_ARGS__))\n"
    "#define clack_std_gate_take(...) CL_SIM(\"takes\", clack_std_gate_take(__VA_ARGS__))\n"
    "#define clack_std_gate_give(...) CL_SIM_(\"gives back\", clack_std_gate_give(__VA_ARGS__))\n"
    "#define clack_std_cond_new(...) CL_SIM_NEW(3, clack_std_cond_new(__VA_ARGS__))\n"
    "#define clack_std_cond_wait(...) CL_SIM(\"waits for\", clack_std_cond_wait(__VA_ARGS__))\n"
    "#define clack_std_cond_wake(...) CL_SIM_(\"wakes who waits for\", clack_std_cond_wake(__VA_ARGS__))\n"
    "#define clack_std_seat_wait(...) CL_SIM_(\"parks\", clack_std_seat_wait(__VA_ARGS__))\n"
    "#define clack_std_seat_wake(...) CL_SIM_(\"unparks\", clack_std_seat_wake(__VA_ARGS__))\n"
    "#define clack_std_seat_name_of(...) __extension__({ clack_sim_task_name(__VA_ARGS__); clack_std_seat_name_of(__VA_ARGS__); })\n"
    "#define clack_std_time_sleep(...) CL_SIM_(\"sleeps\", clack_std_time_sleep(__VA_ARGS__))\n"
    "#define clack_time_sleep_ms(...) CL_SIM_(\"sleeps\", clack_time_sleep_ms(__VA_ARGS__))\n"
    "#define clack_std_bell_new(...) CL_SIM_NEW(13, clack_std_bell_new(__VA_ARGS__))\n"
    "#define clack_std_bell_next(...) CL_SIM(\"waits for the next of\", clack_std_bell_next(__VA_ARGS__))\n"
    "#define clack_std_task_over(t) CL_SIM_T(\"asks whether it is over:\", (ClackTaskState *)(intptr_t)(t), false, clack_std_task_over(t))\n"
    "#define clack_std_task_abort(...) CL_SIM_(\"stops\", clack_std_task_abort(__VA_ARGS__))\n"
    "#define clack_task_spawn(...) clack_sim_task_spawn(__VA_ARGS__)\n"
    "#define clack_std_proc_spawn(...) (clack_sim_refuse(\"start a program\"), clack_std_proc_spawn(__VA_ARGS__))\n"  /* before it is looked for among the files in memory */
    "#define clack_std_proc_exec(...) (clack_sim_refuse(\"start a program\"), clack_std_proc_exec(__VA_ARGS__))\n"
    "#define clack_task_join(...) CL_SIM(\"waits for the result of\", clack_task_join(__VA_ARGS__))\n"
    "#define clack_task_output(...) CL_SIM_(\"waits for the result of\", clack_task_output(__VA_ARGS__))\n"
    "#define clack_task_abort(...) CL_SIM_(\"stops\", clack_task_abort(__VA_ARGS__))\n"
    "#define clack_task_stop(...) CL_SIM_(\"stops\", clack_task_stop(__VA_ARGS__))\n"
    "#define clack_task_is_finished(t) CL_SIM_T(\"asks whether it is over:\", (t).p, false, clack_task_is_finished(t))\n"
    "#define clack_task_drop(t) __extension__({ ClackTask cl_sim_t_ = t; if (cl_sim_t_.p) { clack_sim_begin(NULL); clack_sim_task_seen(cl_sim_t_.p, true, true); clack_task_drop(cl_sim_t_); clack_sim_end(); } })\n"
    "#define clack_task_select_wait(...) CL_SIM(\"waits for the first arm of select!\", clack_task_select_wait(__VA_ARGS__))\n"
    "#define clack_thread_join(...) CL_SIM(\"waits for the end of a thread\", clack_thread_join(__VA_ARGS__))\n"
    "#define clack_thread_spawn(...) CL_SIM(\"starts\", clack_thread_spawn(__VA_ARGS__))\n"
    "#define clack_sync_open(kind, ...) CL_SIM_NEW((kind) == CLACK_PERMITS ? 7 : 6, clack_sync_open(kind, __VA_ARGS__))\n"
    "#define clack_sync_send(...) CL_SIM(\"sends on\", clack_sync_send(__VA_ARGS__))\n"
    "#define clack_sync_recv(...) CL_SIM(\"receives from\", clack_sync_recv(__VA_ARGS__))\n"
    "#define clack_sync_acquire(...) CL_SIM(\"takes a permit of\", clack_sync_acquire(__VA_ARGS__))\n"
    "#define clack_sync_permits(...) CL_SIM_(\"changes the permits of\", clack_sync_permits(__VA_ARGS__))\n"
    "#define clack_sync_changed(...) CL_SIM(\"waits for a change of\", clack_sync_changed(__VA_ARGS__))\n"
    "#define clack_sync_unseen(...) CL_SIM(\"looks at\", clack_sync_unseen(__VA_ARGS__))\n"
    "#define clack_sync_look(...) CL_SIM_(\"looks at\", clack_sync_look(__VA_ARGS__))\n"
    "#define clack_sync_count(...) CL_SIM(\"counts\", clack_sync_count(__VA_ARGS__))\n"
    "#define clack_sync_close(...) CL_SIM_(\"closes\", clack_sync_close(__VA_ARGS__))\n"
    "#define clack_sync_subscribe(...) CL_SIM(\"makes another end of\", clack_sync_subscribe(__VA_ARGS__))\n"
    "#define clack_sync_clone(e) __extension__({ ClackEnd *cl_sim_e_ = e; if (cl_sim_e_) { clack_sim_begin(\"makes another end of\"); (void)clack_sync_is_closed(cl_sim_e_); cl_sim_e_ = clack_sync_clone(cl_sim_e_); clack_sim_end(); } cl_sim_e_; })\n"
    "#define clack_sync_drop(e) __extension__({ ClackEnd *cl_sim_e_ = e; if (cl_sim_e_) { clack_sim_begin(\"lets go of\"); clack_sync_drop(cl_sim_e_); clack_sim_end(); } })\n"
    "#define clack_sync_is_closed(...) CL_SIM(\"asks whether it is closed:\", clack_sync_is_closed(__VA_ARGS__))\n"
    "#define clack_mutex_new(...) CL_SIM_NEW(1, clack_mutex_new(__VA_ARGS__))\n"
    "#define clack_mutex_lock(...) CL_SIM_(\"takes a lock\", clack_mutex_lock(__VA_ARGS__))\n"
    "#define clack_chan_new(...) CL_SIM_NEW(6, clack_chan_new(__VA_ARGS__))\n"
    "#define clack_chan_send(...) CL_SIM(\"sends on a channel\", clack_chan_send(__VA_ARGS__))\n"
    "#define clack_chan_recv(...) CL_SIM(\"receives from a channel\", clack_chan_recv(__VA_ARGS__))\n"
    "#define clack_chan_recv_timeout(...) CL_SIM(\"receives from a channel\", clack_chan_recv_timeout(__VA_ARGS__))\n"
    "#define clack_chan_try_recv(...) CL_SIM(\"looks into a channel\", clack_chan_try_recv(__VA_ARGS__))\n"
    "#define clack_chan_close(...) CL_SIM_(\"closes a channel\", clack_chan_close(__VA_ARGS__))\n"
    "#define clack_chan_drop(...) CL_SIM_(\"drops a channel\", clack_chan_drop(__VA_ARGS__))\n";
/* Where it matters who is the last to let go of an `Arc`, or how many there are, its counts are steps as well. */
static const char *const sim_counts=
    "#define clack_share_new(n) __extension__({ void *cl_sim_ = clack_share_new(n); clack_sim_share_new(cl_sim_); cl_sim_; })\n"
    "#define clack_share_more(at) (clack_sim_share(at, \"clones\", 2), clack_share_more(at))\n"
    "#define clack_share_less(at) (clack_sim_share(at, \"lets go of\", 3), clack_share_less(at))\n"
    "#define clack_share_seen(at) (clack_sim_share(at, \"clones\", 2), clack_share_seen(at))\n"
    "#define clack_share_unseen(at) (clack_sim_share(at, NULL, 3), clack_share_unseen(at))\n"
    "#define clack_share_up(at) (clack_sim_share(at, \"upgrades a Weak of\", 3), clack_share_up(at))\n"
    "#define clack_share_take(at) (clack_sim_share(at, \"takes the value out of\", 3), clack_share_take(at))\n"
    "#define clack_share_sole(at) (clack_sim_share(at, \"asks whether it alone has\", 1), clack_share_sole(at))\n"
    "#define clack_share_strong(at) (clack_sim_share(at, \"counts\", 1), clack_share_strong(at))\n"
    "#define clack_share_weak(at) (clack_sim_share(at, \"counts\", 1), clack_share_weak(at))\n";
static void simulated_calls(CG *g,StrBuf *out) {
    sb_push_str(out,sim_glue);
    static Text const counted[]={"clack_share_strong(","clack_share_weak(","clack_share_take(","clack_share_sole(","clack_share_up(","clack_sync_drop("};
    bool counts=false;
    for (size_t i=0;i<sizeof(counted)/sizeof(*counted);i++) counts|=(g->body.data && strstr(g->body.data,counted[i])) || (g->helpers.data && strstr(g->helpers.data,counted[i]));
    for (int i=0;i<g->p->struct_count && !counts;i++) counts=g->p->all_structs[i]->on_drop && g->p->all_structs[i]->span.file_id!=g->p->library_file;
    for (int i=0;i<g->p->enum_count && !counts;i++) counts=g->p->all_enums[i]->on_drop && g->p->all_enums[i]->span.file_id!=g->p->library_file;
    if (counts) sb_push_str(out,sim_counts);
    if (g->tries) sb_push_str(out,"extern bool clack_sim_tries; __attribute__((constructor)) static void cl_sim_tries(void) { clack_sim_tries = true; }\n");
    /* Requests leave the process in a library of their own, which the scheduler does not see. */
    for (Text at=g->body.data;at && (at=strstr(at,"clack_http_"));at+=11) {
        size_t n=strspn(at,"abcdefghijklmnopqrstuvwxyz_0123456789");
        if (at[n]=='(') sb_printf(out,"#undef %.*s\n#define %.*s(...) (clack_sim_refuse(\"send an HTTP request\"), %.*s(__VA_ARGS__))\n",(int)n,at,(int)n,at,(int)n,at);
    }
}
static void simulated_line(CG *g,Span s) {
    if (g->sim && s.line && s.file_id!=g->p->library_file && s.file_id!=g->p->traits_file) line(g,"clack_sim_at = %s;",quote(g,fmt(g,"%s:%u",file(g,s),(unsigned)s.line)));
}
