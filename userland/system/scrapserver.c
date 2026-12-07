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
 * holders), a copy of it. libgs's scrap.c is the other side. */

#include "gs.h"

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
            } else {
                empty();
                a.status = GS_OK;
            }
            break;
        case GS_SCRAP_LIST:
            a.status = GS_OK;
            break;
        case GS_SCRAP_GET:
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
