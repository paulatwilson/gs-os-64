#include "swap.h"
#include "arch.h"
#include "gsfs.h"
#include "kernel.h"
#include "mmu.h"
#include "pmm.h"

#define SLOTS_PER_WORD 64

_Static_assert(GSFS_BLOCK_SIZE == PAGE_SIZE, "one swap block per page");

/* A set bit is free. Words before first_word are full. */
static u64 *free_slots;
static u64 slot_count;
static u64 word_count;
static u64 first_word;
static struct block_device *swap_disk;
static u64 swap_start;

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
