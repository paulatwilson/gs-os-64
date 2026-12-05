/* Claims: "I'm using this file, wait your turn."
 *
 * A program claims a file by its path to say that only it may work on the
 * file for now; another program asking for the same claim is told it's
 * busy. It doesn't stop anyone reading or writing the file: programs that
 * share a file agree to claim it first (like Unix's flock). System/nameupdate
 * uses one so only one copy updates System/Names at a time.
 *
 *   - Claiming needs U (update) on the file, so only someone who could
 *     change the file can make others wait for it.
 *   - A claim belongs to the path, as resolved (full, case as typed).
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
 * means "you already hold CLAIMS_PER_TASK". */
#define CLAIMS_PER_TASK  4
#define MAX_CLAIMS       (MAX_TASKS * CLAIMS_PER_TASK)

static struct {
    int  task;              /* 0 when free (task 0 is Idle, which never claims) */
    char path[PATH_LEN];
} claims[MAX_CLAIMS];
static struct lock claims_lock;

static int find(const char *path)
{
    usize len = strlen(path) + 1;
    for (int i = 0; i < MAX_CLAIMS; i++)
        if (claims[i].task && !memcmp(claims[i].path, path, len))
            return i;
    return -1;
}

static int take(int task, const char *path)
{
    int i = find(path);
    if (i >= 0)
        return claims[i].task == task ? GS_OK : GS_ERR_BUSY;
    int mine = 0, slot = -1;
    for (int j = 0; j < MAX_CLAIMS; j++) {
        if (claims[j].task == task)
            mine++;
        else if (!claims[j].task && slot < 0)
            slot = j;
    }
    if (mine >= CLAIMS_PER_TASK)
        return GS_ERR_TOO_MANY;
    if (slot < 0)                   /* can't happen: there's room for all */
        return GS_ERR_TOO_MANY;
    claims[slot].task = task;
    strlcpy(claims[slot].path, path, PATH_LEN);
    return GS_OK;
}

i64 claim_call(struct process *p, const char *path, u64 what)
{
    int task = task_current()->id;
    int err;
    if (what == GS_CLAIM_RELEASE) {
        lock_take(&claims_lock);
        int i = find(path);
        if (i >= 0 && claims[i].task == task) {
            claims[i].task = 0;
            err = GS_OK;
        } else
            err = GS_ERR_NOT_FOUND;
        lock_give(&claims_lock);
        return err;
    }
    if (what != GS_CLAIM_TRY)
        return GS_ERR_BAD_CALL;

    struct gsfs *fs = files_lock();
    struct gsfs_node n;
    err = checked_lookup(p, fs, path, GS_PERM_UPDATE, &n);
    files_unlock();
    if (err)
        return err;

    lock_take(&claims_lock);
    err = take(task, path);
    lock_give(&claims_lock);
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
