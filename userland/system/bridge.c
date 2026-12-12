/* bridge (System/Startup/bridge on the disk): GS/Bridge, the link to the
 * host computer (docs/bridge-spec.md).
 *
 * Paul's choices (12 Dec 2026): one system program owns the host channel
 * and every program that wants the host asks it, so nothing needs a way
 * round (A, over the kernel letting each program take turns and over a
 * second channel). It starts with the clipboard: the Scrap and the host's
 * clipboard swap text only when someone copies or pastes, never in the
 * background (A, over checking every second and over the host pushing).
 * Text now, pictures when a program copies them.
 *
 *   - CLIP_PUT: a program copied text; it goes to the host's clipboard.
 *   - CLIP_GET: the Scrap is about to paste, or look at what it has. If
 *     the host copied since we last looked, the Scrap gets the host's
 *     text (the newest copy wins, wherever it was made).
 *
 * `known` is the host clipboard's change count after our last look or
 * copy, so a paste only fetches what the host copied since, and our own
 * copies never come back as "new".
 *
 * Started from System/Startup as the system (the host channel needs
 * admin); init starts it again if it stops. With no host channel it ends
 * with 0, and init leaves it. Scout still opens the channel itself, one
 * request at a time, until it moves over to us. */

#include "host_exchange.h"

static i64 known = -1;              /* -1: we haven't looked yet */
static bool away;                   /* the host didn't answer: skip pastes until a copy gets through */

static void put(const struct gs_bridge_letter *l)
{
    struct gs_share_info in;
    if (l->share <= 0 || gs_share_open(l->share, &in) != GS_OK)
        return;
    if (l->offset <= in.bytes && l->length <= in.bytes - l->offset) {
        i64 count;
        int err = host_clip_put((const char *)in.address + l->offset, l->length, &count);
        if (err == GS_OK) {
            known = count;
            away = false;
        } else if (!away) {
            gs_log_warning("GS/Bridge: couldn't copy to the host: %s", gs_error_text(err));
            away = true;
        }
    }
    gs_share_drop(l->share);
}

/* Fills in a CLIP_GET answer for `task`. */
static void get(int task, struct gs_bridge_answer *a)
{
    if (away) {
        a->status = GS_ERR_NOT_FOUND;
        return;
    }
    i64 count;
    char *text;
    u64 length;
    int err = host_clip_get(known, &count, &text, &length);
    if (err) {
        gs_log_warning("GS/Bridge: couldn't read the host's clipboard: %s", gs_error_text(err));
        away = true;
        a->status = GS_ERR_NOT_FOUND;
        return;
    }
    if (!text) {
        a->status = GS_ERR_NOT_FOUND;             /* nothing new on the host */
        return;
    }
    known = count;
    a->status = GS_OK;
    if (length) {
        struct gs_share_info out;
        int s = gs_share_make(length, &out);
        if (s < 0) {
            a->status = s;
        } else {
            memcpy((void *)out.address, text, length);
            a->status = gs_share_give(s, task, GS_SHARE_READ_ONLY);
            if (a->status == GS_OK) {
                a->share = s;
                a->length = length;
            }
            gs_share_drop(s);                     /* theirs alone now */
        }
    }
    gs_free_memory(text);
}

int main(void)
{
    if (gs_exchange(GS_EXCHANGE_OPEN, NULL, 0) == GS_ERR_NOT_FOUND)
        return 0;                                 /* no host channel: nothing to do */
    gs_exchange(GS_EXCHANGE_CLOSE, NULL, 0);
    int box = gs_box_open(GS_BRIDGE_BOX, GS_POST_ANYONE);
    if (box < 0) {
        gs_log_warning("GS/Bridge: can't open its letterbox: %s", gs_error_text(box));
        return 1;
    }
    gs_log("GS/Bridge started");

    for (;;) {
        struct gs_message m;
        int len = gs_box_collect(box, &m, GS_FOREVER);
        if (len != (int)sizeof(struct gs_bridge_letter))
            continue;
        struct gs_bridge_letter l;
        memcpy(&l, m.data, sizeof(l));
        if (l.magic != GS_BRIDGE_MAGIC)
            continue;
        l.reply[sizeof(l.reply) - 1] = '\0';

        struct gs_bridge_answer a;
        memset(&a, 0, sizeof(a));
        a.magic = GS_BRIDGE_MAGIC;
        a.op = l.op;
        a.serial = l.serial;
        switch (l.op) {
        case GS_BRIDGE_CLIP_PUT:
            put(&l);
            a.status = GS_OK;
            break;
        case GS_BRIDGE_CLIP_GET:
            get(m.from_task, &a);
            break;
        default:
            a.status = GS_ERR_BAD_CALL;
        }
        /* A share nobody collects goes back when its taker ends. */
        if (l.reply[0])
            gs_box_post(l.reply, &a, sizeof(a));
    }
}
