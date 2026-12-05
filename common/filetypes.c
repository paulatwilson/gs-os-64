/* File types: working out what a file is. See filetypes.h. */

#include "filetypes.h"

/* Small helpers of our own, so this builds both in GS/OS 64 and on the Mac. */

static bool space(char c) { return c == ' ' || c == '\t'; }

static char lower(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c; }

static bool same_name(const char *a, const char *b)
{
    while (*a && *b && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    c = lower(c);
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

/* Copies the next word of the line into out (at most max-1 characters). */
static const char *next_word(const char *p, const char *end, char *out, usize max)
{
    while (p < end && space(*p))
        p++;
    usize n = 0;
    while (p < end && !space(*p)) {
        if (n + 1 < max)
            out[n++] = *p;
        p++;
    }
    out[n] = '\0';
    return p;
}

static void parse_line(struct ft_table *t, const char *p, const char *end)
{
    char name[16], exts[96], mime[96], header[64];
    p = next_word(p, end, name, sizeof(name));
    if (!name[0] || name[0] == '#' || t->count == FT_MAX_TYPES)
        return;
    p = next_word(p, end, exts, sizeof(exts));
    p = next_word(p, end, mime, sizeof(mime));
    p = next_word(p, end, header, sizeof(header));

    struct ft_type *ty = &t->types[t->count];
    for (usize i = 0; i < sizeof(*ty); i++)
        ((u8 *)ty)[i] = 0;
    for (int i = 0; i < 5 && name[i]; i++)
        ty->name[i] = name[i];

    /* Extensions: "png" or "jpg,jpeg", or "-" */
    if (!(exts[0] == '-' && exts[1] == '\0')) {
        const char *e = exts;
        while (*e && ty->ext_count < FT_MAX_EXTS) {
            if (*e == '.')
                e++;                       /* ".png" means the same as "png" */
            int n = 0;
            while (*e && *e != ',') {
                if (n < 11)
                    ty->exts[ty->ext_count][n++] = lower(*e);
                e++;
            }
            if (n)
                ty->ext_count++;
            if (*e == ',')
                e++;
        }
    }

    if (!(mime[0] == '-' && mime[1] == '\0'))
        for (usize i = 0; mime[i] && i + 1 < sizeof(ty->mime); i++)
            ty->mime[i] = mime[i];

    /* Header: "offset:hexbytes", or "-" */
    if (!(header[0] == '-' && header[1] == '\0')) {
        const char *h = header;
        u32 at = 0;
        while (*h >= '0' && *h <= '9')
            at = at * 10 + (u32)(*h++ - '0');
        if (*h == ':') {
            h++;
            ty->header_at = at;
            while (h[0] && h[1] && ty->header_len < FT_MAX_HEADER) {
                int hi = hex_digit(h[0]), lo = hex_digit(h[1]);
                if (hi < 0 || lo < 0)
                    break;
                ty->header[ty->header_len++] = (u8)(hi * 16 + lo);
                h += 2;
            }
        }
    }

    /* The rest of the line is the description. */
    while (p < end && space(*p))
        p++;
    usize n = 0;
    while (p < end && n + 1 < sizeof(ty->description))
        ty->description[n++] = *p++;
    while (n && space(ty->description[n - 1]))
        n--;
    ty->description[n] = '\0';

    t->count++;
}

int ft_parse(struct ft_table *t, const char *text, usize len)
{
    t->count = 0;
    const char *p = text, *end = text + len;
    while (p < end) {
        const char *line_end = p;
        while (line_end < end && *line_end != '\n')
            line_end++;
        const char *e = line_end;
        if (e > p && e[-1] == '\r')
            e--;
        parse_line(t, p, e);
        p = line_end < end ? line_end + 1 : end;
    }
    return t->count;
}

/* A type may have several lines, one per header (MP3 files start in two
 * ways); ft_find returns its first line. */
const struct ft_type *ft_find(const struct ft_table *t, const char *name)
{
    for (int i = 0; i < t->count; i++)
        if (same_name(t->types[i].name, name))
            return &t->types[i];
    return 0;
}

static bool header_matches(const struct ft_type *ty, const u8 *data, usize len)
{
    if (!ty->header_len || ty->header_at + (u32)ty->header_len > len)
        return false;
    for (int i = 0; i < ty->header_len; i++)
        if (data[ty->header_at + (u32)i] != ty->header[i])
            return false;
    return true;
}

const struct ft_type *ft_by_header(const struct ft_table *t, const u8 *data, usize len)
{
    for (int i = 0; i < t->count; i++)
        if (header_matches(&t->types[i], data, len))
            return &t->types[i];
    return 0;
}

bool ft_header_allows(const struct ft_table *t, const char *type, const u8 *data, usize len)
{
    bool any = false;
    for (int i = 0; i < t->count; i++) {
        if (!header_matches(&t->types[i], data, len))
            continue;
        any = true;
        if (same_name(t->types[i].name, type))
            return true;
    }
    return !any;
}

const struct ft_type *ft_by_extension(const struct ft_table *t, const char *name)
{
    const char *dot = 0;
    for (const char *p = name; *p; p++) {
        if (*p == '/')
            dot = 0;
        else if (*p == '.')
            dot = p;
    }
    if (!dot || !dot[1])
        return 0;
    char ext[12];
    int n = 0;
    for (const char *p = dot + 1; *p && n < 11; p++)
        ext[n++] = lower(*p);
    ext[n] = '\0';
    for (int i = 0; i < t->count; i++)
        for (int e = 0; e < t->types[i].ext_count; e++)
            if (same_name(t->types[i].exts[e], ext))
                return &t->types[i];
    return 0;
}

bool ft_looks_like_text(const u8 *data, usize len)
{
    if (len > FT_SNIFF)
        len = FT_SNIFF;
    for (usize i = 0; i < len;) {
        u8 c = data[i];
        if (c < 0x80) {
            if (c < 0x20 && c != '\t' && c != '\n' && c != '\r' && c != 0x0c && c != 0x1b)
                return false;            /* a control character (0x1b: colour codes) */
            if (c == 0x7f)
                return false;
            i++;
            continue;
        }
        /* UTF-8: a lead byte, then 1 to 3 continuation bytes. */
        int more = (c & 0xe0) == 0xc0 ? 1 : (c & 0xf0) == 0xe0 ? 2 : (c & 0xf8) == 0xf0 ? 3 : -1;
        if (more < 0)
            return false;
        for (int k = 1; k <= more; k++) {
            if (i + (usize)k >= len)
                return true;              /* cut off at the end of the sample */
            if ((data[i + (usize)k] & 0xc0) != 0x80)
                return false;
        }
        i += (usize)more + 1;
    }
    return true;
}

const char *ft_detect(const struct ft_table *t, const char *name, const u8 *data, usize len)
{
    const struct ft_type *by_header = ft_by_header(t, data, len);
    const struct ft_type *by_ext = ft_by_extension(t, name);
    if (by_header) {
        /* Several types can share a header (DOCX and EPUB are ZIP
         * inside): if the extension names one of them, it decides. */
        if (by_ext && ft_header_allows(t, by_ext->name, data, len))
            return by_ext->name;
        return by_header->name;
    }
    if (by_ext)
        return by_ext->name;
    if (ft_looks_like_text(data, len))  /* an empty file counts as text */
        return "TXT";
    return "DAT";
}
