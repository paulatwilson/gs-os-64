/* smb: use a network share (SMB): Mac File Sharing, Windows, a NAS
 * (docs/network-spec.md, step 4). libsmb2 does the work, through the
 * glue in userland/smb2port/gs_smb.c.
 *
 *   smb //alice@10.0.2.2                    the server's shares
 *   smb //alice@10.0.2.2/Share ls [folder]  what's in a folder
 *   smb //alice@10.0.2.2/Share get name [file]
 *   smb //alice@10.0.2.2/Share put file [name]
 *   smb find                                servers that announce
 *                                           themselves (Bonjour)
 *
 * A folder after the share (//server/Share/Notes) is where names start.
 * It asks for the password; an empty one asks for guest access. No user:
 * your own name.
 *
 * Its package.info (read by the Makefile):
 *   description = Use a network share (Mac, Windows or NAS file sharing)
 */

#include "gs.h"
#include "date.h"
#include "gs_smb.h"
#include "gs_find.h"
#include <string.h>

static int usage(void)
{
    eprintf("Usage: smb find                            servers on the network\n"
            "       smb //[user@]server                 the shares\n"
            "       smb //[user@]server/share [ls] [folder]\n"
            "       smb //[user@]server/share get name [file]\n"
            "       smb //[user@]server/share put file [name]\n"
            "       smb //[user@]server/share rm name\n");
    return 1;
}

static void show_server(const struct gs_found_server *server, void *arg)
{
    (void)arg;
    if (server->port == 445)
        printf("  %-32s //%s\n", server->name, server->address);
    else
        printf("  %-32s //%s:%u\n", server->name, server->address, server->port);
}

static void show_share(const char *name, const char *remark, void *arg)
{
    int *count = arg;
    (*count)++;
    if (*remark)
        printf("  %-24s %s\n", name, remark);
    else
        printf("  %s\n", name);
}

static void show_item(const struct gs_smb_item *item, void *arg)
{
    int *count = arg;
    (*count)++;
    struct date_time d;
    date_from_seconds(item->modified, &d);
    char size[24];
    if (item->folder)
        strlcpy(size, "folder", sizeof(size));
    else
        snprintf(size, sizeof(size), "%llu", (unsigned long long)item->size);
    printf("  %12s  %04d-%02d-%02d %02d:%02d  %s%s\n", size, d.year, d.month, d.day,
           d.hour, d.minute, item->name, item->folder ? "/" : "");
}

/* A name in the share, from the folder in the address and the one given. */
static bool share_path(char *out, usize room, const char *base, const char *name)
{
    while (*name == '/')
        name++;
    int n = *base && *name ? snprintf(out, room, "%s/%s", base, name)
                           : snprintf(out, room, "%s", *name ? name : base);
    usize len = strlen(out);
    while (len && out[len - 1] == '/')
        out[--len] = 0;
    return n < (int)room;
}

static const char *last_name(const char *path)
{
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

int main(int argc, char **argv)
{
    if (argc < 2)
        return usage();
    if (strcmp(argv[1], "find") == 0) {
        if (argc > 2)
            return usage();
        char why[GS_FIND_WHY];
        int found = gs_find_servers(2000, show_server, NULL, why);
        if (found < 0) {
            eprintf("smb: %s\n", why);
            return 1;
        }
        if (found == 0)
            printf("No servers found. (Some don't announce themselves: try smb //server.)\n");
        return 0;
    }
    struct gs_smb_where where;
    char why[GS_SMB_WHY];
    if (gs_smb_parse(argv[1], &where, why) != GS_OK) {
        eprintf("smb: %s\n", why);
        return 1;
    }
    const char *action = argc > 2 ? argv[2] : "ls";
    bool list = strcmp(action, "ls") == 0;
    bool get = strcmp(action, "get") == 0;
    bool put = strcmp(action, "put") == 0;
    bool rm = strcmp(action, "rm") == 0;
    if ((!list && !get && !put && !rm) || ((get || put || rm) && argc < 4) || argc > 5 ||
        (rm && argc > 4) ||
        (list && argc > 4) || (!where.share[0] && argc > 2))
        return usage();

    struct gs_user_info me;
    const char *user = where.user[0] ? where.user :
                       gs_get_user(&me) == GS_OK ? me.name : "";
    char password[128];
    printf("Password for %s on %s: ", user, where.server);
    gs_read_line(password, sizeof(password), true);
    printf("\n");

    struct smb2_context *smb2 = gs_smb_connect(&where, password, why);
    memset(password, 0, sizeof(password));
    if (!smb2) {
        eprintf("smb: %s\n", why);
        return 1;
    }

    int result = GS_OK, count = 0;
    char remote[sizeof(where.path) + 256];
    if (!where.share[0]) {
        result = gs_smb_shares(smb2, show_share, &count, why);
        if (result == GS_OK && !count)
            printf("  (no shares you can see)\n");
    } else if (list) {
        if (!share_path(remote, sizeof(remote), where.path, argc > 3 ? argv[3] : ""))
            return usage();
        result = gs_smb_list(smb2, remote, show_item, &count, why);
        if (result == GS_OK)
            printf("%d item%s\n", count, count == 1 ? "" : "s");
    } else if (rm) {
        if (!share_path(remote, sizeof(remote), where.path, argv[3]) || !*remote)
            return usage();
        result = gs_smb_delete(smb2, remote, why);
        if (result == GS_OK)
            printf("Deleted %s\n", remote);
    } else {
        const char *name = argv[3];
        const char *local = argc > 4 ? argv[4] : last_name(name);
        if (put && argc <= 4) {
            /* put file: the same name there */
            local = name;
            name = last_name(name);
        } else if (put) {
            local = argv[3];
            name = argv[4];
        }
        if (!share_path(remote, sizeof(remote), where.path, name) || !*remote || !*local)
            return usage();
        u64 start = gs_uptime();
        u64 bytes = 0;
        struct gs_file_info info;
        if (get) {
            result = gs_smb_get(smb2, remote, local, NULL, NULL, why);
            if (result == GS_OK && gs_info(local, &info) == GS_OK)
                bytes = info.size;
        } else {
            if (gs_info(local, &info) == GS_OK)
                bytes = info.size;
            result = gs_smb_put(smb2, local, remote, NULL, NULL, why);
        }
        if (result == GS_OK)
            printf("%s %llu bytes in %llu ms\n", get ? "Got" : "Put",
                   (unsigned long long)bytes, (unsigned long long)(gs_uptime() - start));
    }
    if (result != GS_OK)
        eprintf("smb: %s\n", why);
    gs_smb_disconnect(smb2);
    return result == GS_OK ? 0 : 1;
}
