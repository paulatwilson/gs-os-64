/* libgs memory: malloc, calloc, realloc and free.
 *
 * The system hands out memory in blocks of whole 4 KB pages
 * (gs_new_memory). That's too coarse for everyday use, such as one line
 * of text, so this shares blocks out in smaller pieces.
 *
 *   - Small pieces (up to 32 KB) come in 12 sizes: 16, 32, 64 ... 32768
 *     bytes. A request is rounded up to the next size. Pieces are cut
 *     from pools: the first is 64 KB, and each new one is twice the size
 *     of the last, up to 1 MB, so a program that uses lots of small
 *     pieces doesn't need lots of blocks. A freed piece goes on a list
 *     for its size, ready to be used again. Its memory stays with the
 *     program.
 *   - Big pieces (over 32 KB) get a block of their own from the system,
 *     and freeing one gives the block straight back.
 *
 * Every piece starts with a small header that says which kind it is and
 * how big, so free() and realloc() know what they've been given. */

#include "gs.h"

#define SIZES      12
#define SMALLEST   16                     /* size 0 is 16 bytes; each is double */
#define BIGGEST    (SMALLEST << (SIZES - 1))
#define POOL_FIRST (64 * 1024)
#define POOL_MOST  (1024 * 1024)
#define BIG        0xb16                  /* `kind` of a piece with its own block */

struct header {                           /* 16 bytes, so pieces stay 16-aligned */
    u32 kind;                             /* 0 to SIZES-1, or BIG */
    u32 check;                            /* catches free() of something else */
    u64 size;                             /* bytes the program may use */
};

#define CHECK 0x6d656d21                  /* "mem!" */

struct free_piece {
    struct free_piece *next;
};

static struct free_piece *free_lists[SIZES];
static u8 *pool;                          /* the rest of the current pool */
static u64 pool_left;
static u64 pool_next = POOL_FIRST;        /* the size of the next pool */

static int size_for(u64 bytes)
{
    int i = 0;
    while ((u64)(SMALLEST << i) < bytes)
        i++;
    return i;
}

static void *new_small(int kind)
{
    u64 piece = sizeof(struct header) + ((u64)SMALLEST << kind);
    struct header *h;
    if (free_lists[kind]) {
        /* The list links pieces by the address the program used, just
         * after the header (see free), so step back to the header. */
        struct free_piece *f = free_lists[kind];
        free_lists[kind] = f->next;
        h = (struct header *)f - 1;
    } else {
        if (pool_left < piece) {
            /* The old pool's last few bytes are too small: start a new one. */
            u8 *fresh = gs_new_memory(pool_next);
            if (!fresh)
                return NULL;
            pool = fresh;
            pool_left = pool_next;
            if (pool_next < POOL_MOST)
                pool_next *= 2;
        }
        h = (struct header *)pool;
        pool += piece;
        pool_left -= piece;
    }
    h->kind = (u32)kind;
    h->check = CHECK;
    h->size = (u64)SMALLEST << kind;
    return h + 1;
}

void *malloc(usize bytes)
{
    if (bytes == 0)
        bytes = 1;
    if (bytes <= BIGGEST)
        return new_small(size_for(bytes));
    if (bytes > ((u64)1 << 40))
        return NULL;                      /* far too big; also stops overflow */
    struct header *h = gs_new_memory(sizeof(struct header) + bytes);
    if (!h)
        return NULL;
    h->kind = BIG;
    h->check = CHECK;
    h->size = bytes;
    return h + 1;
}

static struct header *header_of(void *p)
{
    struct header *h = (struct header *)p - 1;
    if (h->check != CHECK || (h->kind >= SIZES && h->kind != BIG)) {
        eprintf(C_RED "free: that isn't memory from malloc (%p)" C_RESET "\n", p);
        gs_exit(-3);
    }
    return h;
}

void free(void *p)
{
    if (!p)
        return;
    struct header *h = header_of(p);
    h->check = 0;                         /* a second free() of it is caught */
    if (h->kind == BIG) {
        gs_free_memory(h);
        return;
    }
    struct free_piece *f = p;
    f->next = free_lists[h->kind];
    free_lists[h->kind] = f;
}

void *calloc(usize count, usize size)
{
    if (size && count > ((u64)1 << 40) / size)
        return NULL;
    void *p = malloc(count * size);
    if (p)
        memset(p, 0, count * size);       /* reused pieces aren't clean */
    return p;
}

void *realloc(void *p, usize bytes)
{
    if (!p)
        return malloc(bytes);
    if (bytes == 0) {
        free(p);
        return NULL;
    }
    struct header *h = header_of(p);
    if (bytes <= h->size)
        return p;                         /* it already fits */
    void *bigger = malloc(bytes);
    if (!bigger)
        return NULL;                      /* the old piece is left as it was */
    memcpy(bigger, p, h->size);
    free(p);
    return bigger;
}
