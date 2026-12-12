/* GS/OS 64 boot loader (step 9).
 *
 * Like the ProDOS boot code, its one job is to find the system on disk
 * and start it. It reads the GS/OS 64 volume, finds System/kernel
 * (type SYS), copies it into memory and jumps to it.
 *
 * It reuses the kernel's own disk driver and filesystem code. */

#include "kernel.h"
#include "hal.h"
#include "virtio_blk.h"
#include "gsfs.h"

#define KERNEL_PATH  "System/kernel"
#define LOAD_BUFFER  ((u8 *)0x50000000UL)       /* scratch space for the file */
#define LOAD_MAX     (64UL * 1024 * 1024)

/* Just enough of the ELF format to load a program. */
struct elf64_header {
    u8  ident[16];
    u16 type, machine;
    u32 version;
    u64 entry, phoff, shoff;
    u32 flags;
    u16 ehsize, phentsize, phnum, shentsize, shnum, shstrndx;
};

struct elf64_phdr {
    u32 type, flags;
    u64 offset, vaddr, paddr, filesz, memsz, align;
};

#define PT_LOAD       1
#define EM_AARCH64    183

/* `device_tree` goes to the kernel as it came to us (the kernel checks it). */
extern void loader_jump(u64 entry, u64 device_tree) __attribute__((noreturn));

static struct gsfs fs;

static void fail(const char *why)
{
    kprintf("  " C_RED "Can't start GS/OS 64: %s" C_RESET "\n", why);
    for (;;)
        __asm__ volatile("wfe");
}

void loader_main(u64 device_tree)
{
    hal_console_init();
    kprintf("\n  " C_GREY "GS/OS 64 boot loader" C_RESET "\n");

    struct block_device *disk = virtio_blk_init();
    if (!disk)
        fail("no disk found");

    int err = gsfs_mount(&fs, disk, NULL);
    if (err)
        fail(gsfs_error(err));

    struct gsfs_node kernel;
    err = gsfs_lookup(&fs, KERNEL_PATH, &kernel);
    if (err)
        fail("System/kernel not found");
    if (memcmp(kernel.e.type, "SYS", 4) != 0)
        fail("System/kernel is not a SYS file");
    if (kernel.e.data.size > LOAD_MAX)
        fail("kernel too big");

    i64 n = gsfs_read(&fs, &kernel, GSFS_DATA, 0, LOAD_BUFFER, kernel.e.data.size);
    if (n != (i64)kernel.e.data.size)
        fail("disk error reading the kernel");

    struct elf64_header *eh = (struct elf64_header *)LOAD_BUFFER;
    if (memcmp(eh->ident, "\x7f" "ELF", 4) != 0 || eh->machine != EM_AARCH64)
        fail("kernel is not a 64-bit ARM program");

    for (u16 i = 0; i < eh->phnum; i++) {
        struct elf64_phdr *ph = (struct elf64_phdr *)
            (LOAD_BUFFER + eh->phoff + (u64)i * eh->phentsize);
        if (ph->type != PT_LOAD)
            continue;
        memcpy((void *)ph->paddr, LOAD_BUFFER + ph->offset, ph->filesz);
        memset((u8 *)ph->paddr + ph->filesz, 0, ph->memsz - ph->filesz);
    }

    kprintf("  Loaded /%s/%s (%lu KB)\n", gsfs_volume_name(&fs), KERNEL_PATH,
            kernel.e.data.size / 1024);
    loader_jump(eh->entry, device_tree);
}
