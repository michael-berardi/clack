/* Developer switches, in the environment. CLACK_SHOW_LOANS=name prints each instruction of the functions whose name has this in it, and who
 * holds which loan before it. CLACK_KEEP_GOING=1 goes on with the next function after an error, to see all of them at once. */
static const char *const op_names[]={"nop","int","float","bool","str","assign","move","binop","unop","call","index","borrow","borrow_mut","drop","require","ensure","prove","invariant","unsafe","ffi"};
static bool shows(const Borrow *bc) {
    static const char *of; static bool asked;
    if (!asked) { asked=true; of=getenv("CLACK_SHOW_LOANS"); }
    return of && bc->l->f->name && strstr(bc->l->f->name,of);
}
static void show_locals(const Borrow *bc) {
    fprintf(stderr,"== %s, %d places, outside from %d, inside from %d\n",bc->l->f->name,bc->n,bc->outside,bc->inside);
    for (int i=0;i<bc->n;i++) { MirLocal *v=&bc->l->f->locals[i]; fprintf(stderr,"  %d %s: %s%s%s%s%s refs=%d\n",i,v->name?v->name:"-",v->type_name?v->type_name:"?",v->window?" window":"",v->lent?" lent":"",v->view?" view":"",v->parts?" parts":"",v->refs); }
}
static void show_loans(const Borrow *bc,int set) {
    for (int k=set;k;k=bc->nodes[k].next) { LoanNode n=bc->nodes[k]; fprintf(stderr," %s%d%s%s@%d",n.kind==BORROWED_MUT?n.read_only?"r":"m":"",n.origin,n.through?"*":"",n.exact?"!":"",n.depth); if (n.part) fprintf(stderr,".%s",bc->parts[n.part-1]); if (n.at) fprintf(stderr," in .%s",bc->parts[n.at-1]); }
}
static void show_step(const Borrow *bc,const MirBlock *b,int j,const Place *p) {
    const MirInst *in=&b->insts[j];
    for (int i=0;i<bc->n;i++) if (p[i].loans) { fprintf(stderr,"      %d:",i); show_loans(bc,p[i].loans); fputc('\n',stderr); }
    int op=(int)in->op; char number[16]; snprintf(number,sizeof(number),"op%d",op);
    fprintf(stderr,"  b%d.%d %s %s dst=%d src=%d,%d part=%s line %d\n",b->id,j,op<(int)(sizeof(op_names)/sizeof(op_names[0]))?op_names[op]:number,in->str_val?in->str_val:"",in->dst,in->src1,in->src2,in->part?in->part:"",(int)in->span.start);
}
static bool keeps_going(void) { static int on=-1; if (on<0) on=getenv("CLACK_KEEP_GOING")!=NULL; return on; }
/* The errors so far are put aside, so that the next function is looked at. */
static void go_on(DiagList *d,int *aside) { if (keeps_going()) { *aside+=d->error_count; d->error_count=0; } }
