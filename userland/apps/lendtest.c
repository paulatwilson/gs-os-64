/* lendtest: TEST ONLY, not kept. Step 4, bit 1 of docs/gpu-spec.md.
 *
 * A window drawn with the GPU and lent to the window server. Its two
 * pictures are made into GPU pictures before the first show, so the
 * window server borrows them (gs_api.h, "Lending") and nothing is
 * copied through memory. The memory itself stays black: if the window
 * server made its own copy instead, the window would look black.
 *
 * It draws a dark blue inside, a red square at the top left (20 dots),
 * a green one at the bottom right, and SPRITES Ink-drawn balls bouncing,
 * as fast as the window server takes frames. The close box ends it. */

#include "gs.h"
#include "ink.h"
#include "foundry.h"
#include "windowserver.h"

#define BELL_BOX 0
#define S 32
#define SPRITES 200

static struct gs_window w;
static int pic[2];

int main(void)
{
    char box_name[GS_BOX_NAME];
    int box = gs_app_box_name(box_name, NULL);
    if (box == GS_OK)
        box = gs_box_open(box_name, GS_POST_SAME_USER);
    if (box < 0)
        return 1;
    gs_box_bell(box, BELL_BOX);
    if (foundry_start())
        return 1;
    if (gs_window_new(&w, box_name, 0, "Lend Test", 480, 320, WS_PLACE_ANY, 0, 0))
        return 1;
    for (int k = 0; k < 2; k++) {
        pic[k] = foundry_new_picture(w.shares[k], 0, w.width, w.height, w.width * 4, GS_GPU_BGRX,
                                     GS_GPU_DRAW_INTO | GS_GPU_DRAW_FROM);
        if (pic[k] <= 0)
            return 1;
    }

    /* The ball, drawn with Ink onto clear dots: premultiplied. */
    struct gs_share_info s;
    if (gs_share_make(S * S * 4, &s) < 0)
        return 1;
    ink_canvas c;
    ink_canvas_init(&c, (u32 *)s.address, S, S, S, 1);
    ink_circle(&c, S / 2.0f, S / 2.0f, S / 2.0f - 1, INK_HEX(0xf5821f));
    int ball = foundry_new_picture(s.number, 0, S, S, S * 4, GS_GPU_BGRA, GS_GPU_DRAW_FROM);
    foundry_upload(ball, NULL);

    i32 x[SPRITES], y[SPRITES], dx[SPRITES], dy[SPRITES];
    u32 seed = 12345;
    for (int i = 0; i < SPRITES; i++) {
        seed = seed * 1103515245u + 12345u;
        x[i] = (i32)(seed >> 8) % (i32)(w.width - S);
        y[i] = (i32)(seed >> 16) % (i32)(w.height - S);
        dx[i] = 1 + (i32)(seed % 5);
        dy[i] = 1 + (i32)((seed >> 4) % 5);
    }

    for (;;) {
        struct gs_message m;
        while (gs_box_collect(box, &m, 0) >= 0) {
            u32 window;
            struct ws_event ev[WS_WINDOW_EVENTS_MAX];
            int n = gs_window_events(&m, &window, ev);
            for (int k = 0; k < n; k++) {
                if (gs_window_note(&w, &ev[k]))
                    continue;
                if (ev[k].kind == WS_CLOSE) {
                    gs_window_close(&w);
                    return 0;
                }
            }
        }
        int b = gs_window_back(&w);
        if (b < 0) {
            gs_bell_wait(GS_BELL(BELL_BOX), 100);
            continue;
        }
        for (int i = 0; i < SPRITES; i++) {
            x[i] += dx[i];
            y[i] += dy[i];
            if (x[i] < 0 || x[i] > (i32)(w.width - S)) dx[i] = -dx[i];
            if (y[i] < 0 || y[i] > (i32)(w.height - S)) dy[i] = -dy[i];
        }
        struct gs_rect all = { 0, 0, w.width, w.height };
        struct gs_rect red = { 0, 0, 20, 20 }, green = { w.width - 20, w.height - 20, 20, 20 };
        foundry_frame(pic[b]);
        foundry_fill(&all, 0xff102040);
        foundry_premultiplied(true);
        for (int i = 0; i < SPRITES; i++) {
            struct gs_rect at = { (u32)x[i], (u32)y[i], S, S };
            foundry_picture(ball, NULL, &at, 1.0f);
        }
        foundry_premultiplied(false);
        foundry_fill(&red, 0xffff0000);
        foundry_fill(&green, 0xff00ff00);
        foundry_frame_done();
        gs_window_show(&w, b, 0, 0, (i32)w.width, (i32)w.height);
    }
}
