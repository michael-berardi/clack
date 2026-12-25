/* `clack check` after an edit looks only at what the edit can have changed (slice.c). */
#ifndef CLACK_SLICE_H
#define CLACK_SLICE_H
#include "clack.h"

typedef enum { SLICE_OFF, SLICE_LEARN, SLICE_PART } SliceMode;
extern SliceMode clack_slice;
extern bool clack_slice_again;  /* the same check comes once more: keep what it is to look at besides */

/* Functions that are to be checked though they are as they were: those that lie in one of these places. */
typedef struct ClackWish { const char *path; uint32_t start, end; } ClackWish;
extern const ClackWish *clack_wishes; extern int clack_wish_count;

/* What is known of the program from the last check that found no fault. SLICE_SAME: nothing has changed since; SLICE_SOME: a part is
 * ready to be checked; SLICE_ALL: all of it has to be, and is learned from. `question`: what else the answer depends on. */
typedef enum { SLICE_SAME, SLICE_SOME, SLICE_ALL } SliceAnswer;
SliceAnswer clack_slice_begin(const char *index_path, const char *question);
/* All of it is checked, and learned from. */
void clack_slice_learn(const char *index_path, const char *question);
/* After a check of all: writes what was learned. After one of a part: false if more may be affected than was looked at. */
bool clack_slice_end(const DiagList *d, const SourceSet *ss);
/* Whether each fault is in what was checked for its own sake, so that a check of all says the same. */
bool clack_about_types(const char *code);  /* a fault with this code is only sure when every type is worked out (driver.c) */
bool clack_slice_vouches(const DiagList *d, const SourceSet *ss);
bool clack_slice_more(const DiagList *d);
void clack_slice_stop(void);
int clack_slice_checked(int *all);  /* how many functions were checked, and how many there are */

/* ---- what the stages tell and ask ---- */
bool clack_slice_lex(Arena *arena, SourceSet *ss, int file_id, bool rust, TokenList *out, DiagList *diags);
void clack_slice_file(const SourceSet *ss, int file_id, const TokenList *tokens);
void clack_slice_module(const SourceSet *ss, Span at, int file_id);
void clack_slice_outside(const char *kind, const char *name, bool there);  /* "env" or "file" */
void clack_slice_program(bool *abstract, bool *methods);
bool clack_slice_new_use(const SourceSet *ss, Span at);
void clack_slice_effects(const SourceSet *ss, SemaProgram *p, unsigned *effects, bool done);
void clack_slice_stops(const SemaProgram *p, bool *stops, bool *aborts, bool done);
bool clack_slice_facts(const Item *fn, unsigned char *keeps, unsigned char *gives, bool done);  /* false: nothing is known of it */
void clack_slice_stays(const Item *fn, int param, bool *stays, bool done);
void clack_slice_places(const SemaProgram *p);          /* before views.h goes over the program */
void clack_slice_comes(const Item *fn, const unsigned char *texts, int what);
void clack_slice_viewed(const SemaProgram *p);
#endif
