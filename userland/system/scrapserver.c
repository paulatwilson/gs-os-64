/* scrapserver (System/Scrap on the disk): the person's Scrap, for copy and paste between programs
 * (desktop-spec, piece 4, step 6).
 *
 * Started by login for each session, as the person (question 79), so
 * its letterbox is PERSON/APP like any app's and only the person's
 * programs and the system can post to it. It holds the Scrap in memory
 * only: logging out ends it, which empties it (question 78).
 *
 * The Scrap is one share: a gs_scrap_table, then each kind (TXT, and
 * later pictures), labelled with its file type (question 80). A copy
 * hands over a share of the same shape; we keep our own copy of it
 * (question 81), up to GS_SHARE_MAX in all (question 82). A paste is
 * given our share, read only; if it can't be (the share has too many
 * holders), a copy of it. libgs's scrap.c is the other side.
 *
 * GS/Bridge joins us to the host computer's clipboard (docs/bridge-spec.md,
 * Paul's choices, 12 Dec 2026): text a program copies goes to the host
 * too, and before a paste, or a look at what's here, we ask whether the
 * host copied since. If it did, its text is the Scrap now: the newest copy
 * wins. With no GS/Bridge, or no answer in time, the Scrap is as it was. */

#include "gs.h"

#define BRIDGE_MS 600                        /* under libgs's second for our own answer */

static int store;                            /* our share, 0 when empty */
static struct gs_scrap_table *table;

static void empty(void)
{
    if (store > 0)
        gs_share_drop(store);
    store = 0;
    table = NULL;
}

/* A new Scrap from a share given to us. */
static int take(int share)
{
    struct gs_share_info in;
    int err = gs_share_open(share, &in);
    if (err)
        return err;
    /* Read the table once: the sender could still change its share. */
    struct gs_scrap_table t;
    if (in.bytes < sizeof(t)) {
        gs_share_drop(share);
        return GS_ERR_BAD_FORMAT;
    }
    memcpy(&t, (void *)in.address, sizeof(t));
    u64 total = sizeof(t);
    bool good = t.magic == GS_SCRAP_MAGIC && t.count >= 1 && t.count <= GS_SCRAP_KINDS;
    for (u32 i = 0; good && i < t.count; i++) {
        t.kinds[i].type[sizeof(t.kinds[i].type) - 1] = '\0';
        u64 off = t.kinds[i].offset, len = t.kinds[i].length;
        if (!t.kinds[i].type[0] || off > in.bytes || len > in.bytes - off)
            good = false;
        else
            total += len;
    }
    if (!good) {
        gs_share_drop(share);
        return GS_ERR_BAD_FORMAT;
    }
    if (total > GS_SHARE_MAX) {
        gs_share_drop(share);
        return GS_ERR_TOO_BIG;
    }

    struct gs_share_info out;
    int s = gs_share_make(total, &out);
    if (s < 0) {
        gs_share_drop(share);
        return s;
    }
    struct gs_scrap_table *mine = (struct gs_scrap_table *)out.address;
    mine->magic = GS_SCRAP_MAGIC;
    mine->count = t.count;
    u64 at = sizeof(*mine);
    for (u32 i = 0; i < t.count; i++) {
        memcpy(mine->kinds[i].type, t.kinds[i].type, sizeof(mine->kinds[i].type));
        mine->kinds[i].offset = at;
        mine->kinds[i].length = t.kinds[i].length;
        memcpy((u8 *)out.address + at, (const u8 *)in.address + t.kinds[i].offset, t.kinds[i].length);
        at += t.kinds[i].length;
    }
    gs_share_drop(share);
    empty();
    store = s;
    table = mine;
    return GS_OK;
}

/* A new Scrap of one kind, TXT, from the host's text. */
static int take_text(const u8 *text, u64 length)
{
    struct gs_share_info out;
    int s = gs_share_make(sizeof(struct gs_scrap_table) + length, &out);
    if (s < 0)
        return s;
    struct gs_scrap_table *mine = (struct gs_scrap_table *)out.address;
    memset(mine, 0, sizeof(*mine));
    mine->magic = GS_SCRAP_MAGIC;
    mine->count = 1;
    memcpy(mine->kinds[0].type, "TXT", 4);
    mine->kinds[0].offset = sizeof(*mine);
    mine->kinds[0].length = length;
    memcpy((u8 *)out.address + sizeof(*mine), text, length);
    empty();
    store = s;
    table = mine;
    return GS_OK;
}

/* Our box for GS/Bridge's answers, opened the first time:
 * PERSON/bridge.TASK. Only we and the system can post to it. */
static int bridge_answers = -1;
static char bridge_answer_name[GS_BOX_NAME];
static u32 bridge_serial;

static int open_bridge_answers(void)
{
    if (bridge_answers >= 0)
        return GS_OK;
    struct gs_user_info me;
    int err = gs_get_user(&me);
    if (err)
        return err;
    u8 none[16] = { 0 };
    if ((err = gs_app_box_name(bridge_answer_name, none)) != GS_OK)
        return err;
    snprintf(bridge_answer_name + 33, GS_BOX_NAME - 33, "bridge.%d", me.task);
    int box = gs_box_open(bridge_answer_name, GS_POST_SAME_USER);
    if (box < 0)
        return box;
    bridge_answers = box;
    return GS_OK;
}

static void drop_given(i32 share)
{
    struct gs_share_info info;
    if (share > 0 && gs_share_open(share, &info) == GS_OK)
        gs_share_drop(share);
}

/* A program copied: its text goes to the host too. No answer asked for. */
static void send_to_host(void)
{
    int task = gs_box_owner(GS_BRIDGE_BOX);
    if (task <= 0 || !table)
        return;
    for (u32 i = 0; i < table->count; i++) {
        if (strncmp(table->kinds[i].type, "TXT", sizeof(table->kinds[i].type)) != 0)
            continue;
        if (gs_share_give(store, task, GS_SHARE_READ_ONLY) != GS_OK)
            return;
        struct gs_bridge_letter l;
        memset(&l, 0, sizeof(l));
        l.magic = GS_BRIDGE_MAGIC;
        l.op = GS_BRIDGE_CLIP_PUT;
        l.share = store;
        l.offset = table->kinds[i].offset;
        l.length = table->kinds[i].length;
        gs_box_post(GS_BRIDGE_BOX, &l, sizeof(l));
        return;
    }
}

/* Before a paste or a look: has the host copied since? */
static void catch_up_with_host(void)
{
    int task = gs_box_owner(GS_BRIDGE_BOX);
    if (task <= 0 || open_bridge_answers() != GS_OK)
        return;
    struct gs_bridge_letter l;
    memset(&l, 0, sizeof(l));
    l.magic = GS_BRIDGE_MAGIC;
    l.op = GS_BRIDGE_CLIP_GET;
    l.serial = ++bridge_serial;
    strlcpy(l.reply, bridge_answer_name, sizeof(l.reply));
    if (gs_box_post(GS_BRIDGE_BOX, &l, sizeof(l)) != GS_OK)
        return;

    u64 until = gs_uptime() + BRIDGE_MS;
    for (;;) {
        u64 now = gs_uptime();
        if (now >= until)
            return;                          /* too slow: keep what we have */
        struct gs_message m;
        int len = gs_box_collect(bridge_answers, &m, until - now);
        if (len < 0)
            return;
        struct gs_bridge_answer a;
        if (m.from_task != task || len != (int)sizeof(a))
            continue;
        memcpy(&a, m.data, sizeof(a));
        if (a.magic != GS_BRIDGE_MAGIC)
            continue;
        if (a.serial != bridge_serial) {
            drop_given(a.share);             /* a late answer to a look that gave up */
            continue;
        }
        if (a.status != GS_OK)
            return;                          /* nothing new on the host */
        if (a.share <= 0) {
            empty();                         /* the host copied something that isn't text */
            return;
        }
        struct gs_share_info in;
        if (gs_share_open(a.share, &in) == GS_OK) {
            if (a.length <= in.bytes)
                take_text((const u8 *)in.address, a.length);
            gs_share_drop(a.share);
        }
        return;
    }
}

static bool has(const char *type)
{
    for (u32 i = 0; table && i < table->count; i++)
        if (strncmp(table->kinds[i].type, type, sizeof(table->kinds[i].type)) == 0)
            return true;
    return false;
}

/* Gives the Scrap to `task`, read only; a copy if ours can't be given. */
static int give(int task, i32 *given)
{
    if (gs_share_give(store, task, GS_SHARE_READ_ONLY) == GS_OK) {
        *given = store;
        return GS_OK;
    }
    u64 bytes = sizeof(*table);
    for (u32 i = 0; i < table->count; i++)
        bytes = table->kinds[i].offset + table->kinds[i].length;
    struct gs_share_info out;
    int s = gs_share_make(bytes, &out);
    if (s < 0)
        return s;
    memcpy((void *)out.address, table, bytes);
    int err = gs_share_give(s, task, GS_SHARE_READ_ONLY);
    gs_share_drop(s);                        /* theirs alone now */
    if (err)
        return err;
    *given = s;
    return GS_OK;
}

int main(void)
{
    char name[GS_BOX_NAME];
    int box = gs_app_box_name(name, NULL);
    if (box == GS_OK)
        box = gs_box_open(name, GS_POST_SAME_USER);
    if (box < 0)
        return 1;                            /* one Scrap a person: it's running already */

    for (;;) {
        struct gs_message m;
        int len = gs_box_collect(box, &m, GS_FOREVER);
        if (len != (int)sizeof(struct gs_scrap_letter))
            continue;
        struct gs_scrap_letter l;
        memcpy(&l, m.data, sizeof(l));
        if (l.magic != GS_SCRAP_MAGIC)
            continue;
        l.type[sizeof(l.type) - 1] = '\0';
        l.reply[sizeof(l.reply) - 1] = '\0';

        struct gs_scrap_answer a;
        memset(&a, 0, sizeof(a));
        a.magic = GS_SCRAP_MAGIC;
        a.op = l.op;
        a.serial = l.serial;
        switch (l.op) {
        case GS_SCRAP_PUT:
            if (l.share > 0) {
                a.status = take(l.share);
                if (a.status == GS_OK)
                    send_to_host();
            } else {
                empty();
                a.status = GS_OK;
            }
            break;
        case GS_SCRAP_LIST:
            catch_up_with_host();
            a.status = GS_OK;
            break;
        case GS_SCRAP_GET:
            catch_up_with_host();
            a.status = has(l.type) ? give(m.from_task, &a.share) : GS_ERR_NOT_FOUND;
            break;
        default:
            a.status = GS_ERR_BAD_CALL;
        }
        for (u32 i = 0; table && i < table->count; i++) {
            memcpy(a.kinds[i].type, table->kinds[i].type, sizeof(a.kinds[i].type));
            a.kinds[i].length = table->kinds[i].length;
        }
        a.count = table ? table->count : 0;
        gs_box_post(l.reply, &a, sizeof(a));
    }
}
