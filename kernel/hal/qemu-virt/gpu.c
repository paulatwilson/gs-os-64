/* QEMU virt board: the GPU, through virtio-gpu in 3D ("virgl").
 *
 * The screen driver (screen.c) brings the card up and uses its 2D side.
 * This file is its 3D side, for GS_CALL_GPU (kernel/core/gpu.c):
 *
 *   - A context per program: the card keeps each one's GPU state apart,
 *     and a command list can only use pictures attached to its context.
 *   - Pictures ("3D resources"): their dots live in our memory (the
 *     program's share), attached as the picture's backing. The card keeps
 *     its own copy on the Mac's GPU, so changed areas are copied across:
 *     to the card (upload) after drawing with the CPU, back (download)
 *     after drawing with the GPU.
 *   - Command lists are passed on as they are. They're virgl's language,
 *     written by Foundry in userland; the card checks them, not us.
 *
 * Like the screen, it waits for each answer. A fenced command is only
 * answered once the GPU has finished it.
 *
 * The protocol: the virtio specification (1.2), section 5.7, and
 * virglrenderer's virgl_hw.h for the formats and uses. */

#include "hal.h"
#include "kernel.h"
#include "virtio_gpu.h"

#define CMD_RESOURCE_UNREF         0x0102
#define CMD_RESOURCE_ATTACH_BACKING 0x0106
#define CMD_RESOURCE_DETACH_BACKING 0x0107
#define CMD_CTX_CREATE             0x0200
#define CMD_CTX_DESTROY            0x0201
#define CMD_CTX_ATTACH_RESOURCE    0x0202
#define CMD_CTX_DETACH_RESOURCE    0x0203
#define CMD_RESOURCE_CREATE_3D     0x0204
#define CMD_TRANSFER_TO_HOST_3D    0x0205
#define CMD_TRANSFER_FROM_HOST_3D  0x0206
#define CMD_SUBMIT_3D              0x0207

/* virgl's numbers (virgl_hw.h) */
#define PIPE_BUFFER                0
#define PIPE_TEXTURE_2D            2
#define VIRGL_FORMAT_B8G8R8A8      1
#define VIRGL_FORMAT_B8G8R8X8      2
#define VIRGL_FORMAT_Z32_FLOAT     18
#define VIRGL_FORMAT_R8_UNORM      64
#define VIRGL_BIND_DEPTH_STENCIL   (1u << 0)
#define VIRGL_BIND_RENDER_TARGET   (1u << 1)
#define VIRGL_BIND_SAMPLER_VIEW    (1u << 3)
#define VIRGL_BIND_VERTEX_BUFFER   (1u << 4)

typedef struct virtio_gpu_hdr hdr_t;

struct ctx_create {
    hdr_t hdr;
    u32 nlen, context_init;
    char debug_name[64];
};

struct resource_create_3d {
    hdr_t hdr;
    u32 resource_id, target, format, bind;
    u32 width, height, depth, array_size;
    u32 last_level, nr_samples, flags, padding;
};

struct resource_only {               /* ATTACH, DETACH, UNREF and the context ones */
    hdr_t hdr;
    u32 resource_id, padding;
};

struct attach_backing {
    hdr_t hdr;
    u32 resource_id, nr_entries;
};

struct mem_entry {
    u64 addr;
    u32 length, padding;
};

struct transfer_3d {
    hdr_t hdr;
    u32 x, y, z, w, h, d;
    u64 offset;
    u32 resource_id, level, stride, layer_stride;
};

struct submit_3d {
    hdr_t hdr;
    u32 size, padding;
};

static union {
    hdr_t hdr;
    struct ctx_create ctx;
    struct resource_create_3d create;
    struct resource_only res;
    struct attach_backing attach;
    struct transfer_3d transfer;
    struct submit_3d submit;
} cmd __attribute__((aligned(16)));

static u64 next_fence = 1;

/* Each picture's row length, for transfers (by id; ids are small). */
#define ROWS_KEPT 4096
static u32 row_bytes_of[ROWS_KEPT];
static bool is_data[ROWS_KEPT];      /* HAL_GPU_DATA: a buffer, its areas in words */

static int send(u32 type, u32 ctx, u32 len, const void *more, u32 more_len, bool fence)
{
    cmd.hdr.type = type;
    cmd.hdr.ctx_id = ctx;
    if (fence) {
        cmd.hdr.flags = VIRTIO_GPU_FLAG_FENCE;
        cmd.hdr.fence_id = next_fence++;
    }
    return virtio_gpu_send(&cmd, len, more, more_len, sizeof(hdr_t)) == VIRTIO_GPU_RESP_OK ? 0 : -1;
}

u32 hal_gpu_kind(void)
{
    return virtio_gpu_has_3d() ? HAL_GPU_VIRGL : HAL_GPU_NONE;
}

int hal_gpu_context(u32 ctx, bool make)
{
    memset(&cmd, 0, sizeof(cmd));
    if (!make) {
        int result = send(CMD_CTX_DESTROY, ctx, sizeof(hdr_t), NULL, 0, true);
        if (result)
            virtio_gpu_fail();
        return result;
    }
    cmd.ctx.nlen = 6;
    memcpy(cmd.ctx.debug_name, "gsos64", 6);
    return send(CMD_CTX_CREATE, ctx, sizeof(struct ctx_create), NULL, 0, false);
}

int hal_gpu_picture(u32 ctx, u32 id, const struct hal_gpu_picture *p)
{
    if (id >= ROWS_KEPT)
        return -1;

    /* 1. The picture. */
    memset(&cmd, 0, sizeof(cmd));
    cmd.create.resource_id = id;
    cmd.create.target = PIPE_TEXTURE_2D;
    cmd.create.width = p->width;
    cmd.create.height = p->height;
    if (p->format == HAL_GPU_DATA) {
        /* A buffer of bytes. Bound as corners, but GL lets any buffer
         * serve as a list of corners (indices) too. */
        cmd.create.target = PIPE_BUFFER;
        cmd.create.format = VIRGL_FORMAT_R8_UNORM;
        cmd.create.bind = VIRGL_BIND_VERTEX_BUFFER;
        cmd.create.width = p->width * 4;
    } else if (p->format == HAL_GPU_DEPTH) {
        cmd.create.format = VIRGL_FORMAT_Z32_FLOAT;
        cmd.create.bind = VIRGL_BIND_DEPTH_STENCIL;
    } else {
        cmd.create.format = p->format == HAL_GPU_BGRA ? VIRGL_FORMAT_B8G8R8A8 : VIRGL_FORMAT_B8G8R8X8;
        if (p->use & HAL_GPU_DRAW_FROM)
            cmd.create.bind |= VIRGL_BIND_SAMPLER_VIEW;
        if (p->use & HAL_GPU_DRAW_INTO)
            cmd.create.bind |= VIRGL_BIND_RENDER_TARGET;
    }
    cmd.create.depth = 1;
    cmd.create.array_size = 1;
    if (send(CMD_RESOURCE_CREATE_3D, ctx, sizeof(struct resource_create_3d), NULL, 0, false))
        return -1;

    /* 2. Its dots are in our memory: a list of runs of pages, joined
     *    where pages sit next to each other. */
    u64 bytes = (u64)(p->height - 1) * p->row_bytes + (u64)p->width * 4;
    struct mem_entry *list = p->work;
    if (p->work_bytes < p->page_count * sizeof(struct mem_entry)) {
        hal_gpu_picture_drop(ctx, id);
        return -1;
    }
    u32 n = 0;
    u64 left = bytes;
    for (u64 i = 0; left && i < p->page_count; i++) {
        u64 start = p->pages[i] + (i == 0 ? p->first : 0);
        u64 len = PAGE_SIZE - (i == 0 ? p->first : 0);
        if (len > left)
            len = left;
        if (n && list[n - 1].addr + list[n - 1].length == start)
            list[n - 1].length += (u32)len;
        else
            list[n++] = (struct mem_entry){ start, (u32)len, 0 };
        left -= len;
    }
    memset(&cmd, 0, sizeof(cmd));
    cmd.attach.resource_id = id;
    cmd.attach.nr_entries = n;
    int r = left ? -1 : send(CMD_RESOURCE_ATTACH_BACKING, 0, sizeof(struct attach_backing),
                             list, n * sizeof(struct mem_entry), false);
    if (r) {
        hal_gpu_picture_drop(ctx, id);
        return -1;
    }

    /* 3. Its program's command lists may use it. */
    memset(&cmd, 0, sizeof(cmd));
    cmd.res.resource_id = id;
    if (send(CMD_CTX_ATTACH_RESOURCE, ctx, sizeof(struct resource_only), NULL, 0, false)) {
        hal_gpu_picture_drop(ctx, id);
        return -1;
    }
    row_bytes_of[id] = p->row_bytes;
    is_data[id] = p->format == HAL_GPU_DATA;
    return 0;
}

int hal_gpu_picture_drop(u32 ctx, u32 id)
{
    virtio_gpu_unshow(id);
    /* Each step may fail if the picture was only half made: carry on. */
    memset(&cmd, 0, sizeof(cmd));
    cmd.res.resource_id = id;
    send(CMD_CTX_DETACH_RESOURCE, ctx, sizeof(struct resource_only), NULL, 0, false);
    memset(&cmd, 0, sizeof(cmd));
    cmd.res.resource_id = id;
    send(CMD_RESOURCE_DETACH_BACKING, 0, sizeof(struct resource_only), NULL, 0, false);
    memset(&cmd, 0, sizeof(cmd));
    cmd.res.resource_id = id;
    if (id < ROWS_KEPT) {
        row_bytes_of[id] = 0;
        is_data[id] = false;
    }
    int result = send(CMD_RESOURCE_UNREF, 0, sizeof(struct resource_only), NULL, 0, true);
    if (result)
        virtio_gpu_fail();              /* backing may still be attached */
    return result;
}

int hal_gpu_picture_lend(u32 ctx, u32 id, bool attach)
{
    memset(&cmd, 0, sizeof(cmd));
    cmd.res.resource_id = id;
    int result = send(attach ? CMD_CTX_ATTACH_RESOURCE : CMD_CTX_DETACH_RESOURCE, ctx,
                      sizeof(struct resource_only), NULL, 0, !attach);
    if (result && !attach)
        virtio_gpu_fail();
    return result;
}

static int transfer(u32 type, u32 ctx, u32 id, u32 x, u32 y, u32 w, u32 h, bool fence)
{
    if (id >= ROWS_KEPT || !row_bytes_of[id])
        return -1;
    memset(&cmd, 0, sizeof(cmd));
    if (is_data[id]) {               /* a buffer: x and w in words, sent in bytes */
        cmd.transfer = (struct transfer_3d){
            .x = x * 4, .w = w * 4, .h = 1, .d = 1, .offset = (u64)x * 4, .resource_id = id,
        };
        return send(type, ctx, sizeof(struct transfer_3d), NULL, 0, fence);
    }
    cmd.transfer = (struct transfer_3d){
        .x = x, .y = y, .w = w, .h = h, .d = 1,
        .offset = (u64)y * row_bytes_of[id] + (u64)x * 4,   /* where the area starts in memory */
        .resource_id = id,
        .stride = row_bytes_of[id],
    };
    return send(type, ctx, sizeof(struct transfer_3d), NULL, 0, fence);
}

int hal_gpu_upload(u32 ctx, u32 id, u32 x, u32 y, u32 w, u32 h)
{
    return transfer(CMD_TRANSFER_TO_HOST_3D, ctx, id, x, y, w, h, false);
}

int hal_gpu_download(u32 ctx, u32 id, u32 x, u32 y, u32 w, u32 h)
{
    return transfer(CMD_TRANSFER_FROM_HOST_3D, ctx, id, x, y, w, h, true);
}

int hal_gpu_submit(u32 ctx, const void *list, u32 bytes, bool finish)
{
    memset(&cmd, 0, sizeof(cmd));
    cmd.submit.size = bytes;
    return send(CMD_SUBMIT_3D, ctx, sizeof(struct submit_3d), list, bytes, finish);
}

int hal_gpu_show(u32 ctx, u32 id, u32 x, u32 y, u32 w, u32 h)
{
    (void)ctx;                       /* the kernel checked it's this context's picture */
    if (id >= ROWS_KEPT || !row_bytes_of[id])
        return -1;
    return virtio_gpu_show(id, x, y, w, h);
}
