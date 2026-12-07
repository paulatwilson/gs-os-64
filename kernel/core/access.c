/* GS/OS 64 access: who may do what.
 *
 * Every file and folder has an owner, a group, and five letters each for
 * the owner, the group and everyone else: C R U D X.
 *   - R on a folder lets you look inside and go through it, so a home
 *     folder that only its owner may read is private all the way down.
 *   - C on a folder lets you add things to it.
 *   - U on an item lets you change or rename it; D lets you delete it.
 *   - X lets you run a program or an APP package.
 *   - The system itself and the admin group may do everything,
 *     except change a file another program has claimed (claim.c).
 */

#include "process.h"
#include "gs_api.h"
#include "kernel.h"
#include "files.h"

/* Owners and groups are ids. The system's and the admin group's are
 * this disk's own (files_builtin), never fixed in the code. */
u32 who_bits(const gs_id *uid, const gs_id *gid)
{
    if (is_system_id(uid))
        return GS_WHO_SYSTEM | GS_WHO_ADMIN;
    if (gs_id_set(gid) && gs_id_same(gid, files_builtin(GS_ID_ADMIN_GROUP)))
        return GS_WHO_ADMIN;
    return 0;
}

bool is_system_id(const gs_id *id)
{
    return gs_id_set(id) && gs_id_same(id, files_builtin(GS_ID_SYSTEM));
}

bool is_system(const struct process *p)
{
    return !p || (who_bits(&p->uid, &p->gid) & GS_WHO_SYSTEM);
}

/* Being in the admin group is not enough: admin must be on too, which
 * only addo does (docs/addo-spec.md). So an admin's everyday programs,
 * and anything nasty they run, can't do everything. */
u32 process_who(const struct process *p)
{
    if (!p)
        return GS_WHO_SYSTEM | GS_WHO_ADMIN;
    u32 w = who_bits(&p->uid, &p->gid);
    if (w & GS_WHO_SYSTEM)
        return w;
    if (w & GS_WHO_ADMIN)
        return p->admin_on ? GS_WHO_ADMIN | GS_WHO_CAN_ADMIN : GS_WHO_CAN_ADMIN;
    return 0;
}

bool is_admin(const struct process *p)
{
    return (process_who(p) & GS_WHO_ADMIN) != 0;
}

bool may(const struct process *p, const struct gsfs_entry *e, int want)
{
    if (is_admin(p))
        return true;
    u32 letters;
    if (gs_id_set(&e->owner) && gs_id_same(&e->owner, &p->uid))
        letters = (e->permissions >> GS_PERM_OWNER_SHIFT) & GS_PERM_ALL;
    else if (gs_id_set(&e->group) && gs_id_same(&e->group, &p->gid))
        letters = (e->permissions >> GS_PERM_GROUP_SHIFT) & GS_PERM_ALL;
    else
        letters = e->permissions & GS_PERM_ALL;
    return ((int)letters & want) == want;
}

int checked_lookup(struct process *p, struct gsfs *fs, const char *path, int want,
                   struct gsfs_node *out)
{
    if (is_admin(p)) {
        int err = gsfs_lookup(fs, path, out);
        if (!err && (want & (GS_PERM_UPDATE | GS_PERM_DELETE)))
            err = claim_busy(&out->e);        /* claims bind admins too */
        return err;
    }

    /* Walk it ourselves, checking each folder on the way. */
    struct gsfs_node cur;
    gsfs_root(fs, &cur);
    const char *s = path;
    if (*s == '/') {
        s++;
        const char *end = s;
        while (*end && *end != '/')
            end++;
        if ((usize)(end - s) != cur.e.name_length || memcmp(s, cur.e.name, (usize)(end - s)))
            return GS_ERR_NOT_FOUND;
        s = end;
    }
    for (;;) {
        while (*s == '/')
            s++;
        if (!*s)
            break;
        const char *end = s;
        while (*end && *end != '/')
            end++;
        if (!(cur.e.flags & GSFS_F_FOLDER))
            return GS_ERR_NOT_FOLDER;
        if (!may(p, &cur.e, GS_PERM_READ))
            return GS_ERR_DENIED;
        struct gsfs_node next;
        int err = gsfs_find(fs, &cur, s, (usize)(end - s), &next);
        if (err)
            return err;
        cur = next;
        s = end;
    }
    if (want && !may(p, &cur.e, want))
        return GS_ERR_DENIED;
    /* Another program's claim: nobody else may change it (claim.c). */
    if (want & (GS_PERM_UPDATE | GS_PERM_DELETE)) {
        int err = claim_busy(&cur.e);
        if (err)
            return err;
    }
    *out = cur;
    return GS_OK;
}

static int may_pass(void *ctx, const struct gsfs_node *folder)
{
    return may(ctx, &folder->e, GS_PERM_READ) ? GSFS_OK : GS_ERR_DENIED;
}

int checked_find_id(struct process *p, struct gsfs *fs, const u8 id[16], int want,
                    struct gsfs_node *out, char path[PATH_LEN])
{
    bool rebuilt = fs->ix_rebuilt;
    fs->ix_rebuilt = false;
    int err = gsfs_find_id(fs, id, out, is_admin(p) ? NULL : may_pass, p, path, PATH_LEN);
    if (fs->ix_rebuilt)
        kprintf("  " C_GREEN "ok" C_RESET "  Index: rebuilt, %lu items (it was wrong)\n",
                fs->ix_items);
    fs->ix_rebuilt |= rebuilt;
    if (err)
        return err;
    if (want && !may(p, &out->e, want))
        return GS_ERR_DENIED;
    if (want & (GS_PERM_UPDATE | GS_PERM_DELETE))
        return claim_busy(&out->e);    /* claims bind admins too */
    return GS_OK;
}

int checked_parent(struct process *p, struct gsfs *fs, const char *path, int want,
                   struct gsfs_node *out)
{
    char parent[PATH_LEN];
    strlcpy(parent, path, sizeof(parent));
    char *cut = parent + strlen(parent);
    while (cut > parent && *cut != '/')
        cut--;
    if (cut == parent)
        parent[1] = '\0';      /* the volume itself */
    else
        *cut = '\0';
    if (!parent[0] || (parent[0] == '/' && !parent[1]))
        return GS_ERR_BAD_NAME;
    int err = checked_lookup(p, fs, parent, GS_PERM_READ | want, out);
    if (!err && !(out->e.flags & GSFS_F_FOLDER))
        err = GS_ERR_NOT_FOLDER;
    return err;
}
