/* Foundry: GS/OS 64's GPU drawing library (see foundry.h).
 *
 * This file speaks virgl, QEMU's 3D language (virglrenderer's
 * virgl_protocol.h). The Pi's language will be a second part beside it.
 *
 * How it draws. Every shape is one rectangle: four corners drawn as a
 * strip of two triangles. There are no vertex buffers: the vertex shader
 * works out each corner from its number (0 to 3) and the rectangle, which
 * travels in the command list as shader constants. So a picture is just
 * "where on the target, which part of the source, how solid".
 *
 * Objects Foundry makes in its context, once:
 *   shaders   one vertex shader, two fragment ones (a colour; a picture)
 *   states    blending (straight alpha, like Ink), no depth, plain
 *             rasteriser, two samplers (sharp and smooth)
 * and, the first time each picture is used, a "surface" (to draw into
 * it) and a "sampler view" (to draw from it). */

#include "foundry.h"

/* ---- virgl's numbers ---- */
#define CMD(cmd, obj, len)   ((u32)(cmd) | ((u32)(obj) << 8) | ((u32)(len) << 16))
enum {
    CCMD_CREATE_OBJECT = 1, CCMD_BIND_OBJECT = 2, CCMD_DESTROY_OBJECT = 3,
    CCMD_SET_VIEWPORT_STATE = 4, CCMD_SET_FRAMEBUFFER_STATE = 5, CCMD_DRAW_VBO = 8,
    CCMD_SET_SAMPLER_VIEWS = 10, CCMD_SET_CONSTANT_BUFFER = 12,
    CCMD_BIND_SAMPLER_STATES = 18, CCMD_BIND_SHADER = 31,
};
enum {
    OBJ_BLEND = 1, OBJ_RASTERIZER = 2, OBJ_DSA = 3, OBJ_SHADER = 4,
    OBJ_VERTEX_ELEMENTS = 5, OBJ_SAMPLER_VIEW = 6, OBJ_SAMPLER_STATE = 7, OBJ_SURFACE = 8,
};
#define SHADER_VERTEX        0
#define SHADER_FRAGMENT      1
#define PRIM_TRIANGLE_STRIP  5
#define VIRGL_BGRA           1
#define VIRGL_BGRX           2
#define BLEND_ONE            0x01
#define BLEND_SRC_ALPHA      0x03
#define BLEND_INV_SRC_ALPHA  0x13
#define WRAP_CLAMP_TO_EDGE   2
#define MIPFILTER_NONE       2

/* Our object numbers (any we like, unique in our context). */
enum { H_VS = 1, H_FS_FILL, H_FS_PICTURE, H_BLEND, H_DSA, H_RASTER, H_VE, H_SHARP, H_SMOOTH };
#define H_SURFACE(pic)       (1000 + (u32)(pic) * 2)
#define H_VIEW(pic)          (1001 + (u32)(pic) * 2)

/* ---- The shaders, in TGSI (Gallium's shader language, as text) ---- */

/* Corner n of the rectangle: x from bit 0, y from bit 1. CONST[0] is the
 * rectangle on the target (x0, y0, x1, y1, in clip space), CONST[1] the
 * same in the source picture (0 to 1). */
static const char vs_text[] =
    "VERT\n"
    "DCL SV[0], VERTEXID\n"
    "DCL OUT[0], POSITION\n"
    "DCL OUT[1], GENERIC[0]\n"
    "DCL CONST[0..1]\n"
    "DCL TEMP[0..1]\n"
    "IMM[0] UINT32 {1, 0, 0, 0}\n"
    "IMM[1] FLT32 {0.0000, 1.0000, 0.0000, 0.0000}\n"
    "  0: AND TEMP[0].x, SV[0].xxxx, IMM[0].xxxx\n"
    "  1: USHR TEMP[0].y, SV[0].xxxx, IMM[0].xxxx\n"
    "  2: U2F TEMP[0].xy, TEMP[0].xyyy\n"
    "  3: LRP TEMP[1].x, TEMP[0].xxxx, CONST[0].zzzz, CONST[0].xxxx\n"
    "  4: LRP TEMP[1].y, TEMP[0].yyyy, CONST[0].wwww, CONST[0].yyyy\n"
    "  5: MOV TEMP[1].zw, IMM[1].xxxy\n"
    "  6: MOV OUT[0], TEMP[1]\n"
    "  7: LRP TEMP[1].x, TEMP[0].xxxx, CONST[1].zzzz, CONST[1].xxxx\n"
    "  8: LRP TEMP[1].y, TEMP[0].yyyy, CONST[1].wwww, CONST[1].yyyy\n"
    "  9: MOV OUT[1], TEMP[1]\n"
    " 10: END\n";

/* One colour: CONST[0] (red, green, blue, solid). */
static const char fs_fill_text[] =
    "FRAG\n"
    "PROPERTY FS_COLOR0_WRITES_ALL_CBUFS 1\n"
    "DCL OUT[0], COLOR\n"
    "DCL CONST[0]\n"
    "  0: MOV OUT[0], CONST[0]\n"
    "  1: END\n";

/* A picture's dot, made CONST[0].x more see-through. */
static const char fs_picture_text[] =
    "FRAG\n"
    "PROPERTY FS_COLOR0_WRITES_ALL_CBUFS 1\n"
    "DCL IN[0], GENERIC[0], LINEAR\n"
    "DCL OUT[0], COLOR\n"
    "DCL SAMP[0]\n"
    "DCL SVIEW[0], 2D, FLOAT\n"
    "DCL CONST[0]\n"
    "DCL TEMP[0]\n"
    "  0: TEX TEMP[0], IN[0], SAMP[0], 2D\n"
    "  1: MUL TEMP[0].w, TEMP[0].wwww, CONST[0].xxxx\n"
    "  2: MOV OUT[0], TEMP[0]\n"
    "  3: END\n";

/* ---- What Foundry knows about each picture (by number) ---- */
#define MAX_ID 4096
#define HAS_SURFACE 1
#define HAS_VIEW    2
static struct { u16 width, height; u8 format, made; } pics[MAX_ID];

static bool started;
static u32 list[GS_GPU_LIST_MAX / 4];
static u32 n;                            /* words in the list so far */
static int target;                       /* this frame's picture */
static u32 bound_fs;                     /* the fragment shader in use */
static bool smooth, bound_smooth;

static u32 f2u(float f)
{
    union { float f; u32 u; } v = { f };
    return v.u;
}

static int flush(bool finish)
{
    if (!n)
        return GS_OK;
    int r = gs_gpu_submit(list, n * 4, finish ? GS_GPU_FINISH : 0);
    n = 0;
    return r;
}

/* Room for `words` more, sending what's there if it's full. */
static void room(u32 words)
{
    if (n + words > sizeof(list) / 4)
        flush(false);
}

static void shader(u32 handle, u32 type, const char *text)
{
    u32 bytes = (u32)strlen(text) + 1;
    u32 words = (bytes + 3) / 4;
    room(6 + words);
    list[n++] = CMD(CCMD_CREATE_OBJECT, OBJ_SHADER, 5 + words);
    list[n++] = handle;
    list[n++] = type;
    list[n++] = bytes;                   /* the whole text, in one piece */
    list[n++] = 300;                     /* room for the translated shader */
    list[n++] = 0;                       /* no stream output */
    list[n + words - 1] = 0;             /* the padding after the text */
    memcpy(&list[n], text, bytes);
    n += words;
}

static void bind_shader(u32 handle, u32 type)
{
    room(3);
    list[n++] = CMD(CCMD_BIND_SHADER, 0, 2);
    list[n++] = handle;
    list[n++] = type;
}

static void bind(u32 obj, u32 handle)
{
    room(2);
    list[n++] = CMD(CCMD_BIND_OBJECT, obj, 1);
    list[n++] = handle;
}

static void sampler_state(u32 handle, bool linear)
{
    room(10);
    list[n++] = CMD(CCMD_CREATE_OBJECT, OBJ_SAMPLER_STATE, 9);
    list[n++] = handle;
    list[n++] = WRAP_CLAMP_TO_EDGE | WRAP_CLAMP_TO_EDGE << 3 | WRAP_CLAMP_TO_EDGE << 6 |
                (u32)linear << 9 | MIPFILTER_NONE << 11 | (u32)linear << 13;
    for (int i = 0; i < 7; i++)
        list[n++] = 0;                   /* lod bias, min and max lod, border colour */
}

int foundry_start(void)
{
    if (started)
        return GS_OK;
    struct gs_gpu_info info;
    int r = gs_gpu_info(&info);
    if (r)
        return r;
    if (info.kind != GS_GPU_VIRGL)
        return GS_ERR_NOT_FOUND;         /* the Pi's part isn't written yet */
    if ((r = gs_gpu_open()))
        return r;

    n = 0;
    shader(H_VS, SHADER_VERTEX, vs_text);
    shader(H_FS_FILL, SHADER_FRAGMENT, fs_fill_text);
    shader(H_FS_PICTURE, SHADER_FRAGMENT, fs_picture_text);

    /* Blending, straight alpha as Ink mixes: colour = src * a + dst * (1 - a). */
    list[n++] = CMD(CCMD_CREATE_OBJECT, OBJ_BLEND, 11);
    list[n++] = H_BLEND;
    list[n++] = 0;
    list[n++] = 0;
    list[n++] = 1 | BLEND_SRC_ALPHA << 4 | BLEND_INV_SRC_ALPHA << 9 |
                BLEND_ONE << 17 | BLEND_INV_SRC_ALPHA << 22 | 0xfu << 27;
    for (int i = 1; i < 8; i++)
        list[n++] = 0;

    list[n++] = CMD(CCMD_CREATE_OBJECT, OBJ_DSA, 5);     /* no depth, no stencil */
    list[n++] = H_DSA;
    for (int i = 0; i < 4; i++)
        list[n++] = 0;

    list[n++] = CMD(CCMD_CREATE_OBJECT, OBJ_RASTERIZER, 9);
    list[n++] = H_RASTER;
    list[n++] = 1u << 1 | 1u << 29;      /* depth clip; dot centres at .5 */
    list[n++] = f2u(1.0f);               /* point size */
    list[n++] = 0;
    list[n++] = 0;
    list[n++] = f2u(1.0f);               /* line width */
    list[n++] = 0;
    list[n++] = 0;
    list[n++] = 0;

    list[n++] = CMD(CCMD_CREATE_OBJECT, OBJ_VERTEX_ELEMENTS, 1);   /* none: see the top */
    list[n++] = H_VE;

    sampler_state(H_SHARP, false);
    sampler_state(H_SMOOTH, true);

    bind_shader(H_VS, SHADER_VERTEX);
    bind(OBJ_BLEND, H_BLEND);
    bind(OBJ_DSA, H_DSA);
    bind(OBJ_RASTERIZER, H_RASTER);
    bind(OBJ_VERTEX_ELEMENTS, H_VE);
    list[n++] = CMD(CCMD_BIND_SAMPLER_STATES, 0, 3);
    list[n++] = SHADER_FRAGMENT;
    list[n++] = 0;
    list[n++] = H_SHARP;
    bound_fs = 0;
    smooth = bound_smooth = false;

    if ((r = flush(true)))
        return r;
    started = true;
    return GS_OK;
}

/* ---- Pictures ---- */

int foundry_new_picture(int share, u32 offset, u32 width, u32 height, u32 row_bytes,
                        u32 format, u32 use)
{
    struct gs_gpu_picture g = { share, offset, width, height, row_bytes, format, use };
    int id = gs_gpu_picture(&g);
    if (id <= 0)
        return id;
    if (id >= MAX_ID) {
        gs_gpu_drop(id);
        return GS_ERR_TOO_MANY;
    }
    pics[id].width = (u16)width;
    pics[id].height = (u16)height;
    pics[id].format = format == GS_GPU_BGRA ? VIRGL_BGRA : VIRGL_BGRX;
    pics[id].made = 0;
    return id;
}

void foundry_drop(int pic)
{
    if (pic > 0 && pic < MAX_ID && pics[pic].made) {
        if (pics[pic].made & HAS_SURFACE) {
            room(2);
            list[n++] = CMD(CCMD_DESTROY_OBJECT, OBJ_SURFACE, 1);
            list[n++] = H_SURFACE(pic);
        }
        if (pics[pic].made & HAS_VIEW) {
            room(2);
            list[n++] = CMD(CCMD_DESTROY_OBJECT, OBJ_SAMPLER_VIEW, 1);
            list[n++] = H_VIEW(pic);
        }
        flush(true);
    }
    if (pic > 0 && pic < MAX_ID)
        pics[pic] = (typeof(pics[0])){ 0 };
    gs_gpu_drop(pic);
}

static const struct gs_rect *whole(int pic, const struct gs_rect *area, struct gs_rect *all)
{
    if (area)
        return area;
    *all = (struct gs_rect){ 0, 0, pic > 0 && pic < MAX_ID ? pics[pic].width : 0,
                             pic > 0 && pic < MAX_ID ? pics[pic].height : 0 };
    return all;
}

int foundry_upload(int pic, const struct gs_rect *area)
{
    struct gs_rect all;
    int r = flush(false);                /* drawing already listed comes first */
    return r ? r : gs_gpu_upload(pic, whole(pic, area, &all));
}

int foundry_download(int pic, const struct gs_rect *area)
{
    struct gs_rect all;
    int r = flush(true);
    return r ? r : gs_gpu_download(pic, whole(pic, area, &all));
}

/* ---- A frame ---- */

void foundry_frame(int pic)
{
    if (!started || pic <= 0 || pic >= MAX_ID || !pics[pic].width)
        return;
    target = pic;
    if (!(pics[pic].made & HAS_SURFACE)) {
        room(6);
        list[n++] = CMD(CCMD_CREATE_OBJECT, OBJ_SURFACE, 5);
        list[n++] = H_SURFACE(pic);
        list[n++] = (u32)pic;
        list[n++] = pics[pic].format;
        list[n++] = 0;                   /* level */
        list[n++] = 0;                   /* layers */
        pics[pic].made |= HAS_SURFACE;
    }
    room(4 + 8);
    list[n++] = CMD(CCMD_SET_FRAMEBUFFER_STATE, 0, 3);
    list[n++] = 1;                       /* one colour picture */
    list[n++] = 0;                       /* no depth */
    list[n++] = H_SURFACE(pic);
    /* Clip space -1 to 1 becomes dots 0 to width (and height), top down. */
    float w = pics[pic].width, h = pics[pic].height;
    list[n++] = CMD(CCMD_SET_VIEWPORT_STATE, 0, 7);
    list[n++] = 0;
    list[n++] = f2u(w / 2);
    list[n++] = f2u(h / 2);
    list[n++] = f2u(0.5f);
    list[n++] = f2u(w / 2);
    list[n++] = f2u(h / 2);
    list[n++] = f2u(0.5f);
}

/* The rectangle `to` on the target, and the part `from` of the source
 * (in 0 to 1), as the vertex shader's constants; then draw it. */
static void rectangle(const struct gs_rect *to, float u0, float v0, float u1, float v1)
{
    float w = pics[target].width, h = pics[target].height;
    room(11 + 13);
    list[n++] = CMD(CCMD_SET_CONSTANT_BUFFER, 0, 2 + 8);
    list[n++] = SHADER_VERTEX;
    list[n++] = 0;
    list[n++] = f2u(to->x * 2.0f / w - 1);
    list[n++] = f2u(to->y * 2.0f / h - 1);
    list[n++] = f2u((to->x + to->width) * 2.0f / w - 1);
    list[n++] = f2u((to->y + to->height) * 2.0f / h - 1);
    list[n++] = f2u(u0);
    list[n++] = f2u(v0);
    list[n++] = f2u(u1);
    list[n++] = f2u(v1);

    list[n++] = CMD(CCMD_DRAW_VBO, 0, 12);
    list[n++] = 0;                       /* first corner */
    list[n++] = 4;                       /* corners */
    list[n++] = PRIM_TRIANGLE_STRIP;
    list[n++] = 0;                       /* not indexed */
    list[n++] = 1;                       /* one copy */
    list[n++] = 0;
    list[n++] = 0;
    list[n++] = 0;
    list[n++] = 0;
    list[n++] = 0;                       /* lowest corner number */
    list[n++] = 3;                       /* highest */
    list[n++] = 0;
}

static void use_fs(u32 handle)
{
    if (bound_fs != handle) {
        bind_shader(handle, SHADER_FRAGMENT);
        bound_fs = handle;
    }
}

void foundry_fill(const struct gs_rect *to, u32 colour)
{
    if (!target || !to)
        return;
    use_fs(H_FS_FILL);
    room(7);
    list[n++] = CMD(CCMD_SET_CONSTANT_BUFFER, 0, 2 + 4);
    list[n++] = SHADER_FRAGMENT;
    list[n++] = 0;
    list[n++] = f2u(((colour >> 16) & 0xff) / 255.0f);
    list[n++] = f2u(((colour >> 8) & 0xff) / 255.0f);
    list[n++] = f2u((colour & 0xff) / 255.0f);
    list[n++] = f2u((colour >> 24) / 255.0f);
    rectangle(to, 0, 0, 1, 1);
}

void foundry_smooth(bool on)
{
    smooth = on;
}

void foundry_picture(int pic, const struct gs_rect *from, const struct gs_rect *to, float opacity)
{
    if (!target || !to || pic <= 0 || pic >= MAX_ID || !pics[pic].width)
        return;
    if (!(pics[pic].made & HAS_VIEW)) {
        room(7);
        list[n++] = CMD(CCMD_CREATE_OBJECT, OBJ_SAMPLER_VIEW, 6);
        list[n++] = H_VIEW(pic);
        list[n++] = (u32)pic;
        list[n++] = pics[pic].format;
        list[n++] = 0;                   /* layer */
        list[n++] = 0;                   /* level */
        list[n++] = 0 | 1 << 3 | 2 << 6 | 3 << 9;   /* red, green, blue, solid as they are */
        pics[pic].made |= HAS_VIEW;
    }
    use_fs(H_FS_PICTURE);
    room(4 + 4 + 7);
    list[n++] = CMD(CCMD_SET_SAMPLER_VIEWS, 0, 3);
    list[n++] = SHADER_FRAGMENT;
    list[n++] = 0;
    list[n++] = H_VIEW(pic);
    if (smooth != bound_smooth) {
        list[n++] = CMD(CCMD_BIND_SAMPLER_STATES, 0, 3);
        list[n++] = SHADER_FRAGMENT;
        list[n++] = 0;
        list[n++] = smooth ? H_SMOOTH : H_SHARP;
        bound_smooth = smooth;
    }
    list[n++] = CMD(CCMD_SET_CONSTANT_BUFFER, 0, 2 + 4);
    list[n++] = SHADER_FRAGMENT;
    list[n++] = 0;
    list[n++] = f2u(opacity < 0 ? 0 : opacity > 1 ? 1 : opacity);
    list[n++] = 0;
    list[n++] = 0;
    list[n++] = 0;

    struct gs_rect all;
    from = whole(pic, from, &all);
    float w = pics[pic].width, h = pics[pic].height;
    rectangle(to, from->x / w, from->y / h, (from->x + from->width) / w,
              (from->y + from->height) / h);
}

int foundry_frame_done(void)
{
    target = 0;
    return flush(true);
}
