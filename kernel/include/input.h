/* GS/OS 64 keyboard and pointer: the kernel's side (see input.c). */
#ifndef INPUT_H
#define INPUT_H

#include "types.h"

struct process;

void input_start(void);                                        /* at start-up, after the interrupt controller */
bool input_interrupt(u32 irq);                                 /* true if it was an input device's */
i64  input_call(struct process *p, u64 op, u64 a1, u64 a2, u64 a3);   /* GS_CALL_INPUT */
void input_release_for(int task_id);
int  input_owner(void);                                        /* task id holding input, 0 if none */                           /* a program ended */

#endif
