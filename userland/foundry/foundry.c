/* Foundry: GS/OS 64's GPU drawing library (see foundry.h).
 *
 * This file speaks virgl, QEMU's 3D language (virglrenderer's
 * virgl_protocol.h). The Pi's language will be a second part beside it.
 *
 * How it draws (GPU step 7, 8 Dec 2026). Every 2D shape is one
 * rectangle: two triangles. There are
 * no vertex buffers: the vertex shader works out each corner from its
 * number (0 to 3), and each rectangle's numbers (where, which part of
 * the source, colour, ...) travel in the command list as the vertex
 * shader's constants, 5 sets of 4 a rectangle. Rectangles drawn one
 * after another with the same shader, picture, sampler and blending are
 * a batch: up to BATCH of them go in one constant buffer and one draw
 * of two triangles each (6 corners: the shader finds its rectangle as
 * the corner's number / 6). Not instancing: QEMU's virgl on the Mac
 * asks the Mac's OpenGL for an extension it hasn't got.
 * A batch is sent when the next rectangle needs something else, when
 * it's full, and before anything else goes into the list, so the order
 * stays the order the program drew in.
 *
 * What's bound (shaders, blending, rasteriser and clip, depth state,
 * sampler and picture, framebuffer and viewport) is remembered, and
 * bound again only when it changes. The 3D part (foundry3d.c) binds its
 * own between 2D draws; fd_restore_2d forgets all of it, and the next
 * batch binds what it needs.
 *
 * Objects Foundry's 2D makes in its context, once (numbers below 200:
 * see foundry_private.h):
 *   shaders   one vertex shader; fragment shaders for a colour, a
 *             picture, a picture with rounded corners, and Ink's GPU
 *             engine's two: a cover (how much of each dot a shape
 *             covers) tinted, and a rectangle with smooth edges
 *   states    blending (straight alpha, like Ink; and premultiplied, for
 *             pictures Ink drew onto clear dots), no depth, two
 *             rasterisers (plain, and clipped), two samplers (sharp and
 *             smooth)
 * and, the first time each picture is used, a "surface" (to draw into
 * it) and a "sampler view" (to draw from it), at 1000 and up. */

#include "foundry_private.h"
#include "foundry_2d.h"
#include "math.h"

/* ---- virgl's numbers (the shared ones are in foundry_private.h) ---- */
#define PRIM_TRIANGLES       4
#define VIRGL_BGRA           1
#define VIRGL_BGRX           2
#define BLEND_ONE            0x01
#define BLEND_SRC_ALPHA      0x03
#define BLEND_INV_SRC_ALPHA  0x13
#define WRAP_CLAMP_TO_EDGE   2
#define MIPFILTER_NONE       2

/* Our object numbers (any we like, unique in our context, below 200). */
enum { H_VS = 1, H_FS_FILL, H_FS_PICTURE, H_BLEND, H_DSA, H_RASTER, H_VE, H_SHARP, H_SMOOTH,
       H_FS_ROUNDED, H_BLEND_PRE, H_RASTER_CLIP, H_FS_COVER, H_FS_RECT };
#define H_SURFACE(pic)       (1000 + (u32)(pic) * 2)
#define H_VIEW(pic)          (1001 + (u32)(pic) * 2)

/* Rectangles in one batch. Their constants (5 sets of 4 floats each)
 * must fit the smallest vertex shader constant room a GPU may have (256
 * sets of 4 in OpenGL ES). */
#define BATCH      48
#define PER        5                     /* sets of 4 a rectangle */

/* ---- The shaders, in TGSI (Gallium's shader language, as text) ----
 *
 * The vertex shader. Rectangle i's constants start at CONST[5 i]:
 *   0  its middle (x, y) and half its x side (x, y), in clip space
 *   1  half its y side (x, y), in clip space; its size in dots (w, h)
 *   2  the part of the source: u0, v0, u1, v1 (0 to 1)
 *   3  A, for the fragment shader (a colour, or opacity and so on)
 *   4  B, the same
 * Corner number v is rectangle v / 6's corner c: v mod 6 is 0 1 2 (a
 * triangle) then 3 4 5, which are c = 1 2 3 (the other). Corner c is
 * at fx = bit 0, fy = bit 1 of c: the middle, plus (2 fx -
 * 1) times the x side, plus (2 fy - 1) times the y side (so turned
 * rectangles are no different). Out: GENERIC[0] the source spot,
 * GENERIC[1] the spot in the rectangle in dots from its top left,
 * GENERIC[2] A and GENERIC[3] B (the same at all four corners). */
#define STR_(x) #x
#define STR(x)  STR_(x)
static const char vs_text[] =
    "VERT\n"
    "DCL SV[0], VERTEXID\n"
    "DCL OUT[0], POSITION\n"
    "DCL OUT[1], GENERIC[0]\n"
    "DCL OUT[2], GENERIC[1]\n"
    "DCL OUT[3], GENERIC[2]\n"
    "DCL OUT[4], GENERIC[3]\n"
    "DCL CONST[0.." STR(239) "]\n"
    "DCL ADDR[0]\n"
    "DCL TEMP[0..4]\n"
    "IMM[0] UINT32 {6, 5, 0, 0}\n"
    "IMM[1] FLT32 {0.0000, 1.0000, 2.0000, -1.0000}\n"
    "IMM[2] FLT32 {3.0000, -2.0000, 0.5000, 0.0000}\n"
    "  0: UDIV TEMP[0].z, SV[0].xxxx, IMM[0].xxxx\n"                  /* the rectangle */
    "  1: UMOD TEMP[0].w, SV[0].xxxx, IMM[0].xxxx\n"                  /* its corner, 0 to 5 */
    "  2: U2F TEMP[0].w, TEMP[0].wwww\n"
    "  3: SGE TEMP[1].x, TEMP[0].wwww, IMM[2].xxxx\n"
    "  4: MAD TEMP[0].w, TEMP[1].xxxx, IMM[2].yyyy, TEMP[0].wwww\n"   /* 0 1 2, then 1 2 3 */
    "  5: MUL TEMP[1].x, TEMP[0].wwww, IMM[2].zzzz\n"
    "  6: FLR TEMP[0].y, TEMP[1].xxxx\n"                              /* fy */
    "  7: MAD TEMP[0].x, TEMP[0].yyyy, IMM[2].yyyy, TEMP[0].wwww\n"   /* fx */
    "  8: UMUL TEMP[0].z, TEMP[0].zzzz, IMM[0].yyyy\n"
    "  9: UARL ADDR[0].x, TEMP[0].zzzz\n"
    " 10: MOV TEMP[1], CONST[ADDR[0].x]\n"
    " 11: MOV TEMP[2], CONST[ADDR[0].x+1]\n"
    " 12: MAD TEMP[3].xy, TEMP[0].xyyy, IMM[1].zzzz, IMM[1].wwww\n"    /* 2 f - 1 */
    " 13: MAD TEMP[4].xy, TEMP[3].xxxx, TEMP[1].zwww, TEMP[1].xyyy\n"
    " 14: MAD TEMP[4].xy, TEMP[3].yyyy, TEMP[2].xyyy, TEMP[4].xyyy\n"
    " 15: MOV TEMP[4].zw, IMM[1].xxxy\n"
    " 16: MOV OUT[0], TEMP[4]\n"
    " 17: MOV TEMP[1], CONST[ADDR[0].x+2]\n"
    " 18: LRP TEMP[3].x, TEMP[0].xxxx, TEMP[1].zzzz, TEMP[1].xxxx\n"
    " 19: LRP TEMP[3].y, TEMP[0].yyyy, TEMP[1].wwww, TEMP[1].yyyy\n"
    " 20: MOV TEMP[3].zw, IMM[1].xxxy\n"
    " 21: MOV OUT[1], TEMP[3]\n"
    " 22: MUL TEMP[3].xy, TEMP[0].xyyy, TEMP[2].zwww\n"
    " 23: MOV OUT[2], TEMP[3]\n"
    " 24: MOV OUT[3], CONST[ADDR[0].x+3]\n"
    " 25: MOV OUT[4], CONST[ADDR[0].x+4]\n"
    " 26: END\n";
_Static_assert(BATCH * PER - 1 == 239, "the vertex shader's CONST range");

#define FS_HEAD \
    "FRAG\n" \
    "PROPERTY FS_COLOR0_WRITES_ALL_CBUFS 1\n" \
    "DCL IN[0], GENERIC[0], LINEAR\n" \
    "DCL IN[1], GENERIC[1], LINEAR\n" \
    "DCL IN[2], GENERIC[2], LINEAR\n" \
    "DCL IN[3], GENERIC[3], LINEAR\n" \
    "DCL OUT[0], COLOR\n"

/* One colour: A. */
static const char fs_fill_text[] =
    FS_HEAD
    "  0: MOV OUT[0], IN[2]\n"
    "  1: END\n";

/* A picture's dot, made A.x more see-through. A.y is 1 if the picture
 * is premultiplied: then the colour fades too. */
static const char fs_picture_text[] =
    FS_HEAD
    "DCL SAMP[0]\n"
    "DCL SVIEW[0], 2D, FLOAT\n"
    "DCL TEMP[0..1]\n"
    "IMM[0] FLT32 {1.0000, 0.0000, 0.0000, 0.0000}\n"
    "  0: TEX TEMP[0], IN[0], SAMP[0], 2D\n"
    "  1: LRP TEMP[1].x, IN[2].yyyy, IN[2].xxxx, IMM[0].xxxx\n"
    "  2: MUL TEMP[0].xyz, TEMP[0].xyzz, TEMP[1].xxxx\n"
    "  3: MUL TEMP[0].w, TEMP[0].wwww, IN[2].xxxx\n"
    "  4: MOV OUT[0], TEMP[0]\n"
    "  5: END\n";

/* The same, with rounded corners. B is the rectangle's width and height
 * in dots, then the top corners' radius and the bottom ones'. How much
 * of a dot is inside: 0.5 less its distance from the rounded
 * rectangle's edge, clamped (as Ink's draw_inside: r - length + 0.5).
 * With p the dot's place from the middle, c half the size:
 *     q = |p| - (c - r)
 *     distance = length(max(q, 0)) + min(max(q.x, q.y), 0) - r
 * The min term matters: without it a radius of 0 is half in everywhere. */
static const char fs_rounded_text[] =
    FS_HEAD
    "DCL SAMP[0]\n"
    "DCL SVIEW[0], 2D, FLOAT\n"
    "DCL TEMP[0..2]\n"
    "IMM[0] FLT32 {0.5000, 0.0000, 1.0000, 0.0000}\n"
    "  0: TEX TEMP[0], IN[0], SAMP[0], 2D\n"
    "  1: MUL TEMP[2].xy, IN[3].xyyy, IMM[0].xxxx\n"              /* c */
    "  2: ADD TEMP[1].xy, IN[1].xyyy, -TEMP[2].xyyy\n"            /* p */
    "  3: SLT TEMP[2].z, IN[1].yyyy, TEMP[2].yyyy\n"              /* in the top half? */
    "  4: LRP TEMP[2].z, TEMP[2].zzzz, IN[3].zzzz, IN[3].wwww\n"  /* r */
    "  5: ADD TEMP[2].xy, TEMP[2].xyyy, -TEMP[2].zzzz\n"          /* c - r */
    "  6: ADD TEMP[1].xy, |TEMP[1].xyyy|, -TEMP[2].xyyy\n"        /* q */
    "  7: MAX TEMP[2].x, TEMP[1].xxxx, TEMP[1].yyyy\n"
    "  8: MIN TEMP[2].x, TEMP[2].xxxx, IMM[0].yyyy\n"             /* min(max(q.x, q.y), 0) */
    "  9: MAX TEMP[1].xy, TEMP[1].xyyy, IMM[0].yyyy\n"
    " 10: DP2 TEMP[1].x, TEMP[1].xyyy, TEMP[1].xyyy\n"
    " 11: SQRT TEMP[1].x, TEMP[1].xxxx\n"                         /* length(max(q, 0)) */
    " 12: ADD TEMP[1].x, TEMP[1].xxxx, TEMP[2].xxxx\n"
    " 13: ADD TEMP[1].x, TEMP[2].zzzz, -TEMP[1].xxxx\n"           /* -distance */
    " 14: ADD_SAT TEMP[1].x, TEMP[1].xxxx, IMM[0].xxxx\n"         /* how much is inside */
    " 15: MUL TEMP[1].x, TEMP[1].xxxx, IN[2].xxxx\n"              /* and the opacity */
    " 16: LRP TEMP[1].y, IN[2].yyyy, TEMP[1].xxxx, IMM[0].zzzz\n"
    " 17: MUL TEMP[0].xyz, TEMP[0].xyzz, TEMP[1].yyyy\n"
    " 18: MUL TEMP[0].w, TEMP[0].wwww, TEMP[1].xxxx\n"
    " 19: MOV OUT[0], TEMP[0]\n"
    " 20: END\n";

/* Ink's GPU engine: a cover. The picture holds four covers in each dot
 * (one a byte); B has a 1 for the one to use. A is the colour,
 * premultiplied (drawn with premultiplied blending). */
static const char fs_cover_text[] =
    FS_HEAD
    "DCL SAMP[0]\n"
    "DCL SVIEW[0], 2D, FLOAT\n"
    "DCL TEMP[0]\n"
    "  0: TEX TEMP[0], IN[0], SAMP[0], 2D\n"
    "  1: DP4 TEMP[0].x, TEMP[0], IN[3]\n"
    "  2: MUL OUT[0], IN[2], TEMP[0].xxxx\n"
    "  3: END\n";

/* Ink's GPU engine: a rectangle with smooth edges, as ink_rect. B is the
 * rectangle in dots from the drawn rectangle's top left (x0, y0, x1,
 * y1); a dot's share is how much of its row the rectangle covers times
 * how much of its column. A is the colour, premultiplied. */
static const char fs_rect_text[] =
    FS_HEAD
    "DCL TEMP[0..1]\n"
    "IMM[0] FLT32 {0.5000, 0.0000, 1.0000, 0.0000}\n"
    "  0: ADD TEMP[0].xy, IN[1].xyyy, IMM[0].xxxx\n"
    "  1: MIN TEMP[0].xy, TEMP[0].xyyy, IN[3].zwww\n"
    "  2: ADD TEMP[1].xy, IN[1].xyyy, -IMM[0].xxxx\n"
    "  3: MAX TEMP[1].xy, TEMP[1].xyyy, IN[3].xyyy\n"
    "  4: ADD_SAT TEMP[0].xy, TEMP[0].xyyy, -TEMP[1].xyyy\n"
    "  5: MUL TEMP[0].x, TEMP[0].xxxx, TEMP[0].yyyy\n"
    "  6: MUL OUT[0], IN[2], TEMP[0].xxxx\n"
    "  7: END\n";

/* ---- What Foundry knows about each picture (by number) ---- */
#define MAX_ID 4096
#define HAS_SURFACE 1
#define HAS_VIEW    2
static struct { u16 width, height; u8 format, made; } pics[MAX_ID];

static bool started;
static u32 list[GS_GPU_LIST_MAX / 4];
static u32 n;                            /* words in the list so far */
static int target;                       /* this frame's picture */
static bool smooth;
static bool premultiplied;
static bool clipped;                     /* foundry_clip's area is in force */
static u32 scissor[2];                   /* the clip in dots, as SET_SCISSOR_STATE takes it */
static void (*on_submit)(void);          /* fd2_on_submit */

/* The batch being gathered, and what it needs bound. */
struct need { u32 fs, view, sampler, blend; };
static float batch[BATCH * PER * 4];
static u32 nbatch;
static struct need want;

/* What's bound now; 0 is "not known" (after fd_restore_2d, say). */
static struct need bound;
static u32 bound_raster;
static bool fixed_bound;                 /* the vertex shader, depth state, vertex elements */
static bool frame_bound;                 /* the framebuffer and viewport for `target` */
static bool scissor_bound;

static u32 f2u(float f)
{
    union { float f; u32 u; } v = { f };
    return v.u;
}

/* Send the list as it is: the bottom layer. */
static int submit(bool finish)
{
    if (!n)
        return GS_OK;
    if (on_submit)
        on_submit();                     /* covers the list draws from go first */
    int r = gs_gpu_submit(list, n * 4, finish ? GS_GPU_FINISH : 0);
    n = 0;
    return r;
}

/* Room for `words` more, sending what's there if it's full. */
static void room(u32 words)
{
    if (n + words > sizeof(list) / 4)
        submit(false);
}

static void emit(void);

/* Everything drawn so far into the list, then the list sent. */
static int flush(bool finish)
{
    emit();
    return submit(finish);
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
    list[n++] = 2048;                    /* room for the translated shader */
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

/* Forget everything bound: the next batch binds what it needs. */
static void forget(void)
{
    bound = (struct need){ 0 };
    bound_raster = 0;
    fixed_bound = frame_bound = scissor_bound = false;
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
    nbatch = 0;
    shader(H_VS, SHADER_VERTEX, vs_text);
    shader(H_FS_FILL, SHADER_FRAGMENT, fs_fill_text);
    shader(H_FS_PICTURE, SHADER_FRAGMENT, fs_picture_text);
    shader(H_FS_ROUNDED, SHADER_FRAGMENT, fs_rounded_text);
    shader(H_FS_COVER, SHADER_FRAGMENT, fs_cover_text);
    shader(H_FS_RECT, SHADER_FRAGMENT, fs_rect_text);

    /* Blending, straight alpha as Ink mixes: colour = src * a + dst * (1 - a).
     * Premultiplied (the colour already has a in it): src + dst * (1 - a). */
    for (int pre = 0; pre < 2; pre++) {
        room(12);
        list[n++] = CMD(CCMD_CREATE_OBJECT, OBJ_BLEND, 11);
        list[n++] = pre ? H_BLEND_PRE : H_BLEND;
        list[n++] = 0;
        list[n++] = 0;
        list[n++] = 1 | (pre ? BLEND_ONE : BLEND_SRC_ALPHA) << 4 | BLEND_INV_SRC_ALPHA << 9 |
                    BLEND_ONE << 17 | BLEND_INV_SRC_ALPHA << 22 | 0xfu << 27;
        for (int i = 1; i < 8; i++)
            list[n++] = 0;
    }

    room(6);
    list[n++] = CMD(CCMD_CREATE_OBJECT, OBJ_DSA, 5);     /* no depth, no stencil */
    list[n++] = H_DSA;
    for (int i = 0; i < 4; i++)
        list[n++] = 0;

    /* Two rasterisers: plain, and the same clipped to a rectangle (the
     * scissor, set by foundry_clip). */
    for (int clip = 0; clip < 2; clip++) {
        room(10);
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

    room(2);
    list[n++] = CMD(CCMD_CREATE_OBJECT, OBJ_VERTEX_ELEMENTS, 1);   /* none: see the top */
    list[n++] = H_VE;

    sampler_state(H_SHARP, false);
    sampler_state(H_SMOOTH, true);

    forget();
    smooth = false;
    premultiplied = false;
    clipped = false;
    target = 0;

    if ((r = submit(true)))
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
        emit();                          /* drawing from it goes first */
        if (pics[pic].made & HAS_SURFACE) {
            room(2);
            list[n++] = CMD(CCMD_DESTROY_OBJECT, OBJ_SURFACE, 1);
            list[n++] = H_SURFACE(pic);
            if (pic == target)
                target = 0;
            frame_bound = false;
        }
        if (pics[pic].made & HAS_VIEW) {
            room(2);
            list[n++] = CMD(CCMD_DESTROY_OBJECT, OBJ_SAMPLER_VIEW, 1);
            list[n++] = H_VIEW(pic);
            if (bound.view == H_VIEW(pic))
                bound.view = 0;          /* a new picture may get the same number */
        }
        flush(true);
    }
    if (pic > 0 && pic < MAX_ID)
        pics[pic] = (typeof(pics[0])){ 0 };
    gs_gpu_drop(pic);
}

/* A picture's sampler view (to draw from it), made the first time. */
u32 fd_view(int pic, u32 *width, u32 *height)
{
    if (!started || pic <= 0 || pic >= MAX_ID || !pics[pic].width)
        return 0;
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
    *width = pics[pic].width;
    *height = pics[pic].height;
    return H_VIEW(pic);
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
    emit();
    target = pic;
    clipped = false;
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
    frame_bound = false;
}

/* The framebuffer and viewport for the target (no depth). */
static void target_state(void)
{
    int pic = target;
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

/* Bind what the batch needs that isn't bound yet. */
static void bind_for_batch(void)
{
    if (!fixed_bound) {
        bind_shader(H_VS, SHADER_VERTEX);
        bind(OBJ_DSA, H_DSA);
        bind(OBJ_VERTEX_ELEMENTS, H_VE);
        fixed_bound = true;
    }
    if (!frame_bound) {
        target_state();
        frame_bound = true;
    }
    u32 raster = clipped ? H_RASTER_CLIP : H_RASTER;
    if (clipped && !scissor_bound) {
        room(4);
        list[n++] = CMD(CCMD_SET_SCISSOR_STATE, 0, 3);
        list[n++] = 0;                   /* the first (and only) scissor */
        list[n++] = scissor[0];
        list[n++] = scissor[1];
        scissor_bound = true;
    }
    if (bound_raster != raster) {
        bind(OBJ_RASTERIZER, raster);
        bound_raster = raster;
    }
    if (bound.fs != want.fs) {
        bind_shader(want.fs, SHADER_FRAGMENT);
        bound.fs = want.fs;
    }
    if (bound.blend != want.blend) {
        bind(OBJ_BLEND, want.blend);
        bound.blend = want.blend;
    }
    if (want.view && bound.view != want.view) {
        room(4);
        list[n++] = CMD(CCMD_SET_SAMPLER_VIEWS, 0, 3);
        list[n++] = SHADER_FRAGMENT;
        list[n++] = 0;
        list[n++] = want.view;
        bound.view = want.view;
    }
    if (want.view && bound.sampler != want.sampler) {
        room(4);
        list[n++] = CMD(CCMD_BIND_SAMPLER_STATES, 0, 3);
        list[n++] = SHADER_FRAGMENT;
        list[n++] = 0;
        list[n++] = want.sampler;
        bound.sampler = want.sampler;
    }
}

/* Put the batch into the list: its constants, and one draw of 4 corners
 * for each rectangle. */
static void emit(void)
{
    if (!nbatch)
        return;
    u32 count = nbatch, words = count * PER * 4;
    nbatch = 0;
    bind_for_batch();
    room(3 + words + 13);
    list[n++] = CMD(CCMD_SET_CONSTANT_BUFFER, 0, 2 + words);
    list[n++] = SHADER_VERTEX;
    list[n++] = 0;
    memcpy(&list[n], batch, words * 4);
    n += words;
    list[n++] = CMD(CCMD_DRAW_VBO, 0, 12);
    list[n++] = 0;                       /* first corner */
    list[n++] = 6 * count;               /* corners: two triangles a rectangle */
    list[n++] = PRIM_TRIANGLES;
    list[n++] = 0;                       /* not indexed */
    list[n++] = 1;                       /* one copy */
    list[n++] = 0;
    list[n++] = 0;
    list[n++] = 0;
    list[n++] = 0;
    list[n++] = 0;                       /* lowest corner number */
    list[n++] = 6 * count - 1;           /* highest */
    list[n++] = 0;
}

/* Room in the batch for a rectangle that needs `need`: its 20 floats.
 * A rectangle that needs something else sends the batch first. */
static float *add(u32 fs, u32 view, u32 blend)
{
    struct need need = { fs, view, view ? (smooth ? H_SMOOTH : H_SHARP) : 0, blend };
    if (nbatch && (nbatch == BATCH || need.fs != want.fs || need.view != want.view ||
                   need.sampler != want.sampler || need.blend != want.blend))
        emit();
    want = need;
    return &batch[nbatch++ * PER * 4];
}

static u32 blend_now(void)
{
    return premultiplied ? H_BLEND_PRE : H_BLEND;
}

/* A rectangle's place: x, y, width and height in dots on the target,
 * turned by `turn` (radians, clockwise on screen) round its middle. */
static void place(float *d, float x, float y, float width, float height, float turn)
{
    float w = pics[target].width, h = pics[target].height;
    float hw = width / 2.0f, hh = height / 2.0f;
    d[0] = (x + hw) * 2.0f / w - 1;
    d[1] = (y + hh) * 2.0f / h - 1;
    if (turn != 0) {
        float c = cosf(turn), s = sinf(turn);
        d[2] = c * hw * 2.0f / w;        /* the turned x side: (cos, sin), dots top down */
        d[3] = s * hw * 2.0f / h;
        d[4] = -s * hh * 2.0f / w;       /* the turned y side: (-sin, cos) */
        d[5] = c * hh * 2.0f / h;
    } else {
        d[2] = hw * 2.0f / w;
        d[3] = 0;
        d[4] = 0;
        d[5] = hh * 2.0f / h;
    }
    d[6] = width;
    d[7] = height;
}

static void set4(float *d, float a, float b, float c, float e)
{
    d[0] = a;
    d[1] = b;
    d[2] = c;
    d[3] = e;
}

/* A straight colour as the shaders take it: premultiplied when `pre`. */
static void colour4(float *d, u32 colour, bool pre)
{
    float a = (colour >> 24) / 255.0f, k = pre ? a : 1.0f;
    set4(d, ((colour >> 16) & 0xff) / 255.0f * k, ((colour >> 8) & 0xff) / 255.0f * k,
         (colour & 0xff) / 255.0f * k, a);
}

void foundry_fill(const struct gs_rect *to, u32 colour)
{
    if (!target || !to)
        return;
    float *d = add(H_FS_FILL, 0, blend_now());
    place(d, (float)(i32)to->x, (float)(i32)to->y, to->width, to->height, 0);
    set4(d + 8, 0, 0, 1, 1);
    colour4(d + 12, colour, premultiplied);
    set4(d + 16, 0, 0, 0, 0);
}

void foundry_clip(const struct gs_rect *area)
{
    if (!started)
        return;
    emit();                              /* drawing so far isn't clipped by this */
    if (!area || !target) {
        clipped = false;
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
    clipped = true;
    scissor[0] = (u32)x0 | (u32)y0 << 16;
    scissor[1] = (u32)x1 | (u32)y1 << 16;
    scissor_bound = false;
}

void foundry_smooth(bool on)
{
    smooth = on;
}

void foundry_premultiplied(bool on)
{
    premultiplied = on;
}

/* A picture, with the fragment shader `fs`: A is (opacity, premultiplied),
 * B is `more` (or nothing). */
static void draw_picture(int pic, const struct gs_rect *from, const struct gs_rect *to,
                         float opacity, u32 fs, const float *more, float turn)
{
    u32 pw, ph, view;
    if (!target || !to || !(view = fd_view(pic, &pw, &ph)))
        return;
    float *d = add(fs, view, blend_now());
    place(d, (float)(i32)to->x, (float)(i32)to->y, to->width, to->height, turn);
    struct gs_rect all;
    from = whole(pic, from, &all);
    float w = pw, h = ph;
    set4(d + 8, from->x / w, from->y / h, (from->x + from->width) / w, (from->y + from->height) / h);
    set4(d + 12, opacity < 0 ? 0 : opacity > 1 ? 1 : opacity, premultiplied ? 1.0f : 0.0f, 0, 0);
    if (more)
        set4(d + 16, more[0], more[1], more[2], more[3]);
    else
        set4(d + 16, 0, 0, 0, 0);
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
    frame_bound = false;
    return flush(true);
}

/* ---- Ink's GPU engine (foundry_2d.h) ---- */

void fd2_cover(int sheet, u32 channel, const struct gs_rect *from, i32 x, i32 y, u32 colour)
{
    u32 pw, ph, view;
    if (!target || !from || !(colour >> 24) || !(view = fd_view(sheet, &pw, &ph)))
        return;
    bool was = smooth;
    smooth = false;                      /* a cover is drawn dot for dot */
    float *d = add(H_FS_COVER, view, H_BLEND_PRE);
    smooth = was;
    place(d, (float)x, (float)y, from->width, from->height, 0);
    float w = pw, h = ph;
    set4(d + 8, from->x / w, from->y / h, (from->x + from->width) / w, (from->y + from->height) / h);
    colour4(d + 12, colour, true);
    /* Dots are 0xAARRGGBB: byte 0 is blue (.z), 1 green, 2 red, 3 see-through. */
    static const u8 lane[4] = { 2, 1, 0, 3 };
    set4(d + 16, 0, 0, 0, 0);
    d[16 + lane[channel & 3]] = 1;
}

void fd2_rect(float x0, float y0, float x1, float y1, u32 colour)
{
    if (!target || !(colour >> 24) || x1 <= x0 || y1 <= y0)
        return;
    float l = floorf(x0), t = floorf(y0), r = ceilf(x1), b = ceilf(y1);
    float *d = add(H_FS_RECT, 0, H_BLEND_PRE);
    place(d, l, t, r - l, b - t, 0);
    set4(d + 8, 0, 0, 1, 1);
    colour4(d + 12, colour, true);
    set4(d + 16, x0 - l, y0 - t, x1 - l, y1 - t);
}

void fd2_dots(int pic, const struct gs_rect *from, i32 x, i32 y)
{
    u32 pw, ph, view;
    if (!target || !from || !(view = fd_view(pic, &pw, &ph)))
        return;
    bool was = smooth;
    smooth = false;                      /* dot for dot */
    float *d = add(H_FS_PICTURE, view, H_BLEND_PRE);
    smooth = was;
    place(d, (float)x, (float)y, from->width, from->height, 0);
    float w = pw, h = ph;
    set4(d + 8, from->x / w, from->y / h, (from->x + from->width) / w, (from->y + from->height) / h);
    set4(d + 12, 1, 1, 0, 0);            /* solid as they are, premultiplied */
    set4(d + 16, 0, 0, 0, 0);
}

void fd2_on_submit(void (*fn)(void))
{
    on_submit = fn;
}

u32 fd2_target(u32 *width, u32 *height)
{
    if (!target)
        return 0;
    *width = pics[target].width;
    *height = pics[target].height;
    return (u32)target;
}

/* ---- Shared with Foundry's other parts (foundry_private.h) ---- */

u32 *fd_words(u32 words)
{
    emit();                              /* 2D drawn so far goes first */
    room(words);
    u32 *at = &list[n];
    n += words;
    return at;
}

int fd_flush(bool finish)
{
    return flush(finish);
}

u32 fd_target(u32 *width, u32 *height)
{
    if (!target)
        return 0;
    *width = pics[target].width;
    *height = pics[target].height;
    return H_SURFACE(target);
}

void fd_restore_2d(void)
{
    if (!started)
        return;
    emit();
    forget();                            /* the next 2D batch binds what it needs */
}
