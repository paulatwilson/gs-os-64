/* Foundry's 3D part (GPU step 6; foundry.h, "3D").
 *
 * This file speaks virgl too, through foundry_private.h, into the same
 * command list as the 2D part.
 *
 * How it draws. A mesh is a list of corners (place, normal, texture
 * spot, colour) and, if given, a list of triangles (three corner numbers
 * each). Meshes are packed into a few big GPU data pictures ("pools"),
 * sent once and drawn as often as you like, like kept pictures.
 *
 * Each draw sends one block of constants: the corner-to-screen matrix
 * (camera times the mesh's place), the place on its own (for normals and
 * the haze), the sun, and where its texture is. The vertex shader lights
 * each corner (the sun, plus a dim light from everywhere) and works out
 * how much haze lies between it and the camera. The fragment shader
 * blends colour, texture and haze. Faces turned away aren't drawn, and
 * a depth picture keeps near things in front of far ones.
 *
 * Objects it makes in the context, once (numbers 200 to 299):
 *   shaders   one vertex shader, two fragment ones (colours; a texture)
 *   states    no blending, depth test and write, a rasteriser that
 *             drops back faces and clips, two samplers, corner layout
 * and a surface for each depth picture. */

#include "foundry_private.h"
#include "math.h"

/* ---- virgl's numbers (virgl_hw.h, Gallium's p_defines.h) ---- */
#define PRIM_TRIANGLES        4
#define VIRGL_Z32_FLOAT       18
#define VIRGL_R32G32_FLOAT    29
#define VIRGL_R32G32B32_FLOAT 30
#define VIRGL_B8G8R8A8        1
#define CLEAR_DEPTH           1          /* PIPE_CLEAR_DEPTH */
#define FUNC_LESS             1
#define FACE_BACK             2
#define WRAP_CLAMP_TO_EDGE    2
#define MIPFILTER_NONE        2

/* Our object numbers. */
enum { H3_VS = 200, H3_FS_COLOUR, H3_FS_TEXTURE, H3_BLEND, H3_DSA, H3_RASTER, H3_VE,
       H3_SHARP, H3_SMOOTH };
#define H3_DEPTH_SURFACE(slot) (240 + (u32)(slot))
#define DEPTHS 8

/* ---- The shaders ----
 * Vertex shader constants:
 *   CONST[0..3]   the corner-to-clip-space matrix, one row each
 *   CONST[4..6]   the mesh's place in the world, one row each (x, y, z)
 *   CONST[7]      towards the sun (world, length 1)
 *   CONST[8]      the sun's colour
 *   CONST[9]      the light from everywhere
 *   CONST[10]     the camera (x, y, z), and in w how fast the haze
 *                 thickens (1 over the distance that hides half)
 *   CONST[11]     the texture's place in its picture: x, y, then width
 *                 and height (0 to 1)
 *   CONST[12..43] the lamps (foundry_lamps), two each: where (x, y, z)
 *                 and 1 / reach squared in w; then its colour (0: none)
 * Out: GENERIC[0] the lit colour; GENERIC[1] the texture spot (x, y)
 * and how much isn't haze (z, 1 near, 0 far).
 *
 * Light at a corner: the sun (as much as the corner faces it), the light
 * from everywhere, and each lamp: its colour times (1 - d^2 / reach^2)^2,
 * times how much the corner faces it (a quarter even facing away, so
 * pools look soft). Then a corner's alpha below 1 makes it light itself:
 * at 0 it shows its own colour whatever the light (lamps, windows). The
 * lamps are written out one by one (no loops: kept to what virgl surely
 * takes); vs3_make builds the text. */
#define LAMPS FOUNDRY_LAMPS
static char vs3_text[24576];
static void vs3_make(void)
{
    static const char head[] =
        "VERT\n"
        "DCL IN[0]\n"
        "DCL IN[1]\n"
        "DCL IN[2]\n"
        "DCL IN[3]\n"
        "DCL OUT[0], POSITION\n"
        "DCL OUT[1], GENERIC[0]\n"
        "DCL OUT[2], GENERIC[1]\n"
        "DCL CONST[0..43]\n"
        "DCL TEMP[0..5]\n"
        "IMM[0] FLT32 {1.0000, 0.0000, 0.0000, 0.0000}\n"
        "IMM[1] FLT32 {0.7500, 0.2500, 0.0001, 0.0000}\n";
    static const char *const start[] = {
        "MOV TEMP[0].xyz, IN[0].xyzz",
        "MOV TEMP[0].w, IMM[0].xxxx",
        "DP4 OUT[0].x, CONST[0], TEMP[0]",
        "DP4 OUT[0].y, CONST[1], TEMP[0]",
        "DP4 OUT[0].z, CONST[2], TEMP[0]",
        "DP4 OUT[0].w, CONST[3], TEMP[0]",
        "DP4 TEMP[1].x, CONST[4], TEMP[0]",            /* the corner in the world */
        "DP4 TEMP[1].y, CONST[5], TEMP[0]",
        "DP4 TEMP[1].z, CONST[6], TEMP[0]",
        "DP3 TEMP[2].x, CONST[4].xyzz, IN[1].xyzz",     /* its normal in the world */
        "DP3 TEMP[2].y, CONST[5].xyzz, IN[1].xyzz",
        "DP3 TEMP[2].z, CONST[6].xyzz, IN[1].xyzz",
        "DP3 TEMP[2].w, TEMP[2].xyzz, TEMP[2].xyzz",
        "RSQ TEMP[2].w, TEMP[2].wwww",
        "MUL TEMP[2].xyz, TEMP[2].xyzz, TEMP[2].wwww",
        "DP3 TEMP[3].x, TEMP[2].xyzz, CONST[7].xyzz",   /* how much it faces the sun */
        "MAX TEMP[3].x, TEMP[3].xxxx, IMM[0].yyyy",
        "MAD TEMP[3].xyz, CONST[8].xyzz, TEMP[3].xxxx, CONST[9].xyzz",
    };
    static const char *const lamp[] = {
        "ADD TEMP[4].xyz, CONST[%d].xyzz, -TEMP[1].xyzz",       /* towards the lamp */
        "DP3 TEMP[5].x, TEMP[4].xyzz, TEMP[4].xyzz",
        "MAD TEMP[5].y, -TEMP[5].xxxx, CONST[%d].wwww, IMM[0].xxxx",
        "MAX TEMP[5].y, TEMP[5].yyyy, IMM[0].yyyy",
        "MUL TEMP[5].y, TEMP[5].yyyy, TEMP[5].yyyy",            /* how near */
        "ADD TEMP[5].x, TEMP[5].xxxx, IMM[1].zzzz",
        "RSQ TEMP[5].x, TEMP[5].xxxx",
        "DP3 TEMP[5].z, TEMP[4].xyzz, TEMP[2].xyzz",
        "MUL TEMP[5].z, TEMP[5].zzzz, TEMP[5].xxxx",            /* how much it faces it */
        "MAD TEMP[5].z, TEMP[5].zzzz, IMM[1].xxxx, IMM[1].yyyy",
        "MAX TEMP[5].z, TEMP[5].zzzz, IMM[0].yyyy",
        "MUL TEMP[5].y, TEMP[5].yyyy, TEMP[5].zzzz",
        "MAD TEMP[3].xyz, CONST[%d].xyzz, TEMP[5].yyyy, TEMP[3].xyzz",
    };
    static const char *const end[] = {
        "LRP TEMP[3].xyz, IN[3].wwww, TEMP[3].xyzz, IMM[0].xxxx",   /* glow: alpha below 1 */
        "MUL OUT[1].xyz, IN[3].xyzz, TEMP[3].xyzz",
        "MOV OUT[1].w, IMM[0].xxxx",
        "ADD TEMP[1].xyz, TEMP[1].xyzz, -CONST[10].xyzz",          /* the haze: 2 to the */
        "DP3 TEMP[1].x, TEMP[1].xyzz, TEMP[1].xyzz",               /* -(distance / half) */
        "SQRT TEMP[1].x, TEMP[1].xxxx",
        "MUL TEMP[1].x, TEMP[1].xxxx, -CONST[10].wwww",
        "EX2 TEMP[1].x, TEMP[1].xxxx",
        "MAD OUT[2].xy, IN[2].xyyy, CONST[11].zwww, CONST[11].xyyy",
        "MOV OUT[2].z, TEMP[1].xxxx",
        "MOV OUT[2].w, IMM[0].xxxx",
    };
    usize n = 0, room = sizeof(vs3_text);
    int line = 0;
    char ins[96];
    n += (usize)snprintf(vs3_text + n, room - n, "%s", head);
    for (u32 i = 0; i < sizeof(start) / sizeof(start[0]); i++)
        n += (usize)snprintf(vs3_text + n, room - n, "%3d: %s\n", line++, start[i]);
    for (int l = 0; l < LAMPS; l++)
        for (u32 i = 0; i < sizeof(lamp) / sizeof(lamp[0]); i++) {
            snprintf(ins, sizeof(ins), lamp[i], i == 12 ? 13 + 2 * l : 12 + 2 * l);
            n += (usize)snprintf(vs3_text + n, room - n, "%3d: %s\n", line++, ins);
        }
    for (u32 i = 0; i < sizeof(end) / sizeof(end[0]); i++)
        n += (usize)snprintf(vs3_text + n, room - n, "%3d: %s\n", line++, end[i]);
    snprintf(vs3_text + n, room - n, "%3d: END\n", line);
}

/* Colours only: CONST[0] is the haze's colour. */
static const char fs3_colour_text[] =
    "FRAG\n"
    "PROPERTY FS_COLOR0_WRITES_ALL_CBUFS 1\n"
    "DCL IN[0], GENERIC[0], PERSPECTIVE\n"
    "DCL IN[1], GENERIC[1], PERSPECTIVE\n"
    "DCL OUT[0], COLOR\n"
    "DCL CONST[0]\n"
    "DCL TEMP[0]\n"
    "  0: LRP TEMP[0].xyz, IN[1].zzzz, IN[0].xyzz, CONST[0].xyzz\n"
    "  1: MOV TEMP[0].w, IN[0].wwww\n"
    "  2: MOV OUT[0], TEMP[0]\n"
    "  3: END\n";

/* A texture times the lit colour. Dots less than half solid aren't
 * drawn at all (cut-outs, as sprites in a 3D world need). */
static const char fs3_texture_text[] =
    "FRAG\n"
    "PROPERTY FS_COLOR0_WRITES_ALL_CBUFS 1\n"
    "DCL IN[0], GENERIC[0], PERSPECTIVE\n"
    "DCL IN[1], GENERIC[1], PERSPECTIVE\n"
    "DCL OUT[0], COLOR\n"
    "DCL SAMP[0]\n"
    "DCL SVIEW[0], 2D, FLOAT\n"
    "DCL CONST[0]\n"
    "DCL TEMP[0..1]\n"
    "IMM[0] FLT32 {0.5000, 1.0000, 0.0000, 0.0000}\n"
    "  0: TEX TEMP[0], IN[1], SAMP[0], 2D\n"
    "  1: ADD TEMP[1].x, TEMP[0].wwww, -IMM[0].xxxx\n"
    "  2: KILL_IF TEMP[1].xxxx\n"
    "  3: MUL TEMP[0].xyz, TEMP[0].xyzz, IN[0].xyzz\n"
    "  4: LRP TEMP[0].xyz, IN[1].zzzz, TEMP[0].xyzz, CONST[0].xyzz\n"
    "  5: MOV TEMP[0].w, IMM[0].yyyy\n"
    "  6: MOV OUT[0], TEMP[0]\n"
    "  7: END\n";

/* ---- State ---- */
static bool ready;                       /* our objects are made */
static struct { int pic; u32 width, height; } depths[DEPTHS];

static float view[16];                   /* the camera: world to clip space, rows */
static float eye[3];
static float sun_to[3] = { 0, 1, 0 }, sun_colour[3] = { 1, 1, 1 }, ambient[3] = { 0.3f, 0.3f, 0.3f };
static float haze[3], haze_rate;         /* 1 / the distance that hides half */
static float lamps[LAMPS * 8];           /* CONST[12..43]: where and 1 / reach^2, colour */

static bool in_3d;                       /* between foundry_3d and foundry_2d */
static u32 bound_fs3;
static bool smooth3;
static u32 bound_sampler3;               /* 0: 2D's are bound */

/* Meshes live in pools: big data pictures on shares we keep mapped. */
#define POOLS      8
#define POOL_WORDS (1024u * 1024)        /* 4 MB each */
static struct { int pic, share; u32 *words; u32 used, meshes; } pools[POOLS];   /* meshes: in it now */

static void make_shader(u32 handle, u32 type, const char *text)
{
    u32 bytes = (u32)strlen(text) + 1, words = (bytes + 3) / 4;
    u32 *w = fd_words(6 + words);
    w[0] = CMD(CCMD_CREATE_OBJECT, OBJ_SHADER, 5 + words);
    w[1] = handle;
    w[2] = type;
    w[3] = bytes;
    w[4] = bytes > 2048 ? bytes : 2048;  /* room for the translated shader (tokens) */
    w[5] = 0;
    w[6 + words - 1] = 0;
    memcpy(&w[6], text, bytes);
}

static void bind3(u32 obj, u32 handle)
{
    u32 *w = fd_words(2);
    w[0] = CMD(CCMD_BIND_OBJECT, obj, 1);
    w[1] = handle;
}

static void bind_shader3(u32 handle, u32 type)
{
    u32 *w = fd_words(3);
    w[0] = CMD(CCMD_BIND_SHADER, 0, 2);
    w[1] = handle;
    w[2] = type;
}

static void sampler3(u32 handle, bool linear)
{
    u32 *w = fd_words(10);
    w[0] = CMD(CCMD_CREATE_OBJECT, OBJ_SAMPLER_STATE, 9);
    w[1] = handle;
    w[2] = WRAP_CLAMP_TO_EDGE | WRAP_CLAMP_TO_EDGE << 3 | WRAP_CLAMP_TO_EDGE << 6 |
           (u32)linear << 9 | MIPFILTER_NONE << 11 | (u32)linear << 13;
    for (int i = 3; i < 10; i++)
        w[i] = 0;
}

/* Our objects, the first time 3D is used. */
static bool start3(void)
{
    if (ready)
        return true;
    if (foundry_start())
        return false;
    vs3_make();
    make_shader(H3_VS, SHADER_VERTEX, vs3_text);
    make_shader(H3_FS_COLOUR, SHADER_FRAGMENT, fs3_colour_text);
    make_shader(H3_FS_TEXTURE, SHADER_FRAGMENT, fs3_texture_text);

    u32 *w = fd_words(12);               /* no blending: every dot is solid */
    w[0] = CMD(CCMD_CREATE_OBJECT, OBJ_BLEND, 11);
    w[1] = H3_BLEND;
    w[2] = 0;
    w[3] = 0;
    w[4] = 0xfu << 27;
    for (int i = 5; i < 12; i++)
        w[i] = 0;

    w = fd_words(6);                     /* nearer dots win, and are kept */
    w[0] = CMD(CCMD_CREATE_OBJECT, OBJ_DSA, 5);
    w[1] = H3_DSA;
    w[2] = 1u | 1u << 1 | FUNC_LESS << 2;
    w[3] = w[4] = w[5] = 0;

    w = fd_words(10);                    /* back faces dropped; clipped to the area */
    w[0] = CMD(CCMD_CREATE_OBJECT, OBJ_RASTERIZER, 9);
    w[1] = H3_RASTER;
    w[2] = 1u << 1 | (u32)FACE_BACK << 8 | 1u << 14 | 1u << 15 | 1u << 29;
    w[3] = fd_f2u(1.0f);
    w[4] = w[5] = 0;
    w[6] = fd_f2u(1.0f);
    w[7] = w[8] = w[9] = 0;

    /* A corner (foundry_corner): place, normal, texture spot, colour. */
    static const u32 layout[4][2] = {
        { 0, VIRGL_R32G32B32_FLOAT }, { 12, VIRGL_R32G32B32_FLOAT },
        { 24, VIRGL_R32G32_FLOAT }, { 32, VIRGL_B8G8R8A8 },
    };
    w = fd_words(2 + 16);
    w[0] = CMD(CCMD_CREATE_OBJECT, OBJ_VERTEX_ELEMENTS, 1 + 16);
    w[1] = H3_VE;
    for (int i = 0; i < 4; i++) {
        w[2 + i * 4] = layout[i][0];     /* where in the corner */
        w[3 + i * 4] = 0;                /* every corner, not every copy */
        w[4 + i * 4] = 0;                /* vertex buffer 0 */
        w[5 + i * 4] = layout[i][1];
    }
    sampler3(H3_SHARP, false);
    sampler3(H3_SMOOTH, true);
    if (fd_flush(true))
        return false;
    ready = true;
    return true;
}

/* ---- Depth pictures ---- */

int foundry_new_depth(u32 width, u32 height)
{
    if (!start3())
        return GS_ERR_NOT_FOUND;
    int slot = -1;
    for (int i = 0; i < DEPTHS && slot < 0; i++)
        if (!depths[i].pic)
            slot = i;
    if (slot < 0)
        return GS_ERR_TOO_MANY;
    /* Its room is in a share of our own. The kernel keeps that memory
     * while the picture lasts, so the share itself can go at once. */
    struct gs_share_info s;
    int share = gs_share_make((u64)width * height * 4, &s);
    if (share < 0)
        return share;
    struct gs_gpu_picture g = { share, 0, width, height, width * 4, GS_GPU_DEPTH, GS_GPU_DRAW_INTO };
    int pic = gs_gpu_picture(&g);
    gs_share_drop(share);
    if (pic <= 0)
        return pic ? pic : GS_ERR_IO;
    u32 *w = fd_words(6);
    w[0] = CMD(CCMD_CREATE_OBJECT, OBJ_SURFACE, 5);
    w[1] = H3_DEPTH_SURFACE(slot);
    w[2] = (u32)pic;
    w[3] = VIRGL_Z32_FLOAT;
    w[4] = w[5] = 0;
    depths[slot].pic = pic;
    depths[slot].width = width;
    depths[slot].height = height;
    return pic;
}

static int depth_slot(int pic)
{
    for (int i = 0; pic > 0 && i < DEPTHS; i++)
        if (depths[i].pic == pic)
            return i;
    return -1;
}

void foundry_drop_depth(int pic)
{
    int slot = depth_slot(pic);
    if (slot < 0)
        return;
    u32 *w = fd_words(2);
    w[0] = CMD(CCMD_DESTROY_OBJECT, OBJ_SURFACE, 1);
    w[1] = H3_DEPTH_SURFACE(slot);
    fd_flush(true);
    gs_gpu_drop(pic);
    depths[slot].pic = 0;
}

/* ---- Meshes ---- */

static u32 *pool_room(u32 words, int *pool, u32 *at)
{
    for (int i = 0; i < POOLS; i++) {
        if (!pools[i].pic) {
            struct gs_share_info s;
            int share = gs_share_make(POOL_WORDS * 4, &s);
            if (share < 0)
                return NULL;
            struct gs_gpu_picture g = { share, 0, POOL_WORDS, 1, POOL_WORDS * 4, GS_GPU_DATA,
                                        GS_GPU_DRAW_FROM };
            int pic = gs_gpu_picture(&g);
            if (pic <= 0) {
                gs_share_drop(share);
                return NULL;
            }
            pools[i].pic = pic;
            pools[i].share = share;
            pools[i].words = (u32 *)s.address;
            pools[i].used = 0;
        }
        if (POOL_WORDS - pools[i].used >= words) {
            *pool = i;
            *at = pools[i].used;
            pools[i].used += words;
            pools[i].meshes++;
            return pools[i].words + *at;
        }
    }
    return NULL;
}

int foundry_new_mesh(const foundry_corner *corners, u32 count, const u32 *triangles, u32 triangle_count,
                 foundry_mesh *m)
{
    *m = (foundry_mesh){ 0 };
    if (!start3())
        return GS_ERR_NOT_FOUND;
    if (!count || (!triangles && count % 3))
        return GS_ERR_BAD_CALL;
    u32 cw = count * (sizeof(foundry_corner) / 4), iw = triangles ? triangle_count * 3 : 0;
    for (u32 i = 0; i < iw; i++)
        if (triangles[i] >= count)
            return GS_ERR_BAD_CALL;
    int pool;
    u32 at;
    u32 *w = pool_room(cw + iw, &pool, &at);
    if (!w)
        return GS_ERR_NO_MEMORY;
    memcpy(w, corners, cw * 4);
    if (iw)
        memcpy(w + cw, triangles, iw * 4);
    struct gs_rect area = { at, 0, cw + iw, 1 };
    int r = fd_flush(false);
    if (!r)
        r = gs_gpu_upload(pools[pool].pic, &area);
    if (r) {
        if (!--pools[pool].meshes)      /* not made: its room goes back as a dropped mesh's */
            pools[pool].used = 0;
        return r;
    }
    m->pool = pools[pool].pic;
    m->corners_at = at * 4;
    m->triangles_at = iw ? (at + cw) * 4 : 0;
    m->count = iw ? iw : count;
    return GS_OK;
}

void foundry_forget_meshes(void)
{
    for (int i = 0; i < POOLS; i++)
        pools[i].used = pools[i].meshes = 0;
}

/* Let one mesh go: its pool is used again from the start once the last
 * mesh in it has gone (as Foundry's sheets of kept pictures are). */
void foundry_drop_mesh(const foundry_mesh *m)
{
    for (int i = 0; i < POOLS; i++)
        if (m->pool && pools[i].pic == m->pool && pools[i].meshes && !--pools[i].meshes)
            pools[i].used = 0;
}

/* ---- The camera, the light and places ---- */

static void multiply(float out[16], const float a[16], const float b[16])
{
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++)
            out[r * 4 + c] = a[r * 4] * b[c] + a[r * 4 + 1] * b[4 + c] +
                             a[r * 4 + 2] * b[8 + c] + a[r * 4 + 3] * b[12 + c];
}

void foundry_camera(float x, float y, float z, float yaw, float pitch, float fov,
                    float near, float far, float aspect)
{
    /* Looking along -z at yaw 0 and pitch 0; yaw turns right, pitch up.
     * The camera's axes in the world: right, up, and back (towards it). */
    float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch);
    float right[3] = { cy, 0, sy };
    float up[3] = { -sy * sp, cp, cy * sp };
    float back[3] = { -sy * cp, -sp, cy * cp };      /* ahead is (sy cp, sp, -cy cp) */
    float look[16] = {
        right[0], right[1], right[2], -(right[0] * x + right[1] * y + right[2] * z),
        up[0], up[1], up[2], -(up[0] * x + up[1] * y + up[2] * z),
        back[0], back[1], back[2], -(back[0] * x + back[1] * y + back[2] * z),
        0, 0, 0, 1,
    };
    /* Perspective, as OpenGL's: depth -1 at near, 1 at far. */
    float f = 1.0f / tanf(fov / 2);
    float lens[16] = {
        f / aspect, 0, 0, 0,
        0, f, 0, 0,
        0, 0, (far + near) / (near - far), 2 * far * near / (near - far),
        0, 0, -1, 0,
    };
    multiply(view, lens, look);
    eye[0] = x, eye[1] = y, eye[2] = z;
}

void foundry_light(const float towards_sun[3], u32 sun, u32 everywhere, u32 haze_colour,
                   float haze_half)
{
    float len = sqrtf(towards_sun[0] * towards_sun[0] + towards_sun[1] * towards_sun[1] +
                      towards_sun[2] * towards_sun[2]);
    for (int i = 0; i < 3; i++) {
        int shift = 16 - i * 8;
        sun_to[i] = len > 0 ? towards_sun[i] / len : 0;
        sun_colour[i] = ((sun >> shift) & 0xff) / 255.0f;
        ambient[i] = ((everywhere >> shift) & 0xff) / 255.0f;
        haze[i] = ((haze_colour >> shift) & 0xff) / 255.0f;
    }
    haze_rate = haze_half > 0 ? 1.0f / haze_half : 0;
}

void foundry_lamps(const foundry_lamp *list, int count)
{
    memset(lamps, 0, sizeof(lamps));
    for (int i = 0; i < count && i < LAMPS; i++) {
        float *l = &lamps[i * 8];
        l[0] = list[i].x;
        l[1] = list[i].y;
        l[2] = list[i].z;
        l[3] = list[i].reach > 0 ? 1 / (list[i].reach * list[i].reach) : 1;
        for (int c = 0; c < 3; c++)
            l[4 + c] = list[i].reach > 0 ? ((list[i].colour >> (16 - c * 8)) & 0xff) / 255.0f : 0;
    }
}

void foundry_place_at(foundry_place *p, float x, float y, float z, float yaw, float pitch,
                      float scale)
{
    /* Turned by pitch round x first, then by yaw round y (right when
     * seen from above), scaled, then moved to (x, y, z). */
    float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch);
    float m[12] = {
        cy * scale, -sy * sp * scale, -sy * cp * scale, x,
        0, cp * scale, -sp * scale, y,
        sy * scale, cy * sp * scale, cy * cp * scale, z,
    };
    memcpy(p->m, m, sizeof(m));
}

/* ---- Drawing ---- */

void foundry_3d(int depth, const struct gs_rect *area)
{
    u32 tw, th, target = fd_target(&tw, &th);
    int slot = depth_slot(depth);
    if (!ready || !target || slot < 0 || !area)
        return;
    in_3d = true;
    bound_fs3 = 0;
    bound_sampler3 = 0;
    u32 *w = fd_words(4);
    w[0] = CMD(CCMD_SET_FRAMEBUFFER_STATE, 0, 3);
    w[1] = 1;                            /* one colour picture */
    w[2] = H3_DEPTH_SURFACE(slot);
    w[3] = target;

    /* Up on screen is up in the world: the viewport turns y over. */
    float x = (float)(i32)area->x, y = (float)(i32)area->y;
    float aw = area->width, ah = area->height;
    w = fd_words(8);
    w[0] = CMD(CCMD_SET_VIEWPORT_STATE, 0, 7);
    w[1] = 0;
    w[2] = fd_f2u(aw / 2);
    w[3] = fd_f2u(-ah / 2);
    w[4] = fd_f2u(0.5f);
    w[5] = fd_f2u(x + aw / 2);
    w[6] = fd_f2u(y + ah / 2);
    w[7] = fd_f2u(0.5f);

    /* Clipped to the area (and the target). */
    i64 x0 = (i32)area->x, y0 = (i32)area->y, x1 = x0 + area->width, y1 = y0 + area->height;
    x0 = x0 < 0 ? 0 : x0 > tw ? tw : x0;
    x1 = x1 < x0 ? x0 : x1 > tw ? tw : x1;
    y0 = y0 < 0 ? 0 : y0 > th ? th : y0;
    y1 = y1 < y0 ? y0 : y1 > th ? th : y1;
    w = fd_words(4);
    w[0] = CMD(CCMD_SET_SCISSOR_STATE, 0, 3);
    w[1] = 0;
    w[2] = (u32)x0 | (u32)y0 << 16;
    w[3] = (u32)x1 | (u32)y1 << 16;

    bind_shader3(H3_VS, SHADER_VERTEX);
    bind3(OBJ_BLEND, H3_BLEND);
    bind3(OBJ_DSA, H3_DSA);
    bind3(OBJ_RASTERIZER, H3_RASTER);
    bind3(OBJ_VERTEX_ELEMENTS, H3_VE);

    /* Every depth starts as far as can be. */
    union { double d; u32 u[2]; } far = { 1.0 };
    w = fd_words(9);
    w[0] = CMD(CCMD_CLEAR, 0, 8);
    w[1] = CLEAR_DEPTH;
    w[2] = w[3] = w[4] = w[5] = 0;
    w[6] = far.u[0];
    w[7] = far.u[1];
    w[8] = 0;
}

void foundry_smooth_3d(bool on)
{
    smooth3 = on;
}

void foundry_draw_mesh(const foundry_mesh *m, const foundry_place *at, const foundry_kept *texture)
{
    if (!in_3d || !m || !m->pool || !at)
        return;
    u32 view_obj = 0, pw = 0, ph = 0;
    if (texture && !(view_obj = fd_view(texture->sheet, &pw, &ph)))
        return;

    /* The fragment shader, its texture and the haze colour. */
    u32 fs = texture ? H3_FS_TEXTURE : H3_FS_COLOUR;
    if (bound_fs3 != fs) {
        bind_shader3(fs, SHADER_FRAGMENT);
        bound_fs3 = fs;
    }
    u32 *w;
    if (texture) {
        w = fd_words(4);
        w[0] = CMD(CCMD_SET_SAMPLER_VIEWS, 0, 3);
        w[1] = SHADER_FRAGMENT;
        w[2] = 0;
        w[3] = view_obj;
        u32 sampler = smooth3 ? H3_SMOOTH : H3_SHARP;
        if (bound_sampler3 != sampler) {
            w = fd_words(4);
            w[0] = CMD(CCMD_BIND_SAMPLER_STATES, 0, 3);
            w[1] = SHADER_FRAGMENT;
            w[2] = 0;
            w[3] = sampler;
            bound_sampler3 = sampler;
        }
    }
    w = fd_words(7);
    w[0] = CMD(CCMD_SET_CONSTANT_BUFFER, 0, 2 + 4);
    w[1] = SHADER_FRAGMENT;
    w[2] = 0;
    w[3] = fd_f2u(haze[0]);
    w[4] = fd_f2u(haze[1]);
    w[5] = fd_f2u(haze[2]);
    w[6] = fd_f2u(1);

    /* The vertex shader's constants (see the top). */
    float place[16] = { at->m[0], at->m[1], at->m[2], at->m[3], at->m[4], at->m[5], at->m[6],
                        at->m[7], at->m[8], at->m[9], at->m[10], at->m[11], 0, 0, 0, 1 };
    float clip[16];
    multiply(clip, view, place);
    float c[48 + LAMPS * 8];
    memcpy(c, clip, sizeof(clip));
    memcpy(c + 16, at->m, sizeof(at->m));
    float tex[4] = { 0, 0, 1, 1 };
    if (texture) {
        tex[0] = (float)texture->at.x / pw;
        tex[1] = (float)texture->at.y / ph;
        tex[2] = (float)texture->at.width / pw;
        tex[3] = (float)texture->at.height / ph;
    }
    float lights[20] = {
        sun_to[0], sun_to[1], sun_to[2], 0,
        sun_colour[0], sun_colour[1], sun_colour[2], 0,
        ambient[0], ambient[1], ambient[2], 0,
        eye[0], eye[1], eye[2], haze_rate,
        tex[0], tex[1], tex[2], tex[3],
    };
    memcpy(c + 28, lights, sizeof(lights));
    memcpy(c + 48, lamps, sizeof(lamps));
    enum { NC = 48 + LAMPS * 8 };
    w = fd_words(3 + NC);
    w[0] = CMD(CCMD_SET_CONSTANT_BUFFER, 0, 2 + NC);
    w[1] = SHADER_VERTEX;
    w[2] = 0;
    for (int i = 0; i < NC; i++)
        w[3 + i] = fd_f2u(c[i]);

    /* Its corners, and its triangles if it has a list of them. */
    w = fd_words(4);
    w[0] = CMD(CCMD_SET_VERTEX_BUFFERS, 0, 3);
    w[1] = sizeof(foundry_corner);
    w[2] = m->corners_at;
    w[3] = (u32)m->pool;
    bool indexed = m->triangles_at != 0;
    if (indexed) {
        w = fd_words(4);
        w[0] = CMD(CCMD_SET_INDEX_BUFFER, 0, 3);
        w[1] = (u32)m->pool;
        w[2] = 4;                        /* bytes a corner number */
        w[3] = m->triangles_at;
    }
    w = fd_words(13);
    w[0] = CMD(CCMD_DRAW_VBO, 0, 12);
    w[1] = 0;                            /* the first */
    w[2] = m->count;
    w[3] = PRIM_TRIANGLES;
    w[4] = indexed;
    w[5] = 1;                            /* one copy */
    w[6] = 0;
    w[7] = 0;
    w[8] = 0;
    w[9] = 0;
    w[10] = 0;                           /* lowest corner number */
    w[11] = indexed ? 0xffffffffu : m->count - 1;   /* highest (not known: any) */
    w[12] = 0;
}

void foundry_2d(void)
{
    if (!in_3d)
        return;
    in_3d = false;
    fd_restore_2d();
}
