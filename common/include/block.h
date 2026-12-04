/* GS/OS 64 block devices: anything that stores data in fixed-size
 * sectors (QEMU's virtual disk, the Pi's SD card, a disk image file).
 * The filesystem only ever talks to this interface. */
#ifndef BLOCK_H
#define BLOCK_H

#include "types.h"

#define SECTOR_SIZE 512

struct block_device {
    const char *name;
    u64 sectors;                 /* size in 512-byte sectors */
    int (*read)(struct block_device *dev, u64 sector, u32 count, void *buf);
    int (*write)(struct block_device *dev, u64 sector, u32 count, const void *buf);
    void *priv;
};

#endif
