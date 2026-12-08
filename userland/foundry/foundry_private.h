/* Foundry's insides, shared by its parts. Not for programs: they use
 * foundry.h.
 *
 *   foundry.c     2D: fills, pictures, kept pictures, clipping, and the
 *                 command list itself (Ink's GPU engine builds on it).
 *   foundry3d.c   3D (GPU step 6): meshes, depth, the camera.
 *
 * Both write into one virgl command list per program. The helpers here
 * are the only way the 3D part reaches it, so foundry.c can be rebuilt
 * freely as long as each keeps the meaning written beside it.
 *
 * Object numbers in the virgl context (each part makes its own):
 *   1 to 199      2D
 *   200 to 299    3D
 *   1000 and up   surfaces and views of pictures (foundry.c) */
#ifndef FOUNDRY_PRIVATE_H
#define FOUNDRY_PRIVATE_H

#include "foundry.h"

/* ---- virgl's numbers (virglrenderer's virgl_protocol.h) ---- */
#define CMD(cmd, obj, len)   ((u32)(cmd) | ((u32)(obj) << 8) | ((u32)(len) << 16))
enum {
    CCMD_CREATE_OBJECT = 1, CCMD_BIND_OBJECT = 2, CCMD_DESTROY_OBJECT = 3,
    CCMD_SET_VIEWPORT_STATE = 4, CCMD_SET_FRAMEBUFFER_STATE = 5, CCMD_SET_VERTEX_BUFFERS = 6,
    CCMD_CLEAR = 7, CCMD_DRAW_VBO = 8, CCMD_SET_INDEX_BUFFER = 11,
    CCMD_SET_SAMPLER_VIEWS = 10, CCMD_SET_CONSTANT_BUFFER = 12, CCMD_SET_SCISSOR_STATE = 15,
    CCMD_BIND_SAMPLER_STATES = 18, CCMD_BIND_SHADER = 31,
};
enum {
    OBJ_BLEND = 1, OBJ_RASTERIZER = 2, OBJ_DSA = 3, OBJ_SHADER = 4,
    OBJ_VERTEX_ELEMENTS = 5, OBJ_SAMPLER_VIEW = 6, OBJ_SAMPLER_STATE = 7, OBJ_SURFACE = 8,
};
#define SHADER_VERTEX        0
#define SHADER_FRAGMENT      1

static inline u32 fd_f2u(float f)
{
    union { float f; u32 u; } v = { f };
    return v.u;
}

/* Room for `words` more words in the list (sending what's there first if
 * it's full): write them at the pointer it gives. At most 4096. */
u32 *fd_words(u32 words);

/* Send the list now. finish: wait until the GPU has done it. */
int  fd_flush(bool finish);

/* The frame's target (from foundry_frame): its surface's object number,
 * and its size in dots. 0 if there's no frame. */
u32  fd_target(u32 *width, u32 *height);

/* A picture's sampler view object (to draw from it), made the first
 * time, and its size in dots. 0 if it isn't a picture Foundry knows. */
u32  fd_view(int picture, u32 *width, u32 *height);

/* The 3D part bound its own objects and framebuffer. Bind 2D's again
 * (shaders, blending, depth state, rasteriser and clip, vertex
 * elements, samplers, the framebuffer as foundry_frame left it, and the
 * viewport), so the next 2D draw comes out as if 3D never happened. */
void fd_restore_2d(void);

#endif
