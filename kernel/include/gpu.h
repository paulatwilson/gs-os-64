/* GS/OS 64 GPU: the kernel's side (see gpu.c). */
#ifndef GPU_H
#define GPU_H

#include "types.h"

struct process;

void gpu_start(void);                                             /* at start-up, after the screen */
i64  gpu_call(struct process *p, u64 op, u64 a1, u64 a2, u64 a3); /* GS_CALL_GPU */
void gpu_release_for(int task);                                   /* a program ended */

#endif
