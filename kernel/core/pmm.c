/* GS/OS 64 memory manager (step 4).
 * Keeps one bit per 4 KB page of RAM: 1 = in use, 0 = free.
 * Pages holding the kernel itself are marked in use at start. */

#include "pmm.h"
#include "hal.h"
#include "arch.h"
#include "kernel.h"

#define MAX_PAGES (1UL << 20)          /* up to 4 GB of RAM */

static u8 bitmap[MAX_PAGES / 8];
static u64 ram_base;
static usize total_pages;
static usize free_pages;
static usize first_free;               /* no free page comes before this one */

extern char __kernel_end[];

static bool used(usize i)      { return bitmap[i / 8] & (1 << (i % 8)); }
static void mark(usize i)      { bitmap[i / 8] |=  (u8)(1 << (i % 8)); }
static void unmark(usize i)    { bitmap[i / 8] &= (u8)~(1 << (i % 8)); }

void pmm_init(void)
{
    ram_base = hal_ram_base();
    total_pages = hal_ram_size() / PAGE_SIZE;
    if (total_pages > MAX_PAGES)
        total_pages = MAX_PAGES;

    /* Everything from the start of RAM to the end of the kernel is taken
     * (device tree, kernel code, data and this bitmap). */
    usize reserved = ((u64)__kernel_end - ram_base) / PAGE_SIZE;
    for (usize i = 0; i < reserved; i++)
        mark(i);
    free_pages = total_pages - reserved;
    first_free = reserved;
}

void *page_alloc(usize count)
{
    u64 flags = irq_save();
    usize run = 0;

    /* Start at the first free page, not the start of RAM: with memory
     * nearly full, searching from the start every time gets very slow. */
    for (usize i = first_free; i < total_pages; i++) {
        run = used(i) ? 0 : run + 1;
        if (run == count) {
            usize first = i + 1 - count;
            for (usize j = first; j <= i; j++)
                mark(j);
            free_pages -= count;
            if (first == first_free)
                while (first_free < total_pages && used(first_free))
                    first_free++;
            irq_restore(flags);
            void *p = (void *)(ram_base + first * PAGE_SIZE);
            memset(p, 0, count * PAGE_SIZE);
            return p;
        }
    }

    irq_restore(flags);
    return NULL;
}

void page_free(void *addr, usize count)
{
    u64 flags = irq_save();
    usize first = ((u64)addr - ram_base) / PAGE_SIZE;
    if (first < first_free)
        first_free = first;
    for (usize i = first; i < first + count; i++) {
        if (used(i)) {
            unmark(i);
            free_pages++;
        }
    }
    irq_restore(flags);
}

usize pmm_total_pages(void) { return total_pages; }
usize pmm_free_pages(void)  { return free_pages; }
