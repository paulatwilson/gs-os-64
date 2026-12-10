/* GS/OS 64 files: mounting the disk and opening files.
 * Housekeeping (Tidy, defrag) is done by ordinary programs, through the
 * system calls; the kernel only provides the disk operations. */

#include "files.h"
#include "kernel.h"
#include "hal.h"
#include "lock.h"
#include "virtio_blk.h"
#include "process.h"
#include "timer.h"
#include "log.h"
#include "swap.h"

static struct gsfs fs;
static bool mounted;

/* A new file id: the clock in milliseconds (the time of day at start-up,
 * plus the milliseconds since), then random bits. Called with the files
 * lock held. */
static void new_id(u8 id[16])
{
    static u64 start_ms;
    if (!start_ms)
        start_ms = hal_rtc_seconds() * 1000 - timer_ms();
    u8 random[10];
    random_fill(random, sizeof(random));
    gsfs_make_id(id, start_ms + timer_ms(), random);
}

static struct lock fs_lock;

struct gsfs *files_lock(void)
{
    u64 flags = irq_save();
    u32 mine = fs_lock.next++;
    while (fs_lock.serving != mine)
        task_wait_event(&fs_lock);
    irq_restore(flags);
    return &fs;
}

void files_unlock(void)
{
    u64 flags = irq_save();
    lock_give(&fs_lock);
    task_wake_event(&fs_lock);
    irq_restore(flags);
}

void files_enable_disk_irqs(void)
{
    int irq = virtio_blk_enable_irqs(task_wait_event, task_wake_event);
    if (irq >= 0)
        hal_irq_enable((u32)irq);
}

/* ---- Opening files ---- */

/* Opening a file is just finding it. Keeping files tidy is the job of
 * the Tidy program, not the kernel. */
int file_open(const char *path, struct gsfs_node *n)
{
    return gsfs_lookup(&fs, path, n);
}

/* ---- Start-up ---- */

void files_start(void)
{
    struct block_device *disk = virtio_blk_init();
    if (!disk) {
        kprintf("  " C_YELLOW "--" C_RESET "  No disk found\n");
        return;
    }
    kprintf("  " C_GREEN "ok" C_RESET "  Disk: %lu MB\n", disk->sectors / 2048);

    files_lock();
    fs.new_id = new_id;
    int err = gsfs_mount(&fs, disk, hal_rtc_seconds);
    files_unlock();
    if (err) {
        kprintf("  " C_RED "!!" C_RESET "  Volume: %s\n", gsfs_error(err));
        return;
    }
    mounted = true;
    if (fs.ix_rebuilt)
        kprintf("  " C_GREEN "ok" C_RESET "  Index: rebuilt, %lu items (the last change was cut short)\n",
                fs.ix_items);
    else if (fs.ix_bad)
        kprintf("  " C_YELLOW "--" C_RESET "  Index: can't be used\n");
    process_init(gsfs_volume_name(&fs));
    swap_init(&fs);
    log_crash_setup(disk, fs.sb.crash_start, fs.sb.crash_blocks);
    kprintf("  " C_GREEN "ok" C_RESET "  Volume: /%s, %lu MB free of %lu MB\n",
            gsfs_volume_name(&fs), gsfs_free_bytes(&fs) / (1024 * 1024),
            gsfs_total_bytes(&fs) / (1024 * 1024));
}

bool files_mounted(void)
{
    return mounted;
}

const char *files_volume_name(void)
{
    return gsfs_volume_name(&fs);
}

/* Fixed once the disk is mounted, so no lock is needed. */
const gs_id *files_builtin(enum gs_builtin which)
{
    return &gsfs_builtin(&fs)->id[which];
}
