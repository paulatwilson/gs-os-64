#include "swap.h"
#include "arch.h"
#include "gsfs.h"
#include "hal.h"
#include "kernel.h"
#include "mmu.h"
#include "pmm.h"
#include "sched.h"

#define SLOTS_PER_WORD 64

_Static_assert(GSFS_BLOCK_SIZE == PAGE_SIZE, "one swap block per page");

/* A set bit is free. Words before first_word are full. */
static u64 *free_slots;
static u64 slot_count;
static u64 word_count;
static u64 first_word;
static struct block_device *swap_disk;
static u64 swap_start;

struct page_owner {
    u64 *space;
    u64 va;
};

/* Indexed by physical page. A program's address space is its identity
 * here, and its page-table teardown removes the entries. */
static struct page_owner *owners;
static u64 ram_start, ram_pages, clock_hand;
static int reclaimer;
static u64 wanted_free, reclaim_epoch;

void swap_init(const struct gsfs *fs)
{
    u64 start = fs->sb.swap_start;
    u64 blocks = fs->sb.swap_blocks;
    u64 total = fs->sb.total_blocks;
    if (!blocks) {
        kprintf("  Swap: disabled (no swap area)\n");
        return;
    }
    if (total > fs->dev->sectors / (GSFS_BLOCK_SIZE / SECTOR_SIZE) ||
        !start || start < fs->sb.bitmap_start ||
        start - fs->sb.bitmap_start < fs->sb.bitmap_blocks ||
        start >= total || blocks > total - start) {
        kprintf("  Swap: disabled (invalid swap area)\n");
        return;
    }

    u64 words = (blocks + SLOTS_PER_WORD - 1) / SLOTS_PER_WORD;
    usize bytes = words * sizeof(*free_slots);
    free_slots = page_alloc((bytes + PAGE_SIZE - 1) / PAGE_SIZE);
    if (!free_slots) {
        kprintf("  Swap: disabled (no memory for slot bitmap)\n");
        return;
    }
    memset(free_slots, 0xff, bytes);
    unsigned tail = blocks % SLOTS_PER_WORD;
    if (tail)
        free_slots[words - 1] = (1ULL << tail) - 1;
    slot_count = blocks;
    word_count = words;
    swap_disk = fs->dev;
    swap_start = start;
    kprintf("  Swap: %lu slots at block %lu\n", blocks, start);

    ram_start = hal_ram_base();
    ram_pages = pmm_total_pages();
    bytes = ram_pages * sizeof(*owners);
    owners = page_alloc((bytes + PAGE_SIZE - 1) / PAGE_SIZE);
    if (!owners)
        kprintf("  Swap eviction: disabled (no memory for page ownership)\n");
}

void swap_track_page(u64 *space, u64 va, u64 pa)
{
    u64 index = (pa - ram_start) / PAGE_SIZE;
    if (owners && index < ram_pages)
        owners[index] = (struct page_owner){ space, va & ~(PAGE_SIZE - 1) };
}

bool swap_untrack_page(u64 *space, u64 va, u64 pa)
{
    u64 index = (pa - ram_start) / PAGE_SIZE;
    if (!owners || index >= ram_pages || owners[index].space != space ||
        owners[index].va != (va & ~(PAGE_SIZE - 1)))
        return false;
    owners[index].space = NULL;
    return true;
}

bool swap_alloc(u64 *slot)
{
    u64 flags = irq_save();
    while (first_word < word_count && !free_slots[first_word])
        first_word++;
    bool found = first_word < word_count;
    if (found) {
        unsigned bit = __builtin_ctzll(free_slots[first_word]);
        free_slots[first_word] &= ~(1ULL << bit);
        *slot = first_word * SLOTS_PER_WORD + bit;
    }
    __asm__ volatile("" ::: "memory");
    irq_restore(flags);
    return found;
}

bool swap_release(u64 slot)
{
    if (slot >= slot_count)
        return false;
    u64 word = slot / SLOTS_PER_WORD;
    u64 mask = 1ULL << (slot % SLOTS_PER_WORD);
    u64 flags = irq_save();
    bool allocated = !(free_slots[word] & mask);
    if (allocated) {
        free_slots[word] |= mask;
        if (word < first_word)
            first_word = word;
    }
    __asm__ volatile("" ::: "memory");
    irq_restore(flags);
    return allocated;
}

/* One owner holds the entry and its slot until the DMA completes. */
static enum swap_fault restore_page(u64 *space, u64 va, u64 slot, u32 flags)
{
    const u32 sectors = GSFS_BLOCK_SIZE / SECTOR_SIZE;
    enum swap_fault result = SWAP_NO_MEMORY;
    /* Streaming faults can use RAM as fast as the worker frees it. Wait
     * at the reserve so page-ins do not drain the kernel's headroom. */
    if (pmm_free_pages() <= RESERVE_PAGES)
        swap_reclaim(RESERVE_PAGES + 1);
    void *page = page_alloc(1);
    if (page) {
        if (slot >= slot_count ||
            swap_disk->read(swap_disk, (swap_start + slot) * sectors, sectors, page)) {
            page_free(page, 1);
            page = NULL;
            result = SWAP_READ_ERROR;
        } else {
            if (flags & MAP_EXEC) {
                arch_push_code(page, PAGE_SIZE);
                arch_code_ready();
            }
            result = SWAP_RESTORED;
        }
    }
    mmu_end_swap_io(space, va, (u64)page);
    return result;
}

enum swap_fault swap_page_in(u64 *space, u64 va, u32 access)
{
    u64 irq = irq_save();
    u64 slot;
    u32 flags;
    enum swap_fault result = SWAP_BAD_ACCESS;
    if (mmu_lookup_swap(space, va, &slot, &flags) && (flags & access) == access) {
        if (!mmu_begin_swap_io(space, va, &slot, &flags)) {
            /* Another task restored the entry while we waited. */
            if (mmu_lookup(space, va, access == MAP_WRITE))
                result = SWAP_RESTORED;
        } else if ((flags & access) == access) {
            result = restore_page(space, va, slot, flags);
        } else {
            mmu_end_swap_io(space, va, 0);
        }
    }
    irq_restore(irq);
    return result;
}

/* Look at up to two revolutions. Short IRQ-masked batches keep the
 * ownership record stable from inspection through claiming a victim. */
static bool evict_one(u64 target)
{
    u64 slot;
    if (!swap_alloc(&slot))
        return false;
    bool recent = false;
    for (u64 scanned = 0; scanned < 2 * ram_pages && pmm_free_pages() < target;) {
        u64 irq = irq_save();
        for (u32 batch = 0; batch < 128 && scanned < 2 * ram_pages; batch++, scanned++) {
            u64 index = clock_hand++;
            if (clock_hand == ram_pages)
                clock_hand = 0;
            struct page_owner owner = owners[index];
            if (!owner.space)
                continue;
            u64 pa = ram_start + index * PAGE_SIZE;
            enum mmu_age age = mmu_age_page(owner.space, owner.va, pa);
            if (age == MMU_RECENT)
                recent = true;
            if (age != MMU_COLD)
                continue;

            pa = mmu_begin_eviction(owner.space, owner.va, slot);
            if (!pa)
                continue;
            const u32 sectors = GSFS_BLOCK_SIZE / SECTOR_SIZE;
            int err = swap_disk->write(swap_disk, (swap_start + slot) * sectors, sectors, (void *)pa);
            if (!err)
                page_free((void *)pa, 1);
            mmu_end_swap_io(owner.space, owner.va, err ? pa : 0);
            irq_restore(irq);
            return !err;
        }
        irq_restore(irq);
        if (scanned >= ram_pages && !recent)
            break;
    }
    swap_release(slot);
    return pmm_free_pages() >= target;
}

static bool reclaim_requested(void *unused)
{
    (void)unused;
    return wanted_free != 0;
}

static void reclaim_task(void)
{
    for (;;) {
        u64 irq = irq_save();
        u64 target = wanted_free;
        if (pmm_free_pages() < RESERVE_PAGES + 64 && target < RESERVE_PAGES + 128)
            target = RESERVE_PAGES + 128;
        irq_restore(irq);

        bool progress = true;
        while (pmm_free_pages() < target && (progress = evict_one(target))) {
            irq = irq_save();
            if (wanted_free > target)
                target = wanted_free;
            task_wake_event(&reclaim_epoch);
            irq_restore(irq);
        }

        irq = irq_save();
        if (progress && wanted_free > target) {
            irq_restore(irq);
            continue;
        }
        wanted_free = 0;
        reclaim_epoch++;
        task_wake_event(&reclaim_epoch);
        irq_restore(irq);
        task_sleep_unless(100, reclaim_requested, NULL);
    }
}

void swap_start_reclaimer(void)
{
    if (owners)
        reclaimer = task_create("Swap", reclaim_task);
}

bool swap_reclaim(u64 free_pages)
{
    u64 irq = irq_save();
    u64 epoch = reclaim_epoch;
    while (pmm_free_pages() < free_pages && free_pages <= ram_pages &&
           reclaimer > 0 && epoch == reclaim_epoch && !task_stopping()) {
        if (wanted_free < free_pages)
            wanted_free = free_pages;
        task_wake(reclaimer);
        task_wait_event(&reclaim_epoch);
    }
    bool ready = pmm_free_pages() >= free_pages;
    irq_restore(irq);
    return ready;
}
