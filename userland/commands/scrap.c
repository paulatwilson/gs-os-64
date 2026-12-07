/* scrap: the Scrap, from a shell (desktop-spec, piece 4, step 6).
 *   scrap            show the text in the Scrap
 *   scrap FILE       put a text file in the Scrap, in place of what was there
 *   scrap -v         list what's in it: each kind and its size
 *   scrap -e         empty it
 * Letters go together in any order: scrap -ev. With a file or -e, -v
 * lists what's in it afterwards.
 *
 * Its package.info (read by the Makefile):
 *   description = Show the Scrap; put a file in it; -v to list it, -e to empty it
 */

#include "gs.h"
#include "filetypes.h"

static void size_text(char *out, usize max, u64 bytes)
{
    if (bytes >= 1024 * 1024)
        snprintf(out, max, "%lu MB", (unsigned long)(bytes / (1024 * 1024)));
    else if (bytes >= 1024)
        snprintf(out, max, "%lu KB", (unsigned long)(bytes / 1024));
    else
        snprintf(out, max, "%lu B", (unsigned long)bytes);
}

static int fail(const char *what, int err)
{
    if (err == GS_ERR_NO_TASK)
        printf(C_RED "scrap: The Scrap isn't running" C_RESET "\n");
    else if (err == GS_ERR_TOO_BIG)
        printf(C_RED "scrap: %s%sToo big to copy" C_RESET "\n", what ? what : "", what ? ": " : "");
    else
        printf(C_RED "scrap: %s%s%s" C_RESET "\n", what ? what : "", what ? ": " : "", gs_error_text(err));
    return 1;
}

static int put_file(const char *path)
{
    struct gs_file_info info;
    int err = gs_info(path, &info);
    if (err)
        return fail(path, err);
    if (info.flags & GS_FLAG_FOLDER) {
        printf(C_RED "scrap: %s is a folder" C_RESET "\n", path);
        return 1;
    }
    if (info.size > GS_SHARE_MAX)
        return fail(path, GS_ERR_TOO_BIG);
    char *text = malloc(info.size ? (usize)info.size : 1);
    if (!text)
        return fail(path, GS_ERR_NO_MEMORY);
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0) {
        free(text);
        return fail(path, fd);
    }
    u64 got = 0;
    while (got < info.size) {
        i64 n = gs_read(fd, text + got, info.size - got);
        if (n < 0) {
            gs_close(fd);
            free(text);
            return fail(path, (int)n);
        }
        if (n == 0)
            break;
        got += (u64)n;
    }
    gs_close(fd);
    bool is_text = ft_looks_like_text((const u8 *)text, got);
    for (u64 i = 0; is_text && i < got; i++)
        if (text[i] == '\0')
            is_text = false;
    if (!is_text) {
        free(text);
        printf(C_RED "scrap: %s: Only text can go in the Scrap for now" C_RESET "\n", path);
        return 1;
    }
    struct gs_scrap_kind k = { "TXT", text, got };
    err = gs_scrap_put(&k, 1);
    free(text);
    return err ? fail(path, err) : 0;
}

static int list(void)
{
    struct gs_scrap_kind kinds[GS_SCRAP_KINDS];
    int n = gs_scrap_list(kinds, GS_SCRAP_KINDS);
    if (n < 0)
        return fail(NULL, n);
    if (n == 0) {
        printf("The Scrap is empty.\n");
        return 0;
    }
    for (int i = 0; i < n; i++) {
        char size[24];
        size_text(size, sizeof(size), kinds[i].length);
        printf("  %-5s %8s\n", kinds[i].type, size);
    }
    return 0;
}

static int show(void)
{
    struct gs_scrap s;
    int err = gs_scrap_get("TXT", &s);
    if (err == GS_ERR_NOT_FOUND) {
        /* Empty, or something other than text. */
        struct gs_scrap_kind kinds[GS_SCRAP_KINDS];
        int n = gs_scrap_list(kinds, GS_SCRAP_KINDS);
        if (n < 0)
            return fail(NULL, n);
        printf(n == 0 ? "The Scrap is empty.\n" : "There's no text in the Scrap.\n");
        return 0;
    }
    if (err)
        return fail(NULL, err);
    gs_write(GS_STDOUT, s.data, s.length);
    if (s.length && ((const char *)s.data)[s.length - 1] != '\n')
        print("\n");                         /* so the prompt starts on a line of its own */
    gs_scrap_done(&s);
    return 0;
}

int main(int argc, char **argv)
{
    bool verbose = false, clear = false;
    const char *file = NULL;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        bool options = a[0] == '-' && a[1];
        for (const char *c = a + 1; *c && options; c++)
            options = *c == 'v' || *c == 'e';
        if (!options) {
            if (file) {
                printf("Usage: scrap [-v] [-e] [file]\n");
                return 1;
            }
            file = a;
            continue;
        }
        verbose |= strchr(a, 'v') != NULL;
        clear |= strchr(a, 'e') != NULL;
    }
    if (file && clear) {
        printf(C_RED "scrap: Use -e or a file, not both" C_RESET "\n");
        return 1;
    }

    if (clear) {
        int err = gs_scrap_put(NULL, 0);
        if (err)
            return fail(NULL, err);
    } else if (file && put_file(file) != 0) {
        return 1;
    }
    if (verbose)
        return list();
    if (!clear && !file)
        return show();
    return 0;
}
