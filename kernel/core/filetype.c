/* A saved file's type, worked out by the system.
 *
 * Programs can't be trusted to set types right, so when a save of a
 * file's data fork finishes, the kernel checks it against the list of
 * known types, System/File Types (common/filetypes.c has the rules):
 *
 *   - A type the program gave is kept, unless the file's header says it
 *     can't be that (a PNG saved as BAS). Then the header wins.
 *   - With no type given, a file keeps the type it had, on the same
 *     terms.
 *   - TXT and DAT are what's used when nothing better is known, so a
 *     file given or having only those is always worked out again:
 *     features.bas saved as TXT becomes BAS.
 *   - A new file with no type given is worked out: its header, then its
 *     name's ending, then TXT if it looks like text, else DAT.
 *
 * The list is read when first needed, and again whenever it changes.
 * Without it, types are left as they were (TXT for a new file). */

#include "filetype.h"
#include "filetypes.h"
#include "pmm.h"
#include "kernel.h"

#define LIST_PATH   "System/File Types"
#define LIST_MAX    (64 * 1024)          /* as much of the list as is read */

static struct ft_table *table;           /* NULL until read */
static u64 table_modified;
static bool table_tried;

/* The list, read again if it has changed since. NULL if there's none. */
static const struct ft_table *known_types(struct gsfs *fs)
{
    struct gsfs_node n;
    if (gsfs_lookup(fs, LIST_PATH, &n) != GSFS_OK || (n.e.flags & GSFS_F_FOLDER))
        return table_tried && table ? table : NULL;
    if (table_tried && n.e.modified == table_modified)
        return table;
    table_tried = true;
    table_modified = n.e.modified;

    usize table_pages = (sizeof(struct ft_table) + PAGE_SIZE - 1) / PAGE_SIZE;
    usize text_pages = LIST_MAX / PAGE_SIZE;
    char *text = page_alloc(text_pages);
    if (!table)
        table = page_alloc(table_pages);
    if (!text || !table) {
        if (text)
            page_free(text, text_pages);
        return table && table->count ? table : NULL;
    }
    i64 got = gsfs_read(fs, &n, GSFS_DATA, 0, text, LIST_MAX);
    if (got > 0) {
        memset(table, 0, sizeof(*table));
        ft_parse(table, text, (usize)got);
    }
    page_free(text, text_pages);
    return table->count ? table : NULL;
}

void filetype_at_save(struct gsfs *fs, const char *name, const char *given, const char *old,
                      const u8 *head, usize len, char out[8])
{
    const char *keep = given[0] ? given : old;
    strlcpy(out, keep[0] ? keep : "TXT", 8);
    const struct ft_table *t = known_types(fs);
    if (!t)
        return;
    if (len > FT_SNIFF)
        len = FT_SNIFF;
    bool only_default = !keep[0] || filetype_same(keep, "TXT") || filetype_same(keep, "DAT");
    if (only_default || !ft_header_allows(t, keep, head, len))
        strlcpy(out, ft_detect(t, name, head, len), 8);
}
