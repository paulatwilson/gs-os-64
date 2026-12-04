/* GS/OS 64 system calls: everything a program can ask the system to do.
 * See common/include/gs_api.h for the list.
 *
 * Every pointer a program passes in is checked before the kernel touches
 * it, and every file operation is checked against the file's owner,
 * group and permissions (see access.c). */

#include "gs_api.h"
#include "process.h"
#include "files.h"
#include "console.h"
#include "kernel.h"
#include "hal.h"
#include "pmm.h"
#include "sched.h"
#include "timer.h"
#include "arch.h"
#include "sha256.h"

void psci_system_off(void);
void psci_system_reset(void);

#define WRITE_MAX (64UL * 1024 * 1024)

/* ---- Helpers ---- */

static struct open_file *get_file(struct process *p, i64 fd)
{
    if (fd < 0 || fd >= MAX_FILES || p->files[fd].kind == FD_NONE)
        return NULL;
    return &p->files[fd];
}

static int user_path(struct process *p, u64 user_ptr, char *out)
{
    char raw[PATH_LEN];
    int err = copy_string_in(p, raw, user_ptr, sizeof(raw));
    if (err)
        return err;
    return path_resolve(p, raw, out);
}

/* The file's entry may have moved (renamed, or its folder tidied):
 * re-check it, and find it again by path if needed. */
static int refresh(struct gsfs *fs, struct open_file *of)
{
    if (gsfs_reload(fs, &of->node) == GSFS_OK)
        return GS_OK;
    return gsfs_lookup(fs, of->path, &of->node);
}

static void fill_info(struct gsfs *fs, const struct gsfs_node *n, struct gs_file_info *info)
{
    memset(info, 0, sizeof(*info));
    memcpy(info->name, n->e.name, sizeof(info->name));
    memcpy(info->type, n->e.type, sizeof(info->type));
    info->flags = n->e.flags & ~GSFS_F_USED;
    info->permissions = n->e.permissions;
    info->owner = n->e.owner;
    info->group = n->e.group;
    info->size = (n->e.flags & GSFS_F_FOLDER) ? 0 : n->e.data.size;
    info->resource_size = n->e.resource.size;
    info->created = n->e.created;
    info->modified = n->e.modified;
    if (n->e.flags & GSFS_F_FOLDER)
        gsfs_folder_usage(fs, n, &info->items, &info->blocks);
    else
        gsfs_pieces(fs, n, GSFS_DATA, &info->pieces);
}

static const char *last_part(const char *path)
{
    const char *s = path;
    for (const char *c = path; *c; c++)
        if (*c == '/')
            s = c + 1;
    return s;
}

/* New things belong to whoever made them. */
static void make_mine(struct process *p, struct gsfs *fs, struct gsfs_node *n)
{
    n->e.owner = p->uid;
    n->e.group = p->gid;
    gsfs_save(fs, n);
}

/* ---- Files ---- */

static i64 sys_open(struct process *p, u64 path_u, u64 mode, u64 type_u)
{
    char path[PATH_LEN], type[8] = "";
    int err = user_path(p, path_u, path);
    if (err)
        return err;
    if (type_u && (err = copy_string_in(p, type, type_u, sizeof(type))))
        return err;
    if (mode != GS_OPEN_READ && mode != GS_OPEN_WRITE)
        return GS_ERR_BAD_CALL;

    int fd = -1;
    for (int i = 3; i < MAX_FILES; i++)
        if (p->files[i].kind == FD_NONE) { fd = i; break; }
    if (fd < 0)
        return GS_ERR_TOO_MANY;
    struct open_file *of = &p->files[fd];

    struct gsfs *fs = files_lock();
    if (mode == GS_OPEN_READ) {
        err = checked_lookup(p, fs, path, GS_PERM_READ, &of->node);
        files_unlock();
        if (err)
            return err;
        of->kind = (of->node.e.flags & GSFS_F_FOLDER) ? FD_FOLDER : FD_FILE;
    } else {
        struct gsfs_node folder;
        err = checked_lookup(p, fs, path, GS_PERM_UPDATE, &of->node);
        if (err == GS_ERR_NOT_FOUND)     /* a new file: needs C on its folder */
            err = checked_parent(p, fs, path, GS_PERM_CREATE, &folder) ? GS_ERR_DENIED : GS_ERR_NOT_FOUND;
        files_unlock();
        if (err == GS_OK && (of->node.e.flags & GSFS_F_FOLDER))
            return GS_ERR_IS_FOLDER;
        if (err == GS_OK && (of->node.e.flags & GSFS_F_LOCKED))
            return GS_ERR_LOCKED;
        if (err && err != GS_ERR_NOT_FOUND)
            return err;
        if (type[0])
            strlcpy(of->type, type, sizeof(of->type));
        else if (err == GS_OK)
            memcpy(of->type, of->node.e.type, sizeof(of->type));
        else
            strlcpy(of->type, "TXT", sizeof(of->type));
        of->kind = FD_FILE;
    }
    of->mode = (int)mode;
    of->pos = 0;
    of->buf = NULL;
    of->buf_len = of->buf_pages = 0;
    strlcpy(of->path, path, PATH_LEN);
    return fd;
}

int file_close(struct process *p, int fd)
{
    struct open_file *of = get_file(p, fd);
    if (!of)
        return GS_ERR_BAD_FILE;
    int err = GS_OK;

    if (of->kind == FD_FILE && of->mode == GS_OPEN_WRITE) {
        /* The whole file is known now, so it can be placed in one piece. */
        struct gsfs *fs = files_lock();
        struct gsfs_node n;
        err = gsfs_lookup(fs, of->path, &n);
        if (err == GSFS_ERR_NOT_FOUND) {
            err = gsfs_create_path(fs, of->path, of->type, 0, &n);
            if (!err)
                make_mine(p, fs, &n);
        }
        if (!err)
            err = gsfs_write_all(fs, &n, GSFS_DATA, of->buf ? of->buf : (u8 *)"", of->buf_len);
        files_unlock();
        if (of->buf)
            page_free(of->buf, of->buf_pages);
    }
    of->kind = FD_NONE;
    return err;
}

void files_close_all(struct process *p)
{
    for (int i = 0; i < MAX_FILES; i++)
        if (p->files[i].kind == FD_FILE || p->files[i].kind == FD_FOLDER)
            file_close(p, i);
}

static i64 file_write(struct open_file *of, u64 buf, u64 len)
{
    if (of->mode != GS_OPEN_WRITE)
        return GS_ERR_BAD_FILE;
    if (of->buf_len + len > WRITE_MAX)
        return GS_ERR_TOO_BIG;
    u64 need = (of->buf_len + len + PAGE_SIZE - 1) / PAGE_SIZE;
    if (need > of->buf_pages) {
        u64 pages = of->buf_pages ? of->buf_pages : 1;
        while (pages < need)
            pages *= 2;
        u8 *bigger = page_alloc(pages);
        if (!bigger)
            return GS_ERR_NO_MEMORY;
        if (of->buf) {
            memcpy(bigger, of->buf, of->buf_len);
            page_free(of->buf, of->buf_pages);
        }
        of->buf = bigger;
        of->buf_pages = pages;
    }
    memcpy(of->buf + of->buf_len, (const void *)buf, len);
    of->buf_len += len;
    return (i64)len;
}

static i64 file_read(struct open_file *of, u64 buf, u64 len)
{
    if (of->mode != GS_OPEN_READ || of->kind != FD_FILE)
        return GS_ERR_BAD_FILE;
    struct gsfs *fs = files_lock();
    int err = refresh(fs, of);
    i64 n = err ? err : gsfs_read(fs, &of->node, GSFS_DATA, of->pos, (void *)buf, len);
    files_unlock();
    if (n > 0)
        of->pos += (u64)n;
    return n;
}

static i64 sys_read_folder(struct process *p, i64 fd, u64 info_u)
{
    struct open_file *of = get_file(p, fd);
    if (!of || of->kind != FD_FOLDER)
        return GS_ERR_BAD_FILE;
    if (!user_range_ok(p, info_u, sizeof(struct gs_file_info), true))
        return GS_ERR_BAD_ADDRESS;

    struct gsfs *fs = files_lock();
    struct gsfs_node item;
    int r = refresh(fs, of);
    if (r == GS_OK)
        r = gsfs_folder_next(fs, &of->node, &of->pos, &item);
    if (r == 1)
        fill_info(fs, &item, (struct gs_file_info *)info_u);
    files_unlock();
    return r;
}

static i64 sys_info(struct process *p, u64 path_u, u64 info_u)
{
    char path[PATH_LEN];
    int err = user_path(p, path_u, path);
    if (err)
        return err;
    if (!user_range_ok(p, info_u, sizeof(struct gs_file_info), true))
        return GS_ERR_BAD_ADDRESS;

    struct gsfs *fs = files_lock();
    struct gsfs_node n;
    err = checked_lookup(p, fs, path, 0, &n);
    if (!err)
        fill_info(fs, &n, (struct gs_file_info *)info_u);
    files_unlock();
    return err;
}

static i64 sys_create(struct process *p, u64 path_u, u64 type_u, u64 is_folder)
{
    char path[PATH_LEN], type[8] = "";
    int err = user_path(p, path_u, path);
    if (err)
        return err;
    if (type_u && (err = copy_string_in(p, type, type_u, sizeof(type))))
        return err;
    if (!is_folder && !type[0])
        strlcpy(type, "TXT", sizeof(type));     /* folders default to DIR */

    struct gsfs *fs = files_lock();
    struct gsfs_node folder, n;
    err = checked_parent(p, fs, path, GS_PERM_CREATE, &folder);
    if (!err)
        err = gsfs_create(fs, &folder, last_part(path), type, is_folder ? GSFS_F_FOLDER : 0, &n);
    if (!err)
        make_mine(p, fs, &n);
    files_unlock();
    return err;
}

static i64 sys_delete(struct process *p, u64 path_u)
{
    char path[PATH_LEN];
    int err = user_path(p, path_u, path);
    if (err)
        return err;
    struct gsfs *fs = files_lock();
    struct gsfs_node folder, n;
    if (!(err = checked_parent(p, fs, path, 0, &folder)) &&
        !(err = gsfs_find(fs, &folder, last_part(path), strlen(last_part(path)), &n)))
        err = may(p, &n.e, GS_PERM_DELETE) ? gsfs_delete(fs, &n) : GS_ERR_DENIED;
    files_unlock();
    return err;
}

/* Rename or move. If the new path is an existing folder, the item moves
 * into it and keeps its name. */
static i64 sys_rename(struct process *p, u64 old_u, u64 new_u)
{
    char from[PATH_LEN], to[PATH_LEN];
    int err;
    if ((err = user_path(p, old_u, from)) || (err = user_path(p, new_u, to)))
        return err;

    usize flen = strlen(from);
    if (memcmp(to, from, flen) == 0 && to[flen] == '/')
        return GS_ERR_BAD_NAME;            /* can't move a folder into itself */

    struct gsfs *fs = files_lock();
    struct gsfs_node from_folder, item, dest;
    const char *name;
    if ((err = checked_parent(p, fs, from, 0, &from_folder)) ||
        (err = gsfs_find(fs, &from_folder, last_part(from), strlen(last_part(from)), &item)))
        goto out;
    if (checked_lookup(p, fs, to, 0, &dest) == GS_OK && (dest.e.flags & GSFS_F_FOLDER) &&
        strlen(to) != flen) {
        name = last_part(from);              /* into a folder, keeping its name */
    } else {
        name = last_part(to);
        if ((err = checked_parent(p, fs, to, 0, &dest)))
            goto out;
    }
    /* Renaming in place needs U on the item. Moving it to another folder
     * takes it out of one and into another: D on the item, C on the
     * new folder. */
    bool same_folder = dest.block == from_folder.block && dest.index == from_folder.index;
    if (same_folder ? !may(p, &item.e, GS_PERM_UPDATE)
                    : !may(p, &item.e, GS_PERM_DELETE) || !may(p, &dest.e, GS_PERM_CREATE)) {
        err = GS_ERR_DENIED;
        goto out;
    }
    err = gsfs_move(fs, &item, &dest, name);
out:
    files_unlock();
    return err;
}

/* Locking, owners and permissions: only the owner (or an admin). */
static int owned_item(struct process *p, struct gsfs *fs, const char *path, struct gsfs_node *n)
{
    int err = checked_lookup(p, fs, path, 0, n);
    if (!err && !is_admin(p) && n->e.owner != p->uid)
        err = GS_ERR_DENIED;
    return err;
}

static i64 sys_set_lock(struct process *p, u64 path_u, u64 locked)
{
    char path[PATH_LEN];
    int err = user_path(p, path_u, path);
    if (err)
        return err;
    struct gsfs *fs = files_lock();
    struct gsfs_node n;
    if (!(err = owned_item(p, fs, path, &n)))
        err = locked ? gsfs_set_flags(fs, &n, GSFS_F_LOCKED, 0)
                     : gsfs_set_flags(fs, &n, 0, GSFS_F_LOCKED);
    files_unlock();
    return err;
}

static i64 sys_set_access(struct process *p, u64 path_u, u64 perms)
{
    char path[PATH_LEN];
    int err = user_path(p, path_u, path);
    if (err)
        return err;
    /* Only admins may make a program run as its owner. */
    if ((perms & GS_PERM_RUN_AS_OWNER) && !is_admin(p))
        return GS_ERR_DENIED;
    struct gsfs *fs = files_lock();
    struct gsfs_node n;
    if (!(err = owned_item(p, fs, path, &n))) {
        n.e.permissions = (u16)perms;
        err = gsfs_save(fs, &n);
    }
    files_unlock();
    return err;
}

static i64 sys_set_owner(struct process *p, u64 path_u, u64 uid, u64 group)
{
    char path[PATH_LEN];
    if (!is_admin(p))
        return GS_ERR_DENIED;
    int err = user_path(p, path_u, path);
    if (err)
        return err;
    struct gsfs *fs = files_lock();
    struct gsfs_node n;
    if (!(err = gsfs_lookup(fs, path, &n))) {
        n.e.owner = (u32)uid;
        n.e.group = (u32)group;
        err = gsfs_save(fs, &n);
    }
    files_unlock();
    return err;
}

static i64 sys_set_prefix(struct process *p, u64 path_u)
{
    char path[PATH_LEN];
    int err = user_path(p, path_u, path);
    if (err)
        return err;
    struct gsfs *fs = files_lock();
    struct gsfs_node n;
    err = checked_lookup(p, fs, path, GS_PERM_READ, &n);
    files_unlock();
    if (err)
        return err;
    if (!(n.e.flags & GSFS_F_FOLDER))
        return GS_ERR_NOT_FOLDER;
    strlcpy(p->prefix, path, PATH_LEN);
    return GS_OK;
}

static i64 copy_out_string(struct process *p, u64 buf, u64 len, const char *s)
{
    usize n = strlen(s) + 1;
    if (n > len)
        return GS_ERR_TOO_BIG;
    if (!user_range_ok(p, buf, n, true))
        return GS_ERR_BAD_ADDRESS;
    memcpy((void *)buf, s, n);
    return GS_OK;
}

/* ---- Programs and tasks ---- */

static i64 sys_spawn(struct process *p, u64 path_u, u64 argc, u64 argv_u, u64 who_u)
{
    char path[PATH_LEN];
    struct gs_identity who;
    int err = user_path(p, path_u, path);
    if (err)
        return err;
    if (argc > 32)
        return GS_ERR_TOO_MANY;
    if (argc && !user_range_ok(p, argv_u, argc * 8, false))
        return GS_ERR_BAD_ADDRESS;
    if (who_u) {
        /* Starting a program as someone else: only the system (login). */
        if (p->uid != GS_UID_SYSTEM)
            return GS_ERR_DENIED;
        if (!user_range_ok(p, who_u, sizeof(who), false))
            return GS_ERR_BAD_ADDRESS;
        memcpy(&who, (const void *)who_u, sizeof(who));
        who.name[sizeof(who.name) - 1] = '\0';
        who.home[sizeof(who.home) - 1] = '\0';
        if (who.home[0] != '/')
            return GS_ERR_BAD_NAME;
    }

    /* Copy the arguments into one kernel page. */
    char *store = page_alloc(1);
    if (!store)
        return GS_ERR_NO_MEMORY;
    const char *argv[33];
    usize used = 0;
    for (u64 i = 0; i < argc; i++) {
        u64 s = ((const u64 *)argv_u)[i];
        if ((err = copy_string_in(p, store + used, s, PAGE_SIZE - used)))
            goto out;
        argv[i] = store + used;
        used += strlen(store + used) + 1;
    }
    err = process_spawn_as(p, path, (int)argc, argv, who_u ? &who : NULL);
out:
    page_free(store, 1);
    return err;
}

static i64 sys_get_user(struct process *p, u64 info_u)
{
    if (!user_range_ok(p, info_u, sizeof(struct gs_user_info), true))
        return GS_ERR_BAD_ADDRESS;
    struct gs_user_info *u = (void *)info_u;
    memset(u, 0, sizeof(*u));
    u->uid = p->uid;
    u->group = p->gid;
    u->real_uid = p->real_uid;
    u->colour = p->colour;
    strlcpy(u->name, p->user_name, sizeof(u->name));
    strlcpy(u->home, p->home, sizeof(u->home));
    return GS_OK;
}

/* Admins see every task; everyone else sees only their own programs. */
static i64 sys_tasks(struct process *p, u64 info_u, u64 max)
{
    struct task list[MAX_TASKS];
    if (max > MAX_TASKS)
        max = MAX_TASKS;
    if (!user_range_ok(p, info_u, max * sizeof(struct gs_task_info), true))
        return GS_ERR_BAD_ADDRESS;
    int n = task_list(list, MAX_TASKS);
    struct gs_task_info *out = (void *)info_u;
    int shown = 0;
    for (int i = 0; i < n && (u64)shown < max; i++) {
        struct process *tp = list[i].proc;
        if (!is_admin(p) && (!tp || tp->real_uid != p->real_uid))
            continue;
        struct gs_task_info *t = &out[shown++];
        memset(t, 0, sizeof(*t));
        t->id = list[i].id;
        t->uid = tp ? tp->real_uid : GS_UID_SYSTEM;
        strlcpy(t->name, list[i].name, sizeof(t->name));
        strlcpy(t->state, task_state_name(list[i].state), sizeof(t->state));
        t->ticks = list[i].ticks;
        t->is_program = tp != NULL;
    }
    return shown;
}

static i64 sys_volume(struct process *p, u64 info_u)
{
    if (!user_range_ok(p, info_u, sizeof(struct gs_volume_info), true))
        return GS_ERR_BAD_ADDRESS;
    struct gs_volume_info *v = (void *)info_u;
    struct gsfs *fs = files_lock();
    strlcpy(v->name, gsfs_volume_name(fs), sizeof(v->name));
    v->total_bytes = gsfs_total_bytes(fs);
    v->free_bytes = gsfs_free_bytes(fs);
    files_unlock();
    return GS_OK;
}

/* Housekeeping primitives. Deciding *when* to use them is up to
 * programs (Tidy and Defrag); the kernel only does the disk work. */
static i64 sys_defrag_file(struct process *p, u64 path_u)
{
    char path[PATH_LEN];
    int err = user_path(p, path_u, path);
    if (err)
        return err;
    struct gsfs *fs = files_lock();
    struct gsfs_node n;
    if (!(err = checked_lookup(p, fs, path, GS_PERM_UPDATE, &n)) &&
        !(err = gsfs_defrag(fs, &n, GSFS_DATA)))
        err = gsfs_defrag(fs, &n, GSFS_RESOURCE);
    files_unlock();
    return err;
}

static i64 sys_compact(struct process *p, u64 path_u)
{
    char path[PATH_LEN];
    int err = user_path(p, path_u, path);
    if (err)
        return err;
    struct gsfs *fs = files_lock();
    struct gsfs_node n;
    u64 freed = 0;
    if (!(err = checked_lookup(p, fs, path, GS_PERM_UPDATE, &n)))
        err = gsfs_compact_folder(fs, &n, &freed);
    files_unlock();
    return err ? err : (i64)(freed * GSFS_BLOCK_SIZE);
}

/* Random numbers, for things like password salts: a pool stirred with
 * SHA-256 and the timer's fine-grained counter. */
static i64 sys_random(struct process *p, u64 buf, u64 len)
{
    static u8 pool[32];
    static u64 calls;
    if (len > 4096 || !user_range_ok(p, buf, len, true))
        return GS_ERR_BAD_ADDRESS;
    for (u64 done = 0; done < len; done += 32) {
        struct sha256 s;
        u64 mix[4] = { read_sysreg(cntvct_el0), timer_ticks(), hal_rtc_seconds(), ++calls };
        sha256_start(&s);
        sha256_add(&s, pool, sizeof(pool));
        sha256_add(&s, mix, sizeof(mix));
        sha256_finish(&s, pool);
        u8 out[32];
        sha256(pool, sizeof(pool), out);
        for (u64 i = 0; i < 32 && done + i < len; i++)
            ((u8 *)buf)[done + i] = out[i];
    }
    return GS_OK;
}

/* ---- The dispatcher ---- */

struct frame *syscall_dispatch(struct frame *f)
{
    struct process *p = task_current()->proc;
    u64 n = f->x[8], a0 = f->x[0], a1 = f->x[1], a2 = f->x[2], a3 = f->x[3];
    i64 r;

    if (n == GS_CALL_EXIT)
        return process_exit(f, (int)a0);

    irq_enable();     /* calls can take a while: let other tasks run */
    switch (n) {
    case GS_CALL_WRITE: {
        struct open_file *of = get_file(p, (i64)a0);
        if (!of)
            r = GS_ERR_BAD_FILE;
        else if (!user_range_ok(p, a1, a2, false))
            r = GS_ERR_BAD_ADDRESS;
        else
            r = of->kind == FD_CONSOLE ? console_write((const u8 *)a1, a2) : file_write(of, a1, a2);
        break;
    }
    case GS_CALL_READ: {
        struct open_file *of = get_file(p, (i64)a0);
        if (!of)
            r = GS_ERR_BAD_FILE;
        else if (!user_range_ok(p, a1, a2, true))
            r = GS_ERR_BAD_ADDRESS;
        else
            r = of->kind == FD_CONSOLE ? console_read((u8 *)a1, a2) : file_read(of, a1, a2);
        break;
    }
    case GS_CALL_OPEN:        r = sys_open(p, a0, a1, a2); break;
    case GS_CALL_CLOSE:       r = file_close(p, (int)a0); break;
    case GS_CALL_INFO:        r = sys_info(p, a0, a1); break;
    case GS_CALL_READ_FOLDER: r = sys_read_folder(p, (i64)a0, a1); break;
    case GS_CALL_CREATE:      r = sys_create(p, a0, a1, a2); break;
    case GS_CALL_DELETE:      r = sys_delete(p, a0); break;
    case GS_CALL_RENAME:      r = sys_rename(p, a0, a1); break;
    case GS_CALL_SET_LOCK:    r = sys_set_lock(p, a0, a1); break;
    case GS_CALL_SET_PREFIX:  r = sys_set_prefix(p, a0); break;
    case GS_CALL_GET_PREFIX:  r = copy_out_string(p, a0, a1, p->prefix); break;
    case GS_CALL_GET_HOME:    r = copy_out_string(p, a0, a1, p->home); break;
    case GS_CALL_SPAWN:       r = sys_spawn(p, a0, a1, a2, 0); break;
    case GS_CALL_SPAWN_AS:    r = sys_spawn(p, a0, a1, a2, a3 ? a3 : (u64)-1); break;
    case GS_CALL_WAIT:        r = process_wait((int)a0); break;
    case GS_CALL_SLEEP:       task_sleep(a0); r = GS_OK; break;
    case GS_CALL_TIME:        r = (i64)hal_rtc_seconds(); break;
    case GS_CALL_UPTIME:      r = (i64)timer_ms(); break;
    case GS_CALL_TASKS:       r = sys_tasks(p, a0, a1); break;
    case GS_CALL_VOLUME:      r = sys_volume(p, a0); break;
    case GS_CALL_DEFRAG_FILE: r = sys_defrag_file(p, a0); break;
    case GS_CALL_COMPACT:     r = sys_compact(p, a0); break;
    case GS_CALL_GET_USER:    r = sys_get_user(p, a0); break;
    case GS_CALL_SET_OWNER:   r = sys_set_owner(p, a0, a1, a2); break;
    case GS_CALL_SET_ACCESS:  r = sys_set_access(p, a0, a1); break;
    case GS_CALL_STOP:        r = process_stop(p, (int)a0); break;
    case GS_CALL_RANDOM:      r = sys_random(p, a0, a1); break;
    case GS_CALL_CONSOLE:
        if (a0 == GS_CONSOLE_GRAB)
            r = console_grab();
        else {
            console_release();
            r = GS_OK;
        }
        break;
    case GS_CALL_WAIT_HOTKEY: console_wait_hotkey(); r = GS_OK; break;
    case GS_CALL_READ_KEY:    r = console_read_key(a0); break;
    case GS_CALL_SYSTEM:
        if (!user_range_ok(p, a0, sizeof(struct gs_system_info), true)) {
            r = GS_ERR_BAD_ADDRESS;
        } else {
            struct gs_system_info *si = (void *)a0;
            struct task list[MAX_TASKS];
            si->memory_total = (u64)pmm_total_pages() * PAGE_SIZE;
            si->memory_free = (u64)pmm_free_pages() * PAGE_SIZE;
            si->ticks = timer_ticks();
            si->idle_ticks = sched_idle_ticks();
            si->task_count = (u32)task_list(list, MAX_TASKS);
            r = GS_OK;
        }
        break;
    case GS_CALL_POWER:
        kprintf("\n");
        if (a0 == GS_POWER_SHUTDOWN)
            psci_system_off();
        else if (a0 == GS_POWER_RESTART)
            psci_system_reset();
        r = GS_ERR_BAD_CALL;
        break;
    default:
        r = GS_ERR_BAD_CALL;
        break;
    }
    irq_disable();

    /* Asked to stop while in a call? End now instead of going back. */
    if (task_stopping())
        return process_exit(f, -2);

    f->x[0] = (u64)r;
    return f;
}
