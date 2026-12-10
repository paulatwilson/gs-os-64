/* QEMU virt board: what the screen driver (screen.c) shares with the
 * GPU driver (gpu.c). They are one card with one command queue. */
#ifndef VIRTIO_GPU_H
#define VIRTIO_GPU_H

#include "types.h"

void virtio_gpu_enable_irqs(void (*wait)(const void *, u64),
                            void (*wake)(const void *), u64 (*ticks)(void));
bool virtio_gpu_interrupt(u32 irq);
void virtio_gpu_fail(void);

/* Every command and answer starts with this. */
struct virtio_gpu_hdr {
    u32 type;
    u32 flags;                      /* VIRTIO_GPU_FLAG_FENCE: answer once the GPU has finished */
    u64 fence_id;
    u32 ctx_id;
    u8  ring_idx;
    u8  padding[3];
};

#define VIRTIO_GPU_FLAG_FENCE    1
#define VIRTIO_GPU_RESP_OK       0x1100

/* Send a command in one or two pieces (b may be NULL) and wait for the
 * answer. Returns the answer's type, or 0. */
u32  virtio_gpu_send(const void *a, u32 alen, const void *b, u32 blen, u32 answer_len);
/* The card agreed to 3D (virgl). */
bool virtio_gpu_has_3d(void);
/* Screen 0 shows picture `id` (the screen's size) from now on, and this
 * area of it is put on screen. */
int  virtio_gpu_show(u32 id, u32 x, u32 y, u32 w, u32 h);
/* Picture `id` is going: if it's on screen, the screen's own picture
 * goes back. */
void virtio_gpu_unshow(u32 id);

#endif
