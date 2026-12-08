/* QEMU virt board: the virtio-mmio registers.
 * virtio is the standard way virtual machines offer hardware. QEMU's
 * virt board has 32 virtio slots; each device (the disk, the screen)
 * sits in one and is driven through these registers (version 2, the
 * modern layout). Shared by the disk driver and the screen driver. */
#ifndef VIRTIO_MMIO_H
#define VIRTIO_MMIO_H

#define VIRTIO_MAGIC_VALUE         0x000
#define VIRTIO_VERSION             0x004
#define VIRTIO_DEVICE_ID           0x008
#define VIRTIO_DEVICE_FEATURES     0x010
#define VIRTIO_DEVICE_FEATURES_SEL 0x014
#define VIRTIO_DRIVER_FEATURES     0x020
#define VIRTIO_DRIVER_FEATURES_SEL 0x024
#define VIRTIO_QUEUE_SEL           0x030
#define VIRTIO_QUEUE_NUM_MAX       0x034
#define VIRTIO_QUEUE_NUM           0x038
#define VIRTIO_QUEUE_READY         0x044
#define VIRTIO_QUEUE_NOTIFY        0x050
#define VIRTIO_INTERRUPT_STATUS    0x060
#define VIRTIO_INTERRUPT_ACK       0x064
#define VIRTIO_STATUS              0x070
#define VIRTIO_QUEUE_DESC_LOW      0x080
#define VIRTIO_QUEUE_DESC_HIGH     0x084
#define VIRTIO_QUEUE_AVAIL_LOW     0x090
#define VIRTIO_QUEUE_AVAIL_HIGH    0x094
#define VIRTIO_QUEUE_USED_LOW      0x0a0
#define VIRTIO_QUEUE_USED_HIGH     0x0a4
#define VIRTIO_CONFIG              0x100

#define VIRTIO_MAGIC        0x74726976     /* "virt" */
#define VIRTIO_DEVICE_NET   1
#define VIRTIO_DEVICE_BLOCK 2
#define VIRTIO_DEVICE_GPU   16
#define VIRTIO_DEVICE_INPUT 18

#define VIRTIO_STATUS_ACK         1
#define VIRTIO_STATUS_DRIVER      2
#define VIRTIO_STATUS_DRIVER_OK   4
#define VIRTIO_STATUS_FEATURES_OK 8

#define VIRTIO_FEATURE_VERSION_1  (1u << 0)   /* bit 32, in the upper word */

#define VIRTQ_DESC_NEXT   1
#define VIRTQ_DESC_WRITE  2                   /* the device writes this buffer */

#endif
