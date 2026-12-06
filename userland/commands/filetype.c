/* filetype: show or change a file's type.
 *
 *   filetype "Notes"        show its type
 *   filetype "Notes" MD     change it (after a warning)
 *
 * The known types are listed in System/File Types. A file whose header
 * says what it is (a PNG, a PDF, a program) can only be given a type
 * that matches that header: a PNG stays PNG, a program is BIN or SYS.
 * Folders are always DIR or APP.
 *
 * Its package.info (read by the Makefile):
 *   aliases = fil
 *   description = Show a file's type, or change it (with a warning)
 */

#include "gs.h"
#include "filetypes.h"

static struct ft_table table;
static u8 head[FT_SNIFF];

static bool load_types(void)
{
    struct gs_volume_info vol;
    gs_volume(&vol);
    char root[300] = "/", path[400];
    strlcat(root, vol.name, sizeof(root));
    path_join(path, sizeof(path), root, "System/File Types");
    static char text[65536];
    int fd = gs_open(path, GS_OPEN_READ, NULL);
    if (fd < 0)
        return false;
    i64 n = gs_read(fd, text, sizeof(text));
    gs_close(fd);
    if (n < 0)
        return false;
    ft_parse(&table, text, (usize)n);
    return table.count > 0;
}

static const char *describe(const char *type)
{
    const struct ft_type *t = ft_find(&table, type);
    return t ? t->description : "not in System/File Types";
}

/* The types a file with this header may have, as "ZIP, JAR or EPUB". */
static void allowed_list(char *out, usize size, const u8 *data, usize len)
{
    const char *names[FT_MAX_TYPES];
    int n = 0;
    for (int i = 0; i < table.count; i++) {
        const struct ft_type *t = &table.types[i];
        if (!t->header_len || !ft_header_allows(&table, t->name, data, len))
            continue;
        bool seen = false;                     /* a type with two header lines */
        for (int k = 0; k < n; k++)
            if (strcmp(names[k], t->name) == 0)
                seen = true;
        if (!seen)
            names[n++] = t->name;
    }
    out[0] = '\0';
    for (int k = 0; k < n; k++) {
        if (k)
            strlcat(out, k == n - 1 ? " or " : ", ", size);
        strlcat(out, names[k], size);
    }
}

static void warning_box(const char *name, const char *from, const char *to)
{
    printf("\n  " "\x1b[41m\x1b[97m" "  WARNING  " C_RESET "\n");
    printf(C_RED "  Changing a file's type can stop it opening or running properly,\n"
                 "  and programs may read it wrongly. Only do this if you're sure."
           C_RESET "\n\n");
    printf("  Change " C_WHITE "%s" C_RESET " from %s to %s?\n", name, from, to);
    printf(C_YELLOW "  Y to change it, any other key to keep it: " C_RESET);
}

int main(int argc, char **argv)
{
    if (argc != 2 && argc != 3) {
        printf("Usage: filetype <file>            show its type\n"
               "       filetype <file> <TYPE>     change it\n");
        return 1;
    }
    const char *name = argv[1];
    if (!load_types()) {
        printf(C_RED "filetype: couldn't read System/File Types" C_RESET "\n");
        return 1;
    }

    struct gs_file_info info;
    int err = gs_info(name, &info);
    if (err) {
        printf(C_RED "filetype: %s: %s" C_RESET "\n", name, gs_error_text(err));
        return 1;
    }
    if (info.flags & GS_FLAG_FOLDER) {
        if (argc == 2) {
            printf("  %s: %s\n", info.name, info.type);
            return 0;
        }
        printf(C_RED "filetype: %s is a folder; folders are always DIR or APP" C_RESET "\n", name);
        return 1;
    }

    /* The start of the file, for its header. */
    usize len = 0;
    int fd = gs_open(name, GS_OPEN_READ, NULL);
    if (fd >= 0) {
        i64 n = gs_read(fd, head, sizeof(head));
        gs_close(fd);
        if (n > 0)
            len = (usize)n;
    }
    const struct ft_type *by_header = ft_by_header(&table, head, len);

    if (argc == 2) {
        const struct ft_type *t = ft_find(&table, info.type);
        printf("  %s: " C_WHITE "%s" C_RESET "  %s", info.name, info.type, describe(info.type));
        if (t && t->mime[0])
            printf(C_GREY "  (%s)" C_RESET, t->mime);
        printf("\n");
        if (by_header && !ft_header_allows(&table, info.type, head, len))
            printf(C_YELLOW "  Its header says it's %s (%s)." C_RESET "\n",
                   by_header->name, by_header->description);
        return 0;
    }

    /* Changing it. */
    char type[8];
    usize tl = strlen(argv[2]);
    if (tl == 0 || tl > 5) {
        printf(C_RED "filetype: a type is 1 to 5 letters or digits" C_RESET "\n");
        return 1;
    }
    for (usize i = 0; i <= tl; i++) {
        char c = argv[2][i];
        type[i] = (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
    }
    if (strcmp(type, info.type) == 0) {
        printf("  %s is already %s.\n", info.name, type);
        return 0;
    }
    if (!ft_find(&table, type)) {
        printf(C_RED "filetype: %s isn't a known type." C_RESET
               " The list is in System/File Types.\n", type);
        return 1;
    }
    if (!ft_header_allows(&table, type, head, len)) {
        char allowed[512];
        allowed_list(allowed, sizeof(allowed), head, len);
        printf(C_RED "filetype: %s's header says it's %s (%s), so it can't be %s." C_RESET "\n",
               info.name, by_header->name, by_header->description, type);
        printf("  It can only be %s.\n", allowed);
        return 1;
    }
    if (info.flags & GS_FLAG_LOCKED) {
        printf(C_RED "filetype: %s is locked; unlock it first" C_RESET "\n", name);
        return 1;
    }
    if (gs_claim_holder(name)) {        /* say so before asking, not after */
        printf(C_RED "filetype: %s: %s" C_RESET "\n", name, gs_error_about(name, GS_ERR_BUSY));
        return 1;
    }

    warning_box(info.name, info.type, type);
    int k;
    while ((k = gs_read_key(1000)) == GS_ERR_NO_KEY)
        ;
    printf("\n");
    if (k != 'y' && k != 'Y') {
        printf("  Kept as %s.\n", info.type);
        return 1;
    }
    err = gs_set_type(name, type);
    if (err) {
        printf(C_RED "filetype: %s: %s" C_RESET "\n", name, gs_error_about(name, err));
        return 1;
    }
    printf(C_GREEN "  %s is now %s" C_RESET " (%s).\n", info.name, type, describe(type));
    return 0;
}
