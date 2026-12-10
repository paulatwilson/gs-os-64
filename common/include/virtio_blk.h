#ifndef VIRTIO_BLK_H
#define VIRTIO_BLK_H

#include "block.h"

/* Finds the first virtio disk. Returns NULL if there isn't one. */
struct block_device *virtio_blk_init(void);

/* Switch from boot polling to task waits. Call with IRQs masked and no
 * requests outstanding. Returns the device IRQ to enable, or -1. */
int virtio_blk_enable_irqs(void (*wait)(const void *event),
                          void (*wake)(const void *event));
bool virtio_blk_interrupt(u32 irq);

/* Terminal panic path, with IRQs masked and scheduling stopped. */
int virtio_blk_panic_write(u64 sector, u32 count, const void *buf);

#endif
