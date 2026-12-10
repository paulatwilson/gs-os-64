/* GS/OS 64 GPU: the kernel's side (docs/gpu-spec.md).
 *
 * The kernel draws nothing and never reads a command list. Foundry, in
 * userland, writes the lists in the card's own language; the kernel only
 * looks after what each program may use:
 *
 *   - Each program that uses the GPU gets its own context. The card
 *     keeps contexts apart, and a list can only use pictures attached
 *     to its own context.
 *   - A picture is made from a share the program holds open. The share's
 *     memory is kept (pinned) until the picture is dropped, so the card
 *     never touches memory that has gone back to the system.
 *   - A program may hold GS_GPU_PICTURES pictures. Its share memory
 *     already counts against it.
 *   - Everything is let go when the program ends or crashes.
 *   - Lending (step 4): a program draws its window with the GPU into a
 *     picture made from the window's share. When the window server then
 *     makes a picture from that same share (same place and size), it
 *     gets the program's picture, not a copy: no dots move through
 *     memory. The rule: a picture of a share a program holds, made by
 *     another program that holds it too to draw into and from, is lent
 *     to it. The borrower
 *     may only draw from it: its uploads and downloads are refused (so
 *     the window server's uploads do nothing). The picture lasts until
 *     the last of them drops it.
 *
 *   - 3D (step 6): two more kinds of picture. A depth picture (how far
 *     each dot is) is only drawn into, never copied, so it has no
 *     upload or download. A data picture is one row of words the GPU
 *     reads (triangles' corners); it's uploaded like dots. Neither can
 *     be lent or shown.
 *
 * Any program may use it, apps included (Paul, 7 Dec 2026: it's for
 * games). With no GPU every call says GS_ERR_NOT_FOUND, and programs
 * draw with the CPU as before. */

#include "gpu.h"
#include "hal.h"
#include "gs_api.h"
#include "process.h"
#include "sched.h"
#include "share.h"
#include "pmm.h"
#include "lock.h"
#include "kernel.h"
#include "timer.h"
#include "screen.h"

#define MAX_PICTURES (MAX_TASKS * GS_GPU_PICTURES)
#define FIRST_ID     16                     /* the screen's own pictures are below */
#define LAST_ID      4095                   /* the driver keeps facts for ids up to here */
#define LIST_PAGES   (GS_GPU_LIST_MAX / PAGE_SIZE)

struct picture {
    u32 id;                                 /* 0: free slot */
    int task;
    i32 share;
    u32 offset, width, height;
    u32 use;                                /* GS_GPU_DRAW_FROM and/or _INTO */
    bool lent;                              /* borrowed from another program (see Lending) */
    u32 format;                             /* GS_GPU_... */
};

static u32 kind;                            /* HAL_GPU_..., NONE if there's no GPU */
static int ctx_task[MAX_TASKS];             /* context i + 1 belongs to this task, 0: free */
static struct picture pictures[MAX_PICTURES];
static u32 next_id = FIRST_ID;
static void *list_copy;                     /* the kernel's copy of a command list */
static struct lock gpu_lock;
static u64 busy_us;                         /* time spent in the card's calls, for the busy bar */

void gpu_start(void)
{
    kind = hal_gpu_kind();
    if (kind == HAL_GPU_NONE)
        return;
    list_copy = page_alloc(LIST_PAGES);
    if (!list_copy) {
        kind = HAL_GPU_NONE;
        return;
    }
    kprintf("  " C_GREEN "ok" C_RESET "  GPU: %s\n",
            kind == HAL_GPU_VIRGL ? "virtio-gpu in 3D (virgl)" : "VideoCore V3D");
}

/* ---- Helpers (lock held) ---- */

static u32 context_of(int task)
{
    for (int i = 0; i < MAX_TASKS; i++)
        if (ctx_task[i] == task)
            return (u32)i + 1;
    return 0;
}

static i64 open_context(int task, u32 *ctx)
{
    *ctx = context_of(task);
    if (*ctx)
        return GS_OK;
    for (int i = 0; i < MAX_TASKS; i++) {
        if (!ctx_task[i]) {
            if (hal_gpu_context((u32)i + 1, true))
                return GS_ERR_IO;
            ctx_task[i] = task;
            *ctx = (u32)i + 1;
            return GS_OK;
        }
    }
    return GS_ERR_TOO_MANY;                 /* can't happen: one per task */
}

static struct picture *find(int task, u32 id)
{
    for (int i = 0; i < MAX_PICTURES; i++)
        if (pictures[i].id == id && id && pictures[i].task == task)
            return &pictures[i];
    return NULL;
}

static bool id_in_use(u32 id)
{
    for (int i = 0; i < MAX_PICTURES; i++)
        if (pictures[i].id == id)
            return true;
    return false;
}

/* A fresh id, not reused soon: they go round FIRST_ID to LAST_ID. */
static u32 new_id(void)
{
    for (u32 tries = 0; tries <= LAST_ID - FIRST_ID; tries++) {
        u32 id = next_id;
        next_id = next_id == LAST_ID ? FIRST_ID : next_id + 1;
        if (!id_in_use(id))
            return id;
    }
    return 0;
}

/* How many programs hold picture `id` (it's lent to all but one). */
static int holders_of(u32 id)
{
    int n = 0;
    for (int i = 0; i < MAX_PICTURES; i++)
        if (pictures[i].id == id)
            n++;
    return n;
}

static i64 drop(u32 ctx, struct picture *pic)
{
    int bad = -1;
    if (!hal_gpu_failed()) {
        if (holders_of(pic->id) > 1) {
            bad = hal_gpu_picture_lend(ctx, pic->id, false);
        } else {
            bad = hal_gpu_picture_drop(ctx, pic->id);
        }
    }
    if (hal_gpu_dma_safe())
        share_unpin(pic->share);
    *pic = (struct picture){ 0 };
    return bad ? GS_ERR_IO : GS_OK;
}

/* ---- The calls ---- */

static i64 make_picture(struct process *p, int me, u64 info_u)
{
    struct gs_gpu_picture g;
    if (copy_from_user(p, &g, info_u, sizeof(g)))
        return GS_ERR_BAD_ADDRESS;
    /* Colours: up to GS_GPU_SIZE_MAX each way, drawn into and/or from.
     * Depths (3D): drawn into only. Data (3D): one row of up to
     * GS_GPU_DATA_MAX words, read only. */
    bool colour = g.format == GS_GPU_BGRX || g.format == GS_GPU_BGRA;
    bool data = g.format == GS_GPU_DATA;
    if (!g.width || !g.height || g.row_bytes % 4 || g.offset % 4 ||
        (!colour && !data && g.format != GS_GPU_DEPTH) ||
        (data ? g.width > GS_GPU_DATA_MAX || g.height != 1 || g.row_bytes != g.width * 4
              : g.width > GS_GPU_SIZE_MAX || g.height > GS_GPU_SIZE_MAX || g.row_bytes < g.width * 4) ||
        !g.use || (g.use & ~(GS_GPU_DRAW_FROM | GS_GPU_DRAW_INTO)) ||
        (g.format == GS_GPU_DEPTH && g.use != GS_GPU_DRAW_INTO) ||
        (data && g.use != GS_GPU_DRAW_FROM))
        return GS_ERR_BAD_CALL;

    int held = 0;
    struct picture *slot = NULL;
    for (int i = 0; i < MAX_PICTURES; i++) {
        if (pictures[i].id && pictures[i].task == me)
            held++;
        else if (!pictures[i].id && !slot)
            slot = &pictures[i];
    }
    if (held >= GS_GPU_PICTURES || !slot)
        return GS_ERR_TOO_MANY;

    u32 ctx;
    i64 r = open_context(me, &ctx);
    if (r)
        return r;

    /* Lending: another program already draws into a picture of this
     * very share, place and size. Borrow it, to draw from only. */
    if (g.use == GS_GPU_DRAW_FROM && colour) {
        for (int i = 0; i < MAX_PICTURES; i++) {
            struct picture *o = &pictures[i];
            if (!o->id || o->task == me || o->lent || o->use != (GS_GPU_DRAW_FROM | GS_GPU_DRAW_INTO) ||
                o->format != g.format ||
                o->share != g.share || o->offset != g.offset ||
                o->width != g.width || o->height != g.height)
                continue;
            const u64 *pa;
            u64 pages;
            bool writable;
            r = share_pin(me, g.share, &pa, &pages, &writable);   /* it must hold the share too */
            if (r)
                return r;
            if (hal_gpu_picture_lend(ctx, o->id, true)) {
                share_unpin(g.share);
                return GS_ERR_IO;
            }
            *slot = (struct picture){ o->id, me, g.share, g.offset, g.width, g.height,
                                      GS_GPU_DRAW_FROM, true, o->format };
            return o->id;
        }
    }

    u32 id = new_id();
    if (!id)
        return GS_ERR_TOO_MANY;

    const u64 *pa;
    u64 pages;
    bool writable;
    r = share_pin(me, g.share, &pa, &pages, &writable);
    if (r)
        return r;
    /* The dots must fit in the share, and the GPU may only write (by
     * drawing, then downloading) into a share the program may change. */
    u64 end = (u64)g.offset + (u64)(g.height - 1) * g.row_bytes + (u64)g.width * 4;
    if (end > pages * PAGE_SIZE || ((g.use & GS_GPU_DRAW_INTO) && !writable)) {
        share_unpin(g.share);
        return (g.use & GS_GPU_DRAW_INTO) && !writable ? GS_ERR_DENIED : GS_ERR_TOO_BIG;
    }

    u64 skip = g.offset / PAGE_SIZE;
    struct hal_gpu_picture hp = {
        .width = g.width, .height = g.height, .row_bytes = g.row_bytes,
        .format = g.format, .use = g.use,
        .first = g.offset % PAGE_SIZE,
        .pages = pa + skip,
        .page_count = pages - skip,
    };
    u64 work_pages = (HAL_GPU_WORK(hp.page_count) + PAGE_SIZE - 1) / PAGE_SIZE;
    hp.work = page_alloc(work_pages);
    hp.work_bytes = work_pages * PAGE_SIZE;
    if (!hp.work) {
        share_unpin(g.share);
        return GS_ERR_NO_MEMORY;
    }
    int bad = hal_gpu_picture(ctx, id, &hp);
    /* The attach request lends both the page list and the picture's
     * backing to the device. Quarantine them if reset is unconfirmed. */
    bool safe = hal_gpu_dma_safe();
    if (safe)
        page_free(hp.work, work_pages);
    if (bad) {
        if (safe)
            share_unpin(g.share);
        return GS_ERR_IO;
    }
    *slot = (struct picture){ id, me, g.share, g.offset, g.width, g.height, g.use, false, g.format };
    return id;
}

static i64 move_area(struct process *p, int me, u32 id, u64 rect_u, bool up)
{
    struct picture *pic = find(me, id);
    if (!pic)
        return GS_ERR_NOT_FOUND;
    if (pic->lent)
        return GS_ERR_DENIED;               /* its owner draws it */
    if (pic->format == GS_GPU_DEPTH)
        return GS_ERR_BAD_CALL;             /* the GPU keeps the depths */
    struct gs_rect r;
    if (copy_from_user(p, &r, rect_u, sizeof(r)))
        return GS_ERR_BAD_ADDRESS;
    /* Keep the area inside the picture. */
    if (r.x >= pic->width || r.y >= pic->height)
        return GS_OK;
    if (r.width > pic->width - r.x)
        r.width = pic->width - r.x;
    if (r.height > pic->height - r.y)
        r.height = pic->height - r.y;
    if (!r.width || !r.height)
        return GS_OK;
    u32 ctx = context_of(me);
    int bad = up ? hal_gpu_upload(ctx, id, r.x, r.y, r.width, r.height)
                 : hal_gpu_download(ctx, id, r.x, r.y, r.width, r.height);
    return bad ? GS_ERR_IO : GS_OK;
}

static i64 submit(struct process *p, int me, u64 list_u, u64 bytes, u64 flags)
{
    if (!bytes || bytes > GS_GPU_LIST_MAX || bytes % 4 || (flags & ~(u64)GS_GPU_FINISH))
        return GS_ERR_BAD_CALL;
    u32 ctx = context_of(me);
    if (!ctx)
        return GS_ERR_DENIED;               /* open first */
    if (copy_from_user(p, list_copy, list_u, bytes))
        return GS_ERR_BAD_ADDRESS;
    return hal_gpu_submit(ctx, list_copy, (u32)bytes, flags & GS_GPU_FINISH) ? GS_ERR_IO : GS_OK;
}

/* Put a picture on the screen: only the screen's owner, only its own
 * picture, and only one the screen's size. */
static i64 show(struct process *p, int me, u32 id, u64 rect_u)
{
    u32 width, height;
    if (screen_owner(&width, &height) != me)
        return GS_ERR_DENIED;
    struct picture *pic = find(me, id);
    if (!pic || pic->lent || (pic->format != GS_GPU_BGRX && pic->format != GS_GPU_BGRA))
        return GS_ERR_NOT_FOUND;
    if (pic->width != width || pic->height != height)
        return GS_ERR_BAD_CALL;
    struct gs_rect r;
    if (copy_from_user(p, &r, rect_u, sizeof(r)))
        return GS_ERR_BAD_ADDRESS;
    if (r.x >= width || r.y >= height)
        return GS_OK;
    if (r.width > width - r.x)
        r.width = width - r.x;
    if (r.height > height - r.y)
        r.height = height - r.y;
    if (!r.width || !r.height)
        return GS_OK;
    return hal_gpu_show(context_of(me), id, r.x, r.y, r.width, r.height) ? GS_ERR_IO : GS_OK;
}

i64 gpu_call(struct process *p, u64 op, u64 a1, u64 a2, u64 a3)
{
    if (!p)
        return GS_ERR_DENIED;
    if (kind == HAL_GPU_NONE)
        return GS_ERR_NOT_FOUND;
    if (op == GS_GPU_INFO) {
        struct gs_gpu_info info = { kind, GS_GPU_SIZE_MAX, busy_us };
        return copy_to_user(p, a1, &info, sizeof(info)) ? GS_ERR_BAD_ADDRESS : GS_OK;
    }
    int me = task_current()->id;

    lock_take(&gpu_lock);
    if (hal_gpu_failed() && op != GS_GPU_DROP) {
        lock_give(&gpu_lock);
        return GS_ERR_IO;
    }
    /* Every hal_gpu_* call waits for the card's answer, so the time
     * here is the time the GPU spent on this program's work. */
    u64 t0 = timer_us();
    i64 r = GS_ERR_BAD_CALL;
    u32 ctx;
    switch (op) {
    case GS_GPU_OPEN:
        r = open_context(me, &ctx);
        break;
    case GS_GPU_PICTURE:
        r = make_picture(p, me, a1);
        break;
    case GS_GPU_DROP: {
        struct picture *pic = find(me, (u32)a1);
        r = pic ? drop(context_of(me), pic) : GS_ERR_NOT_FOUND;
        break;
    }
    case GS_GPU_UPLOAD:
        r = move_area(p, me, (u32)a1, a2, true);
        break;
    case GS_GPU_DOWNLOAD:
        r = move_area(p, me, (u32)a1, a2, false);
        break;
    case GS_GPU_SUBMIT:
        r = submit(p, me, a1, a2, a3);
        break;
    case GS_GPU_SHOW:
        r = show(p, me, (u32)a1, a2);
        break;
    }
    u64 spent = timer_us() - t0;
    busy_us += spent;
    p->gpu_us += spent;            /* Task Manager's GPU column */
    lock_give(&gpu_lock);
    return r;
}

void gpu_release_for(int task)
{
    /* Only this task can open its context. Most exiting tasks never
     * used the GPU and need no place in the GPU queue. */
    if (kind == HAL_GPU_NONE || !context_of(task))
        return;
    lock_take(&gpu_lock);
    u32 ctx = context_of(task);
    if (ctx) {
        for (int i = 0; i < MAX_PICTURES; i++)
            if (pictures[i].id && pictures[i].task == task)
                drop(ctx, &pictures[i]);
        if (!hal_gpu_failed())
            hal_gpu_context(ctx, false);
        ctx_task[ctx - 1] = 0;
    }
    lock_give(&gpu_lock);
}
