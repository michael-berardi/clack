/* Tasks on one thread (part of clack_thread.c for WebAssembly). See clack_wasm.h: a thread runs when another one waits, on top of it, and
 * that one goes on only when it is over. Where threads would sleep side by side, one that sleeps longer than what is under it would so be
 * waited for although the other is ready first. Nothing may come out differently for that:
 *   - Of the arms of a select!, the one on top is stopped, as it will be when the one under it wins. If that does not win but waits again,
 *     longer than the first one would have slept, the assumption was wrong, and the program ends with a message.
 *   - Who waits with a time limit would find something there that came after it, and who sleeps would go on behind one that sleeps longer.
 *     The program ends with a message. Two that sleep equally long have no order anywhere: 5 ms more are nothing. */
static _Thread_local int64_t napping;  /* the end of a plain sleep */
#define pthread_cond_timedwait clack_w_timedwait  /* what it does besides is done here */
static bool one_thread_stops(int64_t at) {
    Self *s = self_get();
    ClackTaskState *t = s ? s->task : NULL;
    for (ClackTaskState *x = t; x && x->group; x = x->group->owner) {
        Group *g = x->group;
        if (atomic_load(&x->cancel) || g->winner == x->index) return false;  /* it is on its way out */
        if (g->winner != -1) { for (ClackTaskState *z = t;; z = z->group->owner) { lost(z); if (z == x) return true; } }  /* who waits for the arms would stop it now */
        if (g->assumed && at > g->assumed) clack_w_side_by_side();
        for (int i = 0; i < g->n; ++i) {
            ClackTaskState *y = g->tasks[i];
            if (y == x || !y->wakes || y->wakes >= at || atomic_load(&y->cancel)) continue;
            int64_t until = at == INT64_MAX ? 1 : at;
            if (!g->assumed || until < g->assumed) g->assumed = until;
            for (ClackTaskState *z = t;; z = z->group->owner) { lost(z); if (z == x) return true; }
        }
    }
    return false;
}
#define BEFORE_WAIT(until) \
    Self *self_ = self_get(); \
    int64_t at_ = until ? until : INT64_MAX; \
    if (self_ && self_->task) self_->task->wakes = at_; \
    if (!clack_w_queued()) { \
        if (one_thread_stops(at_)) { self_->task->wakes = 0; return; } \
        if (until) clack_w_in_time(at_); \
    } \
    ClackWasmUntil limit_ = {until && until == napping && until < INT64_MAX - 5000000 ? until + 5000000 : until, clack_w_limits}; \
    if (until) clack_w_limits = &limit_
#define AFTER_WAIT() (clack_w_limits = limit_.up, self_ && self_->task ? (void)(self_->task->wakes = 0) : (void)0)
