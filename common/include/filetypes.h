/* File types: working out what a file is.
 *
 * The list of known types lives on the disk in "System/File Types", a
 * text file admins can add to. Each line is:
 *
 *   TYPE  extensions  MIME type   header               description
 *
 *   PNG   png         image/png   0:89504E470D0A1A0A   PNG picture
 *   MP4   mp4         video/mp4   4:66747970           MP4 video
 *   TXT   txt,text    text/plain  -                    Text
 *
 * The header is where it starts (a byte offset) and the bytes, in hex.
 * "-" means none. Lines starting with # are comments. A type can have
 * more lines, one per extra header, with - for extensions and MIME.
 *
 * A file's type is worked out in this order:
 *   1. its header, which always wins (a file called "x.txt" that starts
 *      with %PDF is a PDF). When several types share a header (DOCX,
 *      XLSX and EPUB are all ZIP inside), the extension picks between
 *      them; with no help from the extension, the first listed wins
 *   2. its extension
 *   3. if it looks like text, TXT
 *   4. otherwise DAT: data the system couldn't identify
 *
 * Shared by GS/OS 64 programs (through libgs) and the Mac tool mkvol. */
#ifndef FILETYPES_H
#define FILETYPES_H

#include "types.h"

#define FT_MAX_TYPES    256
#define FT_MAX_EXTS     6
#define FT_MAX_HEADER   16
#define FT_SNIFF        4096    /* how much of a file to look at */

struct ft_type {
    char name[6];                       /* up to 5 characters */
    char exts[FT_MAX_EXTS][12];         /* lower case, no dot */
    int  ext_count;
    u32  header_at;                     /* offset of the header bytes */
    u8   header[FT_MAX_HEADER];
    int  header_len;                    /* 0 = no header */
    char mime[80];                      /* "image/png"; "" if none */
    char description[48];
};

struct ft_table {
    struct ft_type types[FT_MAX_TYPES];
    int count;
};

/* Reads the File Types text. Returns how many types it found. */
int  ft_parse(struct ft_table *t, const char *text, usize len);

/* The type with this name, or NULL. */
const struct ft_type *ft_find(const struct ft_table *t, const char *name);

/* Does this start of a file match any known header? Returns the first
 * type that matches, or NULL. */
const struct ft_type *ft_by_header(const struct ft_table *t, const u8 *data, usize len);

/* May a file starting with these bytes have this type? True if no known
 * header matches, or if `type` is one of the types whose header does
 * (a program can be BIN or SYS: both have the same header). */
bool ft_header_allows(const struct ft_table *t, const char *type, const u8 *data, usize len);

/* The type for a name's extension ("Notes.md" -> MD), or NULL. */
const struct ft_type *ft_by_extension(const struct ft_table *t, const char *name);

/* Does this look like text (UTF-8, no control characters but tab and
 * line endings)? */
bool ft_looks_like_text(const u8 *data, usize len);

/* Works out a type, by the rules above. Never NULL: falls back to DAT. */
const char *ft_detect(const struct ft_table *t, const char *name, const u8 *data, usize len);

#endif
