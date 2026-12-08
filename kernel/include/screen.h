/* GS/OS 64 screen: the kernel's side (see screen.c). */
#ifndef SCREEN_H
#define SCREEN_H

#include "types.h"

struct process;

void screen_find(void);                                   /* at start-up, before the GPU */
void screen_start(void);                                  /* once the disk is mounted */
i64  screen_call(struct process *p, u64 op, u64 arg);    /* GS_CALL_SCREEN */
void screen_release_for(int task_id);                     /* a program ended */
int  screen_owner(u32 *width, u32 *height);               /* who has it open (0: nobody), and its size */

#endif
