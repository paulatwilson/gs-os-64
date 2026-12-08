/* GS/OS 64 network card: the kernel's side (see net.c). */
#ifndef NET_H
#define NET_H

#include "types.h"

struct process;

void net_start(void);                                   /* at start-up, after the interrupt controller */
bool net_interrupt(u32 irq);                            /* true if it was the network card's */
i64  net_call(struct process *p, u64 op, u64 a1, u64 a2);   /* GS_CALL_NET */
void net_release_for(int task_id);                      /* a program ended */

#endif
