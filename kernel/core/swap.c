#include "swap.h"
#include "arch.h"
#include "gsfs.h"
#include "kernel.h"
#include "pmm.h"

#define SLOTS_PER_WORD 64

_Static_assert(GSFS_BLOCK_SIZE == PAGE_SIZE, "one swap block per page");

/* A set bit is free. Words before first_word are full. */
static u64 *free_slots;
static u64 slot_count;
static u64 word_count;
static u64 first_word;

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
