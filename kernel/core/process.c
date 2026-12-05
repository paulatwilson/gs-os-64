/* GS/OS 64 programs: loading, paths, exit and wait. */

#include "process.h"
#include "gs_api.h"
#include "files.h"
#include "kernel.h"
#include "mmu.h"
#include "pmm.h"
#include "sched.h"
#include "arch.h"
#include "console.h"

#define PROCESS_PAGES ((sizeof(struct process) + PAGE_SIZE - 1) / PAGE_SIZE)
#define PROGRAM_MAX   (16UL * 1024 * 1024)
#define MAX_ARGS      32

static char volume_root[GSFS_NAME_MAX + 2];    /* "/Hard Disk" */

#define MAX_EXITS 32
static struct { int id; int code; bool used; } exits[MAX_EXITS];
static int next_exit;

void process_init(const char *volume_name)
{
    volume_root[0] = '/';
    strlcpy(volume_root + 1, volume_name, sizeof(volume_root) - 1);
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
    for (u64 page = addr & ~(PAGE_SIZE - 1); page < addr + len; page += PAGE_SIZE)
        if (!mmu_lookup(p->space, page, write))
            return false;
    return true;
}

/* These are the only places the kernel touches a program's memory
 * through the program's own addresses: everywhere else, PAN stops it. */
int copy_string_in(struct process *p, char *dst, u64 user_src, usize max)
{
    int err = GS_ERR_BAD_NAME;
    user_access_begin();
    for (usize i = 0; i < max; i++) {
        if (i == 0 || ((user_src + i) & (PAGE_SIZE - 1)) == 0)
            if (!user_range_ok(p, user_src + i, 1, false)) {
                err = GS_ERR_BAD_ADDRESS;
                break;
            }
        dst[i] = *(const char *)(user_src + i);
        if (!dst[i]) {
            err = GS_OK;
            break;
        }
    }
    user_access_end();
    return err;
}

int copy_from_user(struct process *p, void *dst, u64 user_src, u64 len)
{
    if (!user_range_ok(p, user_src, len, false))
        return GS_ERR_BAD_ADDRESS;
    user_access_begin();
    memcpy(dst, (const void *)user_src, len);
    user_access_end();
    return GS_OK;
}

int copy_to_user(struct process *p, u64 user_dst, const void *src, u64 len)
{
    if (!user_range_ok(p, user_dst, len, true))
        return GS_ERR_BAD_ADDRESS;
    user_access_begin();
    memcpy((void *)user_dst, src, len);
    user_access_end();
    return GS_OK;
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

/* Find the program file: a BIN, or the binary named inside an APP. */
static int find_program(struct process *parent, struct gsfs *fs, const char *path,
                        struct gsfs_node *prog)
{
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
        *prog = n;
        return GS_OK;
    }
    if (memcmp(n.e.type, "APP", 4) != 0 || !(n.e.flags & GSFS_F_FOLDER))
        return GS_ERR_NOT_PROGRAM;

    /* An application package: its hidden package.info names the binary,
     * on a line like "binary: note pad". */
    char info_path[PATH_LEN], text[512];
    struct gsfs_node info;
    usize plen = strlen(path);
    if (plen + 16 >= PATH_LEN)
        return GS_ERR_BAD_NAME;
    memcpy(info_path, path, plen);
    strlcpy(info_path + plen, "/package.info", PATH_LEN - plen);
    if ((err = gsfs_lookup(fs, info_path, &info)))
        return GS_ERR_NOT_PROGRAM;
    i64 len = gsfs_read(fs, &info, GSFS_DATA, 0, text, sizeof(text) - 1);
    if (len < 0)
        return (int)len;
    text[len] = '\0';

    for (char *line = text; *line;) {
        char *end = line;
        while (*end && *end != '\n')
            end++;
        char next = *end;
        *end = '\0';
        if (memcmp(line, "binary:", 7) == 0) {
            char *name = line + 7;
            while (*name == ' ')
                name++;
            char bin_path[PATH_LEN];
            if (plen + 2 + strlen(name) >= PATH_LEN)
                return GS_ERR_BAD_NAME;
            memcpy(bin_path, path, plen);
            bin_path[plen] = '/';
            strlcpy(bin_path + plen + 1, name, PATH_LEN - plen - 1);
            if ((err = gsfs_lookup(fs, bin_path, prog)))
                return err;
            return memcmp(prog->e.type, "BIN", 4) == 0 ? GS_OK : GS_ERR_NOT_PROGRAM;
        }
        if (!next)
            break;
        line = end + 1;
    }
    return GS_ERR_NOT_PROGRAM;
}

static int load_segments(u64 *space, const u8 *image, u64 size)
{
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

        u32 flags = ((ph->flags & PF_W) ? MAP_WRITE : 0) | ((ph->flags & PF_X) ? MAP_EXEC : 0);
        u64 first = ph->vaddr & ~(PAGE_SIZE - 1);
        for (u64 va = first; va < ph->vaddr + ph->memsz; va += PAGE_SIZE) {
            u64 pa = mmu_lookup(space, va, false);
            if (!pa) {
                void *page = page_alloc(1);
                if (!page)
                    return GS_ERR_NO_MEMORY;
                pa = (u64)page;
            }
            if (mmu_map(space, va, pa & ~(PAGE_SIZE - 1), flags))
                return GS_ERR_NO_MEMORY;
        }
        int err = write_into(space, ph->vaddr, image + ph->offset, ph->filesz);
        if (err)
            return err;
    }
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
    return process_spawn_as(parent, path, argc, argv, NULL);
}

int process_spawn_as(struct process *parent, const char *path, int argc, const char *const *argv,
                     const struct gs_identity *who)
{
    if (argc < 0 || argc > MAX_ARGS)
        return GS_ERR_TOO_MANY;

    /* Read the whole program file into the kernel. */
    struct gsfs *fs = files_lock();
    struct gsfs_node prog;
    int err = find_program(parent, fs, path, &prog);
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
    if ((err = load_segments(space, image, size)))
        goto fail;
    u64 entry = ((struct elf64_header *)image)->entry;

    for (u64 i = 1; i <= USER_STACK_PAGES; i++) {
        void *page = page_alloc(1);
        if (!page || mmu_map(space, USER_END - i * PAGE_SIZE, (u64)page, MAP_WRITE)) {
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
    if (who) {
        /* A new identity, from login. */
        p->uid = p->real_uid = who->uid;
        p->gid = who->group;
        p->colour = who->colour;
        strlcpy(p->user_name, who->name, sizeof(p->user_name));
        strlcpy(p->home, who->home, PATH_LEN);
        strlcpy(p->prefix, who->home, PATH_LEN);
        p->console = who->console < GS_CONSOLES ? (int)who->console : 0;
    } else if (parent) {
        p->uid = parent->uid;
        p->gid = parent->gid;
        p->real_uid = parent->real_uid;
        p->colour = parent->colour;
        strlcpy(p->user_name, parent->user_name, sizeof(p->user_name));
        strlcpy(p->home, parent->home, PATH_LEN);
        strlcpy(p->prefix, parent->prefix, PATH_LEN);
        p->console = parent->console;
    } else {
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
    for (int i = 0; i < 3; i++)
        p->files[i].kind = FD_CONSOLE;

    int id = task_create_user(last_part(path), entry, sp, (u64)argc, sp, space, p);
    if (id < 0) {
        err = GS_ERR_TOO_MANY;
        goto fail;
    }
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
static void release(struct task *t, int code)
{
    struct process *p = t->proc;
    if (p) {
        files_close_all(p);
        console_release_for(t->id);
        mmu_switch(mmu_kernel_space());
        mmu_free_space(p->space);
        page_free(p, PROCESS_PAGES);
    }
    u64 flags = irq_save();
    exits[next_exit] = (typeof(exits[0])){ t->id, code, true };
    next_exit = (next_exit + 1) % MAX_EXITS;
    t->proc = NULL;
    t->space = mmu_kernel_space();
    irq_restore(flags);
}

struct frame *process_exit(struct frame *f, int code)
{
    release(task_current(), code);
    u64 flags = irq_save();
    struct frame *nf = sched_exit_current(f);
    irq_restore(flags);
    return nf;
}

/* A program that was asked to stop arrives here (see sched_switch),
 * running in the kernel on its own stack, and ends cleanly. */
void process_stopped(void)
{
    release(task_current(), -2);
    task_exit();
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
    else if (!is_admin(asker) && t->proc->real_uid != asker->real_uid)
        err = GS_ERR_DENIED;
    else
        t->stop = true;
    irq_restore(flags);
    return err;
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
