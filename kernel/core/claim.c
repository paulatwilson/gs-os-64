/* Claims: "I'm using this file; nobody else may change it."
 *
 * A program claims a file to say that only it may change the file for
 * now. While the claim is held:
 *   - another program asking for the same claim is told it's busy;
 *   - the kernel refuses every other program anything that needs U or D
 *     on the file: saving over it, renaming, moving, deleting, setting its
 *     type (GS_ERR_BUSY), admins and the system included (Paul's choice,
 *     6 Dec 2026). Reading it, and so copying it, still works for everyone.
 *
 *   - Claiming needs U (update) on the file, so only someone who could
 *     change the file can stop others changing it.
 *   - A claim belongs to the file itself, by its id (struct gsfs_entry.id),
 *     not to the path as typed: every spelling of the path is the same
 *     claim, and it stays with the file if the holder renames or moves it.
 *   - GS_CLAIM_HOLDER says which task holds it (0: nobody), so a refusal
 *     can name the program: "notes.txt is in use by GS Edit".
 *   - It's freed by GS_CLAIM_RELEASE, or when the program ends, even if
 *     it crashes or is stopped.
 *   - Waiting is libgs's job (gs_claim tries again until it's free), so
 *     the kernel never blocks here. */

#include "gs_api.h"
#include "process.h"
#include "files.h"
#include "lock.h"
#include "sched.h"
#include "kernel.h"

/* Room for every program's full share, so one program (or one user)
 * can never use up the places others need: GS_ERR_TOO_MANY only ever
 * means "you already hold CLAIMS_PER_TASK" (Paul's choice: 64 each,
 * 6 Dec 2026). About 48 KB in all. */
#define CLAIMS_PER_TASK  64
#define MAX_CLAIMS       (MAX_TASKS * CLAIMS_PER_TASK)

static struct {
    int task;               /* 0 when free (task 0 is Idle, which never claims) */
    u8  id[16];             /* the file's id */
} claims[MAX_CLAIMS];
static struct lock claims_lock;

static int find(const u8 id[16])
{
    for (int i = 0; i < MAX_CLAIMS; i++)
        if (claims[i].task && !memcmp(claims[i].id, id, 16))
            return i;
    return -1;
}

static int take(int task, const u8 id[16])
{
    int i = find(id);
    if (i >= 0)
        return claims[i].task == task ? GS_OK : GS_ERR_BUSY;
    int mine = 0, slot = -1;
    for (int j = 0; j < MAX_CLAIMS; j++) {
        if (claims[j].task == task)
            mine++;
        else if (!claims[j].task && slot < 0)
            slot = j;
    }
    if (mine >= CLAIMS_PER_TASK || slot < 0)     /* slot < 0 can't happen */
        return GS_ERR_TOO_MANY;
    claims[slot].task = task;
    memcpy(claims[slot].id, id, 16);
    return GS_OK;
}

/* GS_ERR_BUSY if another program holds a claim on this file. Called with
 * the files lock held, wherever U or D is checked (access.c, syscall.c). */
int claim_busy(const struct gsfs_entry *e)
{
    int task = task_current()->id;
    lock_take(&claims_lock);
    int i = find(e->id);
    int err = i >= 0 && claims[i].task != task ? GS_ERR_BUSY : GS_OK;
    lock_give(&claims_lock);
    return err;
}

i64 claim_call(struct process *p, const char *path, u64 what)
{
    if (what != GS_CLAIM_TRY && what != GS_CLAIM_RELEASE && what != GS_CLAIM_HOLDER)
        return GS_ERR_BAD_CALL;
    int task = task_current()->id;
    struct gsfs *fs = files_lock();
    struct gsfs_node n;
    /* Claiming needs U, which also says "busy" if someone else holds it.
     * Releasing needs only to find the file. */
    int err = checked_lookup(p, fs, path, what == GS_CLAIM_TRY ? GS_PERM_UPDATE : 0, &n);
    if (!err) {
        lock_take(&claims_lock);
        if (what == GS_CLAIM_TRY)
            err = take(task, n.e.id);
        else if (what == GS_CLAIM_HOLDER) {     /* who has it, so it can be named */
            int i = find(n.e.id);
            err = i >= 0 ? claims[i].task : 0;
        } else {
            int i = find(n.e.id);
            if (i >= 0 && claims[i].task == task)
                claims[i].task = 0;
            else
                err = GS_ERR_NOT_FOUND;
        }
        lock_give(&claims_lock);
    }
    files_unlock();
    return err;
}

/* A program has ended: free its claims. */
void claim_release_all(int task)
{
    lock_take(&claims_lock);
    for (int i = 0; i < MAX_CLAIMS; i++)
        if (claims[i].task == task)
            claims[i].task = 0;
    lock_give(&claims_lock);
}
