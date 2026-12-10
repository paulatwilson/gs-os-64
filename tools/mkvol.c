/* mkvol: make and fill GS/OS 64 disk images on your Mac.
 * Uses exactly the same filesystem code as GS/OS 64 itself.
 *
 *   mkvol new    <image> <size MB> <volume name>
 *   mkvol volume <image> <new name>   rename the volume (its root folder)
 *   mkvol move   <image> <path> <to folder>   move an item, keeping its name
 *   mkvol icon   <image> <package> <SVG file>  give an app package its icon
 *                (the hidden SVG file Icon inside it; docs/names-spec.md)
 *   mkvol folder <image> <path>
 *   mkvol add    <image> <Mac file> <path> [TYPE or auto]
 *   mkvol get    <image> <path> <Mac file>
 *   mkvol list   <image> [path]
 *   mkvol delete <image> <path>
 *   mkvol defrag <image> [path]   make every fragmented file whole again
 *   mkvol access <image> <path> "<owner> <group> <everyone>" [run-as-owner]
 *                e.g. "-RUDX -R--X -R--X" (C R U D X for each)
 *   mkvol owner  <image> <path> <owner> <group>
 *                each an id, or this disk's own: system for the owner;
 *                system, admin, users or guest for the group
 *   mkvol lock   <image> <path>   (or unlock) the ProDOS lock
 *   mkvol app    <image> <path> <Mac binary> <binary name> [aliases] [description]
 *   mkvol setting <image> <package> <name> [value]   (no value: take it out)
 *   mkvol licence <image> <package> <n> <name> <file>   (names-spec, "About the app")
 *   mkvol runlist <image> <package> <name> [value]   the same for "run groups" or
 *                                     "run people", keeping a change made in GS/OS
 *                make or update an application package (an APP folder).
 *                aliases: short names, e.g. "gsedit" or "cat, catalog"
 *                description: one line saying what it does, for help
 *                A plain program (BIN) already at <path>, like the
 *                commands older disks have, is replaced by the package.
 *   mkvol index  <image>   check the index against every folder, item by
 *                item (gsfs_format.h), and say what's in it
 *   mkvol names  <image>   bring System/Names, the hidden list of command
 *                and app names, up to date (docs/names-spec.md)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include "gsfs.h"
#include "access_text.h"
#include "filetypes.h"
#include "gsnames.h"

static int image_fd = -1;
static struct gsfs fs;

static int file_read(struct block_device *d, u64 sector, u32 count, void *buf)
{
    (void)d;
    ssize_t want = (ssize_t)count * SECTOR_SIZE;
    return pread(image_fd, buf, (size_t)want, (off_t)(sector * SECTOR_SIZE)) == want ? 0 : -1;
}

/* For testing recovery only: MKVOL_STOP_AFTER_WRITES=n stops mkvol dead
 * after n writes, as if the power went, so the next mount finds a change
 * cut short. */
static long stop_after = -1;

static int file_write(struct block_device *d, u64 sector, u32 count, const void *buf)
{
    (void)d;
    if (stop_after == 0)
        _exit(3);
    if (stop_after > 0)
        stop_after--;
    ssize_t want = (ssize_t)count * SECTOR_SIZE;
    return pwrite(image_fd, buf, (size_t)want, (off_t)(sector * SECTOR_SIZE)) == want ? 0 : -1;
}

static u64 clock_now(void) { return (u64)time(NULL); }

/* A new file id: milliseconds since 1970, then random bits (version 7). */
static void new_file_id(u8 id[16])
{
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    u8 random[10];
    arc4random_buf(random, sizeof(random));
    gsfs_make_id(id, (u64)t.tv_sec * 1000 + (u64)t.tv_nsec / 1000000, random);
}

static struct block_device dev = { "image", 0, file_read, file_write, NULL };

static void die(const char *what, int err)
{
    fprintf(stderr, "mkvol: %s: %s\n", what, err ? gsfs_error(err) : "failed");
    exit(1);
}

/* Only one program may change a disk image at a time. QEMU locks the
 * image while GS/OS runs from it (the Makefile asks it to), and so do we:
 * if GS/OS were running, both would be writing the disk, each with its
 * own idea of which blocks are free, and files would end up sharing
 * blocks. So if the image is in use, stop and say so. The lock goes
 * when mkvol ends. */
static void lock_image(const char *path)
{
    struct flock l = { 0 };
    l.l_type = F_WRLCK;
    l.l_whence = SEEK_SET;
    l.l_start = 0;
    l.l_len = 0;                       /* the whole file */
    if (fcntl(image_fd, F_SETLK, &l) != 0) {
        fprintf(stderr, "mkvol: %s is in use: is GS/OS running in QEMU?\n"
                        "       Quit it first (Ctrl-A, then X), then try again.\n", path);
        exit(1);
    }
}

static void open_image(const char *path, bool create, u64 size_mb)
{
    image_fd = open(path, create ? (O_RDWR | O_CREAT) : O_RDWR, 0644);
    if (image_fd < 0) {
        perror(path);
        exit(1);
    }
    lock_image(path);                  /* before changing anything */
    if (create && (ftruncate(image_fd, 0) != 0 ||
                   ftruncate(image_fd, (off_t)(size_mb * 1024 * 1024)) != 0)) {
        perror("ftruncate");
        exit(1);
    }
    off_t end = lseek(image_fd, 0, SEEK_END);
    dev.sectors = (u64)end / SECTOR_SIZE;
}

static void mount_image(const char *path)
{
    open_image(path, false, 0);
    fs.new_id = new_file_id;
    int err = gsfs_mount(&fs, &dev, clock_now);
    if (err)
        die(path, err);
    if (fs.ix_rebuilt)
        fprintf(stderr, "mkvol: the index wasn't up to date (a change was cut short), "
                        "so it was built again: %llu items\n", (unsigned long long)fs.ix_items);
}

static void *slurp(const char *path, u64 *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        perror(path);
        exit(1);
    }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    void *buf = malloc(n > 0 ? (size_t)n : 1);
    if (n > 0 && fread(buf, 1, (size_t)n, f) != (size_t)n) {
        perror(path);
        exit(1);
    }
    fclose(f);
    *len = (u64)n;
    return buf;
}

static void list(const char *path)
{
    struct gsfs_node folder, item;
    int err = gsfs_lookup(&fs, path, &folder);
    if (err)
        die(path, err);
    u64 pos = 0;
    while (gsfs_folder_next(&fs, &folder, &pos, &item) == 1) {
        const char *hidden = (item.e.flags & GSFS_F_INVISIBLE) ? "  (hidden)" : "";
        if (item.e.flags & GSFS_F_FOLDER) {
            printf("%-24s %-5s %10s%s\n", item.e.name, item.e.type, "-", hidden);
            continue;
        }
        u64 pieces = 0;
        gsfs_pieces(&fs, &item, GSFS_DATA, &pieces);
        printf("%-24s %-5s %10llu  %3llu piece%s%s\n", item.e.name, item.e.type,
               (unsigned long long)item.e.data.size, (unsigned long long)pieces,
               pieces == 1 ? " " : "s", hidden);
    }
    printf("%llu KB free\n", (unsigned long long)(gsfs_free_bytes(&fs) / 1024));
}

/* Like Linux's e4defrag: walk every folder and make each file whole. */
static u64 seen, fragmented, fixed, compacted, given_back;

static void defrag_folder(struct gsfs_node *folder, int depth)
{
    struct gsfs_node item;
    u64 pos = 0;
    while (gsfs_folder_next(&fs, folder, &pos, &item) == 1) {
        if (item.e.flags & GSFS_F_FOLDER) {
            if (depth < 64)
                defrag_folder(&item, depth + 1);
            continue;
        }
        seen++;
        bool was = false;
        for (int fork = GSFS_DATA; fork <= GSFS_RESOURCE; fork++) {
            u64 pieces;
            if (gsfs_pieces(&fs, &item, fork, &pieces) || pieces <= 1)
                continue;
            was = true;
            int err = gsfs_defrag(&fs, &item, fork);
            if (err)
                printf("  %s: left as it is (%s)\n", item.e.name, gsfs_error(err));
        }
        if (was) {
            fragmented++;
            u64 d = 0, r = 0;
            gsfs_pieces(&fs, &item, GSFS_DATA, &d);
            gsfs_pieces(&fs, &item, GSFS_RESOURCE, &r);
            if (d <= 1 && r <= 1)
                fixed++;
        }
    }

    /* Then give back any wasted space in this folder. */
    if (gsfs_wants_compact(&fs, folder)) {
        u64 freed;
        if (gsfs_compact_folder(&fs, folder, &freed) == GSFS_OK && freed) {
            compacted++;
            given_back += freed;
        }
    }
}

/* Works out a file's type from the disk's own System/File Types list:
 * its header, then the Mac file's extension, then text or DAT. */
static const char *detect_type(const char *mac_name, const void *data, u64 len)
{
    static struct ft_table table;
    struct gsfs_node n;
    if (gsfs_lookup(&fs, "System/File Types", &n)) {
        fprintf(stderr, "mkvol: no type given, and this disk has no System/File Types "
                        "to work one out from. Add a TYPE.\n");
        exit(1);
    }
    static char text[65536];
    i64 got = gsfs_read(&fs, &n, GSFS_DATA, 0, text, sizeof(text));
    if (got < 0)
        die("System/File Types", (int)got);
    ft_parse(&table, text, (usize)got);
    return ft_detect(&table, mac_name, data, len < FT_SNIFF ? len : FT_SNIFF);
}

/* ---- Application packages ----
 * package.info follows the settings standard (docs/editor-spec.md):
 *   binary = defrag      the program inside the package to run
 *   name = Defrag        the app's full name (the folder's, unless changed)
 *   aliases = defrag     short names: see docs/names-spec.md for the rules
 *   id = 7f3a9c21e4b05d88   random, made once, never changed
 *   description = ...    one line saying what it does, for help
 * Updating a package keeps its id, its name and every other line. */

#define INFO_MAX 65536

/* The alias rules are shared with GS/OS: gsnames_alias_ok (common/gsnames.c). */
static bool alias_ok(const char *a, usize len)
{
    char one[GSNAMES_ALIAS_MAX + 2];
    if (len > GSNAMES_ALIAS_MAX)
        return false;
    memcpy(one, a, len);
    one[len] = '\0';
    return gsnames_alias_ok(one);
}

/* Check the aliases given, skipping (and reporting) bad ones and repeats.
 * Clashes ignore case, so "Cat" repeats "cat". */
static void clean_aliases(const char *app, const char *given, char *out, usize size)
{
    out[0] = '\0';
    const char *p = given;
    while (*p) {
        while (*p == ' ' || *p == ',' || *p == '\t')
            p++;
        const char *start = p;
        while (*p && *p != ' ' && *p != ',' && *p != '\t')
            p++;
        usize len = (usize)(p - start);
        if (!len)
            continue;
        if (!alias_ok(start, len)) {
            fprintf(stderr, "mkvol: %s: alias \"%.*s\" skipped: use a-z, 0-9 and -, "
                    "starting with a letter, 2 to 16 characters, and not a shell "
                    "command\n", app, (int)len, start);
            continue;
        }
        bool repeat = false;
        for (const char *q = out; *q && !repeat;) {
            const char *e = q;
            while (*e && *e != ',')
                e++;
            repeat = (usize)(e - q) == len && !strncasecmp(q, start, len);
            q = *e ? e + 2 : e;
        }
        if (repeat || strlen(out) + len + 3 > size)
            continue;
        if (out[0])
            strcat(out, ", ");
        strncat(out, start, len);
    }
}

static bool id_ok(const char *v)
{
    usize n = 0;
    for (; isxdigit((unsigned char)v[n]); n++)
        ;
    return n == 16 && !v[n];
}

static void new_id(char out[17])
{
    unsigned char r[8];
    int fd = open("/dev/urandom", O_RDONLY);
    if (fd < 0 || read(fd, r, sizeof(r)) != (ssize_t)sizeof(r)) {
        perror("/dev/urandom");
        exit(1);
    }
    close(fd);
    for (int i = 0; i < 8; i++)
        snprintf(out + i * 2, 3, "%02x", r[i]);
}

/* Split a line into its lower-case setting name and its value. The old
 * "binary: x" form counts as binary. Returns false for comments and
 * lines that aren't settings. */
static bool split_setting(const char *line, usize len, char *key, usize ksize,
                          const char **val, usize *vlen)
{
    usize i = 0;
    while (i < len && (line[i] == ' ' || line[i] == '\t'))
        i++;
    if (i == len || line[i] == '#')
        return false;
    usize k = i;
    while (k < len && line[k] != '=' && line[k] != ':')
        k++;
    if (k == len)
        return false;
    usize kend = k;
    while (kend > i && (line[kend - 1] == ' ' || line[kend - 1] == '\t'))
        kend--;
    if (kend - i >= ksize)
        return false;
    for (usize j = i; j < kend; j++)
        key[j - i] = (char)tolower((unsigned char)line[j]);
    key[kend - i] = '\0';
    if (line[k] == ':' && strcmp(key, "binary"))
        return false;
    usize v = k + 1, vend = len;
    while (v < vend && (line[v] == ' ' || line[v] == '\t'))
        v++;
    while (vend > v && (line[vend - 1] == ' ' || line[vend - 1] == '\t' || line[vend - 1] == '\r'))
        vend--;
    *val = line + v;
    *vlen = vend - v;
    return true;
}

/* Write a package's package.info, keeping what an older one had.
 * aliases, description: NULL keeps the old ones; "" removes them. */
static void write_package_info(const char *app, const char *bin_name, const char *aliases,
                               const char *description)
{
    char path[1024];
    snprintf(path, sizeof(path), "%s/package.info", app);

    static char old[INFO_MAX], out[INFO_MAX + 1024];
    usize old_len = 0;
    struct gsfs_node n;
    int err = gsfs_lookup(&fs, path, &n);
    bool exists = (err == GSFS_OK);
    if (exists) {
        if (n.e.data.size > INFO_MAX) {
            fprintf(stderr, "mkvol: %s is too big to update\n", path);
            exit(1);
        }
        i64 got = gsfs_read(&fs, &n, GSFS_DATA, 0, old, n.e.data.size);
        if (got < 0)
            die(path, (int)got);
        old_len = (usize)got;
    } else if (err != GSFS_ERR_NOT_FOUND) {
        die(path, err);
    }

    const char *slash = strrchr(app, '/');
    const char *folder = slash ? slash + 1 : app;
    char clean[512];
    if (aliases)
        clean_aliases(app, aliases, clean, sizeof(clean));

    /* A description is one line: anything after a line break is dropped. */
    char desc[512] = "";
    if (description)
        snprintf(desc, sizeof(desc), "%.*s", (int)strcspn(description, "\r\n"), description);

    bool have_binary = false, have_name = false, have_aliases = false, have_id = false;
    bool have_desc = false;
    usize o = 0;
    #define OUT(...) (o += (usize)snprintf(out + o, sizeof(out) - o, __VA_ARGS__))
    if (!exists)
        OUT("# %s\n", folder);
    for (usize i = 0; i < old_len;) {
        usize e = i;
        while (e < old_len && old[e] != '\n')
            e++;
        const char *line = old + i, *val;
        usize len = e - i, vlen;
        char key[32];
        i = e < old_len ? e + 1 : e;
        if (split_setting(line, len, key, sizeof(key), &val, &vlen)) {
            if (!strcmp(key, "binary")) {
                if (!have_binary)
                    OUT("binary = %s\n", bin_name);
                have_binary = true;
                continue;
            }
            if (!strcmp(key, "name"))
                have_name = true;
            if (!strcmp(key, "aliases") && aliases) {
                if (!have_aliases && clean[0])
                    OUT("aliases = %s\n", clean);
                have_aliases = true;
                continue;
            }
            if (!strcmp(key, "description") && description) {
                if (!have_desc && desc[0])
                    OUT("description = %s\n", desc);
                have_desc = true;
                continue;
            }
            if (!strcmp(key, "id")) {
                char v[64];
                snprintf(v, sizeof(v), "%.*s", (int)vlen, val);
                if (have_id || !id_ok(v)) {
                    if (!have_id)
                        fprintf(stderr, "mkvol: %s: id \"%s\" isn't 16 hex digits, "
                                "so it's left out and a new one made\n", app, v);
                    continue;
                }
                have_id = true;
            }
        }
        OUT("%.*s\n", (int)len, line);
    }
    if (!have_binary)
        OUT("binary = %s\n", bin_name);
    if (!have_name)
        OUT("name = %s\n", folder);
    if (!have_aliases && aliases && clean[0])
        OUT("aliases = %s\n", clean);
    if (!have_desc && description && desc[0])
        OUT("description = %s\n", desc);
    if (!have_id) {
        char id[17];
        new_id(id);
        OUT("id = %s\n", id);
    }
    #undef OUT
    if (o >= sizeof(out)) {
        fprintf(stderr, "mkvol: %s would be too big\n", path);
        exit(1);
    }

    if (!exists && (err = gsfs_create_path(&fs, path, "INI", GSFS_F_INVISIBLE, &n)))
        die(path, err);
    if (exists && strncmp(n.e.type, "INI", GSFS_TYPE_MAX) && (err = gsfs_set_type(&fs, &n, "INI")))
        die(path, err);
    if ((err = gsfs_write_all(&fs, &n, GSFS_DATA, out, (u64)o)))
        die(path, err);
}

/* Sets one setting in a package's package.info ("run groups", say),
 * keeping every other line; an empty value takes the setting out. Used
 * for the access lines each command's source asks for, so taking a line
 * out of the source takes it off the disk too. */
static void set_package_setting(const char *app, const char *key, const char *value)
{
    char path[1024];
    snprintf(path, sizeof(path), "%s/package.info", app);
    struct gsfs_node n;
    int err = gsfs_lookup(&fs, path, &n);
    if (err)
        die(path, err);
    if (n.e.data.size > INFO_MAX) {
        fprintf(stderr, "mkvol: %s is too big to update\n", path);
        exit(1);
    }
    static char old[INFO_MAX], out[INFO_MAX + 1024];
    i64 got = gsfs_read(&fs, &n, GSFS_DATA, 0, old, n.e.data.size);
    if (got < 0)
        die(path, (int)got);
    usize old_len = (usize)got;

    char want[64];
    snprintf(want, sizeof(want), "%s", key);
    for (char *c = want; *c; c++)
        *c = (char)tolower((unsigned char)*c);

    usize o = 0;
    bool done = false;
    for (usize i = 0; i < old_len;) {
        usize e = i;
        while (e < old_len && old[e] != '\n')
            e++;
        const char *line = old + i, *val;
        usize len = e - i, vlen;
        char k[64];
        i = e < old_len ? e + 1 : e;
        if (split_setting(line, len, k, sizeof(k), &val, &vlen) && !strcmp(k, want)) {
            if (!done && value[0])
                o += (usize)snprintf(out + o, sizeof(out) - o, "%s = %s\n", key, value);
            done = true;                    /* any repeats go */
            continue;
        }
        o += (usize)snprintf(out + o, sizeof(out) - o, "%.*s\n", (int)len, line);
    }
    if (!done && value[0])
        o += (usize)snprintf(out + o, sizeof(out) - o, "%s = %s\n", key, value);
    if (o >= sizeof(out)) {
        fprintf(stderr, "mkvol: %s would be too big\n", path);
        exit(1);
    }
    if (o == old_len && !memcmp(out, old, o))
        return;                             /* already so */
    if ((err = gsfs_write_all(&fs, &n, GSFS_DATA, out, (u64)o)))
        die(path, err);
}

/* Reads one setting from a package's package.info. False if there's no
 * such line; *out gets the value (ended). */
static bool get_package_setting(const char *app, const char *key, char *out, usize size)
{
    char path[1024];
    snprintf(path, sizeof(path), "%s/package.info", app);
    struct gsfs_node n;
    int err = gsfs_lookup(&fs, path, &n);
    if (err)
        die(path, err);
    if (n.e.data.size > INFO_MAX) {
        fprintf(stderr, "mkvol: %s is too big to read\n", path);
        exit(1);
    }
    static char old[INFO_MAX];
    i64 got = gsfs_read(&fs, &n, GSFS_DATA, 0, old, n.e.data.size);
    if (got < 0)
        die(path, (int)got);
    char want[64];
    snprintf(want, sizeof(want), "%s", key);
    for (char *c = want; *c; c++)
        *c = (char)tolower((unsigned char)*c);
    for (usize i = 0; i < (usize)got;) {
        usize e = i;
        while (e < (usize)got && old[e] != '\n')
            e++;
        const char *line = old + i, *val;
        usize len = e - i, vlen;
        char k[64];
        i = e < (usize)got ? e + 1 : e;
        if (split_setting(line, len, k, sizeof(k), &val, &vlen) && !strcmp(k, want)) {
            snprintf(out, size, "%.*s", (int)vlen, val);
            return true;
        }
    }
    out[0] = '\0';
    return false;
}

/* "admin,sam  bob" as "admin, sam, bob", so lists written differently
 * compare the same. */
static void tidy_names(const char *in, char *out, usize size)
{
    usize o = 0;
    out[0] = '\0';
    for (const char *w = in; *w;) {
        while (*w == ',' || *w == ' ' || *w == '\t')
            w++;
        const char *e = w;
        while (*e && *e != ',' && *e != ' ' && *e != '\t')
            e++;
        if (e > w)
            o += (usize)snprintf(out + o, o < size ? size - o : 0, "%s%.*s",
                                 o ? ", " : "", (int)(e - w), w);
        w = e;
    }
}

/* One of this disk's own ids, by name ("system", or a built-in group's
 * name), or an id written out. Each disk makes its own (gs_id.h), so a
 * name always means the disk being built. */
static bool builtin_word(const char *word, usize len, bool group, gs_id *out)
{
    static const struct {
        const char *name;
        bool group;
        enum gs_builtin which;
    } words[] = {
        { "system", false, GS_ID_SYSTEM },     { "system", true, GS_ID_SYSTEM_GROUP },
        { "admin", true, GS_ID_ADMIN_GROUP },  { "users", true, GS_ID_USERS_GROUP },
        { "guest", true, GS_ID_GUEST_GROUP },
    };
    for (usize i = 0; i < sizeof(words) / sizeof(words[0]); i++)
        if (words[i].group == group && strlen(words[i].name) == len &&
            !strncasecmp(words[i].name, word, len)) {
            *out = gsfs_builtin(&fs)->id[words[i].which];
            return true;
        }
    return gs_id_parse(word, len, out) && gs_id_set(out);
}

/* A run list from a command's source, as the ids GS/OS reads: groups may
 * be named ("run groups = admin"); people can only be ids, since nobody
 * has an account on a disk being built. */
static void run_list_ids(const char *key, const char *in, char *out, usize size)
{
    bool groups = !strcmp(key, "run groups");
    usize o = 0;
    out[0] = '\0';
    for (const char *w = in; *w;) {
        while (*w == ',' || *w == ' ' || *w == '\t')
            w++;
        const char *e = w;
        while (*e && *e != ',' && *e != ' ' && *e != '\t')
            e++;
        if (e == w)
            break;
        gs_id id;
        char text[GS_ID_TEXT_SIZE];
        if (groups ? !builtin_word(w, (usize)(e - w), true, &id)
                   : !(gs_id_parse(w, (usize)(e - w), &id) && gs_id_set(&id))) {
            fprintf(stderr, "mkvol: %s: \"%.*s\" isn't %s\n", key, (int)(e - w), w,
                    groups ? "a built-in group or an id" : "an id");
            exit(1);
        }
        gs_id_text(&id, text);
        o += (usize)snprintf(out + o, o < size ? size - o : 0, "%s%s", o ? ", " : "", text);
        w = e;
    }
}

#define NO_LINE "(none)"

/* A run list line ("run groups" or "run people") from a command's
 * source, without losing a change made in GS/OS (Paul's decision,
 * 5 Dec 2026). "built <name>" remembers what make last put there:
 * - the line still matches it: nobody changed it, so the source's value
 *   goes in (and is remembered);
 * - it doesn't: it was changed in GS/OS, so it's kept, with a note.
 * A package from before "built" lines existed counts as unchanged. */
static void set_package_run_list(const char *app, const char *key, const char *source)
{
    char built_key[80], now[2048], built[2048], a[2100], b[2100], src[2100];
    snprintf(built_key, sizeof(built_key), "built %s", key);
    bool has_now = get_package_setting(app, key, now, sizeof(now));
    bool has_built = get_package_setting(app, built_key, built, sizeof(built));

    if (has_now)
        tidy_names(now, a, sizeof(a));
    else
        snprintf(a, sizeof(a), "%s", NO_LINE);
    if (has_built)
        snprintf(b, sizeof(b), "%s", built);
    else
        snprintf(b, sizeof(b), "%s", a);       /* only make set it before */
    run_list_ids(key, source, src, sizeof(src));

    if (strcmp(a, b) != 0) {
        const char *slash = strrchr(app, '/');
        fprintf(stderr, "mkvol: %s: %s changed in GS/OS (%s), kept\n",
                slash ? slash + 1 : app, key, has_now ? (a[0] ? a : "nobody") : "open");
        return;
    }
    set_package_setting(app, key, src);
    set_package_setting(app, built_key, src[0] ? src : NO_LINE);
}

/* ---- System/Names ----
 * The same rules GS/OS's System/nameupdate uses (common/gsnames.c), so a disk
 * made on the Mac starts with its list ready. Paths in the list are full,
 * as GS/OS writes them: "/Main Drive/System/Commands/catalog". */

static void names_say(void *ctx, const char *message, bool is_new)
{
    (void)ctx;
    if (is_new)
        fprintf(stderr, "mkvol: names: %s\n", message);
}

static const struct gsnames_report names_report = { names_say, NULL };

/* Read every package (APP folder) in one place. */
static void read_place(const char *folder, int place, struct gsnames_package **pkgs,
                       usize *count)
{
    struct gsfs_node dir, item, info;
    int err = gsfs_lookup(&fs, folder, &dir);
    if (err == GSFS_ERR_NOT_FOUND)
        return;
    if (err)
        die(folder, err);
    static char text[INFO_MAX];
    u64 pos = 0;
    while ((err = gsfs_folder_next(&fs, &dir, &pos, &item)) == 1) {
        if (!(item.e.flags & GSFS_F_FOLDER) || strncmp(item.e.type, "APP", GSFS_TYPE_MAX))
            continue;
        char path[1024], full[GSNAMES_PATH_MAX];
        snprintf(path, sizeof(path), "%s/%s/package.info", folder, item.e.name);
        snprintf(full, sizeof(full), "/%s/%s/%s", gsfs_volume_name(&fs), folder, item.e.name);
        usize len = 0;
        if (gsfs_lookup(&fs, path, &info) == GSFS_OK && info.e.data.size <= INFO_MAX) {
            i64 got = gsfs_read(&fs, &info, GSFS_DATA, 0, text, info.e.data.size);
            len = got > 0 ? (usize)got : 0;
        }
        *pkgs = realloc(*pkgs, (*count + 1) * sizeof(**pkgs));
        if (!*pkgs)
            die("names: out of memory", 0);
        if (gsnames_read_info(text, len, full, place, &(*pkgs)[*count], &names_report))
            (*count)++;
    }
    if (err < 0)
        die(folder, err);
}

static void update_names(void)
{
    struct gsnames_package *pkgs = NULL;
    usize count = 0;
    read_place("System/Commands", GSNAMES_COMMANDS, &pkgs, &count);
    read_place("System/Utilities", GSNAMES_UTILITIES, &pkgs, &count);
    read_place("System/Utilities/Control Panel", GSNAMES_UTILITIES, &pkgs, &count);
    read_place("Apps", GSNAMES_APPS, &pkgs, &count);

    const char *list = "System/Names";
    struct gsdb db;
    gsdb_init(&db);
    struct gsfs_node n;
    int err = gsfs_lookup(&fs, list, &n);
    bool exists = (err == GSFS_OK);
    if (err && err != GSFS_ERR_NOT_FOUND)
        die(list, err);
    if (exists && n.e.data.size) {
        char *old = malloc(n.e.data.size);
        i64 got = old ? gsfs_read(&fs, &n, GSFS_DATA, 0, old, n.e.data.size) : -1;
        /* A damaged list is only ever built from the packages, so it's
         * started again (as GS/OS does). */
        if (got < 0 || gsdb_parse(&db, old, (usize)got))
            fprintf(stderr, "mkvol: %s was damaged, so it's made again\n", list);
        free(old);
    }

    if (gsnames_update(&db, pkgs, count, NULL, (u64)time(NULL), &names_report) < 0)
        die("names: out of memory", 0);
    usize len;
    char *text = gsdb_text(&db, &len);
    if (!text)
        die("names: out of memory", 0);

    /* Hidden, -RUD- -R--- -R---: everyone reads it, only the system
     * (System/nameupdate runs as it) and admins change it. */
    if (!exists && (err = gsfs_create_path(&fs, list, "TXT", GSFS_F_INVISIBLE, &n)))
        die(list, err);
    if (exists && !(n.e.flags & GSFS_F_INVISIBLE) &&
        (err = gsfs_set_flags(&fs, &n, GSFS_F_INVISIBLE, 0)))
        die(list, err);
    if (exists && strncmp(n.e.type, "TXT", GSFS_TYPE_MAX) && (err = gsfs_set_type(&fs, &n, "TXT")))
        die(list, err);
    if ((err = gsfs_write_all(&fs, &n, GSFS_DATA, text, (u64)len)))
        die(list, err);
    free(text);
    gsdb_free(&db);
    free(pkgs);
}

/* ---- Checking the index ----
 * Every item in every folder must have its three records (file, owner,
 * group), the file record saying where it is; with nothing else in the
 * index, and the tree itself sound. */

static u64 ix_items, ix_wrong;

static void ix_expect(u8 kind, const u8 *a, const u8 *b, const void *value, usize vlen,
                      const char *name)
{
    u8 key[33];
    usize klen = b ? 33 : 17;
    key[0] = kind;
    memcpy(key + 1, a, 16);
    if (b)
        memcpy(key + 17, b, 16);
    struct btree_item *it = &fs.ix_item;
    int err = btree_get(&fs.ix, key, klen, it);
    if (err || it->value_len != vlen || memcmp(it->value, value, vlen)) {
        static const char *kinds[] = { "", "file", "owner", "group" };
        if (ix_wrong++ < 20)
            fprintf(stderr, "mkvol: index: %s: its %s record is %s\n", name, kinds[kind],
                    err ? "missing" : "wrong");
    }
}

static void ix_check_item(const struct gsfs_node *n)
{
    struct gsfs_ix_place place;
    memcpy(place.folder, n->folder, 16);
    place.slot = n->slot;
    ix_items++;
    ix_expect(GSFS_IX_FILE, n->e.id, NULL, &place, sizeof(place), n->e.name);
    ix_expect(GSFS_IX_OWNER, n->e.owner.b, n->e.id, NULL, 0, n->e.name);
    ix_expect(GSFS_IX_GROUP, n->e.group.b, n->e.id, NULL, 0, n->e.name);
}

static void ix_walk(const struct gsfs_node *folder, int depth)
{
    struct gsfs_node item;
    u64 pos = 0;
    int r;
    if (depth > 64)
        die("index: folders too deep", 0);
    while ((r = gsfs_folder_next(&fs, folder, &pos, &item)) == 1) {
        ix_check_item(&item);
        if (item.e.flags & GSFS_F_FOLDER)
            ix_walk(&item, depth + 1);
    }
    if (r < 0)
        die(folder->e.name, r);
}

static void check_index(void)
{
    if (!fs.ix_open || fs.ix_bad) {
        fprintf(stderr, "mkvol: the index can't be read\n");
        exit(1);
    }
    usize size = fs.ix.pages / 8 + 1;
    u8 *seen = malloc(size);
    int err = btree_check(&fs.ix, seen, size);
    free(seen);
    if (err) {
        fprintf(stderr, "mkvol: the index is damaged (%d)\n", err);
        exit(1);
    }
    struct gsfs_node root;
    gsfs_root(&fs, &root);
    ix_check_item(&root);
    ix_walk(&root, 0);
    u64 records = btree_count(&fs.ix);
    printf("Index: %llu items, %llu records in %u pages (%llu KB), %llu wrong, %llu extra.\n",
           (unsigned long long)ix_items, (unsigned long long)records, fs.ix.pages,
           (unsigned long long)(fs.sb.index.size / 1024), (unsigned long long)ix_wrong,
           (unsigned long long)(records > 3 * ix_items ? records - 3 * ix_items : 0));
    if (ix_wrong || records != 3 * ix_items)
        exit(1);
}

/* The last crash report (docs/system-log-spec.md), read straight from
 * the image: no mounting, nothing written, so it works whatever state
 * the disk is in. Exits 1 if there's no report. */
static int crash_log(const char *path)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        perror(path);
        return 2;
    }
    struct gsfs_super sb;
    static u8 block[GSFS_BLOCK_SIZE];
    if (pread(fd, block, GSFS_BLOCK_SIZE, (off_t)GSFS_SUPER_BLOCK * GSFS_BLOCK_SIZE) != GSFS_BLOCK_SIZE) {
        fprintf(stderr, "mkvol: can't read %s\n", path);
        return 2;
    }
    memcpy(&sb, block, sizeof(sb));
    if (memcmp(sb.magic, GSFS_MAGIC, 8) != 0) {
        fprintf(stderr, "mkvol: %s isn't a GS/OS 64 disk\n", path);
        return 2;
    }
    if (!sb.crash_blocks) {
        printf("This disk has no crash area yet (run make to add one).\n");
        return 1;
    }
    usize bytes = (usize)sb.crash_blocks * GSFS_BLOCK_SIZE;
    u8 *area = malloc(bytes + 1);
    if (!area || pread(fd, area, bytes, (off_t)(sb.crash_start * GSFS_BLOCK_SIZE)) != (ssize_t)bytes) {
        fprintf(stderr, "mkvol: can't read the crash area\n");
        return 2;
    }
    close(fd);
    struct gsfs_crash_head h;
    memcpy(&h, area, sizeof(h));
    if (!h.time || !h.length) {
        printf("No crash report: GS/OS 64 hasn't stopped on this disk.\n");
        return 1;
    }
    usize len = h.length < bytes - sizeof(h) ? h.length : bytes - sizeof(h);
    time_t when = (time_t)h.time;
    struct tm tm;
    gmtime_r(&when, &tm);
    char date[64];
    strftime(date, sizeof(date), "%d %b %Y, %H:%M:%S", &tm);
    bool waiting = memcmp(h.magic, GSFS_CRASH_MAGIC, 8) == 0;
    printf("Crash report from %s (after %llu.%03llu seconds running)\n", date,
           (unsigned long long)(h.uptime_ms / 1000), (unsigned long long)(h.uptime_ms % 1000));
    if (waiting && h.count > 1)
        printf("Not yet seen by GS/OS 64: it stopped %u times before one was saved; this is the last.\n", h.count);
    else if (waiting)
        printf("Not yet seen by GS/OS 64: the next start-up puts it in System/Logs.\n");
    else
        printf("Already saved in System/Logs as a Crash Log.\n");
    printf("\n");
    fwrite(area + sizeof(h), 1, len, stdout);
    if (len && area[sizeof(h) + len - 1] != '\n')
        printf("\n");
    free(area);
    return 0;
}

static void usage(void)
{
    fprintf(stderr,
        "usage:\n"
        "  mkvol new    <image> <size MB> <volume name>\n"
        "  mkvol volume <image> <new name>\n"
        "  mkvol move   <image> <path> <to folder>\n"
        "  mkvol rename <image> <path> <new name>\n"
        "  mkvol icon   <image> <package> <SVG file>\n"
        "  mkvol folder <image> <path>\n"
        "  mkvol add    <image> <Mac file> <path> [TYPE]   (no TYPE: worked out;\n"
        "               auto: worked out, and set on a file that's there too)\n"
        "  mkvol get    <image> <path> <Mac file>\n"
        "  mkvol list   <image> [path]\n"
        "  mkvol delete <image> <path>\n"
        "  mkvol defrag <image> [path]\n"
        "  mkvol app    <image> <path> <Mac binary> <binary name> [aliases] [description]\n"
        "  mkvol setting <image> <package> <name> [value]   (no value: take it out)\n"
        "  mkvol licence <image> <package> <n> <name> <file>\n"
        "  mkvol runlist <image> <package> <name> [value]   (keeps a change made in GS/OS)\n"
        "  mkvol names  <image>\n"
        "  mkvol index  <image>\n"
        "  mkvol id     <image> <path>      (the item's id)\n"
        "  mkvol find   <image> <id>        (the item's path, through the index)\n"
        "  mkvol access <image> <path> \"CRUD- -R--- -R---\" [run-as-owner]\n"
        "  mkvol owner  <image> <path> <owner> <group>\n"
        "  mkvol crash-area <image>          (set aside the crash report's blocks, if missing)\n"
        "  mkvol crash-log  <image>          (print the last crash report)\n"
        "  mkvol swap-area <image> <size MB> (reserve swap blocks, if missing)\n"
        "  mkvol lock   <image> <path>\n"
        "  mkvol unlock <image> <path>\n");
    exit(2);
}

int main(int argc, char **argv)
{
    if (argc < 3)
        usage();
    const char *stop = getenv("MKVOL_STOP_AFTER_WRITES");
    if (stop)
        stop_after = atol(stop);
    const char *cmd = argv[1];
    const char *image = argv[2];
    int err;

    if (!strcmp(cmd, "crash-log") && argc == 3)
        return crash_log(image);
    if (!strcmp(cmd, "new") && argc == 5) {
        open_image(image, true, strtoull(argv[3], NULL, 10));
        fs.new_id = new_file_id;
        if ((err = gsfs_format(&fs, &dev, argv[4], clock_now)))
            die("format", err);
    } else if (!strcmp(cmd, "crash-area") && argc == 3) {
        mount_image(image);
        if ((err = gsfs_crash_area(&fs, GSFS_CRASH_BLOCKS)))
            die("crash area", err);
    } else if (!strcmp(cmd, "swap-area") && argc == 4) {
        const u64 blocks_per_mb = 1024 * 1024 / GSFS_BLOCK_SIZE;
        char *end;
        errno = 0;
        u64 mb = strtoull(argv[3], &end, 10);
        if (errno || argv[3][0] < '0' || argv[3][0] > '9' || *end ||
            !mb || mb > UINT64_MAX / blocks_per_mb)
            usage();
        mount_image(image);
        if ((err = gsfs_swap_area(&fs, mb * blocks_per_mb)))
            die("swap area", err);
    } else if (!strcmp(cmd, "volume") && argc == 4) {
        mount_image(image);
        if ((err = gsfs_rename_volume(&fs, argv[3])))
            die(argv[3], err);
    } else if (!strcmp(cmd, "move") && argc == 5) {
        /* The folder is made if it's missing. A package keeps its id and
         * its run lists, as it's the same folder. */
        mount_image(image);
        struct gsfs_node n, to;
        if ((err = gsfs_lookup(&fs, argv[3], &n)))
            die(argv[3], err);
        err = gsfs_lookup(&fs, argv[4], &to);
        if (err == GSFS_ERR_NOT_FOUND)
            err = gsfs_create_path(&fs, argv[4], NULL, GSFS_F_FOLDER, &to);
        if (err)
            die(argv[4], err);
        if ((err = gsfs_move(&fs, &n, &to, n.e.name)))
            die(argv[3], err);
    } else if (!strcmp(cmd, "rename") && argc == 5) {
        /* A new name in the same folder. A package keeps its id and its
         * run lists, as it's the same folder. */
        mount_image(image);
        struct gsfs_node n, in;
        char folder[1024];
        snprintf(folder, sizeof(folder), "%s", argv[3]);
        char *slash = strrchr(folder, '/');
        if (slash)
            *slash = 0;
        else
            folder[0] = 0;
        if ((err = gsfs_lookup(&fs, argv[3], &n)))
            die(argv[3], err);
        if ((err = gsfs_lookup(&fs, folder, &in)))
            die(folder, err);
        if ((err = gsfs_move(&fs, &n, &in, argv[4])))
            die(argv[3], err);
    } else if (!strcmp(cmd, "icon") && argc == 5) {
        /* An app's icon: the hidden file Icon at the top of its package,
         * an SVG of at most 64 KB (docs/names-spec.md, Icon). */
        mount_image(image);
        struct gsfs_node pkg, n;
        if ((err = gsfs_lookup(&fs, argv[3], &pkg)))
            die(argv[3], err);
        if (!(pkg.e.flags & GSFS_F_FOLDER) || strncmp(pkg.e.type, "APP", GSFS_TYPE_MAX) != 0) {
            fprintf(stderr, "mkvol: %s isn't an app package\n", argv[3]);
            return 1;
        }
        u64 len;
        char *data = slurp(argv[4], &len);
        if (len > 64 * 1024 || !memmem(data, len, "<svg", 4)) {
            fprintf(stderr, "mkvol: %s isn't an SVG of 64 KB or less\n", argv[4]);
            return 1;
        }
        char path[2 * GSFS_NAME_MAX + 8];
        snprintf(path, sizeof(path), "%s/Icon", argv[3]);
        err = gsfs_lookup(&fs, path, &n);
        if (err == GSFS_ERR_NOT_FOUND)
            err = gsfs_create_path(&fs, path, "SVG", 0, &n);
        if (!err && strncmp(n.e.type, "SVG", GSFS_TYPE_MAX) != 0)
            err = gsfs_set_type(&fs, &n, "SVG");
        if (!err)
            err = gsfs_write_all(&fs, &n, GSFS_DATA, data, len);
        if (!err && !(n.e.flags & GSFS_F_INVISIBLE))
            err = gsfs_set_flags(&fs, &n, GSFS_F_INVISIBLE, 0);
        if (err)
            die(path, err);
        free(data);
    } else if (!strcmp(cmd, "folder") && argc == 4) {
        mount_image(image);
        struct gsfs_node n;
        err = gsfs_create_path(&fs, argv[3], NULL, GSFS_F_FOLDER, &n);
        if (err && err != GSFS_ERR_EXISTS)
            die(argv[3], err);
    } else if (!strcmp(cmd, "add") && (argc == 5 || argc == 6)) {
        mount_image(image);
        u64 len;
        void *data = slurp(argv[3], &len);
        bool given = argc == 6 && strcmp(argv[5], "auto") != 0;
        const char *type = given ? argv[5] : detect_type(argv[3], data, len);
        if (argc == 5)
            printf("%s: type %s\n", argv[4], type);
        struct gsfs_node n;
        bool created = false;
        err = gsfs_lookup(&fs, argv[4], &n);
        if (err == GSFS_ERR_NOT_FOUND) {
            err = gsfs_create_path(&fs, argv[4], type, 0, &n);
            created = (err == GSFS_OK);
        }
        if (err)
            die(argv[4], err);

        /* Updating a locked file (like the system's commands): unlock it,
         * write the new version, lock it again, as an installer would. */
        bool was_locked = (n.e.flags & GSFS_F_LOCKED) != 0;
        n.e.flags &= ~(u32)GSFS_F_LOCKED;
        /* Replacing a file: a type given on purpose (or "auto") wins over the old one. */
        if (!created && argc == 6 && strncmp(n.e.type, type, GSFS_TYPE_MAX) != 0 &&
            (err = gsfs_set_type(&fs, &n, type)))
            die(argv[4], err);
        /* Programs must be runnable, even ones added by an older mkvol. */
        if (!strcmp(type, "BIN") || !strcmp(type, "SYS"))
            n.e.permissions = (u16)((n.e.permissions & GSFS_A_RUN_AS_OWNER) | GSFS_A_NEW_PROGRAM);
        if ((err = gsfs_write_all(&fs, &n, GSFS_DATA, data, len))) {
            if (created)
                gsfs_delete(&fs, &n);     /* don't leave an empty file behind */
            die(argv[4], err);
        }
        if (was_locked && (err = gsfs_set_flags(&fs, &n, GSFS_F_LOCKED, 0)))
            die(argv[4], err);
        free(data);
    } else if ((!strcmp(cmd, "lock") || !strcmp(cmd, "unlock")) && argc == 4) {
        mount_image(image);
        struct gsfs_node n;
        if ((err = gsfs_lookup(&fs, argv[3], &n)))
            die(argv[3], err);
        err = !strcmp(cmd, "lock") ? gsfs_set_flags(&fs, &n, GSFS_F_LOCKED, 0)
                                   : gsfs_set_flags(&fs, &n, 0, GSFS_F_LOCKED);
        if (err)
            die(argv[3], err);
    } else if (!strcmp(cmd, "get") && argc == 5) {
        mount_image(image);
        struct gsfs_node n;
        if ((err = gsfs_lookup(&fs, argv[3], &n)))
            die(argv[3], err);
        void *buf = malloc(n.e.data.size ? n.e.data.size : 1);
        if (gsfs_read(&fs, &n, GSFS_DATA, 0, buf, n.e.data.size) < 0)
            die(argv[3], GSFS_ERR_IO);
        FILE *f = fopen(argv[4], "wb");
        if (!f || fwrite(buf, 1, n.e.data.size, f) != n.e.data.size) {
            perror(argv[4]);
            return 1;
        }
        fclose(f);
    } else if (!strcmp(cmd, "delete") && argc == 4) {
        mount_image(image);
        struct gsfs_node n;
        if ((err = gsfs_lookup(&fs, argv[3], &n)) || (err = gsfs_delete(&fs, &n)))
            die(argv[3], err);
    } else if (!strcmp(cmd, "defrag") && (argc == 3 || argc == 4)) {
        mount_image(image);
        struct gsfs_node start;
        if ((err = gsfs_lookup(&fs, argc == 4 ? argv[3] : "", &start)))
            die("defrag", err);
        defrag_folder(&start, 0);
        printf("Checked %llu files: %llu in pieces, %llu made whole.\n",
               (unsigned long long)seen, (unsigned long long)fragmented,
               (unsigned long long)fixed);
        printf("Compacted %llu folders: %llu KB given back.\n",
               (unsigned long long)compacted, (unsigned long long)(given_back * 4));
    } else if ((!strcmp(cmd, "access") && (argc == 5 || argc == 6)) || (!strcmp(cmd, "owner") && argc == 6)) {
        mount_image(image);
        struct gsfs_node n;
        if ((err = gsfs_lookup(&fs, argv[3], &n)))
            die(argv[3], err);
        if (!strcmp(cmd, "access")) {
            i64 a = access_parse(argv[4]);
            if (a < 0 || (argc == 6 && strcmp(argv[5], "run-as-owner"))) {
                fprintf(stderr, "mkvol: access should look like \"CRUD- -R--- -R---\"\n");
                return 2;
            }
            n.e.permissions = (u16)(a | (argc == 6 ? GSFS_A_RUN_AS_OWNER : 0));
        } else if (!builtin_word(argv[4], strlen(argv[4]), false, &n.e.owner) ||
                   !builtin_word(argv[5], strlen(argv[5]), true, &n.e.group)) {
            fprintf(stderr, "mkvol: owner: give ids, or system and a built-in group\n");
            return 2;
        }
        if ((err = gsfs_save(&fs, &n)))
            die(argv[3], err);
    } else if (!strcmp(cmd, "app") && argc >= 6 && argc <= 8) {
        /* An application package: a folder of type APP holding the
         * binary and a hidden package.info naming it. */
        mount_image(image);
        const char *app = argv[3], *bin_name = argv[5];
        struct gsfs_node pkg, n;
        err = gsfs_lookup(&fs, app, &pkg);
        if (err == GSFS_OK && !(pkg.e.flags & GSFS_F_FOLDER)) {
            /* Older disks have each command as a plain program where its
             * package now goes. Replace it (it's locked, so unlock it
             * first). Anything else in the way is left for a person. */
            if (strncmp(pkg.e.type, "BIN", GSFS_TYPE_MAX)) {
                fprintf(stderr, "mkvol: %s is a %.*s file, not a program: move it "
                        "out of the way first\n", app, GSFS_TYPE_MAX, pkg.e.type);
                exit(1);
            }
            if ((err = gsfs_set_flags(&fs, &pkg, 0, GSFS_F_LOCKED)) ||
                (err = gsfs_delete(&fs, &pkg)))
                die(app, err);
            printf("%s: the plain program is now a package\n", app);
            err = GSFS_ERR_NOT_FOUND;
        } else if (err == GSFS_OK && strncmp(pkg.e.type, "APP", GSFS_TYPE_MAX)) {
            fprintf(stderr, "mkvol: %s is a folder, not a package (APP)\n", app);
            exit(1);
        }
        if (err == GSFS_ERR_NOT_FOUND)
            err = gsfs_create_path(&fs, app, "APP", GSFS_F_FOLDER, &pkg);
        if (err)
            die(app, err);

        char path[1024];
        u64 len;
        void *data = slurp(argv[4], &len);
        snprintf(path, sizeof(path), "%s/%s", app, bin_name);
        if (gsfs_lookup(&fs, path, &n) == GSFS_ERR_NOT_FOUND &&
            (err = gsfs_create_path(&fs, path, "BIN", 0, &n)))
            die(path, err);
        /* A locked binary (every command's is) is unlocked, updated and
         * locked again, as mkvol add does. */
        bool was_locked = (n.e.flags & GSFS_F_LOCKED) != 0;
        n.e.flags &= ~(u32)GSFS_F_LOCKED;
        if ((err = gsfs_write_all(&fs, &n, GSFS_DATA, data, len)))
            die(path, err);
        if (was_locked && (err = gsfs_set_flags(&fs, &n, GSFS_F_LOCKED, 0)))
            die(path, err);
        free(data);

        write_package_info(app, bin_name, argc >= 7 ? argv[6] : NULL,
                           argc == 8 ? argv[7] : NULL);
    } else if (!strcmp(cmd, "licence") && argc == 7) {
        /* A licence's text into the package's hidden Licences folder, as
         * TXT, and its two lines into package.info (names-spec, "About
         * the app"). It's saved as "Licence N.txt": many are called
         * COPYING on the Mac. */
        mount_image(image);
        int number = atoi(argv[4]);
        if (number < 1) {
            fprintf(stderr, "mkvol: licence numbers start at 1\n");
            exit(1);
        }
        u64 len;
        void *data = slurp(argv[6], &len);
        char base[32];
        snprintf(base, sizeof(base), "Licence %d.txt", number);
        char folder[1024], path[1200], rel[300], key[64];
        snprintf(folder, sizeof(folder), "%s/Licences", argv[3]);
        struct gsfs_node n;
        err = gsfs_create_path(&fs, folder, NULL, GSFS_F_FOLDER | GSFS_F_INVISIBLE, &n);
        if (err && err != GSFS_ERR_EXISTS)
            die(folder, err);
        snprintf(path, sizeof(path), "%s/%s", folder, base);
        err = gsfs_lookup(&fs, path, &n);
        if (err == GSFS_ERR_NOT_FOUND)
            err = gsfs_create_path(&fs, path, "TXT", 0, &n);
        if (err || (err = gsfs_write_all(&fs, &n, GSFS_DATA, data, len)))
            die(path, err);
        free(data);
        snprintf(rel, sizeof(rel), "Licences/%s", base);
        snprintf(key, sizeof(key), "licence %d name", number);
        set_package_setting(argv[3], key, argv[5]);
        snprintf(key, sizeof(key), "licence %d file", number);
        set_package_setting(argv[3], key, rel);
    } else if (!strcmp(cmd, "setting") && (argc == 5 || argc == 6)) {
        mount_image(image);
        set_package_setting(argv[3], argv[4], argc == 6 ? argv[5] : "");
    } else if (!strcmp(cmd, "runlist") && (argc == 5 || argc == 6) &&
               (!strcmp(argv[4], "run groups") || !strcmp(argv[4], "run people"))) {
        mount_image(image);
        set_package_run_list(argv[3], argv[4], argc == 6 ? argv[5] : "");
    } else if (!strcmp(cmd, "names") && argc == 3) {
        mount_image(image);
        update_names();
    } else if (!strcmp(cmd, "index") && argc == 3) {
        mount_image(image);
        check_index();
    } else if (!strcmp(cmd, "id") && argc == 4) {
        mount_image(image);
        struct gsfs_node n;
        if ((err = gsfs_lookup(&fs, argv[3], &n)))
            die(argv[3], err);
        char text[GS_ID_TEXT_SIZE];
        gs_id_text((const gs_id *)n.e.id, text);
        printf("%s\n", text);
    } else if (!strcmp(cmd, "find") && argc == 4) {
        mount_image(image);
        fs.ix_rebuilt = false;        /* mounting has said so already */
        gs_id id;
        struct gsfs_node n;
        char path[4096];
        if (!gs_id_parse(argv[3], strlen(argv[3]), &id)) {
            fprintf(stderr, "mkvol: \"%s\" isn't an id (like 01a24ced-49c9-7878-adb2-b670cd6bbd0b)\n",
                    argv[3]);
            return 2;
        }
        if ((err = gsfs_find_id(&fs, id.b, &n, NULL, NULL, path, sizeof(path))))
            die(argv[3], err);
        if (fs.ix_rebuilt)
            fprintf(stderr, "mkvol: the index was wrong, so it was built again: %llu items\n",
                    (unsigned long long)fs.ix_items);
        printf("%s\n", path);
    } else if ((!strcmp(cmd, "owned") || !strcmp(cmd, "grouped")) && argc == 4) {
        mount_image(image);
        fs.ix_rebuilt = false;
        gs_id who;
        if (!builtin_word(argv[3], strlen(argv[3]), !strcmp(cmd, "grouped"), &who)) {
            fprintf(stderr, "mkvol: \"%s\" isn't an id, or system or a built-in group\n", argv[3]);
            return 2;
        }
        int kind = !strcmp(cmd, "owned") ? GSFS_IX_OWNER : GSFS_IX_GROUP;
        u8 cursor[16];
        struct gsfs_node n;
        char path[4096];
        u64 count = 0;
        for (err = gsfs_held_next(&fs, kind, who.b, cursor, true, &n); !err;
             err = gsfs_held_next(&fs, kind, who.b, cursor, false, &n)) {
            if ((err = gsfs_find_id(&fs, n.e.id, &n, NULL, NULL, path, sizeof(path))))
                break;
            printf("%s\n", path);
            count++;
        }
        if (err != GSFS_ERR_NOT_FOUND)
            die(argv[3], err);
        if (fs.ix_rebuilt)
            fprintf(stderr, "mkvol: the index was wrong, so it was built again: %llu items\n",
                    (unsigned long long)fs.ix_items);
        fprintf(stderr, "%llu items\n", (unsigned long long)count);
    } else if (!strcmp(cmd, "list") && (argc == 3 || argc == 4)) {
        mount_image(image);
        list(argc == 4 ? argv[3] : "");
    } else {
        usage();
    }

    close(image_fd);
    /* A change the index couldn't follow: the folders are right, but the
     * index has to be built again (gsfs.c). Never let it pass quietly. */
    if (fs.ix_bad) {
        fprintf(stderr, "mkvol: the index no longer matches the folders\n");
        return 1;
    }
    return 0;
}
