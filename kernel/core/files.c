/* GS/OS 64 files: mounting the disk and opening files.
 * Housekeeping (Tidy, defrag) is done by ordinary programs, through the
 * system calls; the kernel only provides the disk operations. */

#include "files.h"
#include "kernel.h"
#include "hal.h"
#include "lock.h"
#include "virtio_blk.h"
#include "process.h"

static struct gsfs fs;
static bool mounted;
static struct lock fs_lock;

struct gsfs *files_lock(void)
{
    lock_take(&fs_lock);
    return &fs;
}

void files_unlock(void)
{
    lock_give(&fs_lock);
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
    int err = gsfs_mount(&fs, disk, hal_rtc_seconds);
    files_unlock();
    if (err) {
        kprintf("  " C_RED "!!" C_RESET "  Volume: %s\n", gsfs_error(err));
        return;
    }
    if (gsfs_needs_upgrade(&fs)) {
        files_lock();
        err = gsfs_upgrade(&fs);
        files_unlock();
        if (err) {
            kprintf("  " C_RED "!!" C_RESET "  Volume upgrade: %s\n", gsfs_error(err));
            return;
        }
        kprintf("  " C_GREEN "ok" C_RESET "  Volume upgraded to the new access letters\n");
    }
    mounted = true;
    process_init(gsfs_volume_name(&fs));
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
