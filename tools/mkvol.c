/* mkvol: make and fill GS/OS 64 disk images on your Mac.
 * Uses exactly the same filesystem code as GS/OS 64 itself.
 *
 *   mkvol new    <image> <size MB> <volume name>
 *   mkvol folder <image> <path>
 *   mkvol add    <image> <Mac file> <path> <TYPE>
 *   mkvol get    <image> <path> <Mac file>
 *   mkvol list   <image> [path]
 *   mkvol delete <image> <path>
 *   mkvol defrag <image> [path]   make every fragmented file whole again
 *   mkvol access <image> <path> "<owner> <group> <everyone>" [run-as-owner]
 *                e.g. "-RUDX -R--X -R--X" (C R U D X for each)
 *   mkvol owner  <image> <path> <uid> <group>
 *   mkvol lock   <image> <path>   (or unlock) the ProDOS lock
 *   mkvol app    <image> <path> <Mac binary> <binary name>
 *                make an application package (an APP folder)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
#include "gsfs.h"
#include "access_text.h"
#include "filetypes.h"

static int image_fd = -1;
static struct gsfs fs;

static int file_read(struct block_device *d, u64 sector, u32 count, void *buf)
{
    (void)d;
    ssize_t want = (ssize_t)count * SECTOR_SIZE;
    return pread(image_fd, buf, (size_t)want, (off_t)(sector * SECTOR_SIZE)) == want ? 0 : -1;
}

static int file_write(struct block_device *d, u64 sector, u32 count, const void *buf)
{
    (void)d;
    ssize_t want = (ssize_t)count * SECTOR_SIZE;
    return pwrite(image_fd, buf, (size_t)want, (off_t)(sector * SECTOR_SIZE)) == want ? 0 : -1;
}

static u64 clock_now(void) { return (u64)time(NULL); }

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
    int err = gsfs_mount(&fs, &dev, clock_now);
    if (!err && gsfs_needs_upgrade(&fs) && !(err = gsfs_upgrade(&fs)))
        fprintf(stderr, "%s: upgraded to the new access letters (C R U D X)\n", path);
    if (err)
        die(path, err);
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

static void usage(void)
{
    fprintf(stderr,
        "usage:\n"
        "  mkvol new    <image> <size MB> <volume name>\n"
        "  mkvol folder <image> <path>\n"
        "  mkvol add    <image> <Mac file> <path> [TYPE]   (no TYPE: worked out)\n"
        "  mkvol get    <image> <path> <Mac file>\n"
        "  mkvol list   <image> [path]\n"
        "  mkvol delete <image> <path>\n"
        "  mkvol defrag <image> [path]\n"
        "  mkvol app    <image> <path> <Mac binary> <binary name>\n"
        "  mkvol access <image> <path> \"CRUD- -R--- -R---\" [run-as-owner]\n"
        "  mkvol owner  <image> <path> <uid> <group>\n"
        "  mkvol lock   <image> <path>\n"
        "  mkvol unlock <image> <path>\n");
    exit(2);
}

int main(int argc, char **argv)
{
    if (argc < 3)
        usage();
    const char *cmd = argv[1];
    const char *image = argv[2];
    int err;

    if (!strcmp(cmd, "new") && argc == 5) {
        open_image(image, true, strtoull(argv[3], NULL, 10));
        if ((err = gsfs_format(&fs, &dev, argv[4], clock_now)))
            die("format", err);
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
        const char *type = argc == 6 ? argv[5] : detect_type(argv[3], data, len);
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
        /* Replacing a file: a type given on purpose wins over the old one. */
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
        } else {
            n.e.owner = (u32)strtoul(argv[4], NULL, 10);
            n.e.group = (u32)strtoul(argv[5], NULL, 10);
        }
        if ((err = gsfs_save(&fs, &n)))
            die(argv[3], err);
    } else if (!strcmp(cmd, "app") && argc == 6) {
        /* An application package: a folder of type APP holding the
         * binary and a hidden package.info naming it. Replaces any old one. */
        mount_image(image);
        const char *app = argv[3], *bin_name = argv[5];
        struct gsfs_node pkg, n;
        err = gsfs_lookup(&fs, app, &pkg);
        if (err == GSFS_ERR_NOT_FOUND)
            err = gsfs_create_path(&fs, app, "APP", GSFS_F_FOLDER, &pkg);
        if (err)
            die(app, err);

        char path[1024], info[300];
        u64 len;
        void *data = slurp(argv[4], &len);
        snprintf(path, sizeof(path), "%s/%s", app, bin_name);
        if (gsfs_lookup(&fs, path, &n) == GSFS_ERR_NOT_FOUND &&
            (err = gsfs_create_path(&fs, path, "BIN", 0, &n)))
            die(path, err);
        if ((err = gsfs_write_all(&fs, &n, GSFS_DATA, data, len)))
            die(path, err);
        free(data);

        int ilen = snprintf(info, sizeof(info), "binary: %s\n", bin_name);
        snprintf(path, sizeof(path), "%s/package.info", app);
        if (gsfs_lookup(&fs, path, &n) == GSFS_ERR_NOT_FOUND &&
            (err = gsfs_create_path(&fs, path, "TXT", GSFS_F_INVISIBLE, &n)))
            die(path, err);
        if ((err = gsfs_write_all(&fs, &n, GSFS_DATA, info, (u64)ilen)))
            die(path, err);
    } else if (!strcmp(cmd, "list") && (argc == 3 || argc == 4)) {
        mount_image(image);
        list(argc == 4 ? argv[3] : "");
    } else {
        usage();
    }

    close(image_fd);
    return 0;
}
