/* The channels and semaphores of std::task: what their functions take and give, and the C for them. Part of codegen_c.c. */
typedef enum { SEND, RECV, ACQUIRE, CHANGED, PEEK, MORE, ASK } SyncDoes;
/* `ms`: -1 waits, 0 does not. */
typedef struct { Text of,name; int args; Text gives; SyncDoes does; int ms; Text symbol; } SyncFn;
static const struct { Text path,name; } sync_types[]={
    {"task::mpsc::Sender","MpscSender"},{"task::mpsc::UnboundedSender","MpscSender"},
    {"task::mpsc::Receiver","MpscReceiver"},{"task::mpsc::UnboundedReceiver","MpscReceiver"},
    {"task::oneshot::Sender","OneshotSender"},{"task::oneshot::Receiver","OneshotReceiver"},
    {"task::broadcast::Sender","BroadcastSender"},{"task::broadcast::Receiver","BroadcastReceiver"},
    {"task::watch::Sender","WatchSender"},{"task::watch::Receiver","WatchReceiver"},
    {"task::Semaphore","Semaphore"},{"task::SemaphorePermit","SemaphorePermit"},{"task::OwnedSemaphorePermit","SemaphorePermit"}};
static const SyncFn sync_fns[]={
    {"mpsc::","channel",1,"(MpscSender<T>,MpscReceiver<T>)",ASK,0,"CLACK_QUEUE"},
    {"mpsc::","unbounded_channel",0,"(MpscSender<T>,MpscReceiver<T>)",ASK,0,"CLACK_QUEUE"},
    {"oneshot::","channel",0,"(OneshotSender<T>,OneshotReceiver<T>)",ASK,0,"CLACK_ONCE"},
    {"broadcast::","channel",1,"(BroadcastSender<T>,BroadcastReceiver<T>)",ASK,0,"CLACK_BROADCAST"},
    {"watch::","channel",1,"(WatchSender<T>,WatchReceiver<T>)",ASK,0,"CLACK_WATCH"},
    {"Semaphore::","new",1,"Semaphore",ASK,0,"CLACK_PERMITS"},{"Semaphore::","const_new",1,"Semaphore",ASK,0,"CLACK_PERMITS"},
    {"MpscSender","send",1,"Result<(),String>",SEND,-1,NULL},{"MpscSender","blocking_send",1,"Result<(),String>",SEND,-1,NULL},
    {"MpscSender","try_send",1,"Result<(),String>",SEND,0,NULL},{"MpscSender","closed",0,"()",CHANGED,-1,NULL},
    {"MpscSender","is_closed",0,"bool",ASK,0,"clack_sync_is_closed(%s)"},
    {"MpscReceiver","recv",0,"Option<T>",RECV,-1,NULL},{"MpscReceiver","blocking_recv",0,"Option<T>",RECV,-1,NULL},
    {"MpscReceiver","try_recv",0,"Result<T,String>",RECV,0,NULL},{"MpscReceiver","close",0,"()",ASK,0,"clack_sync_close(%s)"},
    {"MpscReceiver","is_closed",0,"bool",ASK,0,"clack_sync_is_closed(%s)"},
    {"MpscReceiver","len",0,"usize",ASK,0,"(size_t)clack_sync_count(%s, 0)"},{"MpscReceiver","is_empty",0,"bool",ASK,0,"(clack_sync_count(%s, 0) == 0)"},
    {"OneshotSender","send",1,"Result<(),T>",SEND,0,NULL},{"OneshotSender","closed",0,"()",CHANGED,-1,NULL},
    {"OneshotSender","is_closed",0,"bool",ASK,0,"clack_sync_is_closed(%s)"},
    {"OneshotReceiver","__await",0,"Result<T,String>",RECV,-1,NULL},{"OneshotReceiver","blocking_recv",0,"Result<T,String>",RECV,-1,NULL},
    {"OneshotReceiver","try_recv",0,"Result<T,String>",RECV,0,NULL},{"OneshotReceiver","close",0,"()",ASK,0,"clack_sync_close(%s)"},
    {"BroadcastSender","send",1,"Result<usize,String>",SEND,0,NULL},
    {"BroadcastSender","subscribe",0,"BroadcastReceiver<T>",ASK,0,"clack_sync_subscribe(%s)"},
    {"BroadcastSender","receiver_count",0,"usize",ASK,0,"(size_t)clack_sync_count(%s, 2)"},
    {"BroadcastReceiver","recv",0,"Result<T,String>",RECV,-1,NULL},{"BroadcastReceiver","blocking_recv",0,"Result<T,String>",RECV,-1,NULL},
    {"BroadcastReceiver","try_recv",0,"Result<T,String>",RECV,0,NULL},
    {"BroadcastReceiver","resubscribe",0,"BroadcastReceiver<T>",ASK,0,"clack_sync_subscribe(%s)"},
    {"BroadcastReceiver","len",0,"usize",ASK,0,"(size_t)clack_sync_count(%s, 0)"},{"BroadcastReceiver","is_empty",0,"bool",ASK,0,"(clack_sync_count(%s, 0) == 0)"},
    {"WatchSender","send",1,"Result<(),String>",SEND,0,NULL},{"WatchSender","borrow",0,"T",PEEK,0,"false"},
    {"WatchSender","subscribe",0,"WatchReceiver<T>",ASK,0,"clack_sync_subscribe(%s)"},{"WatchSender","closed",0,"()",CHANGED,-1,NULL},
    {"WatchSender","is_closed",0,"bool",ASK,0,"clack_sync_is_closed(%s)"},
    {"WatchSender","receiver_count",0,"usize",ASK,0,"(size_t)clack_sync_count(%s, 2)"},
    {"WatchReceiver","changed",0,"Result<(),String>",CHANGED,-1,NULL},{"WatchReceiver","has_changed",0,"bool",ASK,0,"clack_sync_unseen(%s)"},
    {"WatchReceiver","borrow",0,"T",PEEK,0,"false"},{"WatchReceiver","borrow_and_update",0,"T",PEEK,0,"true"},
    {"Semaphore","acquire",0,"Result<SemaphorePermit,String>",ACQUIRE,-1,NULL},{"Semaphore","acquire_owned",0,"Result<SemaphorePermit,String>",ACQUIRE,-1,NULL},
    {"Semaphore","acquire_many",1,"Result<SemaphorePermit,String>",ACQUIRE,-1,NULL},{"Semaphore","acquire_many_owned",1,"Result<SemaphorePermit,String>",ACQUIRE,-1,NULL},
    {"Semaphore","try_acquire",0,"Result<SemaphorePermit,String>",ACQUIRE,0,NULL},{"Semaphore","try_acquire_owned",0,"Result<SemaphorePermit,String>",ACQUIRE,0,NULL},
    {"Semaphore","available_permits",0,"usize",ASK,0,"(size_t)clack_sync_count(%s, 0)"},{"Semaphore","add_permits",1,"()",MORE,0,NULL},
    {"Semaphore","close",0,"()",ASK,0,"clack_sync_close(%s)"},{"Semaphore","is_closed",0,"bool",ASK,0,"clack_sync_is_closed(%s)"},
    {"SemaphorePermit","forget",0,"()",ASK,0,"clack_sync_permits(%s, 0)"}};
#define COUNT(a) (sizeof(a)/sizeof((a)[0]))
const char *clack_sync_type(const char *path) {
    if (starts(path,"std::")) path+=5;
    for (size_t i=0;i<COUNT(sync_types);i++) if (eq(sync_types[i].path,path)) return sync_types[i].name;
    return NULL;
}
static const SyncFn *sync_fn(Text of,Text name) {
    size_t n=of?strcspn(of,"<"):0;
    for (size_t i=0;n && i<COUNT(sync_fns);i++) if (strlen(sync_fns[i].of)==n && !strncmp(sync_fns[i].of,of,n) && eq(sync_fns[i].name,name)) return &sync_fns[i];
    return NULL;
}
const char *clack_sync_returns(const char *of,const char *name) { const SyncFn *f=sync_fn(of,name); return f?f->gives:NULL; }
bool clack_is_sync_type(const char *t) {
    size_t n=t?strcspn(t,"<"):0;
    for (size_t i=0;n && i<COUNT(sync_types);i++) if (strlen(sync_types[i].name)==n && !strncmp(sync_types[i].name,t,n)) return true;
    return false;
}
/* The type a function gives, for a channel of `t`. */
static Text sync_gives(CG *g,Text s,Text t) {
    StrBuf b={0};
    for (;*s;s++) {
        if (*s=='T' && !isalnum((unsigned char)s[1])) sb_push_str(&b,t);
        else if (*s=='(' && s[1]!=')') sb_push_str(&b,"Tuple<");
        else if (*s==')' && s[-1]!='(') sb_push_char(&b,'>');
        else sb_push_char(&b,*s);
    }
    return canon(g,save(g,&b));
}
/* Whether a value of this type has the end of a channel in it, a reference, or a receiver that knows how far it has read. */
typedef enum { ENDS, REFERENCES, READERS } Inside;
typedef struct Seen_type { Text type; struct Seen_type *next; } Seen_type;
static bool inside(CG *g,Text t,Inside what,Seen_type **seen);
/* A type as it is written: `&'static T` refers to what is there as long as the program runs. */
static bool inside_written(CG *g,TypeExpr *t,Inside what,Seen_type **seen) {
    if (!t || what!=REFERENCES) return inside(g,type(g,t),what,seen);
    if (t->kind==TY_REF && t->lasts && !t->is_mut) return false;
    if (t->kind!=TY_TUPLE && t->kind!=TY_ARRAY && t->kind!=TY_SLICE && !(t->kind==TY_NAMED && t->arg_count)) return inside(g,type(g,t),what,seen);
    if (t->inner && inside_written(g,t->inner,what,seen)) return true;
    for (int i=0;i<t->arg_count;i++) if (inside_written(g,t->args[i],what,seen)) return true;
    return false;
}
static bool inside(CG *g,Text t,Inside what,Seen_type **seen) {
    if (!t) return false;
    if (*t=='&') return what==REFERENCES;
    if (clack_is_sync_type(t)) return what==ENDS || (what==READERS && (generic(t,"BroadcastReceiver") || generic(t,"WatchReceiver")));
    if (generic(t,"JoinHandle")) return false;
    for (int i=0;arg(g,t,i);i++) if (inside(g,arg(g,t,i),what,seen)) return true;
    Item *it=user_type(g,t);
    if (!it) return false;
    for (Seen_type *s=*seen;s;s=s->next) if (eq(s->type,t)) return false;
    Seen_type *s=arena_alloc(&g->mem,sizeof *s); *s=(Seen_type){t,*seen}; *seen=s;
    for (int i=0;i<it->field_count;i++) if (inside_written(g,it->fields[i].type,what,seen)) return true;
    for (int i=0;i<it->variant_count;i++) {
        EnumVariant *v=&it->variants[i];
        for (int j=0;j<v->tuple_count;j++) if (inside_written(g,v->tuple_types[j],what,seen)) return true;
        for (int j=0;j<v->struct_field_count;j++) if (inside_written(g,v->struct_fields[j].type,what,seen)) return true;
    }
    return false;
}
static bool has_inside(CG *g,Text t,Inside what) { Seen_type *seen=NULL; return inside(g,t,what,&seen); }
static bool holds_ends(CG *g,Text t) { return has_inside(g,t,ENDS); }
/* The ends of channels in v are held by this thread from now on, or by none. */
static void own(CG *g,Value v,Text mine) {
    if (!has_inside(g,v.type,ENDS)) return;
    if (clack_is_sync_type(v.type)) line(g,"clack_sync_own(%s, %s);",v.code,mine);
    else line(g,"%s(&%s, %s);",glue(g,v.type,OWN),v.code,mine);
}
static Value open_channel(CG *g,Expr *e,const Builtin *b,Text want) {
    Text name=last(b->name),of=arena_strndup(&g->mem,b->name+6,(size_t)(name-b->name-6));
    const SyncFn *f=sync_fn(of,name);
    if (e->arg_count!=f->args) { error(g,e->span,fmt(g,"%s%s takes %d argument%s",of,name,f->args,f->args==1?"":"s")); return unit(); }
    if (eq(name,"const_new")) {
        if (!g->in_static) error(g,e->span,"Semaphore::const_new is for a `static`; write Semaphore::new here");
        Value n=eval(g,e->args[0],"usize");
        return val("Semaphore",fmt(g,"clack_sync_static(\"%d:%u\", (int64_t)%s)",e->span.file_id,(unsigned)e->span.start,n.code));
    }
    if (eq(f->gives,"Semaphore")) return tmp(g,"Semaphore",fmt(g,"clack_sync_open(CLACK_PERMITS, (int64_t)%s, NULL, NULL, NULL)",eval(g,e->args[0],"usize").code));
    Text t=e->callee && e->callee->targ_count==1?type(g,e->callee->targs[0]):NULL,room="-1",first="NULL";
    if (!t || gaps(t)) t=generic(want,"Tuple") && arg(g,arg(g,want,0),0)?arg(g,arg(g,want,0),0):NULL;
    if (eq(f->symbol,"CLACK_WATCH")) {
        Value x=eval(g,e->args[0],t);
        if (!t) t=x.type;
        x=transfer(g,x);
        if (!empty(t)) { Text v=fresh(g); line(g,"%s %s = %s;",ctype(g,t),v,x.code); first=fmt(g,"&%s",v); }
    } else if (f->args) room=fmt(g,"(int64_t)%s",eval(g,e->args[0],"usize").code);
    if (!t) t=open_type(g,e,200,"_");
    if (unsaid(t)) { error(g,e->span,fmt(g,"what this channel carries is not known here; write it: `%s%s::<T>(..)`",of,name)); return unit(); }
    if (has_inside(g,t,REFERENCES)) { error(g,e->span,fmt(g,"a channel cannot carry %s: it holds a reference, which may be gone when the value arrives",t)); return unit(); }
    Text all=sync_gives(g,f->gives,t);
    Value r=tmp(g,all,NULL);
    line(g,"%s.f0 = clack_sync_open(%s, %s, %s, %s, &%s.f1);",r.code,f->symbol,room,open_itself(t)?"NULL":ops_of(g,t),first,r.code);
    return r;
}
/* `x.name(..)` of an end of a channel. */
static Value sync_method(CG *g,Expr *e,Expr **args,int count,Value x,const SyncFn *f) {
    if (count!=f->args) { error(g,e->span,fmt(g,"%s takes %d argument%s",f->name,f->args,f->args==1?"":"s")); return unit(); }
    Text t=arg(g,x.type,0); if (!t) t="()";
    Text gives=sync_gives(g,f->gives,t),why=NULL,on=x.code;
    bool nothing=empty(t);
    Value r=unit();
    if (f->does==ASK) {
        Text code=fmt(g,f->symbol,on);
        if (empty(gives)) { line(g,"%s;",code); return unit(); }
        return tmp(g,gives,code);
    }
    if (f->does==MORE) { line(g,"clack_sync_permits(%s, (int64_t)%s);",on,eval(g,args[0],"usize").code); return unit(); }
    if (f->does==PEEK) {
        if (nothing) return unit();
        r=tmp(g,t,NULL);
        line(g,"clack_sync_look(%s, &%s, %s);",on,r.code,f->symbol);
        return r;
    }
    why=fresh(g);
    if (f->does==SEND) {
        Value given=nothing?eval(g,args[0],"()"):transfer(g,eval(g,args[0],t));
        Text value=fresh(g);
        if (nothing) discard(g,given); else line(g,"%s %s = %s;",ctype(g,t),value,given.code);
        r=tmp(g,gives,NULL);
        line(g,"int %s = clack_sync_send(%s, %s%s, %d);",why,on,nothing?"NULL":"&",nothing?"":value,f->ms);
        line(g,"%s.is_ok = %s == CLACK_DONE;",r.code,why);
        if (eq(gives,"Result<usize,String>")) line(g,"if (!%s) %s.ok = (size_t)clack_sync_count(%s, 2);",why,r.code,on);
        if (eq(f->of,"OneshotSender")) { if (!nothing) line(g,"if (%s) %s.err = %s;",why,r.code,value); }
        else {
            line(g,"if (%s) {",why); g->indent++;
            if (!nothing) drop(g,val(t,value));
            line(g,"%s.err = clack_sync_error(%s, %s, 0);",r.code,on,why);
            g->indent--; line(g,"}");
        }
    } else if (f->does==RECV) {
        r=tmp(g,gives,NULL);
        Text lagged=fresh(g);
        line(g,"uint64_t %s = 0;",lagged);
        line(g,"int %s = clack_sync_recv(%s, %s%s%s, %d, &%s);",why,on,nothing?"NULL":"&",nothing?"":r.code,nothing?"":option(gives)?".val":".ok",f->ms,lagged);
        if (option(gives)) set_some(g,gives,r.code,fmt(g,"%s == CLACK_DONE",why));
        else line(g,"%s.is_ok = %s == CLACK_DONE;",r.code,why);
        if (!option(gives)) line(g,"if (%s) %s.err = clack_sync_error(%s, %s, %s);",why,r.code,on,why,lagged);
    } else if (f->does==ACQUIRE) {
        Text n=count?fmt(g,"(int64_t)%s",eval(g,args[0],"usize").code):"1";
        r=tmp(g,gives,NULL);
        line(g,"int %s = clack_sync_acquire(%s, %s, %d, &%s.ok);",why,on,n,f->ms,r.code);
        line(g,"%s.is_ok = %s == CLACK_DONE;",r.code,why);
        line(g,"if (%s) %s.err = clack_sync_error(%s, %s, 0);",why,r.code,on,why);
    } else {
        if (empty(gives)) { line(g,"clack_sync_changed(%s);",on); r=unit(); }
        else {
            r=tmp(g,gives,NULL);
            line(g,"int %s = clack_sync_changed(%s);",why,on);
            line(g,"%s.is_ok = %s == CLACK_DONE;",r.code,why);
            line(g,"if (%s) %s.err = clack_sync_error(%s, %s, 0);",why,r.code,on,why);
        }
    }
    if (f->ms && !e->awaited) stop_point(g);  /* it waits, with or without `.await` */
    return r;
}
