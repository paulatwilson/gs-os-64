#ifndef VIRTIO_BLK_H
#define VIRTIO_BLK_H

#include "block.h"

/* Finds the first virtio disk. Returns NULL if there isn't one. */
struct block_device *virtio_blk_init(void);

#endif
