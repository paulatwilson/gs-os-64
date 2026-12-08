/* One virtio-rng request at boot, before interrupts or other callers.
 * Keep the DMA storage alive even if a slow device misses the deadline. */
#include "hal.h"
#include "arch.h"
#include "board.h"
#include "virtio_mmio.h"

static struct {
    u64 addr;
    u32 len;
    u16 flags, next;
} desc __attribute__((aligned(16)));
static struct {
    u16 flags, idx, ring, event;
} avail __attribute__((aligned(2)));
static volatile struct {
    u16 flags, idx;
    u32 id, len;
    u16 event;
} used __attribute__((aligned(4)));
static u8 bytes[32];

static void queue_address(volatile u32 *regs, int low, const volatile void *address)
{
    regs[low / 4] = (u32)(u64)address;
    regs[low / 4 + 1] = (u32)((u64)address >> 32);
}

bool hal_entropy_seed(u8 seed[32])
{
    for (u64 slot = 0; slot < VIRTIO_MMIO_COUNT; ++slot) {
        volatile u32 *r = (volatile u32 *)(VIRTIO_MMIO_BASE + slot * VIRTIO_MMIO_STRIDE);
        if (r[VIRTIO_MAGIC_VALUE / 4] != VIRTIO_MAGIC || r[VIRTIO_DEVICE_ID / 4] != 4 ||
            r[VIRTIO_VERSION / 4] != 2)
            continue;
        r[VIRTIO_STATUS / 4] = 0;
        r[VIRTIO_STATUS / 4] = 1;
        r[VIRTIO_STATUS / 4] = 3;
        r[VIRTIO_DEVICE_FEATURES_SEL / 4] = 1;
        if (!(r[VIRTIO_DEVICE_FEATURES / 4] & VIRTIO_FEATURE_VERSION_1))
            return false;
        r[VIRTIO_DRIVER_FEATURES_SEL / 4] = 0;
        r[VIRTIO_DRIVER_FEATURES / 4] = 0;
        r[VIRTIO_DRIVER_FEATURES_SEL / 4] = 1;
        r[VIRTIO_DRIVER_FEATURES / 4] = VIRTIO_FEATURE_VERSION_1;
        r[VIRTIO_STATUS / 4] = 11;
        if (!(r[VIRTIO_STATUS / 4] & VIRTIO_STATUS_FEATURES_OK))
            return false;
        r[VIRTIO_QUEUE_SEL / 4] = 0;
        if (r[VIRTIO_QUEUE_NUM_MAX / 4] < 1)
            return false;
        r[VIRTIO_QUEUE_NUM / 4] = 1;
        queue_address(r, VIRTIO_QUEUE_DESC_LOW, &desc);
        queue_address(r, VIRTIO_QUEUE_AVAIL_LOW, &avail);
        queue_address(r, VIRTIO_QUEUE_USED_LOW, &used);
        r[VIRTIO_QUEUE_READY / 4] = 1;
        r[VIRTIO_STATUS / 4] = 15;
        avail.flags = 1; /* polled, no interrupt */
        usize have = 0;
        u64 start = read_sysreg(cntvct_el0);
        while (have < sizeof(bytes)) {
            desc.addr = (u64)(bytes + have);
            desc.len = sizeof(bytes) - have;
            desc.flags = VIRTQ_DESC_WRITE;
            dsb();
            ++avail.idx;
            dsb();
            r[VIRTIO_QUEUE_NOTIFY / 4] = 0;
            while (used.idx != avail.idx)
                if (read_sysreg(cntvct_el0) - start > read_sysreg(cntfrq_el0) * 2)
                    return false;
            dsb();
            u32 n = used.len;
            if (used.id || !n || n > desc.len)
                return false;
            have += n;
        }
        for (usize i = 0; i < sizeof(bytes); ++i) {
            seed[i] = bytes[i];
            ((volatile u8 *)bytes)[i] = 0;
        }
        return true;
    }
    return false;
}
