/* Shares: memory two or more programs can all see.
 *
 * A program makes a share (a block of fresh, zeroed pages, mapped into
 * its own memory), gives it to another program by task id, and tells
 * that program the share's number, usually by letterbox. The other
 * program opens it, and the same pages appear in its map. Nothing is
 * copied: both are looking at the same memory. First user: a window's
 * pictures, drawn by the program and read by the window server.
 *
 * Paul's choices (6 Dec 2026):
 *   - The maker makes it and gives it (like macOS's IOSurface and
 *     Wayland), rather than the window server lending it. So the memory
 *     counts against the maker, and only the maker may give it.
 *   - It can be given read-only, so the window server can't change a
 *     program's picture.
 *   - It lasts until everyone holding it, or given it, has dropped it or
 *     ended; then the pages go back to the system.
 *
 * Limits: each program may hold GS_SHARE_HOLDS shares (made, given or
 * open), and the table has room for every program's, so one program can
 * never use up the places others need. Each share has HOLDERS places. */

#include "gs_api.h"
#include "process.h"
#include "sched.h"
#include "lock.h"
#include "pmm.h"
#include "arch.h"
#include "kernel.h"

#define HOLDERS     4                       /* the maker and up to 3 others */
#define MAX_SHARES  (MAX_TASKS * GS_SHARE_HOLDS)

enum { FREE_PLACE = 0, GIVEN, OPEN };

struct holder {
    int  task;                              /* 0: free place */
    u8   state;                             /* GIVEN (not opened yet) or OPEN */
    bool write;
    bool maker;
    u64  at;                                /* where it's mapped, once OPEN */
};

struct share {
    i32   number;                           /* 0: free slot */
    u64   pages;
    u64  *pa;                               /* the pages, one physical address each */
    u64   list_pages;                       /* pages holding that list */
    u32   pins;                             /* GPU pictures using its memory (share_pin) */
    struct holder h[HOLDERS];
};

static struct share shares[MAX_SHARES];
static struct lock shares_lock;
static i32 next_number = 1;

/* ---- Helpers (call with the lock held) ---- */

static struct share *find(i32 number)
{
    if (number <= 0)
        return NULL;
    for (int i = 0; i < MAX_SHARES; i++)
        if (shares[i].number == number)
            return &shares[i];
    return NULL;
}

static struct holder *holder_of(struct share *s, int task)
{
    for (int i = 0; i < HOLDERS; i++)
        if (s->h[i].task == task)
            return &s->h[i];
    return NULL;
}

static int holdings(int task)
{
    int n = 0;
    for (int i = 0; i < MAX_SHARES; i++)
        if (shares[i].number && holder_of(&shares[i], task))
            n++;
    return n;
}

static bool nobody_holds(const struct share *s)
{
    if (s->pins)
        return false;                       /* a GPU picture still uses it */
    for (int i = 0; i < HOLDERS; i++)
        if (s->h[i].task)
            return false;
    return true;
}

static void free_pages(u64 *pa, u64 pages, u64 list_pages)
{
    for (u64 i = 0; i < pages; i++)
        if (pa[i])
            page_free((void *)pa[i], 1);
    page_free(pa, list_pages);
}

/* Lets go of `task`'s place in slot `s` (lock held). Returns where it was
 * mapped (0 if it was only given), and moves the share's pages into
 * *gone if nobody holds it any more, for freeing once unlocked. */
static u64 let_go(struct share *s, struct holder *h, struct share *gone)
{
    u64 at = h->state == OPEN ? h->at : 0;
    *h = (struct holder){ 0 };
    gone->number = 0;
    if (nobody_holds(s)) {
        *gone = *s;
        *s = (struct share){ 0 };
    }
    return at;
}

/* ---- The calls ---- */

static i64 share_make(struct process *p, int me, u64 bytes, u64 info_u)
{
    if (bytes == 0 || bytes > GS_SHARE_MAX)
        return GS_ERR_TOO_BIG;
    if (!user_range_ok(p, info_u, sizeof(struct gs_share_info), true))
        return GS_ERR_BAD_ADDRESS;
    u64 pages = (bytes + PAGE_SIZE - 1) / PAGE_SIZE;
    u64 list_pages = (pages * sizeof(u64) + PAGE_SIZE - 1) / PAGE_SIZE;
    if (!memory_room(pages + list_pages))
        return GS_ERR_NO_MEMORY;

    lock_take(&shares_lock);
    bool full = holdings(me) >= GS_SHARE_HOLDS;
    lock_give(&shares_lock);
    if (full)
        return GS_ERR_TOO_MANY;

    u64 *pa = page_alloc(list_pages);       /* comes zeroed */
    if (!pa)
        return GS_ERR_NO_MEMORY;
    for (u64 i = 0; i < pages; i++) {
        pa[i] = (u64)page_alloc(1);
        if (!pa[i]) {
            free_pages(pa, i, list_pages);
            return GS_ERR_NO_MEMORY;
        }
    }

    i64 at = memory_map_share(p, pa, pages, true, true);
    if (at < 0) {
        free_pages(pa, pages, list_pages);
        return at;
    }

    lock_take(&shares_lock);
    struct share *s = NULL;
    for (int i = 0; i < MAX_SHARES && !s; i++)
        if (!shares[i].number)
            s = &shares[i];
    if (s) {
        i32 n = next_number;
        while (find(n) || n <= 0)            /* never two shares with one number */
            n = n >= 0x7fffffff ? 1 : n + 1;
        next_number = n >= 0x7fffffff ? 1 : n + 1;
        *s = (struct share){ .number = n, .pages = pages, .pa = pa, .list_pages = list_pages,
                              .h = { { me, OPEN, true, true, (u64)at } } };
    }
    lock_give(&shares_lock);

    if (!s) {                                /* can't happen: room for everyone's */
        memory_unmap_share(p, (u64)at);
        free_pages(pa, pages, list_pages);
        return GS_ERR_TOO_MANY;
    }
    struct gs_share_info info = { s->number, 1, (u64)at, pages * PAGE_SIZE };
    copy_to_user(p, info_u, &info, sizeof(info));
    return info.number;
}

static i64 share_give(int me, i32 number, int task, u64 flags)
{
    if (flags & ~(u64)GS_SHARE_READ_ONLY)
        return GS_ERR_BAD_CALL;
    if (task == me)
        return GS_ERR_BAD_CALL;
    u64 irq = irq_save();
    struct task *t = task_find(task);
    bool alive = t && t->proc && t->state != TASK_DONE;
    irq_restore(irq);

    i64 r = GS_OK;
    lock_take(&shares_lock);
    struct share *s = find(number);
    struct holder *mine = s ? holder_of(s, me) : NULL;
    if (!s)
        r = GS_ERR_NOT_FOUND;
    else if (!mine || !mine->maker)
        r = GS_ERR_DENIED;                   /* only the maker gives it */
    else if (!alive)
        r = GS_ERR_NO_TASK;
    else {
        struct holder *h = holder_of(s, task);
        if (h) {
            if (h->state == OPEN)
                r = GS_ERR_EXISTS;           /* already in its memory */
            else
                h->write = !(flags & GS_SHARE_READ_ONLY);
        } else if (holdings(task) >= GS_SHARE_HOLDS) {
            r = GS_ERR_TOO_MANY;
        } else {
            h = holder_of(s, 0);
            if (!h)
                r = GS_ERR_TOO_MANY;
            else
                *h = (struct holder){ task, GIVEN, !(flags & GS_SHARE_READ_ONLY), false, 0 };
        }
    }
    lock_give(&shares_lock);
    return r;
}

static i64 share_open(struct process *p, int me, i32 number, u64 info_u)
{
    if (!user_range_ok(p, info_u, sizeof(struct gs_share_info), true))
        return GS_ERR_BAD_ADDRESS;
    lock_take(&shares_lock);
    struct share *s = find(number);
    struct holder *h = s ? holder_of(s, me) : NULL;
    if (!h) {
        lock_give(&shares_lock);
        return s ? GS_ERR_DENIED : GS_ERR_NOT_FOUND;
    }
    struct gs_share_info info = { number, h->write, h->at, s->pages * PAGE_SIZE };
    bool opened = h->state == OPEN;
    const u64 *pa = s->pa;
    u64 pages = s->pages;
    lock_give(&shares_lock);

    /* Only this program changes its own place, and while it holds a place
     * the share can't go away, so the pages are safe to map unlocked. */
    if (!opened) {
        i64 at = memory_map_share(p, pa, pages, info.writable, false);
        if (at < 0)
            return at;
        lock_take(&shares_lock);
        h->state = OPEN;
        h->at = (u64)at;
        lock_give(&shares_lock);
        info.address = (u64)at;
    }
    copy_to_user(p, info_u, &info, sizeof(info));
    return GS_OK;
}

static i64 share_drop(struct process *p, int me, i32 number)
{
    struct share gone;
    lock_take(&shares_lock);
    struct share *s = find(number);
    struct holder *h = s ? holder_of(s, me) : NULL;
    if (!h) {
        lock_give(&shares_lock);
        return GS_ERR_NOT_FOUND;
    }
    u64 at = let_go(s, h, &gone);
    lock_give(&shares_lock);

    if (at)
        memory_unmap_share(p, at);
    if (gone.number)
        free_pages(gone.pa, gone.pages, gone.list_pages);
    return GS_OK;
}

i64 share_call(struct process *p, u64 op, u64 a1, u64 a2, u64 a3)
{
    if (!p)
        return GS_ERR_DENIED;
    int me = task_current()->id;
    switch (op) {
    case GS_SHARE_MAKE: return share_make(p, me, a1, a2);
    case GS_SHARE_GIVE: return share_give(me, (i32)a1, (int)a2, a3);
    case GS_SHARE_OPEN: return share_open(p, me, (i32)a1, a2);
    case GS_SHARE_DROP: return share_drop(p, me, (i32)a1);
    }
    return GS_ERR_BAD_CALL;
}

/* ---- For GPU pictures (gpu.c) ----
 * A picture keeps its share's memory alive until it's dropped, even if
 * the program drops the share first. */
i64 share_pin(int task, i32 number, const u64 **pa, u64 *pages, bool *writable)
{
    lock_take(&shares_lock);
    struct share *s = find(number);
    struct holder *h = s ? holder_of(s, task) : NULL;
    if (!h || h->state != OPEN) {
        lock_give(&shares_lock);
        return GS_ERR_NOT_FOUND;
    }
    s->pins++;
    *pa = s->pa;
    *pages = s->pages;
    *writable = h->write;
    lock_give(&shares_lock);
    return GS_OK;
}

void share_unpin(i32 number)
{
    struct share gone = { 0 };
    lock_take(&shares_lock);
    struct share *s = find(number);
    if (s && s->pins) {
        s->pins--;
        if (nobody_holds(s)) {
            gone = *s;
            *s = (struct share){ 0 };
        }
    }
    lock_give(&shares_lock);
    if (gone.number)
        free_pages(gone.pa, gone.pages, gone.list_pages);
}

/* A program is ending: let go of everything it holds or was given,
 * before its map is freed (so share pages are unmapped, never freed with
 * the rest of its memory). */
void share_release_for(int task, struct process *p)
{
    for (int i = 0; i < MAX_SHARES; i++) {
        struct share gone;
        u64 at = 0;
        bool held = false;
        lock_take(&shares_lock);
        struct holder *h = shares[i].number ? holder_of(&shares[i], task) : NULL;
        if (h) {
            held = true;
            at = let_go(&shares[i], h, &gone);
        }
        lock_give(&shares_lock);
        if (!held)
            continue;
        if (at && p)
            memory_unmap_share(p, at);
        if (gone.number)
            free_pages(gone.pa, gone.pages, gone.list_pages);
    }
}
