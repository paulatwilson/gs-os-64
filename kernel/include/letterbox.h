/* GS/OS 64 letterboxes: messages between programs (see letterbox.c). */
#ifndef LETTERBOX_H
#define LETTERBOX_H

#include "types.h"

struct process;

i64  letterbox_call(struct process *p, u64 op, u64 a1, u64 a2, u64 a3);   /* GS_CALL_LETTERBOX */
void letterbox_release_for(int task);                                     /* a program ended */

#endif
