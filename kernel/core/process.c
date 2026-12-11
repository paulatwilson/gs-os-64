/* GS/OS 64 programs: loading, paths, exit and wait. */

#include "process.h"
#include "screen.h"
#include "gpu.h"
#include "input.h"
#include "net.h"
#include "letterbox.h"
#include "share.h"
#include "gs_api.h"
#include "files.h"
#include "kernel.h"
#include "mmu.h"
#include "pmm.h"
#include "sched.h"
#include "arch.h"
#include "console.h"
#include "timer.h"
#include "gs_run_ids.h"
#include "swap.h"

#define PROCESS_PAGES ((sizeof(struct process) + PAGE_SIZE - 1) / PAGE_SIZE)
#define PROGRAM_MAX   (16UL * 1024 * 1024)
#define MAX_ARGS      32

static char volume_root[GSFS_NAME_MAX + 2];    /* "/Main Drive" */

#define MAX_EXITS 32
static struct { int id; int code; bool used; } exits[MAX_EXITS];
static int next_exit;

void process_init(const char *volume_name)
{
    volume_root[0] = '/';
    strlcpy(volume_root + 1, volume_name, sizeof(volume_root) - 1);
}

/* ---- Renaming drive 0 ---- */

static char renamed_from[GSFS_NAME_MAX + 2];

/* "/Old/x" becomes "/New/x"; anything else is left alone. */
static void follow(char *path, usize size)
{
    usize n = strlen(renamed_from);
    if (memcmp(path, renamed_from, n) != 0 || (path[n] != '/' && path[n] != '\0'))
        return;
    char was[PATH_LEN];
    strlcpy(was, path + n, sizeof(was));
    if (strlen(volume_root) + strlen(was) >= size)
        return;                              /* too long now: it can only fail later */
    usize r = strlen(volume_root);
    memcpy(path, volume_root, r);
    strlcpy(path + r, was, size - r);
}

static void follow_process(struct process *p)
{
    follow(p->prefix, sizeof(p->prefix));
    follow(p->home, sizeof(p->home));
    for (int i = 0; i < MAX_FILES; i++)
        if (p->files[i].kind == FD_FILE || p->files[i].kind == FD_FOLDER)
            follow(p->files[i].path, sizeof(p->files[i].path));
}

void process_drive_renamed(const char *old_root, const char *new_name)
{
    strlcpy(renamed_from, old_root, sizeof(renamed_from));
    process_init(new_name);
    sched_each_process(follow_process);
}

/* ---- Paths ---- */

static bool starts_with_name(const char *s, const char *name)
{
    usize n = strlen(name);
    return memcmp(s, name, n) == 0 && (s[n] == '/' || s[n] == '\0');
}

/* Joins and tidies a path: handles "Home", "." and "..". */
int path_resolve(struct process *p, const char *in, char *out)
{
    char joined[PATH_LEN * 2];
    usize n = 0;

    if (in[0] == '/') {
        joined[0] = '\0';
    } else if (starts_with_name(in, "Home")) {
        strlcpy(joined, p ? p->home : volume_root, sizeof(joined));
        in += 4;
    } else {
        strlcpy(joined, p ? p->prefix : volume_root, sizeof(joined));
    }
    n = strlen(joined);
    if (n + strlen(in) + 2 >= sizeof(joined))
        return GS_ERR_BAD_NAME;
    if (in[0] && in[0] != '/')
        joined[n++] = '/';
    strlcpy(joined + n, in, sizeof(joined) - n);

    /* Rebuild part by part. */
    usize o = 0;
    const char *s = joined;
    out[0] = '\0';
    while (*s) {
        while (*s == '/')
            s++;
        if (!*s)
            break;
        const char *e = s;
        while (*e && *e != '/')
            e++;
        usize len = (usize)(e - s);
        if (len == 1 && s[0] == '.') {
            /* stay */
        } else if (len == 2 && s[0] == '.' && s[1] == '.') {
            /* up one, but never above the volume itself */
            usize cut = o;
            while (cut > 0 && out[cut - 1] != '/')
                cut--;
            if (cut > 1)
                o = cut - 1;
            out[o] = '\0';
        } else {
            if (o + len + 2 >= PATH_LEN)
                return GS_ERR_BAD_NAME;
            out[o++] = '/';
            memcpy(out + o, s, len);
            o += len;
            out[o] = '\0';
        }
        s = e;
    }
    if (o == 0)
        strlcpy(out, volume_root, PATH_LEN);
    return GS_OK;
}

/* ---- Program memory ---- */

bool user_range_ok(struct process *p, u64 addr, u64 len, bool write)
{
    if (!p || addr < USER_BASE || addr + len < addr || addr + len > USER_END)
        return false;
    for (u64 page = addr & ~(PAGE_SIZE - 1); page < addr + len; page += PAGE_SIZE) {
        u64 irq = irq_save();
        u64 slot;
        u32 flags;
        bool valid = mmu_lookup(p->space, page, write) != 0;
        if (!valid) {
            if (mmu_lookup_swap(p->space, page, &slot, &flags))
                valid = !write || (flags & MAP_WRITE);
            else
                valid = memory_lazy_contains(p, page);
        }
        irq_restore(irq);
        if (!valid)
            return false;
    }
    return true;
}

/* The caller holds IRQs masked from translation through the page-sized
 * copy, so the reclaimer cannot take the physical page mid-copy. A caller
 * already running with IRQs off (such as a backtrace) cannot wait for I/O. */
static u64 user_page(struct process *p, u64 va, u32 access, u64 saved_irq)
{
    u64 pa = mmu_touch(p->space, va, access);
    if (!pa && !(saved_irq & DAIF_IRQ)) {
        enum swap_fault fault = swap_page_in(p->space, va, access);
        if (fault == SWAP_RESTORED ||
            (fault == SWAP_BAD_ACCESS && memory_fault_zero(p, va) == GS_OK))
            pa = mmu_touch(p->space, va, access);
    }
    return pa;
}

int copy_string_in(struct process *p, char *dst, u64 user_src, usize max)
{
    for (usize done = 0; done < max;) {
        u64 va = user_src + done;
        if (!p || va < user_src)
            return GS_ERR_BAD_ADDRESS;
        u64 irq = irq_save();
        const char *src = (const void *)user_page(p, va, 0, irq);
        if (!src) {
            irq_restore(irq);
            return GS_ERR_BAD_ADDRESS;
        }
        usize n = PAGE_SIZE - (va & (PAGE_SIZE - 1));
        if (n > max - done)
            n = max - done;
        usize i = 0;
        while (i < n && (dst[done + i] = src[i]))
            i++;
        __asm__ volatile("" ::: "memory");
        irq_restore(irq);
        if (i < n)
            return GS_OK;
        done += n;
    }
    return GS_ERR_BAD_NAME;
}

static int copy_user(struct process *p, u64 va, void *dst, const void *src, u64 len, bool write)
{
    if (!user_range_ok(p, va, len, write))
        return GS_ERR_BAD_ADDRESS;
    for (u64 done = 0; done < len;) {
        u64 at = va + done;
        u64 n = PAGE_SIZE - (at & (PAGE_SIZE - 1));
        if (n > len - done)
            n = len - done;
        u64 irq = irq_save();
        u64 pa = user_page(p, at, write ? MAP_WRITE : 0, irq);
        if (!pa) {
            irq_restore(irq);
            return GS_ERR_BAD_ADDRESS;
        }
        if (write)
            memcpy((void *)pa, (const u8 *)src + done, n);
        else
            memcpy((u8 *)dst + done, (const void *)pa, n);
        irq_restore(irq);
        done += n;
    }
    return GS_OK;
}

int copy_from_user(struct process *p, void *dst, u64 user_src, u64 len)
{
    return copy_user(p, user_src, dst, NULL, len, false);
}

int copy_to_user(struct process *p, u64 user_dst, const void *src, u64 len)
{
    return copy_user(p, user_dst, NULL, src, len, true);
}

/* Write into another map (not the current one) via physical addresses. */
static int write_into(u64 *space, u64 va, const void *src, u64 len)
{
    const u8 *s = src;
    while (len) {
        u64 pa = mmu_lookup(space, va, false);
        if (!pa)
            return GS_ERR_BAD_ADDRESS;
        u64 chunk = PAGE_SIZE - (va & (PAGE_SIZE - 1));
        if (chunk > len)
            chunk = len;
        memcpy((void *)pa, s, chunk);
        va += chunk;
        s += chunk;
        len -= chunk;
    }
    return GS_OK;
}

/* ---- Loading programs ---- */

struct elf64_header {
    u8  ident[16];
    u16 type, machine;
    u32 version;
    u64 entry, phoff, shoff;
    u32 flags;
    u16 ehsize, phentsize, phnum, shentsize, shnum, shstrndx;
};

struct elf64_phdr {
    u32 type, flags;
    u64 offset, vaddr, paddr, filesz, memsz, align;
};

#define PT_LOAD 1
#define PF_X    1
#define PF_W    2

/* ---- Packages and who may run them ----
 *
 * An application package (APP) is a folder holding its program and a
 * hidden package.info, in the settings standard ("name = value", spaces
 * optional, any capitals, # for comments). The kernel reads its part:
 *
 *   binary      = shutdown        the program inside the package
 *   run groups  = admin           who may run it, besides its owner
 *   run people  = paul, sam         and anyone in its owner group
 *   rights      = power           powerful things the program may do
 *
 * With no run lines, anyone with X may run it. With either, only the
 * package's owner, its owner group, and the groups and people listed may:
 * not even an admin gets past it (though an admin can change the list).
 * Everything lives in the package, so deleting it leaves nothing behind.
 *
 * Rights are only given by a package the system owns (the package, its
 * package.info and its program), so a copy of the program elsewhere, or
 * someone's own package claiming "rights = power", gets none. */

#define INFO_VALUE_MAX 256

struct package_info {
    char binary[GSFS_NAME_MAX + 1];
    bool has_run_list;              /* a "run groups" or "run people" line */
    struct gs_run_ids run_groups;
    struct gs_run_ids run_people;
    u32 rights;
};

/* Who is asking to run something. */
struct runner {
    bool system;                    /* the system itself: may run anything */
    gs_id uid, gid;
};

/* If the line is "<key> = value", where its value starts. */
static const char *info_value(const char *line, const char *key)
{
    while (*line == ' ' || *line == '\t')
        line++;
    usize k = strlen(key);
    for (usize i = 0; i < k; i++)
        if ((line[i] | 0x20) != key[i])
            return NULL;
    const char *v = line + k;
    while (*v == ' ' || *v == '\t')
        v++;
    if (*v++ != '=')
        return NULL;
    while (*v == ' ' || *v == '\t')
        v++;
    return v;
}

/* If the line is "<key> = value", copy the value into out. */
static bool info_line(const char *line, const char *key, char *out, usize size)
{
    const char *v = info_value(line, key);
    if (!v)
        return false;
    usize len = strlen(v);
    while (len && (v[len - 1] == ' ' || v[len - 1] == '\t' || v[len - 1] == '\r'))
        len--;
    if (len >= size)
        return false;
    memcpy(out, v, len);
    out[len] = '\0';
    return true;
}

/* One line of package.info. The first of each setting wins, as when
 * programs read settings. False if a run list can't be read: then
 * nobody can tell who may run it, so it isn't run. */
static bool package_line(const char *line, struct package_info *info, bool seen[4])
{
    char v[INFO_VALUE_MAX];
    const char *list;
    if (!seen[0] && info_line(line, "binary", info->binary, sizeof(info->binary)) &&
        info->binary[0]) {
        seen[0] = true;
    } else if (!seen[1] && (list = info_value(line, "run groups"))) {
        seen[1] = info->has_run_list = true;
        return gs_run_ids_parse(list, &info->run_groups);
    } else if (!seen[2] && (list = info_value(line, "run people"))) {
        seen[2] = info->has_run_list = true;
        return gs_run_ids_parse(list, &info->run_people);
    } else if (!seen[3] && info_line(line, "rights", v, sizeof(v))) {
        seen[3] = true;
        /* Names separated by commas; ones this kernel doesn't know are skipped. */
        for (char *w = v; *w;) {
            while (*w == ',' || *w == ' ')
                w++;
            char *e = w;
            while (*e && *e != ',' && *e != ' ')
                e++;
            if (e - w == 5 && !memcmp(w, "power", 5))
                info->rights |= RIGHT_POWER;
            w = e;
        }
    }
    return true;
}

/* Reads a package's package.info, a piece at a time. A line too long to
 * be a setting, or a run list that can't be read, stops it being run. */
static int read_package_info(struct gsfs *fs, const char *path, struct gsfs_node *node,
                             struct package_info *info)
{
    char info_path[PATH_LEN], buf[256], line[GS_RUN_VALUE_SIZE + 32];
    usize plen = strlen(path);
    if (plen + 16 >= PATH_LEN)
        return GS_ERR_BAD_NAME;
    memcpy(info_path, path, plen);
    strlcpy(info_path + plen, "/package.info", PATH_LEN - plen);
    if (gsfs_lookup(fs, info_path, node))
        return GS_ERR_NOT_PROGRAM;

    memset(info, 0, sizeof(*info));
    bool seen[4] = { false, false, false, false };
    usize used = 0;
    u64 size = node->e.data.size;
    for (u64 off = 0; off < size;) {
        i64 got = gsfs_read(fs, node, GSFS_DATA, off, buf, sizeof(buf));
        if (got <= 0)
            return got < 0 ? (int)got : GS_ERR_NOT_PROGRAM;
        off += (u64)got;
        for (i64 i = 0; i < got; i++) {
            if (buf[i] != '\n') {
                if (!buf[i] || used == sizeof(line) - 1)
                    return GS_ERR_BAD_FORMAT;
                line[used++] = buf[i];
                continue;
            }
            line[used] = '\0';
            if (!package_line(line, info, seen))
                return GS_ERR_BAD_FORMAT;
            used = 0;
        }
    }
    line[used] = '\0';                     /* a last line with no newline */
    if (used && !package_line(line, info, seen))
        return GS_ERR_BAD_FORMAT;
    return seen[0] ? GS_OK : GS_ERR_NOT_PROGRAM;
}

static bool may_run_package(const struct runner *r, const struct gsfs_node *pkg,
                            const struct package_info *info)
{
    if (r->system || !info->has_run_list)
        return true;
    if (gs_id_same(&pkg->e.owner, &r->uid) || gs_id_same(&pkg->e.group, &r->gid))
        return true;
    return gs_run_ids_has(&info->run_groups, &r->gid) ||
           gs_run_ids_has(&info->run_people, &r->uid);
}

/* Is the folder holding `path` an application package? */
static bool inside_package(struct gsfs *fs, const char *path)
{
    char folder[PATH_LEN];
    strlcpy(folder, path, sizeof(folder));
    char *slash = NULL;
    for (char *c = folder; *c; c++)
        if (*c == '/')
            slash = c;
    if (!slash || slash == folder)
        return false;
    *slash = '\0';
    struct gsfs_node n;
    return gsfs_lookup(fs, folder, &n) == GSFS_OK && (n.e.flags & GSFS_F_FOLDER) &&
           memcmp(n.e.type, "APP", 4) == 0;
}

/* Find the program file: a BIN, or the binary named inside an APP, and
 * check `r` may run it. `rights` gets what its package lets it do, and
 * `app_id` which app it is: the APP folder's id, or a plain program's own
 * (Paul's choice, question 59: it stays the same if the app is renamed,
 * moved or its program replaced). */
static int find_program(struct process *parent, struct gsfs *fs, const char *path,
                        const struct runner *r, struct gsfs_node *prog, u32 *rights,
                        u8 app_id[16])
{
    *rights = 0;
    struct gsfs_node n;
    int err = checked_lookup(parent, fs, path, GS_PERM_READ | GS_PERM_RUN, &n);
    if (err)
        return err;
    /* Like Unix: with no run permission for anyone, it isn't run at all,
     * even by an admin. */
    if (!(n.e.permissions & GS_ACCESS(GS_PERM_RUN, GS_PERM_RUN, GS_PERM_RUN)))
        return GS_ERR_DENIED;

    /* BIN: a program you run. SYS: part of the system; programs may start
     * one, but the shell won't run it by name. */
    if ((memcmp(n.e.type, "BIN", 4) == 0 || memcmp(n.e.type, "SYS", 4) == 0) &&
        !(n.e.flags & GSFS_F_FOLDER)) {
        /* A program inside a package only runs through its package, so
         * the package's run list can't be stepped round. */
        if (!r->system && inside_package(fs, path))
            return GS_ERR_DENIED;
        *prog = n;
        memcpy(app_id, n.e.id, 16);
        return GS_OK;
    }
    if (memcmp(n.e.type, "APP", 4) != 0 || !(n.e.flags & GSFS_F_FOLDER))
        return GS_ERR_NOT_PROGRAM;

    /* An application package: its hidden package.info names the binary
     * and says who may run it. */
    struct package_info info;
    struct gsfs_node info_node;
    if ((err = read_package_info(fs, path, &info_node, &info)))
        return err;
    for (const char *c = info.binary; *c; c++)
        if (*c == '/')
            return GS_ERR_NOT_PROGRAM;      /* the program must be inside */
    if (!may_run_package(r, &n, &info))
        return GS_ERR_DENIED;

    char bin_path[PATH_LEN];
    usize plen = strlen(path);
    if (plen + 2 + strlen(info.binary) >= PATH_LEN)
        return GS_ERR_BAD_NAME;
    memcpy(bin_path, path, plen);
    bin_path[plen] = '/';
    strlcpy(bin_path + plen + 1, info.binary, PATH_LEN - plen - 1);
    if ((err = gsfs_lookup(fs, bin_path, prog)))
        return err;
    if (memcmp(prog->e.type, "BIN", 4) != 0 || (prog->e.flags & GSFS_F_FOLDER))
        return GS_ERR_NOT_PROGRAM;

    const gs_id *system = files_builtin(GS_ID_SYSTEM);
    if (gs_id_same(&n.e.owner, system) && gs_id_same(&info_node.e.owner, system) &&
        gs_id_same(&prog->e.owner, system))
        *rights = info.rights;
    memcpy(app_id, n.e.id, 16);
    return GS_OK;
}

static int load_segments(u64 *space, const u8 *image, u64 size, u64 *pages)
{
    *pages = 0;
    const struct elf64_header *eh = (const void *)image;
    if (size < sizeof(*eh) || memcmp(eh->ident, "\x7f" "ELF", 4) != 0 ||
        eh->ident[4] != 2 || eh->machine != 183 || eh->type != 2)
        return GS_ERR_NOT_PROGRAM;
    if (eh->phoff + (u64)eh->phnum * eh->phentsize > size)
        return GS_ERR_NOT_PROGRAM;

    for (u16 i = 0; i < eh->phnum; i++) {
        const struct elf64_phdr *ph = (const void *)(image + eh->phoff + (u64)i * eh->phentsize);
        if (ph->type != PT_LOAD || ph->memsz == 0)
            continue;
        if (ph->vaddr < USER_BASE || ph->vaddr + ph->memsz > HEAP_BASE ||
            ph->filesz > ph->memsz || ph->offset + ph->filesz > size)
            return GS_ERR_NOT_PROGRAM;

        u32 flags = ((ph->flags & PF_W) ? MAP_WRITE : 0) |
                    ((ph->flags & PF_X) ? MAP_EXEC : MAP_PAGEABLE);
        u64 first = ph->vaddr & ~(PAGE_SIZE - 1);
        for (u64 va = first; va < ph->vaddr + ph->memsz; va += PAGE_SIZE) {
            u64 pa = mmu_lookup(space, va, false);
            if (!pa) {
                void *page = page_alloc(1);
                if (!page)
                    return GS_ERR_NO_MEMORY;
                pa = (u64)page;
                ++*pages;
            }
            if (mmu_map(space, va, pa & ~(PAGE_SIZE - 1), flags))
                return GS_ERR_NO_MEMORY;
        }
        int err = write_into(space, ph->vaddr, image + ph->offset, ph->filesz);
        if (err)
            return err;
        if (ph->flags & PF_X)                 /* its code: make sure the CPU sees it */
            for (u64 va = first; va < ph->vaddr + ph->memsz; va += PAGE_SIZE)
                arch_push_code((void *)(mmu_lookup(space, va, false) & ~(PAGE_SIZE - 1)), PAGE_SIZE);
    }
    arch_code_ready();
    return GS_OK;
}

static const char *last_part(const char *path)
{
    const char *s = path;
    for (const char *p = path; *p; p++)
        if (*p == '/')
            s = p + 1;
    return s;
}

int process_spawn(struct process *parent, const char *path, int argc, const char *const *argv)
{
    return process_spawn_as(parent, path, argc, argv, NULL, 0);
}

int process_spawn_as(struct process *parent, const char *path, int argc, const char *const *argv,
                     const struct gs_identity *who, int flags)
{
    if (argc < 0 || argc > MAX_ARGS)
        return GS_ERR_TOO_MANY;

    /* Who it will run as: login's new identity, else the parent's. */
    struct runner r;
    if (who) {
        r.uid = who->uid;
        r.gid = who->group;
    } else if (parent) {
        r.uid = parent->uid;
        r.gid = parent->gid;
    } else {
        r.uid = *files_builtin(GS_ID_SYSTEM);
        r.gid = *files_builtin(GS_ID_SYSTEM_GROUP);
    }
    r.system = (who_bits(&r.uid, &r.gid) & GS_WHO_SYSTEM) != 0;

    /* Read the whole program file into the kernel. */
    struct gsfs *fs = files_lock();
    struct gsfs_node prog;
    u32 rights;
    u8 app_id[16];
    int err = find_program(parent, fs, path, &r, &prog, &rights, app_id);
    if (err) {
        files_unlock();
        return err;
    }
    u64 size = prog.e.data.size;
    if (size == 0 || size > PROGRAM_MAX) {
        files_unlock();
        return GS_ERR_NOT_PROGRAM;
    }
    usize image_pages = (size + PAGE_SIZE - 1) / PAGE_SIZE;
    u8 *image = page_alloc(image_pages);
    if (!image) {
        files_unlock();
        return GS_ERR_NO_MEMORY;
    }
    i64 got = gsfs_read(fs, &prog, GSFS_DATA, 0, image, size);
    files_unlock();
    if (got != (i64)size) {
        page_free(image, image_pages);
        return GS_ERR_IO;
    }

    /* Build its memory map. */
    u64 *space = mmu_new_space();
    struct process *p = page_alloc(PROCESS_PAGES);
    if (!space || !p) {
        err = GS_ERR_NO_MEMORY;
        goto fail;
    }
    u64 loaded_pages;
    if ((err = load_segments(space, image, size, &loaded_pages)))
        goto fail;
    u64 entry = ((struct elf64_header *)image)->entry;

    for (u64 i = 1; i <= USER_STACK_PAGES; i++) {
        void *page = page_alloc(1);
        if (!page || mmu_map(space, USER_END - i * PAGE_SIZE, (u64)page, MAP_WRITE | MAP_PAGEABLE)) {
            if (page)
                page_free(page, 1);
            err = GS_ERR_NO_MEMORY;
            goto fail;
        }
    }

    /* Arguments go at the top of its stack, C style: argc and argv. */
    u64 sp = USER_END;
    u64 arg_ptrs[MAX_ARGS + 1];
    for (int i = argc - 1; i >= 0; i--) {
        usize len = strlen(argv[i]) + 1;
        sp -= len;
        if ((err = write_into(space, sp, argv[i], len)))
            goto fail;
        arg_ptrs[i] = sp;
    }
    arg_ptrs[argc] = 0;
    sp &= ~15UL;
    sp -= (u64)(argc + 1) * 8;
    sp &= ~15UL;
    if ((err = write_into(space, sp, arg_ptrs, (u64)(argc + 1) * 8)))
        goto fail;

    /* Its process record. */
    memset(p, 0, PROCESS_PAGES * PAGE_SIZE);
    p->space = space;
    p->base_pages = loaded_pages + USER_STACK_PAGES + PROCESS_PAGES;
    if (who) {
        /* A new identity, from login. */
        p->uid = p->real_uid = who->uid;
        p->gid = who->group;
        p->colour = who->colour;
        strlcpy(p->user_name, who->name, sizeof(p->user_name));
        strlcpy(p->home, who->home, PATH_LEN);
        strlcpy(p->prefix, who->home, PATH_LEN);
        /* GS_CONSOLE_DESKTOP: no console (GS/Term, the Scrap). */
        p->console = who->console <= GS_CONSOLE_DESKTOP ? (int)who->console : 0;
        p->admin_on = (who->flags & GS_IDENTITY_ADMIN) != 0;
        if (p->admin_on && parent) {
            /* addo: the command carries on where it was asked for. */
            strlcpy(p->prefix, parent->prefix, PATH_LEN);
            p->console = parent->console;
        }
    } else if (parent) {
        p->uid = parent->uid;
        p->gid = parent->gid;
        p->real_uid = parent->real_uid;
        p->colour = parent->colour;
        strlcpy(p->user_name, parent->user_name, sizeof(p->user_name));
        strlcpy(p->home, parent->home, PATH_LEN);
        strlcpy(p->prefix, parent->prefix, PATH_LEN);
        p->console = parent->console;
        p->admin_on = parent->admin_on;     /* children of an addo task too */
    } else {
        p->uid = p->real_uid = r.uid;
        p->gid = r.gid;
        strlcpy(p->user_name, "system", sizeof(p->user_name));
        strlcpy(p->home, volume_root, PATH_LEN);
        strlcpy(p->prefix, volume_root, PATH_LEN);
    }
    /* "Run as owner" programs (like Unix setuid) act as their file's owner,
     * but remember who really started them. */
    if (prog.e.permissions & GS_PERM_RUN_AS_OWNER) {
        p->uid = prog.e.owner;
        p->gid = prog.e.group;
    }
    p->rights = rights;            /* never passed on: each program gets its own */
    memcpy(p->app_id, app_id, sizeof(p->app_id));
    /* Launched on the desktop: no console. What it prints goes nowhere,
     * and the Toolbox gives it windows. */
    p->kept = -1;
    p->starter = 0;
    if (flags & (GS_SPAWN_DESKTOP | GS_SPAWN_KEEP_OUTPUT))
        p->console = GS_CONSOLE_DESKTOP;
    if ((flags & GS_SPAWN_KEEP_OUTPUT) && parent) {
        p->starter = task_current()->id;
        p->kept = console_kept_new(p->starter);
        if (p->kept < 0) {
            err = GS_ERR_TOO_MANY;
            goto fail;
        }
    }
    for (int i = 0; i < 3; i++)
        p->files[i].kind = FD_CONSOLE;

    mmu_enable_paging(space);
    int id = task_create_user(last_part(path), entry, sp, (u64)argc, sp, space, p);
    if (id < 0) {
        if (p->kept >= 0)
            console_kept_task(p->kept, 0);   /* let it go */
        err = GS_ERR_TOO_MANY;
        goto fail;
    }
    if (p->kept >= 0)
        console_kept_task(p->kept, id);
    page_free(image, image_pages);
    return id;

fail:
    if (space)
        mmu_free_space(space);
    if (p)
        page_free(p, PROCESS_PAGES);
    page_free(image, image_pages);
    return err;
}

/* ---- Ending ---- */

/* Free everything a program had, and record how it ended. */
static void release(struct task *t, int code, bool keep_saves)
{
    struct process *p = t->proc;
    if (p) {
        t->exit_since = timer_ticks(); t->exit_step = 1; t->watch_told = false;   /* TEMP watchdog */
        mmu_disable_paging(p->space);
        t->exit_step = 2;   /* TEMP watchdog */
        files_close_all(p, keep_saves);
        t->exit_step = 3;   /* TEMP watchdog */
        claim_release_all(t->id);
        t->exit_step = 4;   /* TEMP watchdog */
        console_release_for(t->id);
        t->exit_step = 5;   /* TEMP watchdog */
        gpu_release_for(t->id);        /* before its shares: the GPU stops using their memory */
        t->exit_step = 6;   /* TEMP watchdog */
        share_release_for(t->id, p);   /* shares are unmapped, freed only when nobody holds them */
        t->exit_step = 7;   /* TEMP watchdog */
        memory_take_back_lent(p);      /* the screen's memory isn't the program's to free */
        t->exit_step = 8;   /* TEMP watchdog */
        screen_release_for(t->id);
        t->exit_step = 9;   /* TEMP watchdog */
        input_release_for(t->id);
        t->exit_step = 10;   /* TEMP watchdog */
        net_release_for(t->id);
        t->exit_step = 11;   /* TEMP watchdog */
        letterbox_release_for(t->id);
        /* Map teardown can wait for swap I/O. Resume on the kernel map. */
        u64 flags = irq_save();
        t->space = mmu_kernel_space();
        mmu_switch(t->space);
        irq_restore(flags);
        t->exit_step = 12;   /* TEMP watchdog */
        mmu_free_space(p->space);
    }
    t->exit_since = 0;   /* TEMP watchdog */
    u64 flags = irq_save();
    exits[next_exit] = (typeof(exits[0])){ t->id, code, true };
    next_exit = (next_exit + 1) % MAX_EXITS;
    t->proc = NULL;
    t->space = mmu_kernel_space();
    irq_restore(flags);
    if (p)
        page_free(p, PROCESS_PAGES);
}

/* Every way here is a program's own trap into the kernel (its exit call,
 * a crash, a stop), so interrupts are off. Releasing can wait: for a lock
 * another task holds, for swap I/O, for the GPU. With interrupts off
 * nothing else ran unless it yielded, so one program ending at the wrong
 * moment could stop the whole system, the serial line too (Controls Lab's
 * Busy button, 11 Dec 2026). Release with them on, as process_stopped
 * does and as every ordinary call does; only the last switch away needs
 * them off. */
static struct frame *end_program(struct frame *f, int code, bool keep_saves)
{
    irq_enable();
    release(task_current(), code, keep_saves);
    irq_disable();
    u64 flags = irq_save();
    struct frame *nf = sched_exit_current(f);
    irq_restore(flags);
    return nf;
}

struct frame *process_exit(struct frame *f, int code)
{
    return end_program(f, code, true);
}

struct frame *process_abandon(struct frame *f, int code)
{
    return end_program(f, code, false);
}

/* A program that was asked to stop arrives here (see sched_switch),
 * running in the kernel on its own stack, and ends cleanly. */
void process_stopped(void)
{
    release(task_current(), -2, false);    /* stopped: half-saves are thrown away */
    task_exit();
}

/* Who may ask a program to quit, or stop it: an admin, the person who
 * started it, or a program with the power right (shutdown and restart),
 * since turning off ends every program anyway: asking first only gives
 * their owners the chance to save (Paul's decision, 5 Dec 2026). The
 * right is never passed on, so the task menu's Stop still needs admin. */
static bool may_quit(struct process *asker, struct task *t)
{
    return is_admin(asker) || gs_id_same(&t->proc->real_uid, &asker->real_uid) ||
           (asker->rights & RIGHT_POWER);
}

int process_stop(struct process *asker, int id)
{
    u64 flags = irq_save();
    struct task *t = task_find(id);
    int err = GS_OK;
    if (!t || t->state == TASK_DONE)
        err = GS_ERR_NO_TASK;
    else if (!t->proc)
        err = GS_ERR_DENIED;          /* parts of the system can't be stopped */
    else if (!may_quit(asker, t))
        err = GS_ERR_DENIED;
    else {
        t->stop = true;
        /* Wake it if it's asleep (a long gs_sleep, or waiting for a
         * message or a key), so it stops now rather than when its wait
         * ends, up to a minute later. Every kernel wait loops and checks
         * again, so waking early is safe. */
        if (t->state == TASK_WAITING)
            t->state = TASK_BACKGROUND;
    }
    irq_restore(flags);
    return err;
}

/* ---- Asking politely (GS_CALL_QUIT) ----
 * Only the state lives here. Who to ask, how long to wait and what to do
 * on Cancel is libgs's job (gs_quit_programs). */

static void set_quit(struct task *t, u8 state)
{
    t->quit = state;
    t->quit_since = timer_ms();
}

bool process_quit_asked(void)
{
    struct task *t = task_current();
    return t->proc && t->quit_listen && t->quit == GS_QUIT_ASKED;
}

i64 process_quit(struct process *p, u64 op, u64 arg)
{
    u64 flags = irq_save();
    struct task *me = task_current(), *t;
    i64 r = GS_OK;

    switch (op) {
    case GS_QUIT_LISTEN:
        me->quit_listen = arg != 0;
        break;

    case GS_QUIT_ASK:
        t = task_find((int)arg);
        if (!t || t->state == TASK_DONE)
            r = GS_ERR_NO_TASK;
        else if (!t->proc || !may_quit(p, t))
            r = GS_ERR_DENIED;        /* the same rule as stopping it */
        else if (console_terminal(t->id))
            r = GS_ERR_BUSY;          /* a terminal: it ends with its shells, so it isn't asked */
        else if (!t->quit_listen)
            r = GS_ERR_NOT_LISTENING;
        else if (t->quit == GS_QUIT_NONE || t->quit == GS_QUIT_CANCELLED) {
            set_quit(t, GS_QUIT_ASKED);   /* already being asked: leave it */
            if (t->quit_bell)             /* a program that waits on bells, not keys */
                task_ring(t->id, t->quit_bell);
        }
        break;

    case GS_QUIT_BELL:
        if ((i64)arg == -1)
            me->quit_bell = 0;
        else if (arg > 31)
            r = GS_ERR_BAD_CALL;
        else
            me->quit_bell = GS_BELL(arg);
        break;

    case GS_QUIT_REPLY:
        if (me->quit == GS_QUIT_NONE)
            break;                    /* nobody asked: nothing to answer */
        if (arg == GS_QUIT_SEEN || arg == GS_QUIT_ASKING || arg == GS_QUIT_CANCELLED)
            set_quit(me, (u8)arg);
        else
            r = GS_ERR_BAD_CALL;
        break;

    case GS_QUIT_STATUS:
        t = arg ? task_find((int)arg) : me;
        if (!t || t->state == TASK_DONE)
            r = GS_ERR_NO_TASK;
        else
            r = (i64)((t->quit_listen ? GS_QUIT_LISTENING : 0) | t->quit |
                      ((t->quit == GS_QUIT_NONE ? 0 : timer_ms() - t->quit_since) << 8));
        break;

    default:
        r = GS_ERR_BAD_CALL;
    }
    irq_restore(flags);
    return r;
}

int process_wait(int id)
{
    for (;;) {
        u64 flags = irq_save();
        /* Check "alive" first: if it ends just after, its exit record
         * will already be there when we look. */
        bool alive = task_alive(id);
        if (task_stopping()) {
            irq_restore(flags);
            return GS_ERR_NO_TASK;
        }
        for (int i = 0; i < MAX_EXITS; i++) {
            if (exits[i].used && exits[i].id == id) {
                exits[i].used = false;
                irq_restore(flags);
                return exits[i].code;
            }
        }
        irq_restore(flags);
        if (!alive)
            return GS_ERR_NO_TASK;
        task_sleep(20);
    }
}
