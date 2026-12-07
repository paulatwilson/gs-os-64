/* Letterboxes: short messages between running programs.
 *
 * A program opens a letterbox with a name; others post messages to that
 * name; it collects them when it's ready, waiting if it likes. Before
 * this, GS/OS 64 programs had no way to talk while running. The first
 * users: init telling System/bootscreen how far start-up has got; next,
 * the window server telling programs about clicks, keys and windows.
 *
 * Like the "ports" macOS's Mach kernel is built on, small first:
 *
 *   - Names (Paul's choice): a plain name (bootscreen) is the system's,
 *     and only system programs may open one, so nobody can pretend to be
 *     the window server. Anyone else's start with their id, 32 lowercase
 *     hex digits, and a slash; programs put their app's id after it, so
 *     a person has one letterbox an app (question 63). A name is free
 *     again when its program closes it or ends, so a program that's
 *     restarted can open it again.
 *   - Who may post (Paul's choice), set when it's opened: anyone; the
 *     same user and the system (the default); or the system only.
 *   - Every message is stamped here with the sender's task and user,
 *     which the sender can't fake.
 *   - Up to GS_MESSAGE_MAX (256) bytes a message, GS_BOX_HOLDS (16)
 *     waiting in a letterbox. Posting never waits: a full letterbox says
 *     GS_ERR_BOX_FULL.
 *   - A program collecting from an empty letterbox sleeps until a message
 *     comes or its time is up. Posting wakes it straight away.
 *   - Up to 4 letterboxes a program, with room for every program's 4, so
 *     one program can never use up the places others need. */

#include "gs_api.h"
#include "process.h"
#include "sched.h"
#include "lock.h"
#include "pmm.h"
#include "timer.h"
#include "kernel.h"

#define BOXES_PER_TASK  4
#define MAX_BOXES       (MAX_TASKS * BOXES_PER_TASK)
#define QUEUE_PAGES     ((GS_BOX_HOLDS * sizeof(struct gs_message) + PAGE_SIZE - 1) / PAGE_SIZE)

struct box {
    int   task;                       /* the owner's task id; 0 when free */
    gs_id uid;                        /* who the owner acts as */
    int   who;                        /* GS_POST_... */
    char  name[GS_BOX_NAME];
    struct gs_message *queue;         /* GS_BOX_HOLDS messages, oldest at `first` */
    int   first, count;
    volatile bool waiting;            /* the owner is asleep in COLLECT */
    u32   bell;                       /* rung on each post (GS_BOX_BELL), 0 if none */
};

static struct box boxes[MAX_BOXES];
static struct lock boxes_lock;

static bool name_char(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
           c == '.' || c == '-' || c == '_';
}

/* Is `name` well formed, and may this program open it? */
static int check_name(struct process *p, const char *name)
{
    usize len = strlen(name);
    if (len == 0 || len >= GS_BOX_NAME)
        return GS_ERR_BAD_NAME;
    const char *slash = NULL;
    for (const char *c = name; *c; c++) {
        if (*c == '/') {
            if (slash)
                return GS_ERR_BAD_NAME;          /* only one slash */
            slash = c;
        } else if (!name_char(*c)) {
            return GS_ERR_BAD_NAME;
        }
    }
    if (slash && (slash == name || slash[1] == 0))
        return GS_ERR_BAD_NAME;                  /* "/x" or "paul/" */

    if (is_system(p))
        return GS_OK;                            /* the system may open any name */
    if (!slash)
        return GS_ERR_DENIED;                    /* plain names are the system's */
    static const char digits[] = "0123456789abcdef";
    if (slash - name != 32)
        return GS_ERR_DENIED;                    /* not an id: someone else's name */
    for (int i = 0; i < 16; i++)
        if (name[2 * i] != digits[p->uid.b[i] >> 4] || name[2 * i + 1] != digits[p->uid.b[i] & 15])
            return GS_ERR_DENIED;                /* someone else's id */
    return GS_OK;
}

static int find(const char *name)
{
    usize len = strlen(name) + 1;
    for (int i = 0; i < MAX_BOXES; i++)
        if (boxes[i].task && !memcmp(boxes[i].name, name, len))
            return i;
    return -1;
}

static i64 box_open(struct process *p, int me, u64 name_u, u64 who)
{
    char name[GS_BOX_NAME + 1];
    if (copy_string_in(p, name, name_u, sizeof(name)))
        return GS_ERR_BAD_ADDRESS;
    int err = check_name(p, name);
    if (err)
        return err;
    if (who > GS_POST_SYSTEM)
        return GS_ERR_BAD_CALL;

    void *queue = page_alloc(QUEUE_PAGES);
    if (!queue)
        return GS_ERR_NO_MEMORY;

    lock_take(&boxes_lock);
    int mine = 0, slot = -1;
    for (int i = 0; i < MAX_BOXES; i++) {
        if (boxes[i].task == me)
            mine++;
        else if (!boxes[i].task && slot < 0)
            slot = i;
    }
    i64 r;
    if (find(name) >= 0) {
        r = GS_ERR_EXISTS;
    } else if (mine >= BOXES_PER_TASK || slot < 0) {
        r = GS_ERR_TOO_MANY;
    } else {
        struct box *b = &boxes[slot];
        b->uid = p->uid;
        b->who = (int)who;
        strlcpy(b->name, name, sizeof(b->name));
        b->queue = queue;
        b->first = b->count = 0;
        b->waiting = false;
        b->bell = 0;
        b->task = me;                         /* last: now it can be found */
        queue = NULL;
        r = slot;
    }
    lock_give(&boxes_lock);
    if (queue)
        page_free(queue, QUEUE_PAGES);
    return r;
}

/* Close box i (with the lock held). */
static void close_box(struct box *b)
{
    b->task = 0;
    page_free(b->queue, QUEUE_PAGES);
    b->queue = NULL;
    b->count = 0;
}

static i64 box_close(int me, u64 n)
{
    if (n >= MAX_BOXES)
        return GS_ERR_NOT_FOUND;
    lock_take(&boxes_lock);
    i64 r = GS_ERR_NOT_FOUND;
    if (boxes[n].task == me) {
        close_box(&boxes[n]);
        r = GS_OK;
    }
    lock_give(&boxes_lock);
    return r;
}

static i64 box_post(struct process *p, int me, u64 post_u)
{
    struct gs_post post;
    char name[GS_BOX_NAME + 1];
    struct gs_message m;
    if (copy_from_user(p, &post, post_u, sizeof(post)) ||
        copy_string_in(p, name, (u64)post.to, sizeof(name)))
        return GS_ERR_BAD_ADDRESS;
    if (post.length > GS_MESSAGE_MAX)
        return GS_ERR_TOO_BIG;
    memset(&m, 0, sizeof(m));
    if (post.length && copy_from_user(p, m.data, (u64)post.data, post.length))
        return GS_ERR_BAD_ADDRESS;
    m.from_task = me;                         /* the stamp: the sender can't choose these */
    m.from_user = p->uid;
    m.from_who = process_who(p);
    m.length = post.length;

    lock_take(&boxes_lock);
    i64 r = GS_OK;
    int owner = 0, ring = 0;
    u32 bell = 0;
    int i = find(name);
    if (i < 0) {
        r = GS_ERR_NOT_FOUND;
    } else {
        struct box *b = &boxes[i];
        bool allowed = b->who == GS_POST_ANYONE ||
                       is_system(p) ||
                       (b->who == GS_POST_SAME_USER && gs_id_same(&p->uid, &b->uid));
        if (!allowed) {
            r = GS_ERR_DENIED;
        } else if (b->count == GS_BOX_HOLDS) {
            r = GS_ERR_BOX_FULL;
        } else {
            b->queue[(b->first + b->count) % GS_BOX_HOLDS] = m;
            b->count++;                       /* after the copy: a collector sees a whole message */
            if (b->waiting)
                owner = b->task;
            ring = b->task;
            bell = b->bell;
        }
    }
    lock_give(&boxes_lock);
    if (owner)
        task_wake(owner);
    if (bell)
        task_ring(ring, bell);
    return r;
}

/* For task_sleep_unless: called with interrupts off, just before sleeping.
 * Says "asleep, waiting" if there's still nothing, so a post that comes
 * next knows to wake us. */
static bool has_mail(void *arg)
{
    struct box *b = arg;
    if (b->count > 0)
        return true;
    b->waiting = true;
    return false;
}

static i64 box_collect(struct process *p, int me, u64 n, u64 msg_u, u64 wait_ms)
{
    if (n >= MAX_BOXES)
        return GS_ERR_NOT_FOUND;
    struct box *b = &boxes[n];
    u64 start = timer_ms();
    u64 deadline = wait_ms > ~0ULL - start ? ~0ULL : start + wait_ms;   /* GS_FOREVER: no end */
    struct gs_message m;

    for (;;) {
        lock_take(&boxes_lock);
        if (b->task != me) {
            lock_give(&boxes_lock);
            return GS_ERR_NOT_FOUND;
        }
        b->waiting = false;
        if (b->count > 0) {
            m = b->queue[b->first];
            b->first = (b->first + 1) % GS_BOX_HOLDS;
            b->count--;
            lock_give(&boxes_lock);
            break;
        }
        lock_give(&boxes_lock);

        u64 now = timer_ms();
        if (now >= deadline || task_stopping())
            return GS_ERR_NO_MESSAGE;
        u64 nap = deadline - now;
        if (nap > 60000)
            nap = 60000;                      /* long waits go a minute at a time */
        task_sleep_unless(nap, has_mail, b);
    }
    if (copy_to_user(p, msg_u, &m, sizeof(m)))
        return GS_ERR_BAD_ADDRESS;
    return m.length;
}

i64 letterbox_call(struct process *p, u64 op, u64 a1, u64 a2, u64 a3)
{
    if (!p)
        return GS_ERR_DENIED;
    int me = task_current()->id;
    switch (op) {
    case GS_BOX_OPEN:    return box_open(p, me, a1, a2);
    case GS_BOX_CLOSE:   return box_close(me, a1);
    case GS_BOX_POST:    return box_post(p, me, a1);
    case GS_BOX_COLLECT: return box_collect(p, me, a1, a2, a3);
    case GS_BOX_OWNER: {
        char name[GS_BOX_NAME + 1];
        if (copy_string_in(p, name, a1, sizeof(name)))
            return GS_ERR_BAD_ADDRESS;
        lock_take(&boxes_lock);
        int i = find(name);
        i64 r = i < 0 ? GS_ERR_NOT_FOUND : boxes[i].task;
        lock_give(&boxes_lock);
        return r;
    }
    case GS_BOX_BELL: {
        if (a1 >= MAX_BOXES || (i64)a2 < -1 || (i64)a2 > 31)
            return a1 >= MAX_BOXES ? GS_ERR_NOT_FOUND : GS_ERR_BAD_CALL;
        lock_take(&boxes_lock);
        i64 r = GS_ERR_NOT_FOUND;
        if (boxes[a1].task == me) {
            boxes[a1].bell = (i64)a2 < 0 ? 0 : GS_BELL(a2);
            r = GS_OK;
        }
        lock_give(&boxes_lock);
        return r;
    }
    default:             return GS_ERR_BAD_CALL;
    }
}

/* A program has ended: its letterboxes close, and their names are free. */
void letterbox_release_for(int task)
{
    lock_take(&boxes_lock);
    for (int i = 0; i < MAX_BOXES; i++)
        if (boxes[i].task == task)
            close_box(&boxes[i]);
    lock_give(&boxes_lock);
}
