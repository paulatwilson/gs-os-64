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
 *   shaders   two vertex shaders (a rectangle; one turned), three fragment ones (a colour; a
 *             picture; a picture with rounded corners)
 *   states    blending (straight alpha, like Ink; and premultiplied, for
 *             pictures Ink drew onto clear dots), no depth, plain
 *             rasteriser, two samplers (sharp and smooth)
 * and, the first time each picture is used, a "surface" (to draw into
 * it) and a "sampler view" (to draw from it). */

#include "foundry.h"
#include "math.h"

/* ---- virgl's numbers ---- */
#define CMD(cmd, obj, len)   ((u32)(cmd) | ((u32)(obj) << 8) | ((u32)(len) << 16))
enum {
    CCMD_CREATE_OBJECT = 1, CCMD_BIND_OBJECT = 2, CCMD_DESTROY_OBJECT = 3,
    CCMD_SET_VIEWPORT_STATE = 4, CCMD_SET_FRAMEBUFFER_STATE = 5, CCMD_DRAW_VBO = 8,
    CCMD_SET_SAMPLER_VIEWS = 10, CCMD_SET_CONSTANT_BUFFER = 12, CCMD_SET_SCISSOR_STATE = 15,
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
enum { H_VS = 1, H_FS_FILL, H_FS_PICTURE, H_BLEND, H_DSA, H_RASTER, H_VE, H_SHARP, H_SMOOTH,
       H_FS_ROUNDED, H_BLEND_PRE, H_RASTER_CLIP, H_VS_TURNED };
#define H_SURFACE(pic)       (1000 + (u32)(pic) * 2)
#define H_VIEW(pic)          (1001 + (u32)(pic) * 2)

/* ---- The shaders, in TGSI (Gallium's shader language, as text) ---- */

/* Corner n of the rectangle: x from bit 0, y from bit 1. CONST[0] is the
 * rectangle on the target (x0, y0, x1, y1, in clip space), CONST[1] the
 * same in the source picture (0 to 1). GENERIC[1] is where a dot is in
 * the rectangle, 0 to 1 (for rounded corners). */
static const char vs_text[] =
    "VERT\n"
    "DCL SV[0], VERTEXID\n"
    "DCL OUT[0], POSITION\n"
    "DCL OUT[1], GENERIC[0]\n"
    "DCL OUT[2], GENERIC[1]\n"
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
    " 10: MOV OUT[2].xy, TEMP[0].xyyy\n"
    " 11: END\n";

/* The same, turned: CONST[0] is the middle (x, y) and half the
 * rectangle's width along its turned x axis (z, w); CONST[2].xy half its
 * height along the turned y axis; all in clip space. A corner is
 * middle + (2 fx - 1) * x axis + (2 fy - 1) * y axis. */
static const char vs_turned_text[] =
    "VERT\n"
    "DCL SV[0], VERTEXID\n"
    "DCL OUT[0], POSITION\n"
    "DCL OUT[1], GENERIC[0]\n"
    "DCL OUT[2], GENERIC[1]\n"
    "DCL CONST[0..2]\n"
    "DCL TEMP[0..2]\n"
    "IMM[0] UINT32 {1, 0, 0, 0}\n"
    "IMM[1] FLT32 {0.0000, 1.0000, 2.0000, -1.0000}\n"
    "  0: AND TEMP[0].x, SV[0].xxxx, IMM[0].xxxx\n"
    "  1: USHR TEMP[0].y, SV[0].xxxx, IMM[0].xxxx\n"
    "  2: U2F TEMP[0].xy, TEMP[0].xyyy\n"
    "  3: MAD TEMP[2].xy, TEMP[0].xyyy, IMM[1].zzzz, IMM[1].wwww\n"
    "  4: MAD TEMP[1].xy, TEMP[2].xxxx, CONST[0].zwww, CONST[0].xyyy\n"
    "  5: MAD TEMP[1].xy, TEMP[2].yyyy, CONST[2].xyyy, TEMP[1].xyyy\n"
    "  6: MOV TEMP[1].zw, IMM[1].xxxy\n"
    "  7: MOV OUT[0], TEMP[1]\n"
    "  8: LRP TEMP[1].x, TEMP[0].xxxx, CONST[1].zzzz, CONST[1].xxxx\n"
    "  9: LRP TEMP[1].y, TEMP[0].yyyy, CONST[1].wwww, CONST[1].yyyy\n"
    " 10: MOV OUT[1], TEMP[1]\n"
    " 11: MOV OUT[2].xy, TEMP[0].xyyy\n"
    " 12: END\n";

/* One colour: CONST[0] (red, green, blue, solid). */
static const char fs_fill_text[] =
    "FRAG\n"
    "PROPERTY FS_COLOR0_WRITES_ALL_CBUFS 1\n"
    "DCL OUT[0], COLOR\n"
    "DCL CONST[0]\n"
    "  0: MOV OUT[0], CONST[0]\n"
    "  1: END\n";

/* A picture's dot, made CONST[0].x more see-through. CONST[0].y is 1 if
 * the picture is premultiplied: then the colour fades too. */
static const char fs_picture_text[] =
    "FRAG\n"
    "PROPERTY FS_COLOR0_WRITES_ALL_CBUFS 1\n"
    "DCL IN[0], GENERIC[0], LINEAR\n"
    "DCL OUT[0], COLOR\n"
    "DCL SAMP[0]\n"
    "DCL SVIEW[0], 2D, FLOAT\n"
    "DCL CONST[0]\n"
    "DCL TEMP[0..1]\n"
    "IMM[0] FLT32 {1.0000, 0.0000, 0.0000, 0.0000}\n"
    "  0: TEX TEMP[0], IN[0], SAMP[0], 2D\n"
    "  1: LRP TEMP[1].x, CONST[0].yyyy, CONST[0].xxxx, IMM[0].xxxx\n"
    "  2: MUL TEMP[0].xyz, TEMP[0].xyzz, TEMP[1].xxxx\n"
    "  3: MUL TEMP[0].w, TEMP[0].wwww, CONST[0].xxxx\n"
    "  4: MOV OUT[0], TEMP[0]\n"
    "  5: END\n";

/* The same, with rounded corners. CONST[1] is the rectangle's width and
 * height in dots, then the top corners' radius and the bottom ones'.
 * How much of a dot is inside: 0.5 less its distance from the rounded
 * rectangle's edge, clamped (as Ink's draw_inside: r - length + 0.5).
 * With p the dot's place from the middle, c half the size:
 *     q = |p| - (c - r)
 *     distance = length(max(q, 0)) + min(max(q.x, q.y), 0) - r
 * The min term matters: without it a radius of 0 is half in everywhere. */
static const char fs_rounded_text[] =
    "FRAG\n"
    "PROPERTY FS_COLOR0_WRITES_ALL_CBUFS 1\n"
    "DCL IN[0], GENERIC[0], LINEAR\n"
    "DCL IN[1], GENERIC[1], LINEAR\n"
    "DCL OUT[0], COLOR\n"
    "DCL SAMP[0]\n"
    "DCL SVIEW[0], 2D, FLOAT\n"
    "DCL CONST[0..1]\n"
    "DCL TEMP[0..2]\n"
    "IMM[0] FLT32 {0.5000, 0.0000, 1.0000, 0.0000}\n"
    "  0: TEX TEMP[0], IN[0], SAMP[0], 2D\n"
    "  1: MUL TEMP[1].xy, IN[1].xyyy, CONST[1].xyyy\n"            /* the dot, in dots */
    "  2: MUL TEMP[2].xy, CONST[1].xyyy, IMM[0].xxxx\n"           /* c */
    "  3: ADD TEMP[1].xy, TEMP[1].xyyy, -TEMP[2].xyyy\n"          /* p */
    "  4: SLT TEMP[2].z, IN[1].yyyy, IMM[0].xxxx\n"               /* in the top half? */
    "  5: LRP TEMP[2].z, TEMP[2].zzzz, CONST[1].zzzz, CONST[1].wwww\n"   /* r */
    "  6: ADD TEMP[2].xy, TEMP[2].xyyy, -TEMP[2].zzzz\n"          /* c - r */
    "  7: ADD TEMP[1].xy, |TEMP[1].xyyy|, -TEMP[2].xyyy\n"        /* q */
    "  8: MAX TEMP[2].x, TEMP[1].xxxx, TEMP[1].yyyy\n"
    "  9: MIN TEMP[2].x, TEMP[2].xxxx, IMM[0].yyyy\n"             /* min(max(q.x, q.y), 0) */
    " 10: MAX TEMP[1].xy, TEMP[1].xyyy, IMM[0].yyyy\n"
    " 11: DP2 TEMP[1].x, TEMP[1].xyyy, TEMP[1].xyyy\n"
    " 12: SQRT TEMP[1].x, TEMP[1].xxxx\n"                         /* length(max(q, 0)) */
    " 13: ADD TEMP[1].x, TEMP[1].xxxx, TEMP[2].xxxx\n"
    " 14: ADD TEMP[1].x, TEMP[2].zzzz, -TEMP[1].xxxx\n"           /* -distance */
    " 15: ADD_SAT TEMP[1].x, TEMP[1].xxxx, IMM[0].xxxx\n"         /* how much is inside */
    " 16: MUL TEMP[1].x, TEMP[1].xxxx, CONST[0].xxxx\n"           /* and the opacity */
    " 17: LRP TEMP[1].y, CONST[0].yyyy, TEMP[1].xxxx, IMM[0].zzzz\n"
    " 18: MUL TEMP[0].xyz, TEMP[0].xyzz, TEMP[1].yyyy\n"
    " 19: MUL TEMP[0].w, TEMP[0].wwww, TEMP[1].xxxx\n"
    " 20: MOV OUT[0], TEMP[0]\n"
    " 21: END\n";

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
static u32 bound_vs;                     /* the vertex shader in use */
static bool smooth, bound_smooth;
static bool premultiplied;
static bool clipped;                     /* the clipping rasteriser is bound */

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
    list[n++] = 1024;                    /* room for the translated shader */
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
    shader(H_FS_ROUNDED, SHADER_FRAGMENT, fs_rounded_text);
    shader(H_VS_TURNED, SHADER_VERTEX, vs_turned_text);

    /* Blending, straight alpha as Ink mixes: colour = src * a + dst * (1 - a).
     * Premultiplied (the colour already has a in it): src + dst * (1 - a). */
    for (int pre = 0; pre < 2; pre++) {
        list[n++] = CMD(CCMD_CREATE_OBJECT, OBJ_BLEND, 11);
        list[n++] = pre ? H_BLEND_PRE : H_BLEND;
        list[n++] = 0;
        list[n++] = 0;
        list[n++] = 1 | (pre ? BLEND_ONE : BLEND_SRC_ALPHA) << 4 | BLEND_INV_SRC_ALPHA << 9 |
                    BLEND_ONE << 17 | BLEND_INV_SRC_ALPHA << 22 | 0xfu << 27;
        for (int i = 1; i < 8; i++)
            list[n++] = 0;
    }

    list[n++] = CMD(CCMD_CREATE_OBJECT, OBJ_DSA, 5);     /* no depth, no stencil */
    list[n++] = H_DSA;
    for (int i = 0; i < 4; i++)
        list[n++] = 0;

    /* Two rasterisers: plain, and the same clipped to a rectangle (the
     * scissor, set by foundry_clip). */
    for (int clip = 0; clip < 2; clip++) {
        list[n++] = CMD(CCMD_CREATE_OBJECT, OBJ_RASTERIZER, 9);
        list[n++] = clip ? H_RASTER_CLIP : H_RASTER;
        list[n++] = 1u << 1 | 1u << 29 | (u32)clip << 14;   /* depth clip; dot centres at .5; scissor */
        list[n++] = f2u(1.0f);           /* point size */
        list[n++] = 0;
        list[n++] = 0;
        list[n++] = f2u(1.0f);           /* line width */
        list[n++] = 0;
        list[n++] = 0;
        list[n++] = 0;
    }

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
    bound_vs = H_VS;
    smooth = bound_smooth = false;
    premultiplied = false;
    clipped = false;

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
    foundry_clip(NULL);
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

static void use_vs(u32 handle)
{
    if (bound_vs != handle) {
        bind_shader(handle, SHADER_VERTEX);
        bound_vs = handle;
    }
}
static void draw_corners(void);

/* `to` turned by `turn` (radians, clockwise on screen) round its middle,
 * and the part `from` of the source (0 to 1); then draw it. */
static void turned(const struct gs_rect *to, float turn, float u0, float v0, float u1, float v1)
{
    float w = pics[target].width, h = pics[target].height;
    float c = cosf(turn), s = sinf(turn);
    float hw = to->width / 2.0f, hh = to->height / 2.0f;
    float mx = (float)(i32)to->x + hw, my = (float)(i32)to->y + hh;
    use_vs(H_VS_TURNED);
    room(15);
    list[n++] = CMD(CCMD_SET_CONSTANT_BUFFER, 0, 2 + 12);
    list[n++] = SHADER_VERTEX;
    list[n++] = 0;
    list[n++] = f2u(mx * 2.0f / w - 1);
    list[n++] = f2u(my * 2.0f / h - 1);
    list[n++] = f2u(c * hw * 2.0f / w);          /* the turned x axis: (cos, sin), dots top down */
    list[n++] = f2u(s * hw * 2.0f / h);
    list[n++] = f2u(u0);
    list[n++] = f2u(v0);
    list[n++] = f2u(u1);
    list[n++] = f2u(v1);
    list[n++] = f2u(-s * hh * 2.0f / w);         /* the turned y axis: (-sin, cos) */
    list[n++] = f2u(c * hh * 2.0f / h);
    list[n++] = 0;
    list[n++] = 0;
    draw_corners();
}

/* The rectangle `to` on the target, and the part `from` of the source
 * (in 0 to 1), as the vertex shader's constants; then draw it. */
static void rectangle(const struct gs_rect *to, float u0, float v0, float u1, float v1)
{
    float w = pics[target].width, h = pics[target].height;
    use_vs(H_VS);
    room(11 + 13);
    list[n++] = CMD(CCMD_SET_CONSTANT_BUFFER, 0, 2 + 8);
    list[n++] = SHADER_VERTEX;
    list[n++] = 0;
    /* x and y may be "negative" (off the left or top), as i32 in a u32. */
    float x = (float)(i32)to->x, y = (float)(i32)to->y;
    list[n++] = f2u(x * 2.0f / w - 1);
    list[n++] = f2u(y * 2.0f / h - 1);
    list[n++] = f2u((x + to->width) * 2.0f / w - 1);
    list[n++] = f2u((y + to->height) * 2.0f / h - 1);
    list[n++] = f2u(u0);
    list[n++] = f2u(v0);
    list[n++] = f2u(u1);
    list[n++] = f2u(v1);
    draw_corners();
}

/* Four corners, as a strip of two triangles. */
static void draw_corners(void)
{
    room(13);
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
    float a = (colour >> 24) / 255.0f, k = premultiplied ? a : 1.0f;
    room(7);
    list[n++] = CMD(CCMD_SET_CONSTANT_BUFFER, 0, 2 + 4);
    list[n++] = SHADER_FRAGMENT;
    list[n++] = 0;
    list[n++] = f2u(((colour >> 16) & 0xff) / 255.0f * k);
    list[n++] = f2u(((colour >> 8) & 0xff) / 255.0f * k);
    list[n++] = f2u((colour & 0xff) / 255.0f * k);
    list[n++] = f2u(a);
    rectangle(to, 0, 0, 1, 1);
}

void foundry_clip(const struct gs_rect *area)
{
    if (!started)
        return;
    if (!area || !target) {
        if (clipped) {
            bind(OBJ_RASTERIZER, H_RASTER);
            clipped = false;
        }
        return;
    }
    /* Dots on the target, top down, as the viewport has them. The edges
     * are kept inside the target (x and y may be negative, as i32). */
    i64 x0 = (i32)area->x, y0 = (i32)area->y, x1 = x0 + area->width, y1 = y0 + area->height;
    i64 w = pics[target].width, h = pics[target].height;
    x0 = x0 < 0 ? 0 : x0 > w ? w : x0;
    x1 = x1 < x0 ? x0 : x1 > w ? w : x1;
    y0 = y0 < 0 ? 0 : y0 > h ? h : y0;
    y1 = y1 < y0 ? y0 : y1 > h ? h : y1;
    room(4 + 2);
    list[n++] = CMD(CCMD_SET_SCISSOR_STATE, 0, 3);
    list[n++] = 0;                       /* the first (and only) scissor */
    list[n++] = (u32)x0 | (u32)y0 << 16;
    list[n++] = (u32)x1 | (u32)y1 << 16;
    if (!clipped) {
        bind(OBJ_RASTERIZER, H_RASTER_CLIP);
        clipped = true;
    }
}

void foundry_smooth(bool on)
{
    smooth = on;
}

void foundry_premultiplied(bool on)
{
    if (!started || on == premultiplied)
        return;
    bind(OBJ_BLEND, on ? H_BLEND_PRE : H_BLEND);
    premultiplied = on;
}

/* A picture, with the fragment shader `fs` and its constants: CONST[0]
 * (opacity, premultiplied) and, if `more`, CONST[1]. */
static void draw_picture(int pic, const struct gs_rect *from, const struct gs_rect *to,
                         float opacity, u32 fs, const float *more, float turn)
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
    use_fs(fs);
    room(4 + 4 + 11);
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
    list[n++] = CMD(CCMD_SET_CONSTANT_BUFFER, 0, 2 + (more ? 8 : 4));
    list[n++] = SHADER_FRAGMENT;
    list[n++] = 0;
    list[n++] = f2u(opacity < 0 ? 0 : opacity > 1 ? 1 : opacity);
    list[n++] = f2u(premultiplied ? 1.0f : 0.0f);
    list[n++] = 0;
    list[n++] = 0;
    for (int i = 0; more && i < 4; i++)
        list[n++] = f2u(more[i]);

    struct gs_rect all;
    from = whole(pic, from, &all);
    float w = pics[pic].width, h = pics[pic].height;
    if (turn != 0)
        turned(to, turn, from->x / w, from->y / h, (from->x + from->width) / w,
               (from->y + from->height) / h);
    else
        rectangle(to, from->x / w, from->y / h, (from->x + from->width) / w,
                  (from->y + from->height) / h);
}

void foundry_picture(int pic, const struct gs_rect *from, const struct gs_rect *to, float opacity)
{
    draw_picture(pic, from, to, opacity, H_FS_PICTURE, NULL, 0);
}

void foundry_picture_turned(int pic, const struct gs_rect *from, const struct gs_rect *to,
                            float opacity, float turn)
{
    draw_picture(pic, from, to, opacity, H_FS_PICTURE, NULL, turn);
}

void foundry_picture_rounded(int pic, const struct gs_rect *from, const struct gs_rect *to,
                             float opacity, u32 top_radius, u32 bottom_radius)
{
    if (!to)
        return;
    /* No bigger than half the rectangle, or the corners overlap. */
    u32 most = (to->width < to->height ? to->width : to->height) / 2;
    float more[4] = { (float)to->width, (float)to->height,
                      (float)(top_radius < most ? top_radius : most),
                      (float)(bottom_radius < most ? bottom_radius : most) };
    draw_picture(pic, from, to, opacity, H_FS_ROUNDED, more, 0);
}

int foundry_frame_done(void)
{
    foundry_clip(NULL);
    target = 0;
    return flush(true);
}
