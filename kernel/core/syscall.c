/* GS/OS 64 system calls: everything a program can ask the system to do.
 * See common/include/gs_api.h for the list.
 *
 * Every pointer a program passes in is checked before the kernel touches
 * it, and every file operation is checked against the file's owner,
 * group and permissions (see access.c). The kernel never works on a
 * program's memory in place: it copies in, works on its own copy, and
 * copies out (copy_from_user, copy_to_user). With PAN on, the CPU
 * enforces this. */

#include "gs_api.h"
#include "process.h"
#include "mmu.h"
#include "files.h"
#include "console.h"
#include "screen.h"
#include "gpu.h"
#include "input.h"
#include "net.h"
#include "letterbox.h"
#include "share.h"
#include "sound.h"
#include "kernel.h"
#include "hal.h"
#include "pmm.h"
#include "sched.h"
#include "timer.h"
#include "arch.h"
#include "sha256.h"
#include "filetype.h"
#include "lock.h"
#include "log.h"
#include "swap.h"

void psci_system_off(void);
void psci_system_reset(void);

/* Saving: a file's new contents collect in memory up to this size, then
 * go to disk through the filesystem's writer, so there's no limit but the
 * disk (Paul's decision, 5 Dec 2026). A file this size or smaller is
 * written in one go at close, so it's placed in one run. */
#define SAVE_PIECE (1024UL * 1024)
#define CONSOLE_CHUNK 256      /* console reads and writes go via the stack */

/* ---- Helpers ---- */

static struct open_file *get_file(struct process *p, i64 fd)
{
    if (fd < 0 || fd >= MAX_FILES || p->files[fd].kind == FD_NONE)
        return NULL;
    return &p->files[fd];
}

/* Expand intermediate JumpLinks for every filesystem operation. Entry operations
 * keep the final component so a dangling link can still be inspected or moved. */
static const char *next_slash(const char *s)
{
    while (*s && *s != '/')
        s++;
    return *s ? s : NULL;
}

static int expand_links(struct process *p, struct gsfs *fs, char *path, bool follow)
{
    for (int hops = 0; hops <= 32; hops++) {
        struct gsfs_node node;
        gsfs_root(fs, &node);
        const char *part = next_slash(path + 1);
        usize volume = part ? (usize)(part - path - 1) : strlen(path + 1);
        if (volume != node.e.name_length || memcmp(path + 1, node.e.name, volume))
            return GS_ERR_NOT_FOUND;
        while (part) {
            const char *name = part + 1;
            part = next_slash(name);
            if (!part && !follow)
                return GS_OK;
            if (!(node.e.flags & GSFS_F_FOLDER))
                return GS_ERR_NOT_FOLDER;
            if (!may(p, &node.e, GS_PERM_READ))
                return GS_ERR_DENIED;
            struct gsfs_node child;
            int err = gsfs_find(fs, &node, name, part ? (usize)(part - name) : strlen(name), &child);
            if (err)
                return !part && err == GS_ERR_NOT_FOUND ? GS_OK : err;
            node = child;
            if (!(node.e.flags & GS_FLAG_JUMPLINK))
                continue;
            if (!may(p, &node.e, GS_PERM_READ))
                return GS_ERR_DENIED;
            char next[PATH_LEN];
            usize n = node.e.data.size;
            if (!n || n >= sizeof(next) || (part && strlen(part) >= sizeof(next) - n))
                return GS_ERR_BAD_NAME;
            if (gsfs_read(fs, &node, GSFS_DATA, 0, next, n) != (i64)n)
                return GS_ERR_IO;
            next[n] = 0;
            if (next[0] != '/' || strlen(next) != n)
                return GS_ERR_BAD_NAME;
            if (part)
                strlcpy(next + n, part, sizeof(next) - n);
            strlcpy(path, next, PATH_LEN);
            break;
        }
        if (!(node.e.flags & GS_FLAG_JUMPLINK))
            return GS_OK;
    }
    return GS_ERR_LINK_LOOP;
}

static int user_path_mode(struct process *p, u64 user_ptr, char *out, bool follow)
{
    char raw[PATH_LEN];
    int err = copy_string_in(p, raw, user_ptr, sizeof(raw));
    if (err)
        return err;
    err = path_resolve(p, raw, out);
    if (!err) {
        struct gsfs *fs = files_lock();
        err = expand_links(p, fs, out, follow);
        files_unlock();
    }
    return err;
}

static int user_path(struct process *p, u64 ptr, char *out)
{
    return user_path_mode(p, ptr, out, true);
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
    memcpy(info->name, n->e.name, sizeof(n->e.name));
    memcpy(info->type, n->e.type, sizeof(info->type));
    info->flags = n->e.flags & ~GSFS_F_USED;
    info->permissions = n->e.permissions;
    info->owner = n->e.owner;
    info->group = n->e.group;
    info->size = (n->e.flags & GSFS_F_FOLDER) ? 0 : n->e.data.size;
    info->resource_size = n->e.resource.size;
    info->created = n->e.created;
    info->modified = n->e.modified;
    memcpy(info->id, n->e.id, sizeof(info->id));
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

/* Everything one person owns, read like a folder (GS_OPEN_OWNED). */
static i64 open_owned(struct process *p, u64 person_u, u64 mode)
{
    gs_id who;
    if (mode != GS_OPEN_READ)
        return GS_ERR_BAD_CALL;
    if (copy_from_user(p, who.b, person_u, sizeof(who.b)))
        return GS_ERR_BAD_ADDRESS;
    if (!is_admin(p) && !gs_id_same(&who, &p->uid))
        return GS_ERR_DENIED;
    for (int i = 3; i < MAX_FILES; i++) {
        struct open_file *of = &p->files[i];
        if (of->kind != FD_NONE)
            continue;
        memset(of, 0, sizeof(*of));
        of->kind = FD_OWNED;
        memcpy(of->held, who.b, sizeof(of->held));
        return i;
    }
    return GS_ERR_TOO_MANY;
}

static i64 sys_open(struct process *p, u64 path_u, u64 mode, u64 type_u)
{
    if (mode & GS_OPEN_OWNED)
        return open_owned(p, path_u, mode & ~(u64)GS_OPEN_OWNED);
    char path[PATH_LEN], type[8] = "";
    u8 id[16];
    bool by_id = (mode & GS_OPEN_BY_ID) != 0;
    mode &= ~(u64)GS_OPEN_BY_ID;
    int err = by_id ? (copy_from_user(p, id, path_u, sizeof(id)) ? GS_ERR_BAD_ADDRESS : GS_OK)
                    : user_path(p, path_u, path);
    if (err)
        return err;
    if (by_id) {
        /* A JumpLink's id opens what it points to, as its path does: from
         * here on it's an ordinary open of the path it holds. */
        struct gsfs *fs = files_lock();
        struct gsfs_node link;
        err = checked_find_id(p, fs, id, 0, &link, path);
        if (!err && (link.e.flags & GS_FLAG_JUMPLINK)) {
            usize n = link.e.data.size;
            if (!may(p, &link.e, GS_PERM_READ))
                err = GS_ERR_DENIED;
            else if (!n || n >= PATH_LEN)
                err = GS_ERR_BAD_NAME;
            else if (gsfs_read(fs, &link, GSFS_DATA, 0, path, n) != (i64)n)
                err = GS_ERR_IO;
            else if ((path[n] = 0, path[0] != '/' || strlen(path) != n))
                err = GS_ERR_BAD_NAME;
            else
                err = expand_links(p, fs, path, true);
            by_id = false;
        }
        files_unlock();
        if (err)
            return err;
    }
    if (type_u && (err = copy_string_in(p, type, type_u, sizeof(type))))
        return err;
    u64 new_goal = 0;                 /* where a new file goes: near its folder */
    /* Every file has two forks; GS_OPEN_RESOURCE picks the resource fork. */
    int fork = (mode & GS_OPEN_RESOURCE) ? GSFS_RESOURCE : GSFS_DATA;
    mode &= ~(u64)GS_OPEN_RESOURCE;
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
        err = by_id ? checked_find_id(p, fs, id, GS_PERM_READ, &of->node, path)
                    : checked_lookup(p, fs, path, GS_PERM_READ, &of->node);
        files_unlock();
        if (err)
            return err;
        of->kind = (of->node.e.flags & GSFS_F_FOLDER) ? FD_FOLDER : FD_FILE;
        if (of->kind == FD_FOLDER && fork == GSFS_RESOURCE) {
            of->kind = FD_NONE;
            return GS_ERR_IS_FOLDER;     /* a folder's forks hold its catalog */
        }
    } else {
        struct gsfs_node folder;
        err = by_id ? checked_find_id(p, fs, id, GS_PERM_UPDATE, &of->node, path)
                    : checked_lookup(p, fs, path, GS_PERM_UPDATE, &of->node);
        if (err == GS_ERR_NOT_FOUND && by_id) {
            files_unlock();
            return err;                  /* an id can't make a new file */
        }
        if (err == GS_ERR_NOT_FOUND) {   /* a new file: needs C on its folder */
            memset(&of->node, 0, sizeof(of->node));      /* no id until it's saved */
            int perr = checked_parent(p, fs, path, GS_PERM_CREATE, &folder);
            err = perr ? GS_ERR_DENIED : GS_ERR_NOT_FOUND;
            if (!perr && folder.e.data.extent_count)
                new_goal = folder.e.data.extents[0].start;
        }
        files_unlock();
        if (err == GS_OK && (of->node.e.flags & GSFS_F_FOLDER))
            return GS_ERR_IS_FOLDER;
        if (err == GS_OK && (of->node.e.flags & GSFS_F_LOCKED))
            return GS_ERR_LOCKED;
        if (err && err != GS_ERR_NOT_FOUND)
            return err;
        strlcpy(of->type, type, sizeof(of->type));   /* worked out at close (filetype.c) */
        of->kind = FD_FILE;
    }
    of->mode = (int)mode;
    of->fork = fork;
    of->pos = 0;
    of->buf = NULL;
    of->buf_len = of->buf_pages = 0;
    of->head = NULL;
    of->head_len = 0;
    of->head_lost = false;
    of->failed = 0;
    if (mode == GS_OPEN_WRITE)                   /* near the old file, or its folder */
        gsfs_writer_start(&of->saver, err == GS_OK ? of->node.goal : new_goal);
    strlcpy(of->path, path, PATH_LEN);
    return fd;
}

/* Ends a save: the last piece, then the file switches to its new contents.
 * If a write failed, or `keep` is false (the program crashed or was
 * stopped), the new pieces are thrown away and the old file stays whole. */
static int close_file(struct process *p, int fd, bool keep)
{
    struct open_file *of = get_file(p, fd);
    if (!of)
        return GS_ERR_BAD_FILE;
    int err = GS_OK;

    if (of->kind == FD_FILE && of->mode == GS_OPEN_WRITE) {
        struct gsfs *fs = files_lock();
        if (of->failed || !keep) {
            gsfs_writer_abort(fs, &of->saver);
            err = of->failed;
        } else {
            err = gsfs_writer_add(fs, &of->saver, of->buf ? of->buf : (u8 *)"", of->buf_len);
            struct gsfs_node n;
            if (!err) {
                /* A file that was there when the save began is found again
                 * by its id, wherever it is now, checked as opening it was
                 * (R on the folders above, U, not locked): moved, it's
                 * saved in its new home; deleted, the save is refused. A
                 * new one goes where it was asked for. Claimed by another
                 * program since the save began: the old file stays
                 * (claim.c). */
                bool fresh = false;
                if (gs_id_set((const gs_id *)of->node.e.id)) {
                    char now[PATH_LEN];
                    err = checked_find_id(p, fs, of->node.e.id, GS_PERM_UPDATE, &n, now);
                    if (!err && (n.e.flags & GSFS_F_LOCKED))
                        err = GS_ERR_LOCKED;
                    if (!err)
                        strlcpy(of->path, now, PATH_LEN);
                } else {
                    err = gsfs_lookup(fs, of->path, &n);
                    fresh = err == GSFS_ERR_NOT_FOUND;
                    if (!err)
                        err = claim_busy(&n.e);
                }
                char old[GSFS_TYPE_MAX + 1] = "", type[8];
                if (!err)
                    memcpy(old, n.e.type, GSFS_TYPE_MAX);
                if (of->fork == GSFS_DATA) {     /* the system says what it is */
                    const u8 *head = of->head ? of->head : of->buf ? of->buf : (const u8 *)"";
                    u64 len = of->head || of->head_lost ? of->head_len : of->buf_len;
                    filetype_at_save(fs, last_part(of->path), of->type, old, head, len, type);
                } else {
                    strlcpy(type, of->type[0] ? of->type : old[0] ? old : "TXT", sizeof(type));
                }
                if (fresh) {
                    err = gsfs_create_path(fs, of->path, type, 0, &n);
                    if (!err)
                        make_mine(p, fs, &n);
                } else if (!err && !filetype_same(old, type)) {
                    /* saved with the new contents, in the same write */
                    memset(n.e.type, 0, sizeof(n.e.type));
                    for (usize i = 0; i < GSFS_TYPE_MAX && type[i]; i++)
                        n.e.type[i] = type[i];
                }
            }
            if (err)
                gsfs_writer_abort(fs, &of->saver);
            else
                err = gsfs_writer_finish(fs, &of->saver, &n, of->fork);   /* aborts itself on failure */
        }
        files_unlock();
        if (of->buf)
            page_free(of->buf, of->buf_pages);
        of->buf = NULL;
        if (of->head)
            page_free(of->head, 1);
        of->head = NULL;
    }
    of->kind = FD_NONE;
    return err;
}

int file_close(struct process *p, int fd)
{
    return close_file(p, fd, true);
}

void files_close_all(struct process *p, bool keep_saves)
{
    for (int i = 0; i < MAX_FILES; i++)
        if (p->files[i].kind == FD_FILE || p->files[i].kind == FD_FOLDER ||
            p->files[i].kind == FD_OWNED)
            close_file(p, i, keep_saves);
}

static i64 write_failed(struct open_file *of, int err)
{
    of->failed = err;
    return err;
}

/* Collects what's written, sending each full SAVE_PIECE to disk. After an
 * error the file refuses more writes, and closing it keeps the old file. */
static i64 file_write(struct process *p, struct open_file *of, u64 buf, u64 len)
{
    if (of->mode != GS_OPEN_WRITE)
        return GS_ERR_BAD_FILE;
    if (of->failed)
        return of->failed;
    u64 done = 0;
    while (done < len) {
        u64 take = len - done;
        if (take > SAVE_PIECE - of->buf_len)
            take = SAVE_PIECE - of->buf_len;
        u64 need = (of->buf_len + take + PAGE_SIZE - 1) / PAGE_SIZE;
        if (need > of->buf_pages) {
            u64 pages = of->buf_pages ? of->buf_pages : 1;
            while (pages < need)
                pages *= 2;
            u8 *bigger = page_alloc(pages);
            if (!bigger)
                return write_failed(of, GS_ERR_NO_MEMORY);
            if (of->buf) {
                memcpy(bigger, of->buf, of->buf_len);
                page_free(of->buf, of->buf_pages);
            }
            of->buf = bigger;
            of->buf_pages = pages;
        }
        if (copy_from_user(p, of->buf + of->buf_len, buf + done, take))
            return write_failed(of, GS_ERR_BAD_ADDRESS);
        of->buf_len += take;
        done += take;
        if (of->buf_len == SAVE_PIECE) {
            /* Keep the start: the file's type is worked out from it at close. */
            if (!of->head && !of->head_lost && of->fork == GSFS_DATA) {
                of->head = page_alloc(1);
                if (of->head) {
                    memcpy(of->head, of->buf, PAGE_SIZE);
                    of->head_len = PAGE_SIZE;
                } else {
                    of->head_lost = true;      /* no room: judged by its name alone */
                }
            }
            struct gsfs *fs = files_lock();
            int err = gsfs_writer_add(fs, &of->saver, of->buf, SAVE_PIECE);
            files_unlock();
            if (err)
                return write_failed(of, err);
            of->buf_len = 0;
        }
    }
    return (i64)done;
}

/* Reads a page at a time into the kernel, copying each out to the program. */
static i64 file_read(struct process *p, struct open_file *of, u64 buf, u64 len)
{
    if (of->mode != GS_OPEN_READ || of->kind != FD_FILE)
        return GS_ERR_BAD_FILE;
    u8 *page = page_alloc(1);
    if (!page)
        return GS_ERR_NO_MEMORY;
    struct gsfs *fs = files_lock();
    i64 total = refresh(fs, of);
    while (total >= 0 && (u64)total < len) {
        u64 want = len - (u64)total > PAGE_SIZE ? PAGE_SIZE : len - (u64)total;
        i64 n = gsfs_read(fs, &of->node, of->fork, of->pos, page, want);
        if (n < 0) {
            if (total == 0)
                total = n;
            break;
        }
        if (n > 0 && copy_to_user(p, buf + (u64)total, page, (u64)n)) {
            total = GS_ERR_BAD_ADDRESS;
            break;
        }
        of->pos += (u64)n;
        total += n;
        if ((u64)n < want)
            break;               /* the end of the file */
    }
    files_unlock();
    page_free(page, 1);
    return total;
}

static i64 sys_read_folder(struct process *p, i64 fd, u64 info_u)
{
    struct open_file *of = get_file(p, fd);
    if (!of || (of->kind != FD_FOLDER && of->kind != FD_OWNED))
        return GS_ERR_BAD_FILE;
    if (!user_range_ok(p, info_u, sizeof(struct gs_file_info), true))
        return GS_ERR_BAD_ADDRESS;

    struct gsfs *fs = files_lock();
    struct gsfs_node item;
    struct gs_file_info info;
    int r;
    if (of->kind == FD_OWNED) {
        r = gsfs_held_next(fs, GSFS_IX_OWNER, of->held, of->cursor, of->pos == 0, &item);
        r = r == GS_OK ? 1 : r == GS_ERR_NOT_FOUND ? 0 : r;
        if (r == 1) {
            of->pos = 1;
            of->node = item;           /* gs_info_open: where this one is */
        }
    } else if ((r = refresh(fs, of)) == GS_OK) {
        r = gsfs_folder_next(fs, &of->node, &of->pos, &item);
    }
    if (r == 1)
        fill_info(fs, &item, &info);
    files_unlock();
    if (r == 1 && copy_to_user(p, info_u, &info, sizeof(info)))
        return GS_ERR_BAD_ADDRESS;
    return r;
}

static i64 sys_info(struct process *p, u64 path_u, u64 info_u, bool follow)
{
    char path[PATH_LEN];
    int err = user_path_mode(p, path_u, path, follow);
    if (err)
        return err;
    if (!user_range_ok(p, info_u, sizeof(struct gs_file_info), true))
        return GS_ERR_BAD_ADDRESS;

    struct gsfs *fs = files_lock();
    struct gsfs_node n;
    struct gs_file_info info;
    err = checked_lookup(p, fs, path, 0, &n);
    if (!err)
        fill_info(fs, &n, &info);
    files_unlock();
    if (!err)
        err = copy_to_user(p, info_u, &info, sizeof(info));
    return err;
}

_Static_assert(PATH_LEN == GS_PATH_MAX, "path size");

/* Where an open file is now (GS_INFO_OPEN_FILE): found again by its id,
 * with the same checks as a path, so a move since it was opened is
 * followed. The open file remembers where it was found. */
static i64 sys_info_open(struct process *p, u64 fd, u64 info_u, u64 path_u)
{
    struct open_file *of = get_file(p, (int)fd);
    if (!of || (of->kind != FD_FILE && of->kind != FD_FOLDER && of->kind != FD_OWNED))
        return GS_ERR_BAD_FILE;
    if (!user_range_ok(p, info_u, sizeof(struct gs_file_info), true) ||
        (path_u && !user_range_ok(p, path_u, GS_PATH_MAX, true)))
        return GS_ERR_BAD_ADDRESS;
    if (!gs_id_set((const gs_id *)of->node.e.id))
        return GS_ERR_NOT_FOUND;         /* a new file, not saved yet */

    struct gsfs *fs = files_lock();
    struct gsfs_node n;
    struct gs_file_info info;
    char path[PATH_LEN];
    int err = checked_find_id(p, fs, of->node.e.id, 0, &n, path);
    if (!err) {
        of->node = n;
        strlcpy(of->path, path, PATH_LEN);
        fill_info(fs, &n, &info);
    }
    files_unlock();
    if (!err)
        err = copy_to_user(p, info_u, &info, sizeof(info));
    if (!err && path_u)
        err = copy_to_user(p, path_u, path, strlen(path) + 1);
    return err;
}

/* A type code: 1 to 5 capital letters and digits. A folder's is DIR or
 * APP (a package); a file's never is. The same rule for making an item
 * and for changing its type. */
static bool type_ok(const char *type, bool folder)
{
    usize len = strlen(type);
    if (len == 0 || len > 5)
        return false;
    for (usize i = 0; i < len; i++)
        if (!((type[i] >= 'A' && type[i] <= 'Z') || (type[i] >= '0' && type[i] <= '9')))
            return false;
    bool folder_type = !memcmp(type, "DIR", 4) || !memcmp(type, "APP", 4);
    return folder == folder_type;
}

static i64 sys_create(struct process *p, u64 path_u, u64 type_u, u64 is_folder)
{
    char path[PATH_LEN], type[8] = "";
    int err = user_path_mode(p, path_u, path, false);
    if (err)
        return err;
    if (type_u && (err = copy_string_in(p, type, type_u, sizeof(type))))
        return err;
    if (!type[0])
        strlcpy(type, is_folder ? "DIR" : "TXT", sizeof(type));
    if (!type_ok(type, is_folder))
        return GS_ERR_BAD_NAME;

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

static i64 sys_jumplink(struct process *p, u64 target_u, u64 link_u)
{
    char raw[PATH_LEN], target[PATH_LEN], link[PATH_LEN];
    int err = copy_string_in(p, raw, target_u, sizeof(raw));
    if (!err && !raw[0])
        err = GS_ERR_BAD_NAME;
    if (!err)
        err = path_resolve(p, raw, target);
    if (!err)
        err = user_path_mode(p, link_u, link, false);
    if (err)
        return err;
    struct gsfs *fs = files_lock();
    struct gsfs_node parent, node;
    err = checked_parent(p, fs, link, GS_PERM_CREATE, &parent);
    if (!err)
        err = gsfs_create(fs, &parent, last_part(link), "JUMP", GS_FLAG_JUMPLINK, &node);
    if (!err) {
        make_mine(p, fs, &node);
        err = gsfs_write_all(fs, &node, GSFS_DATA, target, strlen(target));
        if (!err) {
            /* A link that leads back to itself is never any use: refuse it
             * now, not the first time someone opens it. A missing target
             * is fine (it may come later). */
            char follow[PATH_LEN];
            strlcpy(follow, link, sizeof(follow));
            if (expand_links(p, fs, follow, true) == GS_ERR_LINK_LOOP)
                err = GS_ERR_LINK_LOOP;
        }
        if (err)
            gsfs_delete(fs, &node);
    }
    files_unlock();
    return err;
}

static i64 sys_readlink(struct process *p, u64 link_u, u64 buf, u64 size)
{
    char link[PATH_LEN], target[PATH_LEN];
    int err = user_path_mode(p, link_u, link, false);
    if (err)
        return err;
    struct gsfs *fs = files_lock();
    struct gsfs_node node;
    err = checked_lookup(p, fs, link, GS_PERM_READ, &node);
    if (!err) {
        u64 n = node.e.data.size;
        if (!(node.e.flags & GS_FLAG_JUMPLINK))
            err = GS_ERR_BAD_CALL;
        else if (n >= sizeof(target) || n >= size)
            err = GS_ERR_TOO_BIG;
        else if (gsfs_read(fs, &node, GSFS_DATA, 0, target, n) != (i64)n)
            err = GS_ERR_IO;
        else {
            target[n] = 0;
            err = copy_to_user(p, buf, target, n + 1);
        }
    }
    files_unlock();
    return err;
}

static i64 sys_delete(struct process *p, u64 path_u)
{
    char path[PATH_LEN];
    int err = user_path_mode(p, path_u, path, false);
    if (err)
        return err;
    struct gsfs *fs = files_lock();
    struct gsfs_node folder, n;
    if (!(err = checked_parent(p, fs, path, 0, &folder)) &&
        !(err = gsfs_find(fs, &folder, last_part(path), strlen(last_part(path)), &n)))
        err = !may(p, &n.e, GS_PERM_DELETE) ? GS_ERR_DENIED
            : claim_busy(&n.e) ? GS_ERR_BUSY : gsfs_delete(fs, &n);
    files_unlock();
    return err;
}

/* In path mode an existing destination folder can mean move into it.
 * In rename-only mode the destination is a name in the original folder. */
static i64 sys_rename(struct process *p, u64 old_u, u64 new_u, u64 mode)
{
    if (mode != 0 && mode != GS_RENAME_IN_FOLDER)
        return GS_ERR_BAD_CALL;
    bool in_folder = mode == GS_RENAME_IN_FOLDER;
    char from[PATH_LEN], to[PATH_LEN];
    int err = user_path_mode(p, old_u, from, false);
    if (err)
        return err;
    err = in_folder ? copy_string_in(p, to, new_u, sizeof(to)) : user_path_mode(p, new_u, to, false);
    if (err)
        return err;

    usize flen = strlen(from);
    const char *from_name = last_part(from);

    /* Drive 0 itself ("/Main Drive"): renamed in place, by an admin or
     * the system. Booting never depends on its name (the loader reads
     * block 1), so it can be anything a name may be. Every path the
     * kernel keeps follows the new name (process_drive_renamed). */
    usize vlen = strlen(files_volume_name());
    if (from_name == from + 1 && strlen(from_name) == vlen &&
        memcmp(from_name, files_volume_name(), vlen) == 0) {
        if (!in_folder)
            return GS_ERR_BAD_NAME;          /* drive 0 can't be moved */
        if (!is_admin(p))
            return GS_ERR_DENIED;
        for (const char *c = to; *c; c++)
            if (*c == '/')
                return GS_ERR_BAD_NAME;
        struct gsfs *fs = files_lock();
        bool same = strlen(to) == vlen && memcmp(to, from_name, vlen) == 0;
        if (!same && !(err = gsfs_rename_volume(fs, to)))
            process_drive_renamed(from, gsfs_volume_name(fs));
        files_unlock();
        return err;
    }

    if (in_folder && (usize)(from_name - from) + strlen(to) >= sizeof(from))
        return GS_ERR_BAD_NAME;
    if (!in_folder && memcmp(to, from, flen) == 0 && to[flen] == '/')
        return GS_ERR_BAD_NAME;            /* can't move a folder into itself */

    struct gsfs *fs = files_lock();
    struct gsfs_node from_folder, item, dest;
    const char *name;
    if ((err = checked_parent(p, fs, from, 0, &from_folder)) ||
        (err = gsfs_find(fs, &from_folder, from_name, strlen(from_name), &item)))
        goto out;
    if (in_folder) {
        dest = from_folder;
        name = to;
    } else if (checked_lookup(p, fs, to, 0, &dest) == GS_OK && (dest.e.flags & GSFS_F_FOLDER) &&
        strlen(to) != flen) {
        name = from_name;                    /* into a folder, keeping its name */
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
    if ((err = claim_busy(&item.e)))        /* another program has claimed it */
        goto out;
    err = gsfs_move(fs, &item, &dest, name);
out:
    files_unlock();
    return err;
}

/* Locking, owners and permissions: only the owner (or an admin). */
static int owned_item(struct process *p, struct gsfs *fs, const char *path, struct gsfs_node *n)
{
    int err = checked_lookup(p, fs, path, 0, n);
    if (!err && !is_admin(p) && !gs_id_same(&n->e.owner, &p->uid))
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

/* Changes a file's type. Needs U (update) on the file, like changing
 * its contents. Folders keep DIR or APP, and locked files can't change.
 * Which types make sense for a file (its header, System/File Types) is
 * policy, checked by the filetype command, not here. */
static i64 sys_set_type(struct process *p, u64 path_u, u64 type_u)
{
    char path[PATH_LEN], type[8] = "";
    int err = user_path(p, path_u, path);
    if (err)
        return err;
    if ((err = copy_string_in(p, type, type_u, sizeof(type))))
        return err;
    if (!type_ok(type, false))
        return GS_ERR_BAD_NAME;          /* folders keep DIR or APP */
    struct gsfs *fs = files_lock();
    struct gsfs_node n;
    if (!(err = checked_lookup(p, fs, path, GS_PERM_UPDATE, &n))) {
        if (n.e.flags & GSFS_F_FOLDER)
            err = GS_ERR_IS_FOLDER;
        else if (n.e.flags & GSFS_F_LOCKED)
            err = GS_ERR_LOCKED;
        else
            err = gsfs_set_type(fs, &n, type);
    }
    files_unlock();
    return err;
}

/* Hidden (the GS/OS invisible flag): catalog and the file dialogs leave
 * it out. Its own attribute, apart from the lock. Needs U, like the
 * file's type; works on folders and locked files too. */
static i64 sys_set_hidden(struct process *p, u64 path_u, u64 hidden)
{
    char path[PATH_LEN];
    int err = user_path(p, path_u, path);
    if (err)
        return err;
    struct gsfs *fs = files_lock();
    struct gsfs_node n;
    if (!(err = checked_lookup(p, fs, path, GS_PERM_UPDATE, &n)))
        err = hidden ? gsfs_set_flags(fs, &n, GSFS_F_INVISIBLE, 0)
                     : gsfs_set_flags(fs, &n, 0, GSFS_F_INVISIBLE);
    files_unlock();
    return err;
}

static i64 sys_set_owner(struct process *p, u64 path_u, u64 owner_u, u64 group_u)
{
    char path[PATH_LEN];
    if (!is_admin(p))
        return GS_ERR_DENIED;
    int err = user_path(p, path_u, path);
    if (err)
        return err;
    gs_id owner, group;
    if (copy_from_user(p, &owner, owner_u, sizeof(owner)) ||
        copy_from_user(p, &group, group_u, sizeof(group)))
        return GS_ERR_BAD_ADDRESS;
    if (!gs_id_set(&owner) || !gs_id_set(&group))
        return GS_ERR_BAD_CALL;            /* everything has an owner and a group */
    struct gsfs *fs = files_lock();
    struct gsfs_node n;
    if (!(err = gsfs_lookup(fs, path, &n))) {
        n.e.owner = owner;
        n.e.group = group;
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
    return copy_to_user(p, buf, s, n);
}

/* ---- Programs and tasks ---- */

static i64 sys_spawn(struct process *p, u64 path_u, u64 argc, u64 argv_u, u64 who_u, u64 flags)
{
    char path[PATH_LEN];
    struct gs_identity who;
    int err = user_path(p, path_u, path);
    if (err)
        return err;
    if (argc > 32)
        return GS_ERR_TOO_MANY;
    u64 arg_ptrs[32];
    if (argc && copy_from_user(p, arg_ptrs, argv_u, argc * 8))
        return GS_ERR_BAD_ADDRESS;
    if (who_u) {
        /* Starting a program as someone else: only the system (login). */
        if (!is_system(p))
            return GS_ERR_DENIED;
        if (copy_from_user(p, &who, who_u, sizeof(who)))
            return GS_ERR_BAD_ADDRESS;
        if (!gs_id_set(&who.uid) || !gs_id_set(&who.group))
            return GS_ERR_BAD_CALL;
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
        if ((err = copy_string_in(p, store + used, arg_ptrs[i], PAGE_SIZE - used)))
            goto out;
        argv[i] = store + used;
        used += strlen(store + used) + 1;
    }
    err = process_spawn_as(p, path, (int)argc, argv, who_u ? &who : NULL, (int)flags);
out:
    page_free(store, 1);
    return err;
}

static i64 sys_get_user(struct process *p, u64 info_u)
{
    struct gs_user_info u;
    memset(&u, 0, sizeof(u));
    u.uid = p->uid;
    u.group = p->gid;
    u.real_uid = p->real_uid;
    u.who = process_who(p);
    u.real_who = p->admin_on ? GS_WHO_ADMIN : 0;
    u.task = task_current()->id;
    u.colour = p->colour;
    strlcpy(u.name, p->user_name, sizeof(u.name));
    strlcpy(u.home, p->home, sizeof(u.home));
    return copy_to_user(p, info_u, &u, sizeof(u));
}

/* Admins see every task; everyone else sees their own programs and the
 * system's (the kernel's tasks, the window server, the Music Store):
 * seeing them isn't stopping them, which gs_stop still checks. */
static i64 sys_tasks(struct process *p, u64 info_u, u64 max, u64 swap_u)
{
    struct task list[MAX_TASKS];
    struct gs_task_info items[MAX_TASKS];
    u64 swapped[MAX_TASKS];
    if (max > MAX_TASKS)
        max = MAX_TASKS;
    if (!user_range_ok(p, info_u, max * sizeof(struct gs_task_info), true))
        return GS_ERR_BAD_ADDRESS;
    if (swap_u && !user_range_ok(p, swap_u, max * sizeof(swapped[0]), true))
        return GS_ERR_BAD_ADDRESS;
    /* Keep the process records alive while taking the snapshot. Copying
     * it to the caller can fault on a lazy or swapped buffer. */
    u64 irq = irq_save();
    int n = task_list(list, MAX_TASKS);
    int shown = 0;
    for (int i = 0; i < n && (u64)shown < max; i++) {
        struct process *tp = list[i].proc;
        if (!is_admin(p) && tp && !gs_id_same(&tp->real_uid, &p->real_uid) &&
            !is_system_id(&tp->real_uid))
            continue;
        struct gs_task_info t;
        memset(&t, 0, sizeof(t));
        t.id = list[i].id;
        t.uid = tp ? tp->real_uid : *files_builtin(GS_ID_SYSTEM);
        t.runs_as = tp ? tp->uid : *files_builtin(GS_ID_SYSTEM);
        /* About the person who started it: "admin" only with admin on. */
        if (!tp || is_system_id(&t.uid))
            t.who = GS_WHO_SYSTEM | GS_WHO_ADMIN;
        else
            t.who = process_who(tp) & ~(GS_WHO_SYSTEM | (tp->admin_on ? 0 : GS_WHO_ADMIN));
        strlcpy(t.name, list[i].name, sizeof(t.name));
        strlcpy(t.state, task_state_name(list[i].state), sizeof(t.state));
        t.ticks = list[i].ticks;
        t.is_program = tp != NULL;
        t.console = tp ? tp->console : 0;
        u64 pages = tp ? mmu_swapped_pages(tp->space) : 0;
        if (tp) {
            memcpy(t.app, tp->app_id, sizeof(t.app));
            t.memory = (tp->base_pages + tp->block_pages - pages) * PAGE_SIZE;
            t.gpu_us = tp->gpu_us;
            t.starter = tp->starter;
        }
        swapped[shown] = pages * PAGE_SIZE;
        items[shown++] = t;
    }
    irq_restore(irq);
    if (shown && copy_to_user(p, info_u, items, (u64)shown * sizeof(items[0])))
        return GS_ERR_BAD_ADDRESS;
    if (shown && swap_u && copy_to_user(p, swap_u, swapped, (u64)shown * sizeof(swapped[0])))
        return GS_ERR_BAD_ADDRESS;
    return shown;
}

static i64 sys_swap_area(struct process *p, u64 mib)
{
    if (mib && !is_admin(p))
        return GS_ERR_DENIED;
    if (!files_mounted())
        return GS_ERR_NOT_FOUND;

    const u64 blocks_per_mib = (1UL << 20) / GSFS_BLOCK_SIZE;
    struct gsfs *fs = files_lock();
    int err = GS_OK;
    if (mib && !fs->sb.swap_blocks) {
        if (mib > fs->sb.total_blocks / blocks_per_mib)
            err = GS_ERR_NO_SPACE;
        else
            err = gsfs_swap_area(fs, mib * blocks_per_mib);
    }
    i64 configured = fs->sb.swap_blocks / blocks_per_mib;
    files_unlock();
    return err ? err : configured;
}

static i64 sys_volume(struct process *p, u64 info_u)
{
    struct gs_volume_info v;
    memset(&v, 0, sizeof(v));
    struct gsfs *fs = files_lock();
    strlcpy(v.name, gsfs_volume_name(fs), sizeof(v.name));
    v.total_bytes = gsfs_total_bytes(fs);
    v.free_bytes = gsfs_free_bytes(fs);
    v.builtin = *gsfs_builtin(fs);
    files_unlock();
    return copy_to_user(p, info_u, &v, sizeof(v));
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
/* Random bytes: SHA-256 over a pool stirred with the counters and clock
 * each time. Used by GS_CALL_RANDOM and for new file ids. */
static u8 pool[32];
static bool seeded;

bool random_seed(void)
{
    seeded = hal_entropy_seed(pool);
    return seeded;
}

void random_fill(void *out, usize len)
{
    static u64 calls;
    static struct lock random_lock;
    lock_take(&random_lock);
    for (usize done = 0; done < len; done += 32) {
        struct sha256 s;
        u64 mix[4] = { read_sysreg(cntvct_el0), timer_ticks(), hal_rtc_seconds(), ++calls };
        sha256_start(&s);
        sha256_add(&s, pool, sizeof(pool));
        sha256_add(&s, mix, sizeof(mix));
        sha256_finish(&s, pool);
        u8 piece[32];
        sha256(pool, sizeof(pool), piece);
        memcpy((u8 *)out + done, piece, len - done < 32 ? len - done : 32);
    }
    lock_give(&random_lock);
}

static i64 sys_random(struct process *p, u64 buf, u64 len)
{
    if (len > 4096 || !user_range_ok(p, buf, len, true))
        return GS_ERR_BAD_ADDRESS;
    u8 out[32];
    for (u64 done = 0; done < len; done += 32) {
        u64 n = len - done < 32 ? len - done : 32;
        random_fill(out, n);
        if (copy_to_user(p, buf + done, out, n))
            return GS_ERR_BAD_ADDRESS;
    }
    return GS_OK;
}

/* ---- The dispatcher ---- */

/* Bells: wait for any of yours, or ring another program's. */
static i64 bell_call(struct process *p, u64 op, u64 a1, u64 a2)
{
    if (op == GS_BELL_WAIT)
        return (i64)task_bell_wait((u32)a1, a2);
    if (op == GS_BELL_ON_END) {
        if ((i64)a2 < -1 || (i64)a2 > 31)
            return GS_ERR_BAD_CALL;
        return task_watch(task_current()->id, (int)a1, (i64)a2 < 0 ? 0 : GS_BELL(a2));
    }
    if (op != GS_BELL_RING)
        return GS_ERR_BAD_CALL;
    u64 flags = irq_save();
    struct task *t = task_find((int)a1);
    bool ok = t && t->proc && t->state != TASK_DONE &&
              (is_system(p) || gs_id_same(&t->proc->uid, &p->uid));
    bool found = t && t->proc && t->state != TASK_DONE;
    irq_restore(flags);
    if (!found)
        return GS_ERR_NO_TASK;
    if (!ok)
        return GS_ERR_DENIED;
    task_ring((int)a1, (u32)a2);
    return GS_OK;
}

static i64 sys_exchange(struct process *p, u64 op, u64 address, u64 len)
{
    static int owner;
    static int allowed;              /* a task an admin let in (GS_EXCHANGE_ALLOW) */
    int task = task_current()->id;
    if (op == GS_EXCHANGE_ALLOW) {
        if (!is_admin(p))
            return GS_ERR_DENIED;
        if (!task_alive((int)address))
            return GS_ERR_NO_TASK;
        allowed = (int)address;
        return GS_OK;
    }
    /* Admins with admin on, or the one task an admin let in, while it
     * lives (task ids are never used again). */
    if (!is_admin(p) && !(allowed && task == allowed && task_alive(allowed)))
        return GS_ERR_DENIED;
    if (op == GS_EXCHANGE_OPEN) {
        u64 flags = irq_save();
        int err = GS_OK;
        if (owner && owner != task && task_alive(owner))
            err = GS_ERR_BUSY;
        else if (!hal_exchange_init())
            err = GS_ERR_NOT_FOUND;
        else
            owner = task;
        irq_restore(flags);
        return err;
    }
    if (owner != task)
        return GS_ERR_DENIED;

    if (op == GS_EXCHANGE_CLOSE) {
        owner = 0;
        return GS_OK;
    }

    u8 bytes[256];
    if (len > sizeof(bytes))
        len = sizeof(bytes);
    u64 done = 0;
    if (op == GS_EXCHANGE_WRITE) {
        if (copy_from_user(p, bytes, address, len))
            return GS_ERR_BAD_ADDRESS;
        while (done < len && hal_exchange_putc(bytes[done]))
            done++;
    } else if (op == GS_EXCHANGE_READ) {
        if (!user_range_ok(p, address, len, true))
            return GS_ERR_BAD_ADDRESS;
        while (done < len) {
            int byte = hal_exchange_getc();
            if (byte < 0)
                break;
            bytes[done++] = (u8)byte;
        }
        if (done && copy_to_user(p, address, bytes, done))
            return GS_ERR_BAD_ADDRESS;
    } else {
        return GS_ERR_BAD_CALL;
    }
    return (i64)done;
}

struct frame *program_give_up(struct frame *f);   /* exceptions.c */

struct frame *syscall_dispatch(struct frame *f)
{
    struct process *p = task_current()->proc;
    u64 n = f->x[8], a0 = f->x[0], a1 = f->x[1], a2 = f->x[2], a3 = f->x[3];
    i64 r;

    if (n == GS_CALL_EXIT)
        return process_exit(f, (int)a0);
    if (n == GS_CALL_GIVE_UP)
        return program_give_up(f);    /* with interrupts off, as a crash is */

    irq_enable();     /* calls can take a while: let other tasks run */
    switch (n) {
    case GS_CALL_WRITE: {
        struct open_file *of = get_file(p, (i64)a0);
        if (!of)
            r = GS_ERR_BAD_FILE;
        else if (!user_range_ok(p, a1, a2, false))
            r = GS_ERR_BAD_ADDRESS;
        else if (of->kind != FD_CONSOLE)
            r = file_write(p, of, a1, a2);
        else {
            /* To the screen a piece at a time, via a kernel copy. */
            u8 chunk[CONSOLE_CHUNK];
            r = (i64)a2;
            for (u64 done = 0; done < a2;) {
                u64 n = a2 - done > sizeof(chunk) ? sizeof(chunk) : a2 - done;
                i64 w = copy_from_user(p, chunk, a1 + done, n);
                if (!w)
                    w = console_write(chunk, n);
                if (w < 0) {
                    r = w;
                    break;
                }
                done += n;
            }
        }
        break;
    }
    case GS_CALL_READ: {
        struct open_file *of = get_file(p, (i64)a0);
        if (!of)
            r = GS_ERR_BAD_FILE;
        else if (!user_range_ok(p, a1, a2, true))
            r = GS_ERR_BAD_ADDRESS;
        else if (of->kind != FD_CONSOLE)
            r = file_read(p, of, a1, a2);
        else {
            /* Keys come a piece at a time: a short read is normal. */
            u8 chunk[CONSOLE_CHUNK];
            r = console_read(chunk, a2 > sizeof(chunk) ? sizeof(chunk) : a2);
            if (r > 0 && copy_to_user(p, a1, chunk, (u64)r))
                r = GS_ERR_BAD_ADDRESS;
        }
        break;
    }
    case GS_CALL_EXCHANGE:    r = sys_exchange(p, a0, a1, a2); break;
    case GS_CALL_OPEN:        r = sys_open(p, a0, a1, a2); break;
    case GS_CALL_CLOSE:       r = file_close(p, (int)a0); break;
    case GS_CALL_INFO:        r = (a2 & GS_INFO_OPEN_FILE) ? sys_info_open(p, a0, a1, a3)
                                                           : sys_info(p, a0, a1, true); break;
    case GS_CALL_REAL_PATH: {
        char path[PATH_LEN];
        r = user_path(p, a0, path);
        if (!r)
            r = copy_out_string(p, a1, a2, path);
        break;
    }
    case GS_CALL_ENTRY_INFO:  r = sys_info(p, a0, a1, false); break;
    case GS_CALL_JUMPLINK:    r = sys_jumplink(p, a0, a1); break;
    case GS_CALL_READLINK:    r = sys_readlink(p, a0, a1, a2); break;
    case GS_CALL_READ_FOLDER: r = sys_read_folder(p, (i64)a0, a1); break;
    case GS_CALL_CREATE:      r = sys_create(p, a0, a1, a2); break;
    case GS_CALL_DELETE:      r = sys_delete(p, a0); break;
    case GS_CALL_RENAME:      r = sys_rename(p, a0, a1, a2); break;
    case GS_CALL_SET_LOCK:    r = sys_set_lock(p, a0, a1); break;
    case GS_CALL_SET_PREFIX:  r = sys_set_prefix(p, a0); break;
    case GS_CALL_GET_PREFIX:  r = copy_out_string(p, a0, a1, p->prefix); break;
    case GS_CALL_GET_HOME:    r = copy_out_string(p, a0, a1, p->home); break;
    case GS_CALL_SPAWN:
        r = a3 & ~(u64)(GS_SPAWN_DESKTOP | GS_SPAWN_KEEP_OUTPUT) ? GS_ERR_BAD_CALL : sys_spawn(p, a0, a1, a2, 0, a3);
        break;
    case GS_CALL_SPAWN_AS:    r = sys_spawn(p, a0, a1, a2, a3 ? a3 : (u64)-1, 0); break;
    case GS_CALL_WAIT:        r = process_wait((int)a0); break;
    case GS_CALL_SLEEP:       task_sleep(a0); r = GS_OK; break;
    case GS_CALL_TIME:        r = (i64)hal_rtc_seconds(); break;
    case GS_CALL_UPTIME:      r = (i64)timer_ms(); break;
    case GS_CALL_TASKS:       r = sys_tasks(p, a0, a1, 0); break;
    case GS_CALL_TASKS_SWAP:  r = sys_tasks(p, a0, a1, a2); break;
    case GS_CALL_SWAP_INFO: {
        struct gs_swap_info info;
        swap_info(&info);
        r = copy_to_user(p, a0, &info, sizeof(info));
        break;
    }
    case GS_CALL_SWAP_AREA:   r = sys_swap_area(p, a0); break;
    case GS_CALL_VOLUME:      r = sys_volume(p, a0); break;
    case GS_CALL_DEFRAG_FILE: r = sys_defrag_file(p, a0); break;
    case GS_CALL_COMPACT:     r = sys_compact(p, a0); break;
    case GS_CALL_GET_USER:    r = sys_get_user(p, a0); break;
    case GS_CALL_SET_OWNER:   r = sys_set_owner(p, a0, a1, a2); break;
    case GS_CALL_SET_ACCESS:  r = sys_set_access(p, a0, a1); break;
    case GS_CALL_SET_TYPE:    r = sys_set_type(p, a0, a1); break;
    case GS_CALL_SET_HIDDEN:  r = sys_set_hidden(p, a0, a1); break;
    case GS_CALL_STOP:        r = process_stop(p, (int)a0); break;
    case GS_CALL_QUIT:        r = process_quit(p, a0, a1); break;
    case GS_CALL_CLAIM: {
        char path[PATH_LEN];
        r = user_path(p, a0, path);
        if (!r)
            r = claim_call(p, path, a1);
        break;
    }
    case GS_CALL_SECURE_RANDOM: r = seeded ? sys_random(p, a0, a1) : GS_ERR_IO; break;
    case GS_CALL_RANDOM:      r = sys_random(p, a0, a1); break;
    case GS_CALL_CONSOLE:     r = console_call(p, a0, a1, a2); break;
    case GS_CALL_SCREEN:      r = screen_call(p, a0, a1); break;
    case GS_CALL_LETTERBOX:   r = letterbox_call(p, a0, a1, a2, a3); break;
    case GS_CALL_SOUND:       r = sound_call(p, a0, a1); break;
    case GS_CALL_INPUT:       r = input_call(p, a0, a1, a2, a3); break;
    case GS_CALL_BELL:        r = bell_call(p, a0, a1, a2); break;
    case GS_CALL_SHARE:       r = share_call(p, a0, a1, a2, a3); break;
    case GS_CALL_GPU:         r = gpu_call(p, a0, a1, a2, a3); break;
    case GS_CALL_LOG:         r = log_call(p, a0, a1, a2, a3); break;
    case GS_CALL_NET:         r = net_call(p, a0, a1, a2); break;
    case GS_CALL_WAIT_HOTKEY: r = console_wait_hotkey(); break;
    case GS_CALL_READ_KEY:    r = console_read_key(a0); break;
    case GS_CALL_NEW_MEMORY:  r = memory_new(p, a0); break;
    case GS_CALL_FREE_MEMORY: r = memory_free(p, a0); break;
    case GS_CALL_SYSTEM:
    {
        struct gs_system_info si;
        struct task list[MAX_TASKS];
        memset(&si, 0, sizeof(si));
        si.memory_total = (u64)pmm_total_pages() * PAGE_SIZE;
        si.memory_free = (u64)pmm_free_pages() * PAGE_SIZE;
        si.ticks = timer_ticks();
        si.idle_ticks = sched_idle_ticks();
        si.task_count = (u32)task_list(list, MAX_TASKS);
        r = copy_to_user(p, a0, &si, sizeof(si));
        break;
    }
    case GS_CALL_POWER:
        /* Only the system itself (login, at the computer) or a program
         * whose package gives it "rights = power" (see process.c). */
        if (!is_system_id(&p->real_uid) && !(p->rights & RIGHT_POWER)) {
            r = GS_ERR_DENIED;
            break;
        }
        if (a0 == GS_POWER_CHECK) {
            r = GS_OK;
            break;
        }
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
        return process_abandon(f, -2);

    f->x[0] = (u64)r;
    return f;
}
