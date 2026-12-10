/* Ink's text: TrueType fonts, read by stb_truetype, filled by Ink.
 *
 * stb_truetype (v1.28, by Sean Barrett, public domain or MIT; the file is
 * userland/ink/stb_truetype.h, unchanged) knows the TrueType format: it
 * finds each letter and hands back its outline, as lines and curves. Ink
 * fills those outlines with the same smooth filler as its shapes, so text
 * and shapes look alike (desktop-spec.md, "Reading fonts").
 *
 * stb_truetype trusts the files it reads, so no font reaches it before
 * fontcheck.c has checked it, and Ink only asks it for things the
 * checker covers: finding a letter, its widths and its outline. A letter
 * number from the character map is also kept below the font's count of
 * letters before it's used, since stb doesn't check that for widths. */

#include "ink_font.h"
#include "ink_files.h"
#include "ink.h"
#include "math.h"
#include <stddef.h>                 /* size_t, for stb_truetype */

/* What stb_truetype needs, supplied from libgs. */
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#define STBTT_ifloor(x)     ((int)floor(x))
#define STBTT_iceil(x)      ((int)ceil(x))
#define STBTT_sqrt(x)       sqrt(x)
#define STBTT_pow(x, y)     pow(x, y)
#define STBTT_fmod(x, y)    fmod(x, y)
#define STBTT_cos(x)        cos(x)
#define STBTT_acos(x)       acos(x)
#define STBTT_fabs(x)       fabs(x)
#define STBTT_malloc(x, u)  ((void)(u), malloc(x))
#define STBTT_free(x, u)    ((void)(u), free(x))
#define STBTT_assert(x)     ((void)0)        /* the checker has seen to these */
#define STBTT_strlen(x)     strlen(x)
#define STBTT_memcpy        memcpy
#define STBTT_memset        memset
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#pragma clang diagnostic ignored "-Wsign-compare"
#pragma clang diagnostic ignored "-Wunused-parameter"
#include "stb_truetype.h"
#pragma clang diagnostic pop

#define MAX_FONT_BYTES (16u * 1024 * 1024)

struct ink_font {
    u8 *data;
    u64 length;
    u32 glyphs;
    stbtt_fontinfo info;
};

ink_font *ink_font_from_memory(const void *data, u64 length, const char **why)
{
    const char *reason = NULL;
    ink_font *f = NULL;
    if (length > MAX_FONT_BYTES) {
        reason = "is too big (over 16 MB)";
        goto out;
    }
    f = calloc(1, sizeof(*f));
    u8 *copy = malloc(length ? length : 1);
    if (!f || !copy) {
        free(copy);
        reason = ink_out_of_memory;
        goto out;
    }
    memcpy(copy, data, length);
    f->data = copy;
    f->length = length;
    reason = ink_check_font(f->data, f->length, &f->glyphs);
    if (!reason && !stbtt_InitFont(&f->info, f->data, 0))
        reason = "couldn't be opened";
out:
    if (reason) {
        if (f)
            free(f->data);
        free(f);
        f = NULL;
    }
    if (why)
        *why = reason;
    return f;
}

ink_font *ink_open_font(const char *path, char *why, int why_size)
{
    u8 *buf;
    u64 length;
    ink_font *f = NULL;
    const char *reason = ink_read_file(path, MAX_FONT_BYTES, &buf, &length);
    if (reason && strcmp(reason, "is too big") == 0)
        reason = "is too big (over 16 MB)";
    if (!reason)
        f = ink_font_from_memory(buf, length, &reason);
    free(buf);
    if (why && why_size > 0)
        strlcpy(why, reason ? reason : "", (usize)why_size);
    return f;
}

void ink_dispose_font(ink_font *f)
{
    if (!f)
        return;
    free(f->data);
    free(f);
}

void ink_font_metrics(ink_font *f, float size, float *ascent, float *descent, float *line_gap)
{
    int a, d, g;
    stbtt_GetFontVMetrics(&f->info, &a, &d, &g);
    float scale = stbtt_ScaleForMappingEmToPixels(&f->info, size);
    if (ascent) *ascent = a * scale;
    if (descent) *descent = -d * scale;
    if (line_gap) *line_gap = g * scale;
}

/* The next character of UTF-8 text; bad bytes become U+FFFD. */
static u32 next_char(const char **text)
{
    const u8 *s = (const u8 *)*text;
    u32 c = s[0];
    int extra = c < 0x80 ? 0 : (c & 0xe0) == 0xc0 ? 1 : (c & 0xf0) == 0xe0 ? 2 : (c & 0xf8) == 0xf0 ? 3 : -1;
    if (extra < 0) {
        *text += 1;
        return 0xfffd;
    }
    if (extra)
        c &= 0x3f >> extra;
    for (int i = 1; i <= extra; i++) {
        if ((s[i] & 0xc0) != 0x80) {
            *text += i;
            return 0xfffd;
        }
        c = c << 6 | (s[i] & 0x3f);
    }
    *text += 1 + extra;
    return c;
}

/* The letter for character c, kept within the font. */
static int glyph_for(ink_font *f, u32 c)
{
    int g = stbtt_FindGlyphIndex(&f->info, (int)c);
    return (g < 0 || (u32)g >= f->glyphs) ? 0 : g;
}

bool ink_font_has(ink_font *f, u32 c)
{
    return glyph_for(f, c) != 0;
}

float ink_text_width(ink_font *f, float size, const char *text)
{
    float scale = stbtt_ScaleForMappingEmToPixels(&f->info, size);
    float width = 0;
    while (*text) {
        int advance, lsb;
        stbtt_GetGlyphHMetrics(&f->info, glyph_for(f, next_char(&text)), &advance, &lsb);
        width += advance * scale;
    }
    return width;
}

static float draw_words(ink_canvas *c, ink_font *f, float size, float x, float y, const char *text,
                        ink_colour colour);

float ink_text_outline(ink_font *f, float size, float x, float y, float spacing, const char *text,
                       ink_outline_step step, void *ctx)
{
    float scale = stbtt_ScaleForMappingEmToPixels(&f->info, size);
    float pen = x;
    while (*text) {
        int g = glyph_for(f, next_char(&text));
        int advance, lsb;
        stbtt_GetGlyphHMetrics(&f->info, g, &advance, &lsb);
        stbtt_vertex *v = NULL;
        int n = stbtt_GetGlyphShape(&f->info, g, &v);
        if (!n && !stbtt_IsGlyphEmpty(&f->info, g))
            return -1;                         /* its outline couldn't be read into memory */
        bool ok = true;
        /* Font units go up from the baseline; the screen goes down. */
        for (int i = 0; ok && i < n; i++) {
            float p[4] = { pen + v[i].x * scale, y - v[i].y * scale, 0, 0 };
            if (v[i].type == STBTT_vmove) {
                ok = step(ctx, INK_OUTLINE_MOVE, p);
            } else if (v[i].type == STBTT_vcurve) {
                float q[4] = { pen + v[i].cx * scale, y - v[i].cy * scale, p[0], p[1] };
                ok = step(ctx, INK_OUTLINE_QUAD, q);
            } else {
                ok = step(ctx, INK_OUTLINE_LINE, p);   /* (cubic: CFF only, refused when the font is read) */
            }
        }
        stbtt_FreeShape(&f->info, v);
        if (!ok)
            return -1;
        pen += advance * scale + spacing;
    }
    return pen - x;
}

/* Through an engine (ink.h, "Engines"), words drawn the same way again
 * (the same font, size and words, at the same place within a dot) are
 * asked for by a key before any letter is read, so kept words cost only
 * a draw. */
float ink_text(ink_canvas *c, ink_font *f, float size, float x, float y, const char *text, ink_colour colour)
{
    if (!c->engine)
        return draw_words(c, f, size, x, y, text, colour);
    float s = ink_dots(c), px = x * s, py = y * s;
    int ax = (int)floorf(px), ay = (int)floorf(py);
    union { float f; u32 u; } sz = { size * s }, fx = { px - (float)ax }, fy = { py - (float)ay };
    u64 key = ink_engine_hash((u64)(usize)f, (u64)sz.u << 32 | 0x77);
    key = ink_engine_hash(key, (u64)fx.u << 32 | fy.u);
    for (const u8 *t = (const u8 *)text; *t; t++)
        key = ink_engine_hash(key, *t);
    key |= 1;
    if (c->engine->again(c, key, ax, ay, colour))
        return ink_text_width(f, size, text);
    ink_engine_words(key, ax, ay);
    float width = draw_words(c, f, size, x, y, text, colour);
    ink_engine_words(0, 0, 0);
    return width;
}

static float draw_words(ink_canvas *c, ink_font *f, float size, float x, float y, const char *text,
                        ink_colour colour)
{
    float scale = stbtt_ScaleForMappingEmToPixels(&f->info, size);
    ink_path *p = ink_new_path();
    float pen = x;
    while (*text) {
        int g = glyph_for(f, next_char(&text));
        int advance, lsb;
        stbtt_GetGlyphHMetrics(&f->info, g, &advance, &lsb);
        stbtt_vertex *v = NULL;
        int n = p ? stbtt_GetGlyphShape(&f->info, g, &v) : 0;
        if (p && !n && !stbtt_IsGlyphEmpty(&f->info, g))
            c->out_of_memory = true;               /* the letter's outline couldn't be read into memory */
        /* Font units go up from the baseline; the screen goes down. */
        #define PX(u) (pen + (u) * scale)
        #define PY(u) (y - (u) * scale)
        for (int i = 0; i < n; i++) {
            switch (v[i].type) {
            case STBTT_vmove:  ink_move_to(p, PX(v[i].x), PY(v[i].y)); break;
            case STBTT_vline:  ink_line_to(p, PX(v[i].x), PY(v[i].y)); break;
            case STBTT_vcurve: ink_quad_to(p, PX(v[i].cx), PY(v[i].cy), PX(v[i].x), PY(v[i].y)); break;
            default:           ink_line_to(p, PX(v[i].x), PY(v[i].y)); break;   /* cubic: CFF only, refused */
            }
        }
        #undef PX
        #undef PY
        stbtt_FreeShape(&f->info, v);
        pen += advance * scale;
    }
    if (p) {
        ink_fill_path(c, p, colour);
        ink_dispose_path(p);
    } else {
        c->out_of_memory = true;
    }
    return pen - x;
}


/* ---- Capitals (CSS's text-transform: uppercase) ---- */

/* The capital of c, or c if it has none: Latin (with its accents and
 * Latin Extended-A), Greek and Cyrillic. ß has no single capital: see
 * ink_text_upper. */
static u32 capital(u32 c)
{
    if (c >= 'a' && c <= 'z') return c - 32;
    if (c >= 0xe0 && c <= 0xfe && c != 0xf7) return c - 32;
    if (c == 0xff) return 0x178;                             /* ÿ */
    if (c == 0x131) return 'I';                              /* dotless ı */
    if (c == 0x17f) return 'S';                              /* long s */
    if ((c >= 0x100 && c <= 0x12f) || (c >= 0x132 && c <= 0x137) || (c >= 0x14a && c <= 0x177))
        return c & ~1u;                                      /* pairs: capital even, small odd */
    if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17e))
        return c & 1u ? c : c - 1;                           /* pairs: capital odd, small even */
    if (c == 0x3c2) return 0x3a3;                            /* final sigma */
    if (c >= 0x3b1 && c <= 0x3c9) return c - 32;             /* Greek */
    if (c >= 0x430 && c <= 0x44f) return c - 32;             /* Cyrillic */
    if (c >= 0x450 && c <= 0x45f) return c - 80;
    return c;
}

static int put_char(char *out, u32 c)
{
    if (c < 0x80) { out[0] = (char)c; return 1; }
    if (c < 0x800) { out[0] = (char)(0xc0 | c >> 6); out[1] = (char)(0x80 | (c & 0x3f)); return 2; }
    if (c < 0x10000) {
        out[0] = (char)(0xe0 | c >> 12); out[1] = (char)(0x80 | (c >> 6 & 0x3f)); out[2] = (char)(0x80 | (c & 0x3f));
        return 3;
    }
    out[0] = (char)(0xf0 | c >> 18); out[1] = (char)(0x80 | (c >> 12 & 0x3f));
    out[2] = (char)(0x80 | (c >> 6 & 0x3f)); out[3] = (char)(0x80 | (c & 0x3f));
    return 4;
}

int ink_text_upper(const char *text, char *out, int size)
{
    int n = 0;
    if (size <= 0)
        return 0;
    while (*text) {
        u32 c = next_char(&text);
        char b[8];
        int k = c == 0xdf ? (b[0] = 'S', b[1] = 'S', 2) : put_char(b, capital(c));   /* ß becomes SS, as CSS says */
        if (n + k >= size)
            break;                             /* cut short at a whole letter */
        for (int i = 0; i < k; i++)
            out[n++] = b[i];
    }
    out[n] = '\0';
    return n;
}
