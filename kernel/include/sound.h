/* GS/OS 64 sound: the kernel's side (see sound.c). */
#ifndef SOUND_H
#define SOUND_H

#include "types.h"

struct process;

void sound_start(void);                                   /* at start-up */
void sound_tick(void);                                    /* every timer tick */
i64  sound_call(struct process *p, u64 op, u64 arg);     /* GS_CALL_SOUND */

#endif
