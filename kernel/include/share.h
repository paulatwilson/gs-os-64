/* Shares: memory two or more programs can all see (share.c). */
#ifndef SHARE_H
#define SHARE_H

#include "types.h"

struct process;

i64  share_call(struct process *p, u64 op, u64 a1, u64 a2, u64 a3);   /* GS_CALL_SHARE */
/* A program is ending: let go of its shares before its map is freed. */
void share_release_for(int task, struct process *p);

#endif
