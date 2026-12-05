/* GS/OS 64 memory blocks: memory a program asks for while it runs.
 *
 * A program starts with a fixed amount of memory: its code, its data and
 * a 64 KB stack. When it needs more (a text editor loading a file, say),
 * it asks for a block with GS_CALL_NEW_MEMORY and gets back the address
 * of fresh, zeroed pages in its own map, between HEAP_BASE and HEAP_END.
 * It hands a block back with GS_CALL_FREE_MEMORY, and the pages return
 * to the system straight away. Anything it still has when it ends is
 * given back with the rest of its map.
 *
 * Programs don't normally call these directly: malloc() and free() in
 * libgs share out blocks in smaller pieces.
 *
 * Each program keeps a list of its blocks, in address order. A new block
 * goes in the first gap big enough, always leaving one unmapped page
 * after each block. A program that runs off the end of a block hits that
 * page and is stopped, instead of quietly spoiling the next block. */

#include "process.h"
#include "gs_api.h"
#include "kernel.h"
#include "mmu.h"
#include "pmm.h"
#include "arch.h"

/* Always leave this much RAM for the system itself (2 MB), so one
 * program can't use up memory the kernel needs to keep going. */
#define RESERVE_PAGES 512

/* Takes pages [start, start + count) out of the program's map and frees them. */
static void unmap_pages(struct process *p, u64 start, u64 count)
{
    for (u64 i = 0; i < count; i++) {
        u64 pa = mmu_unmap(p->space, start + i * PAGE_SIZE);
        if (pa)
            page_free((void *)pa, 1);
    }
}

i64 memory_new(struct process *p, u64 bytes)
{
    if (!p)
        return GS_ERR_DENIED;
    if (bytes == 0 || bytes > HEAP_END - HEAP_BASE)
        return GS_ERR_TOO_BIG;
    u64 pages = (bytes + PAGE_SIZE - 1) / PAGE_SIZE;
    if (p->block_count == MAX_BLOCKS)
        return GS_ERR_TOO_MANY;
    if (pmm_free_pages() < pages + RESERVE_PAGES)
        return GS_ERR_NO_MEMORY;

    /* The first gap that fits, with a guard page after the block. */
    int slot = 0;
    u64 start = HEAP_BASE;
    for (; slot < p->block_count; slot++) {
        if (start + (pages + 1) * PAGE_SIZE <= p->blocks[slot].start)
            break;
        start = p->blocks[slot].start + (p->blocks[slot].pages + 1) * PAGE_SIZE;
    }
    if (start + pages * PAGE_SIZE > HEAP_END)
        return GS_ERR_NO_MEMORY;     /* no room left in its map */

    for (u64 i = 0; i < pages; i++) {
        void *page = page_alloc(1);  /* comes zeroed */
        if (!page || mmu_map(p->space, start + i * PAGE_SIZE, (u64)page, MAP_WRITE)) {
            if (page)
                page_free(page, 1);
            unmap_pages(p, start, i);
            return GS_ERR_NO_MEMORY;
        }
    }
    dsb();          /* the new table entries are in place before it uses them */
    isb();

    for (int i = p->block_count; i > slot; i--)
        p->blocks[i] = p->blocks[i - 1];
    p->blocks[slot] = (struct mem_block){ start, pages };
    p->block_count++;
    p->block_pages += pages;
    return (i64)start;
}

int memory_free(struct process *p, u64 address)
{
    if (!p)
        return GS_ERR_DENIED;
    for (int i = 0; i < p->block_count; i++) {
        if (p->blocks[i].start != address)
            continue;
        unmap_pages(p, address, p->blocks[i].pages);
        p->block_pages -= p->blocks[i].pages;
        for (int j = i; j < p->block_count - 1; j++)
            p->blocks[j] = p->blocks[j + 1];
        p->block_count--;
        return GS_OK;
    }
    return GS_ERR_BAD_ADDRESS;       /* not the start of one of its blocks */
}
