/* mount: browse a read-only Apple II disk image.
 *
 * Its package.info (read by the Makefile):
 *   description = Browse a read-only disk image
 */

#include "gs.h"

#define BLOCK_BYTES 512
#define SECTOR_BYTES 256
#define FLOPPY_TRACKS 35
#define MAX_IMAGE_BYTES (32 * 1024 * 1024 + 64 * 1024)

enum image_format { PRODOS, APPLE_DOS };

struct image {
    const u8 *data;
    u64 size;
    enum image_format format;
    int sectors_per_track;
    bool dos_order;
    bool dos_catalog_in_prodos_order;
};

static unsigned le16(const u8 *p)
{
    return p[0] | (unsigned)p[1] << 8;
}

static u32 le32(const u8 *p)
{
    return le16(p) | (u32)le16(p + 2) << 16;
}

static bool ends_with(const char *path, const char *suffix)
{
    usize len = strlen(path), n = strlen(suffix);
    if (len < n)
        return false;
    path += len - n;
    for (; *suffix; path++, suffix++) {
        char ch = *path;
        if (ch >= 'A' && ch <= 'Z')
            ch += 'a' - 'A';
        if (ch != *suffix)
            return false;
    }
    return true;
}

/* Convert either way between these two orders on a 16-sector track. */
static const u8 sector_order[] = {0, 14, 13, 12, 11, 10, 9, 8,
                                  7, 6, 5, 4, 3, 2, 1, 15};

static bool prodos_block(const struct image *img, unsigned block, u8 *out)
{
    if ((u64)block * BLOCK_BYTES + BLOCK_BYTES > img->size)
        return false;
    if (img->dos_order) {
        const u8 *track = img->data + (block / 8) * 16 * SECTOR_BYTES;
        unsigned sector = (block % 8) * 2;
        memcpy(out, track + sector_order[sector] * SECTOR_BYTES, SECTOR_BYTES);
        memcpy(out + SECTOR_BYTES, track + sector_order[sector + 1] * SECTOR_BYTES,
               SECTOR_BYTES);
    } else {
        memcpy(out, img->data + block * BLOCK_BYTES, BLOCK_BYTES);
    }
    return true;
}

static bool is_prodos(struct image *img)
{
    u8 block[BLOCK_BYTES];
    if (!prodos_block(img, 2, block))
        return false;
    const u8 *header = block + 4;
    unsigned blocks = le16(header + 37);
    unsigned bitmap = le16(header + 35);
    if (le16(block) || (header[0] >> 4) != 15 || !(header[0] & 15) ||
        header[31] != 39 || header[32] != 13 ||
        bitmap < 3 || bitmap >= blocks || blocks > img->size / BLOCK_BYTES)
        return false;
    img->size = (u64)blocks * BLOCK_BYTES;
    return true;
}

static const u8 *dos_sector(const struct image *img, unsigned track,
                            unsigned sector)
{
    if (track >= FLOPPY_TRACKS || sector >= (unsigned)img->sectors_per_track)
        return NULL;
    if (img->dos_catalog_in_prodos_order)
        sector = sector_order[sector];
    return img->data + (track * img->sectors_per_track + sector) * SECTOR_BYTES;
}

static bool is_dos(struct image *img, bool prodos_order)
{
    unsigned sectors = img->size / (FLOPPY_TRACKS * SECTOR_BYTES);
    if ((sectors != 13 && sectors != 16) ||
        img->size != sectors * FLOPPY_TRACKS * SECTOR_BYTES)
        return false;
    if (prodos_order && sectors != 16)
        return false;
    img->sectors_per_track = sectors;
    img->dos_catalog_in_prodos_order = prodos_order;
    const u8 *vtoc = dos_sector(img, 17, 0);
    if (vtoc[0x34] != FLOPPY_TRACKS || vtoc[0x35] != sectors ||
        le16(vtoc + 0x36) != SECTOR_BYTES || vtoc[0x27] != 122 ||
        !vtoc[1] || !dos_sector(img, vtoc[1], vtoc[2]))
        return false;
    img->format = APPLE_DOS;
    return true;
}

static bool detect_image(struct image *img, const char *path)
{
    if (img->size >= 4 && !memcmp(img->data, "2IMG", 4)) {
        if (img->size < 64)
            return false;
        unsigned header = le16(img->data + 8);
        u32 format = le32(img->data + 12);
        u32 offset = le32(img->data + 24), bytes = le32(img->data + 28);
        if (header < 64 || offset < header || (u64)offset + bytes > img->size ||
            !bytes || format > 1)
            return false;
        img->data += offset;
        img->size = bytes;
        if (format == 1)
            return is_prodos(img) || is_dos(img, true);
        if (is_dos(img, false))
            return true;
        img->dos_order = img->size == FLOPPY_TRACKS * 16 * SECTOR_BYTES;
        return img->dos_order && is_prodos(img);
    }

    if (img->size == FLOPPY_TRACKS * 16 * SECTOR_BYTES) {
        img->dos_order = ends_with(path, ".do") || ends_with(path, ".dsk");
        if (is_prodos(img) || is_dos(img, !img->dos_order))
            return true;
        img->dos_order = !img->dos_order;
        return is_prodos(img) || is_dos(img, !img->dos_order);
    }
    return is_prodos(img) || is_dos(img, false);
}

static void disk_name(char *out, const u8 *bytes, unsigned len, bool dos)
{
    for (unsigned i = 0; i < len; i++) {
        unsigned ch = dos ? bytes[i] & 0x7f : bytes[i];
        /* Early DOS catalogues can store letters as inverse video. */
        if (dos && ch < 32)
            ch += 64;
        out[i] = ch >= 32 && ch <= 126 ? (char)ch : '?';
    }
    while (dos && len && out[len - 1] == ' ')
        len--;
    out[len] = 0;
}

/* With a name, look up a subdirectory. Without one, print the catalogue. */
static int prodos_folder(const struct image *img, unsigned first,
                         const char *name, usize len)
{
    u8 seen[8192] = {0};
    u8 data[BLOCK_BYTES];
    unsigned previous = 0;
    for (unsigned block = first; block; block = le16(data + 2)) {
        if (block >= img->size / BLOCK_BYTES || seen[block / 8] & (1 << (block % 8)) ||
            !prodos_block(img, block, data) || le16(data) != previous)
            return GS_ERR_BAD_FORMAT;
        seen[block / 8] |= 1 << (block % 8);
        if (block == first) {
            unsigned storage = data[4] >> 4;
            if (storage != (first == 2 ? 15 : 14) || data[35] != 39 || data[36] != 13)
                return GS_ERR_BAD_FORMAT;
        }
        for (int i = block == first ? 1 : 0; i < 13; i++) {
            const u8 *entry = data + 4 + 39 * i;
            unsigned storage = entry[0] >> 4, count = entry[0] & 15;
            if (!storage || !count)
                continue;
            char label[16];
            disk_name(label, entry + 1, count, false);
            if (!name)
                printf("  %s%s\n", label, storage == 13 ? "/" : "");
            else if (storage == 13 && count == len && !memcmp(label, name, len)) {
                unsigned child = le16(entry + 17);
                return child > 2 ? (int)child : GS_ERR_BAD_FORMAT;
            }
        }
        previous = block;
    }
    return name ? GS_ERR_NOT_FOUND : GS_OK;
}

static int dos_catalog(const struct image *img)
{
    bool seen[FLOPPY_TRACKS][16] = {{false}};
    const u8 *vtoc = dos_sector(img, 17, 0);
    unsigned track = vtoc[1], sector = vtoc[2];
    while (track) {
        const u8 *data = dos_sector(img, track, sector);
        if (!data || seen[track][sector])
            return GS_ERR_BAD_FORMAT;
        seen[track][sector] = true;
        for (int i = 0; i < 7; i++) {
            const u8 *entry = data + 11 + 35 * i;
            if (!entry[0] || entry[0] == 0xff)
                continue;
            char label[31];
            disk_name(label, entry + 3, 30, true);
            printf("  %s\n", label);
        }
        track = data[1];
        sector = data[2];
    }
    return GS_OK;
}

static int list_folder(const struct image *img, const char *path)
{
    while (*path == '/')
        path++;
    if (img->format == APPLE_DOS)
        return *path ? GS_ERR_NOT_FOUND : dos_catalog(img);

    unsigned block = 2;
    while (*path) {
        const char *end = strchr(path, '/');
        usize len = end ? (usize)(end - path) : strlen(path);
        char name[16];
        if (len >= sizeof(name))
            return GS_ERR_NOT_FOUND;
        for (usize i = 0; i < len; i++)
            name[i] = path[i] >= 'a' && path[i] <= 'z' ? path[i] - 'a' + 'A' : path[i];
        int next = prodos_folder(img, block, name, len);
        if (next < 0)
            return next;
        block = (unsigned)next;
        path += len;
        while (*path == '/')
            path++;
    }
    return prodos_folder(img, block, NULL, 0);
}

static int browse(const struct image *img, const char *folder)
{
    int err = list_folder(img, folder ? folder : "/");
    if (err)
        printf("mount: %s\n", err == GS_ERR_BAD_FORMAT ?
               "damaged directory" : gs_error_text(err));
    if (folder || err)
        return err;

    printf("Enter a folder path to list it, or press Return to eject.\n");
    char path[512];
    for (;;) {
        printf("mount> ");
        if (gs_read_line(path, sizeof(path), false) < 0 || !path[0])
            return GS_OK;
        err = list_folder(img, path);
        if (err)
            printf("mount: %s\n", err == GS_ERR_BAD_FORMAT ?
                   "damaged directory" : gs_error_text(err));
    }
}

int main(int argc, char **argv)
{
    if (argc < 2 || argc > 3) {
        printf("Usage: mount <disk image> [folder to list]\n");
        return 1;
    }
    struct gs_file_info info;
    int err = gs_info(argv[1], &info);
    if (err) {
        printf("mount: %s\n", gs_error_text(err));
        return 1;
    }
    if (info.flags & GS_FLAG_FOLDER || !info.size || info.size > MAX_IMAGE_BYTES) {
        printf("mount: expected a disk image file up to %u bytes\n", MAX_IMAGE_BYTES);
        return 1;
    }

    u8 *data = gs_new_memory(info.size);
    if (!data) {
        printf("mount: not enough memory for the image\n");
        return 1;
    }
    int fd = gs_open(argv[1], GS_OPEN_READ, NULL);
    u64 used = 0;
    if (fd >= 0) {
        while (used < info.size) {
            u64 remaining = info.size - used;
            u64 chunk = remaining > 64 * 1024 ? 64 * 1024 : remaining;
            i64 n = gs_read(fd, data + used, chunk);
            if (n <= 0)
                break;
            used += (u64)n;
        }
        gs_close(fd);
    }

    struct image img = {.data = data, .size = used};
    if (fd < 0)
        printf("mount: %s\n", gs_error_text(fd));
    else if (used != info.size)
        printf("mount: could not read the complete image\n");
    else if (used >= 4 && (!memcmp(data, "WOZ1", 4) || !memcmp(data, "WOZ2", 4)))
        printf("mount: WOZ track decoding is not supported yet\n");
    else if (!detect_image(&img, argv[1]))
        printf("mount: unrecognized or damaged disk image\n");
    else {
        if (img.format == APPLE_DOS)
            printf("Apple DOS (%d sectors per track), read-only\n", img.sectors_per_track);
        else
            printf("ProDOS, read-only\n");
        err = browse(&img, argc == 3 ? argv[2] : NULL);
        gs_free_memory(data);
        return err != GS_OK;
    }
    gs_free_memory(data);
    return 1;
}
