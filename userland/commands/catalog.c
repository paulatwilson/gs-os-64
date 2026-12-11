/* catalog (cat): list a folder, like ProDOS CATALOG.
 *   cat              short listing of the current folder
 *   cat -v [folder]  full listing: type, size, modified, owner, group, access
 *                    (the size counts both forks, data and resources;
 *                    an APP package shows the total of everything in it)
 *   cat -h           include hidden files
 *   cat -i           show each item's file id (with -v, on a line of its own)
 * Letters go together in any order: cat -vi, cat -ivh.
 *
 * Each row starts with two spaces. Before them goes a GS/Term code
 * naming the item's icon (ESC ] 6464 ; icon ; <fallback> ; <path> ST),
 * so on the screen GS/Term draws the icon in those two cells. The serial
 * line skips the code and shows the spaces, as before.
 *
 * Names are coloured by type: each person's own file colours, from their
 * System Settings (the File Colours panel, or by hand for any type; see
 * settings.h). Without one, a type has its default: folders white, APP
 * orange, SYS blue, BIN green, TXT purple, JSON yellow, DAT grey, and
 * other types plain.
 *
 * Access is three blocks of letters: the owner, the group, then everyone
 * else. Each is C R U D X: create (in a folder), read, update, delete,
 * run. A letter in green is allowed; a grey dash is not.
 *
 * Its package.info (read by the Makefile):
 *   aliases = cat
 *   description = List a folder; -v for full details, -h for hidden files, -i for file ids
 */

#include "gs.h"
#include "gs_id.h"
#include "accounts.h"
#include "access_text.h"
#include "settings.h"
#include "timezone.h"
#include "icons.h"

/* Your System Settings, read once; NULL if there's no memory for them
 * (then everything gets its default). */
static gs_settings *settings;

/* The colour a name is shown in: yours for its type, or the default. */
static const char *type_colour(const struct gs_file_info *info)
{
    bool folder = (info->flags & GS_FLAG_FOLDER) && strcmp(info->type, "APP") != 0;
    return gs_file_colour_code(gs_file_colour(settings, folder ? GS_FOLDER_TYPE : info->type));
}

static void size_text(char *out, u64 bytes)
{
    const char *unit = "B ";
    u64 v = bytes;
    if (bytes >= 1024 * 1024) { v = bytes / (1024 * 1024); unit = "MB"; }
    else if (bytes >= 1024)   { v = bytes / 1024; unit = "KB"; }
    char digits[24];
    int n = 0;
    do { digits[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    int o = 0;
    while (n)
        out[o++] = digits[--n];
    out[o++] = ' ';
    out[o++] = unit[0];
    out[o++] = unit[1];
    out[o] = '\0';
}

/* Everything inside a package, both forks of every file, counting any
 * folders inside it too. Each level keeps a folder open, so stop well
 * short of a program's 16 open files. */
#define PACKAGE_DEPTH 8

static u64 package_size(const char *path, int depth)
{
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0)
        return 0;
    u64 total = 0;
    struct gs_file_info info;
    while (gs_read_folder(fd, &info) == 1) {
        if (info.flags & GS_FLAG_FOLDER) {
            if (depth < PACKAGE_DEPTH) {
                char inner[256];
                path_join(inner, sizeof(inner), path, info.name);
                total += package_size(inner, depth + 1);
            }
        } else
            total += info.size + info.resource_size;
    }
    gs_close(fd);
    return total;
}

static void print_date(u64 secs, int this_year)
{
    static const char *months[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                       "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    struct gs_local_time l;                 /* the computer's time zone */
    gs_local_time(secs, &l);
    struct date_time d = l.when;
    if (d.year == this_year)
        printf("%2d %s %02d:%02d", d.day, months[d.month - 1], d.hour, d.minute);
    else
        printf("%2d %s  %d", d.day, months[d.month - 1], d.year);
}

/* One block of access letters, e.g. -RUD- */
static void print_block(u32 letters)
{
    char text[6];
    access_block_text(letters, text);
    for (int i = 0; i < 5; i++)
        printf("%s%c", text[i] == '-' ? C_GREY : C_GREEN, text[i]);
    print(C_RESET);
}

/* The item's icon, for GS/Term to draw in the next two cells. Not sent
 * if the path is too long for GS/Term or has control characters in it.
 * A JumpLink shows what it points to, as Scout does, and ",link" after the
 * fallback asks GS/Term for the arrow badge (a broken link keeps a plain
 * Document icon, still with the badge). */
static void print_icon(const char *folder, const struct gs_file_info *info)
{
    if (!folder[0])
        return;
    bool jump = (info->flags & GS_FLAG_JUMPLINK) != 0;
    char link[1024], target[1024];
    struct gs_file_info resolved;
    if (jump) {
        path_join(link, sizeof(link), folder, info->name);
        if (gs_real_path(link, target, sizeof(target)) == GS_OK &&
            gs_info(target, &resolved) == GS_OK) {
            usize cut = (usize)(path_name(target) - target);
            if (cut) {
                target[cut - 1] = 0;
                folder = target;
                info = &resolved;
            }
        }
    }
    char path[1024];
    const char *fallback;
    gs_item_icon(folder, info, path, sizeof(path), &fallback);
    usize n = strlen(path);
    if (n > 300)
        return;
    for (usize i = 0; i < n; i++)
        if ((u8)path[i] < 0x20 || path[i] == 0x7f)
            return;
    printf("\033]6464;icon;%s%s;%s\033\\", fallback, jump ? ",link" : "", path);
}

static void print_access(u32 p)
{
    print_block((p >> GS_PERM_OWNER_SHIFT) & GS_PERM_ALL);
    print(" ");
    print_block((p >> GS_PERM_GROUP_SHIFT) & GS_PERM_ALL);
    print(" ");
    print_block(p & GS_PERM_ALL);
}

int main(int argc, char **argv)
{
    bool verbose = false, all = false, ids = false;
    const char *path = ".";
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        bool options = a[0] == '-' && a[1];
        for (const char *c = a + 1; *c && options; c++)
            options = *c == 'v' || *c == 'h' || *c == 'i';
        if (!options) {
            path = a;
            continue;
        }
        verbose |= strchr(a, 'v') != NULL;
        all |= strchr(a, 'h') != NULL;
        ids |= strchr(a, 'i') != NULL;
    }

    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0) {
        printf(C_RED "catalog: %s: %s" C_RESET "\n", path, gs_error_text(fd));
        return 1;
    }
    struct gs_file_info info;
    if (gs_info(path, &info) == GS_OK && !(info.flags & GS_FLAG_FOLDER)) {
        printf(C_RED "catalog: %s is a file, not a folder" C_RESET "\n", path);
        gs_close(fd);
        return 1;
    }

    settings = gs_settings_open(GS_SYSTEM_SETTINGS);

    /* The folder's full path, for the icons: our own prefix tidies it
     * ("." and ".." and Home), and ends with us. */
    char here[1024] = "";
    if (gs_set_prefix(path) == GS_OK) {
        if (gs_get_prefix(here, sizeof(here)) < 0)
            here[0] = '\0';
        path = here[0] ? here : ".";        /* we're in it now */
    }

    struct gs_local_time here_now;
    gs_local_time(gs_time(), &here_now);
    struct date_time now = here_now.when;

    if (verbose)
        printf(C_GREY "  %-17s %-5s %7s %-12s %-7s %-6s %s" C_RESET "\n",
               "Name", "Type", "Size", "Modified", "Owner", "Group", "Access");

    int count = 0;
    while (gs_read_folder(fd, &info) == 1) {
        if ((info.flags & GS_FLAG_INVISIBLE) && !all)
            continue;
        count++;
        bool app = strcmp(info.type, "APP") == 0;
        bool folder = (info.flags & GS_FLAG_FOLDER) && !app;
        const char *colour = type_colour(&info);
        print_icon(here, &info);
        char link[512], target[512], suffix[520] = "";
        if (info.flags & GS_FLAG_JUMPLINK) {
            path_join(link, sizeof(link), path, info.name);
            if (gs_readlink(link, target, sizeof(target)) == GS_OK)
                snprintf(suffix, sizeof(suffix), " -> %s", target);
        }
        char id[GS_ID_TEXT_SIZE];
        gs_id_text((const gs_id *)info.id, id);
        if (!verbose) {
            if (ids)
                printf("  %s%-24s" C_RESET " %-5s " C_GREY "%s" C_RESET "%s\n", colour, info.name,
                       info.type, id, suffix);
            else
                printf("  %s%-24s" C_RESET " %s%s\n", colour, info.name, info.type, suffix);
            continue;
        }

        /* Long names are cut short so the columns stay lined up. */
        char name[24];
        strlcpy(name, info.name, sizeof(name));
        if (strlen(info.name) > 17) {
            name[16] = '~';
            name[17] = '\0';
        }
        char size[16] = "-";
        if (app) {
            char inside[256];
            path_join(inside, sizeof(inside), path, info.name);
            size_text(size, package_size(inside, 1));          /* the whole package */
        } else if (!folder)
            size_text(size, info.size + info.resource_size);   /* both forks, as in ProDOS */
        char owner[32];
        user_name(&info.owner, owner, sizeof(owner));
        owner[7] = '\0';

        printf("  %s%-17s" C_RESET " %-5s %7s ", colour, name, info.type, size);
        print_date(info.modified, now.year);
        printf(" %-7s %-6s ", owner, group_name(&info.group));
        print_access(info.permissions);
        if (info.permissions & GS_PERM_RUN_AS_OWNER)
            printf(" " C_ORANGE "runs as owner" C_RESET);
        if (info.flags & GS_FLAG_LOCKED)
            printf(" " C_YELLOW "locked" C_RESET);
        if (info.flags & GS_FLAG_INVISIBLE)
            printf(" " C_GREY "hidden" C_RESET);
        printf("%s\n", suffix);
        if (ids)
            printf("  " C_GREY "%s" C_RESET "\n", id);
    }
    gs_close(fd);
    if (settings)
        gs_settings_close(settings);

    struct gs_volume_info vol;
    gs_volume(&vol);
    printf(C_GREY "  %d item%s.  %lu MB free of %lu MB." C_RESET "\n", count,
           count == 1 ? "" : "s", vol.free_bytes / (1024 * 1024), vol.total_bytes / (1024 * 1024));
    return 0;
}
