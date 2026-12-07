/* The Scrap: copy and paste between programs (desktop-spec, piece 4,
 * step 6).
 *
 * System/Scrap keeps each person's Scrap in memory. It runs as the
 * person, so its letterbox is PERSON/APP like any app's (question 79).
 * Each call here posts it a letter naming our own answer box, and waits
 * up to a second for the answer. What's copied goes in a share given to
 * the Scrap, which keeps its own copy (question 81); a paste gets the
 * Scrap's share back, read only. */

#include "gs.h"

#define ANSWER_MS 1000

/* PERSON/APP for System/Scrap: its app id is the file's own. */
static int scrap_box(char name[GS_BOX_NAME])
{
    static u8 app[16];
    static bool known;
    if (!known) {
        struct gs_volume_info v;
        int err = gs_volume(&v);
        if (err)
            return err;
        char path[GS_PATH_MAX];
        snprintf(path, sizeof(path), "/%s/System/Scrap", v.name);
        struct gs_file_info info;
        if ((err = gs_info(path, &info)) != GS_OK)
            return err;
        memcpy(app, info.id, 16);
        known = true;
    }
    return gs_app_box_name(name, app);
}

/* Our answer box, opened the first time: PERSON/scrap.TASK. The system
 * (GS/Term) lets anyone post, since the Scrap is the person's; every
 * answer is checked to come from the Scrap. */
static int answer_box = -1;
static char answer_name[GS_BOX_NAME];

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
    snprintf(answer_name + 33, GS_BOX_NAME - 33, "scrap.%d", me.task);
    int box = gs_box_open(answer_name, (me.who & GS_WHO_SYSTEM) ? GS_POST_ANYONE : GS_POST_SAME_USER);
    if (box < 0)
        return box;
    answer_box = box;
    return GS_OK;
}

static u32 serial;

/* Asks the Scrap and waits for its answer. `share`, for PUT, is given to
 * the Scrap first; `type`, for GET, is the kind wanted. */
static int ask(u32 op, int share, const char *type, struct gs_scrap_answer *a)
{
    char box[GS_BOX_NAME];
    int err = scrap_box(box);
    int task = err ? err : gs_box_owner(box);
    if (task <= 0)
        return GS_ERR_NO_TASK;                 /* the Scrap isn't running */
    if ((err = open_answer_box()) != GS_OK)
        return err;
    if (share > 0 && (err = gs_share_give(share, task, GS_SHARE_READ_ONLY)) != GS_OK)
        return err;

    struct gs_scrap_letter l;
    memset(&l, 0, sizeof(l));
    l.magic = GS_SCRAP_MAGIC;
    l.op = op;
    l.serial = ++serial;
    l.share = share;
    if (type)
        strlcpy(l.type, type, sizeof(l.type));
    strlcpy(l.reply, answer_name, sizeof(l.reply));
    if ((err = gs_box_post(box, &l, sizeof(l))) != GS_OK)
        return err;

    u64 until = gs_uptime() + ANSWER_MS;
    for (;;) {
        u64 now = gs_uptime();
        if (now >= until)
            return GS_ERR_NO_MESSAGE;
        struct gs_message m;
        int len = gs_box_collect(answer_box, &m, until - now);
        if (len < 0)
            return len;
        if (m.from_task != task || len != (int)sizeof(*a))
            continue;
        memcpy(a, m.data, sizeof(*a));
        if (a->magic != GS_SCRAP_MAGIC)
            continue;
        if (a->serial != serial) {
            /* A late answer to a call that gave up: let go of its share. */
            struct gs_share_info info;
            if (a->share > 0 && gs_share_open(a->share, &info) == GS_OK)
                gs_share_drop(a->share);
            continue;
        }
        if (a->count > GS_SCRAP_KINDS)
            a->count = GS_SCRAP_KINDS;
        return GS_OK;
    }
}

static bool good_type(const char *type)
{
    usize n = strlen(type);
    return n > 0 && n < 8;
}

int gs_scrap_put(const struct gs_scrap_kind *kinds, int count)
{
    if (count < 0 || count > GS_SCRAP_KINDS)
        return GS_ERR_BAD_CALL;
    struct gs_scrap_answer a;
    if (count == 0) {
        int err = ask(GS_SCRAP_PUT, 0, NULL, &a);
        return err ? err : a.status;
    }
    u64 total = sizeof(struct gs_scrap_table);
    for (int i = 0; i < count; i++) {
        if (!good_type(kinds[i].type))
            return GS_ERR_BAD_CALL;
        if (kinds[i].length > GS_SHARE_MAX)
            return GS_ERR_TOO_BIG;
        total += kinds[i].length;
    }
    if (total > GS_SHARE_MAX)
        return GS_ERR_TOO_BIG;

    struct gs_share_info info;
    int s = gs_share_make(total, &info);
    if (s < 0)
        return s;
    struct gs_scrap_table *t = (struct gs_scrap_table *)info.address;
    t->magic = GS_SCRAP_MAGIC;
    t->count = (u32)count;
    u64 at = sizeof(*t);
    for (int i = 0; i < count; i++) {
        strlcpy(t->kinds[i].type, kinds[i].type, sizeof(t->kinds[i].type));
        t->kinds[i].offset = at;
        t->kinds[i].length = kinds[i].length;
        memcpy((u8 *)info.address + at, kinds[i].data, kinds[i].length);
        at += kinds[i].length;
    }
    int err = ask(GS_SCRAP_PUT, s, NULL, &a);
    gs_share_drop(s);              /* the Scrap has its own copy now */
    return err ? err : a.status;
}

int gs_scrap_get(const char *type, struct gs_scrap *scrap)
{
    memset(scrap, 0, sizeof(*scrap));
    scrap->share = -1;
    if (!good_type(type))
        return GS_ERR_BAD_CALL;
    struct gs_scrap_answer a;
    int err = ask(GS_SCRAP_GET, 0, type, &a);
    if (err)
        return err;
    if (a.status != GS_OK)
        return a.status;

    struct gs_share_info info;
    if ((err = gs_share_open(a.share, &info)) != GS_OK)
        return err;
    /* The Scrap made it, but check it before trusting it. */
    const struct gs_scrap_table *t = (const struct gs_scrap_table *)info.address;
    if (info.bytes >= sizeof(*t) && t->magic == GS_SCRAP_MAGIC && t->count <= GS_SCRAP_KINDS) {
        for (u32 i = 0; i < t->count; i++) {
            u64 off = t->kinds[i].offset, len = t->kinds[i].length;
            if (strncmp(t->kinds[i].type, type, sizeof(t->kinds[i].type)) != 0 ||
                off > info.bytes || len > info.bytes - off)
                continue;
            strlcpy(scrap->type, type, sizeof(scrap->type));
            scrap->data = (const u8 *)info.address + off;
            scrap->length = len;
            scrap->share = a.share;
            return GS_OK;
        }
    }
    gs_share_drop(a.share);
    return GS_ERR_NOT_FOUND;
}

void gs_scrap_done(struct gs_scrap *scrap)
{
    if (scrap->share > 0)
        gs_share_drop(scrap->share);
    memset(scrap, 0, sizeof(*scrap));
    scrap->share = -1;
}

int gs_scrap_list(struct gs_scrap_kind *kinds, int max)
{
    struct gs_scrap_answer a;
    int err = ask(GS_SCRAP_LIST, 0, NULL, &a);
    if (err)
        return err;
    if (a.status != GS_OK)
        return a.status;
    int n = 0;
    for (u32 i = 0; i < a.count && n < max; i++, n++) {
        memset(&kinds[n], 0, sizeof(kinds[n]));
        memcpy(kinds[n].type, a.kinds[i].type, sizeof(kinds[n].type));
        kinds[n].type[sizeof(kinds[n].type) - 1] = '\0';
        kinds[n].length = a.kinds[i].length;
    }
    return n;
}
