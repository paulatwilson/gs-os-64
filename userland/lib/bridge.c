/* Asking GS/Bridge, the link to the host computer (docs/bridge-spec.md).
 * The Scrap, Scout and the exchange command all come through here.
 *
 * Each call posts a letter naming our answer box, PERSON/bridge.TASK
 * (opened the first time), and waits for the answer that carries our
 * serial back. A late answer to a call that gave up has its share let go. */

#include "gs.h"

#define STILL_THERE_MS 1000                  /* while waiting for ever: is GS/Bridge still running? */

static int answer_box = -1;
static char answer_name[GS_BOX_NAME];
static u32 serial;

static int open_answer_box(void)
{
    if (answer_box >= 0)
        return GS_OK;
    struct gs_user_info me;
    int err = gs_get_user(&me);
    if (err)
        return err;
    u8 none[16] = { 0 };
    if ((err = gs_app_box_name(answer_name, none)) != GS_OK)
        return err;
    snprintf(answer_name + 33, GS_BOX_NAME - 33, "bridge.%d", me.task);
    /* GS/Bridge is the system, which may always post; the system's own
     * programs (GS/Term) need anyone, and check who answered. */
    int box = gs_box_open(answer_name, (me.who & GS_WHO_SYSTEM) ? GS_POST_ANYONE : GS_POST_SAME_USER);
    if (box < 0)
        return box;
    answer_box = box;
    return GS_OK;
}

static void drop_given(i32 share)
{
    struct gs_share_info info;
    if (share > 0 && gs_share_open(share, &info) == GS_OK)
        gs_share_drop(share);
}

int gs_bridge_ask(const struct gs_bridge_request *r, u64 wait_ms, struct gs_bridge_answer *a)
{
    int task = gs_box_owner(GS_BRIDGE_BOX);
    if (task <= 0)
        return GS_ERR_NO_TASK;
    int err;
    if (a && (err = open_answer_box()) != GS_OK)
        return err;
    if (r->share > 0 && (err = gs_share_give(r->share, task, GS_SHARE_READ_ONLY)) != GS_OK)
        return err;

    struct gs_bridge_letter l;
    memset(&l, 0, sizeof(l));
    l.magic = GS_BRIDGE_MAGIC;
    l.op = r->op;
    l.serial = ++serial;
    l.share = r->share;
    l.offset = r->offset;
    l.length = r->length;
    l.task = r->task;
    if (a)
        strlcpy(l.reply, answer_name, sizeof(l.reply));
    if ((err = gs_box_post(GS_BRIDGE_BOX, &l, sizeof(l))) != GS_OK || !a)
        return err;

    bool forever = wait_ms == GS_FOREVER;
    u64 until = forever ? 0 : gs_uptime() + wait_ms;
    for (;;) {
        u64 slice = STILL_THERE_MS;
        if (!forever) {
            u64 now = gs_uptime();
            if (now >= until)
                return GS_ERR_NO_MESSAGE;
            slice = until - now;
        }
        struct gs_message m;
        int len = gs_box_collect(answer_box, &m, slice);
        if (len == GS_ERR_NO_MESSAGE && forever) {
            if (gs_box_owner(GS_BRIDGE_BOX) != task)
                return GS_ERR_NO_TASK;       /* it stopped while we waited */
            continue;
        }
        if (len < 0)
            return len;
        if (m.from_task != task || len != (int)sizeof(*a))
            continue;
        memcpy(a, m.data, sizeof(*a));
        if (a->magic != GS_BRIDGE_MAGIC)
            continue;
        if (a->serial != serial) {
            drop_given(a->share);
            continue;
        }
        a->why[sizeof(a->why) - 1] = '\0';
        return GS_OK;
    }
}
