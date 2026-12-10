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
 * Shares (share.c) sit in the list too: memory two programs both see,
 * mapped and taken away only by share.c, never freed here.
 *
 * The system can also lend a program some of its own memory (the screen's
 * framebuffer, for System/bootscreen). A lent block sits in the same list,
 * but taking it back only unmaps it: its pages are never freed, because
 * they were never the program's.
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
#include "swap.h"

/* Takes pages [start, start + count) out of the program's map, and frees
 * them unless they were lent. */
static void unmap_pages(struct process *p, u64 start, u64 count, bool lent)
{
    for (u64 i = 0; i < count; i++) {
        u64 pa = mmu_unmap(p->space, start + i * PAGE_SIZE);
        if (pa && !lent)
            page_free((void *)pa, 1);
    }
}

/* Where a new block of `pages` goes: the first gap that fits, with a
 * guard page after it. Returns the address and sets *slot, or 0. */
static u64 find_gap(struct process *p, u64 pages, int *slot)
{
    int i = 0;
    u64 start = HEAP_BASE;
    for (; i < p->block_count; i++) {
        if (start + (pages + 1) * PAGE_SIZE <= p->blocks[i].start)
            break;
        start = p->blocks[i].start + (p->blocks[i].pages + 1) * PAGE_SIZE;
    }
    if (start + pages * PAGE_SIZE > HEAP_END)
        return 0;                    /* no room left in its map */
    *slot = i;
    return start;
}

static void add_block(struct process *p, int slot, struct mem_block b)
{
    for (int i = p->block_count; i > slot; i--)
        p->blocks[i] = p->blocks[i - 1];
    p->blocks[slot] = b;
    p->block_count++;
    if (b.counted)
        p->block_pages += b.pages;
}

/* Take block i out of the map and the list. */
static void remove_block(struct process *p, int i)
{
    unmap_pages(p, p->blocks[i].start, p->blocks[i].pages, p->blocks[i].lent);
    if (p->blocks[i].counted)
        p->block_pages -= p->blocks[i].pages;
    for (int j = i; j < p->block_count - 1; j++)
        p->blocks[j] = p->blocks[j + 1];
    p->block_count--;
}

bool memory_room(u64 pages)
{
    return swap_reclaim(pages + RESERVE_PAGES);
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
    if (!memory_room(pages))
        return GS_ERR_NO_MEMORY;

    int slot;
    u64 start = find_gap(p, pages, &slot);
    if (!start)
        return GS_ERR_NO_MEMORY;

    for (u64 i = 0; i < pages; i++) {
        u64 irq = irq_save();
        /* Other tasks can allocate while a large block is being built. */
        void *page = memory_room(1) ? page_alloc(1) : NULL;
        irq_restore(irq);
        if (!page || mmu_map(p->space, start + i * PAGE_SIZE, (u64)page, MAP_WRITE | MAP_PAGEABLE)) {
            if (page)
                page_free(page, 1);
            unmap_pages(p, start, i, false);
            return GS_ERR_NO_MEMORY;
        }
    }
    dsb();          /* the new table entries are in place before it uses them */
    isb();

    add_block(p, slot, (struct mem_block){ start, pages, false, true, false });
    return (i64)start;
}

i64 memory_lend(struct process *p, u64 pa, u64 pages)
{
    if (!p)
        return GS_ERR_DENIED;
    if (p->block_count == MAX_BLOCKS)
        return GS_ERR_TOO_MANY;
    int slot;
    u64 start = find_gap(p, pages, &slot);
    if (!start)
        return GS_ERR_NO_MEMORY;

    for (u64 i = 0; i < pages; i++) {
        if (mmu_map(p->space, start + i * PAGE_SIZE, pa + i * PAGE_SIZE, MAP_WRITE)) {
            unmap_pages(p, start, i, true);
            return GS_ERR_NO_MEMORY;  /* no room for a page table */
        }
    }
    dsb();
    isb();

    add_block(p, slot, (struct mem_block){ start, pages, true, false, false });
    return (i64)start;
}

i64 memory_map_share(struct process *p, const u64 *pa, u64 pages, bool write, bool counted)
{
    if (p->block_count == MAX_BLOCKS)
        return GS_ERR_TOO_MANY;
    int slot;
    u64 start = find_gap(p, pages, &slot);
    if (!start)
        return GS_ERR_NO_MEMORY;

    for (u64 i = 0; i < pages; i++) {
        if (mmu_map(p->space, start + i * PAGE_SIZE, pa[i], write ? MAP_WRITE : 0)) {
            unmap_pages(p, start, i, true);
            return GS_ERR_NO_MEMORY;  /* no room for a page table */
        }
    }
    dsb();
    isb();

    add_block(p, slot, (struct mem_block){ start, pages, true, counted, true });
    return (i64)start;
}

void memory_unmap_share(struct process *p, u64 address)
{
    for (int i = 0; i < p->block_count; i++)
        if (p->blocks[i].start == address && p->blocks[i].share) {
            remove_block(p, i);
            return;
        }
}

void memory_take_back_lent(struct process *p)
{
    for (int i = 0; i < p->block_count; ) {
        if (p->blocks[i].lent)
            remove_block(p, i);       /* moves the rest down */
        else
            i++;
    }
}

int memory_free(struct process *p, u64 address)
{
    if (!p)
        return GS_ERR_DENIED;
    for (int i = 0; i < p->block_count; i++) {
        if (p->blocks[i].start != address)
            continue;
        if (p->blocks[i].share)
            return GS_ERR_BAD_ADDRESS;   /* a share: drop it (GS_SHARE_DROP) */
        remove_block(p, i);
        return GS_OK;
    }
    return GS_ERR_BAD_ADDRESS;       /* not the start of one of its blocks */
}
