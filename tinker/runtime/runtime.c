/* Tinker's runtime: see runtime.h. */

#include "runtime.h"
#include "gs.h"
#include "dtoa.h"
#include <stdlib.h>
#include <string.h>

struct tk_where tk_rt_where = { "Tinker", 0 };
void (*tk_rt_debug_crashed)(const char *file, i64 line);
const struct tk_shape tk_rt_shape_string = { TK_SHAPE_STRING, 0 };
const struct tk_shape tk_rt_shape_float = { TK_SHAPE_FLOAT, 0 };
const struct tk_shape tk_rt_shape_function = { TK_SHAPE_FUNCTION, 0 };
const struct tk_shape tk_rt_shape_handle = { TK_SHAPE_HANDLE, 0 };

struct tk_handle *tk_rt_handle(void *c, void (*give_up)(void *c))
{
    struct tk_handle *h = malloc(sizeof(*h));
    if (!c || !h) {
        if (c && give_up)
            give_up(c);
        free(h);
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    }
    *h = (struct tk_handle){ 1, &tk_rt_shape_handle, c, give_up };
    return h;
}

void (*tk_rt_before_stop)(void);

/* The one way a program stops: whatever has the screen gives it back
 * first (the Toolbox, while windows are open), so the words are seen; then
 * they're printed (Paul's rule: real bugs stop the program with the file
 * and line), and the program gives up (gs_give_up): the kernel logs it and
 * keeps a crash report, and on the desktop a Stop alert names it. */
void tk_rt_stopped(const char *file, i64 line, const char *what, usize len)
{
    void (*crash)(const char *, i64) = tk_rt_debug_crashed;
    tk_rt_debug_crashed = NULL;         /* once */
    if (crash)
        crash(file, line);              /* the Workshop shows where, and the values */
    void (*before)(void) = tk_rt_before_stop;
    tk_rt_before_stop = NULL;           /* once, even if it stops again */
    if (before)
        before();
    printf("%s, line %ld: stopped: %.*s\n", file, (long)line, (int)len, what);
    /* The kernel logs it, keeps a crash report, and on the desktop names
     * it in a Stop alert (docs/system-log-spec.md, "Programs that stop"). */
    char reason[GS_LOG_TEXT_MAX];
    snprintf(reason, sizeof(reason), "%.*s (line %ld of %s)", (int)len, what, (long)line, file);
    gs_give_up(reason);
}

void tk_rt_stop(const char *file, i64 line, i64 why)
{
    static const char *const words[] = {
        [TK_STOP_OVERFLOW] = "this whole number is too big for an int",
        [TK_STOP_DIVIDE_BY_ZERO] = "divided by zero",
        [TK_STOP_OUT_OF_MEMORY] = "out of memory",
        [TK_STOP_DECIMAL_TOO_BIG] = "this decimal is too big for a float",
        [TK_STOP_NOT_A_NUMBER] = "this decimal isn't a real number",
        [TK_STOP_OUTSIDE_STRING] = "this place is outside the string",
        [TK_STOP_OUTSIDE_LIST] = "this place is outside the list",
        [TK_STOP_BELOW_ZERO] = "this count can't be below 0",
        [TK_STOP_NO_SCREEN] = "windows can't open: another program has this shell's screen (open another "
                              "shell with Ctrl-E)",
        [TK_STOP_NEEDS_DESKTOP] = "this window needs the desktop: start the program there, or with open",
        [TK_STOP_NOT_A_SHORTCUT] = "a shortcut is one letter, A to Z, or \"\" for none",
        [TK_STOP_NOT_PAINTING] = "draw on a canvas only in its window's onPaint handler, and not inside draw3d",
        [TK_STOP_NOT_A_COLOUR] = "a colour is 0x00000000 to 0xFFFFFFFF, as 0xAARRGGBB",
        [TK_STOP_NO_FONT] = "no font of that name in System/Fonts, or it won't open",
        [TK_STOP_NOT_A_KEY] = "not a key code the Toolbox follows: KeyA to KeyZ, Digit0 to Digit9, F1 to F12, the arrows, Space, Enter, Escape, Tab, Backspace or a punctuation key",
        [TK_STOP_NOT_A_CAP] = "a line's ends are capButt, capRound or capSquare",
        [TK_STOP_NOT_A_JOIN] = "a line's corners are joinMiter, joinRound or joinBevel",
        [TK_STOP_SAME_PATH] = "stroke draws one path's lines into another: give it two paths",
        [TK_STOP_TOO_MANY_WITHIN] = "a shape can be filled within 4 paths at most",
        [TK_STOP_NOT_A_GRADIENT] = "a gradient has 1 to 16 stops, as many offsets as colours, each offset 0 to 1 "
                                   "and none less than the one before; its spread is spreadPad, spreadReflect or "
                                   "spreadRepeat",
        [TK_STOP_NOT_A_LAYER_KIND] = "a layer is layerRedrawn or layerKept",
        [TK_STOP_OTHER_WINDOW] = "a layer is drawn only on its own window's canvas",
        [TK_STOP_LAYER_TOO_FAR] = "this part of the layer is too far out: its dots go past an int's 32 bits",
        [TK_STOP_NOT_A_MESH] = "a mesh's triangles are three corner numbers each, 0 to one less than its corners "
                               "(or none, for corners in threes)",
        [TK_STOP_NEEDS_GPU] = "3D is drawn only by the GPU: draw3d goes in onGpuPaint",
        [TK_STOP_NOT_IN_3D] = "draw meshes only inside draw3d's function, into the scene it hands over",
        [TK_STOP_NOT_A_CAMERA] = "a camera's fov is between 0 and 180, and 0 < near < far",
        [TK_STOP_TOO_MANY_LAMPS] = "3D takes 16 lamps at most",
        [TK_STOP_TOO_MANY_3D] = "3D can be drawn in 8 windows at most",
        [TK_STOP_NOT_A_VOICE] = "not a voice VoxBox has: voice and robot are 0 to 1, speed 0.25 to 4, pitch 0 (its own) "
                                "to 127, lively 0 to 3",
        [TK_STOP_NOT_A_SONG] = "not a song MIDI can hold: a tempo of about 3.6 to 60 million; beats above 0; "
                               "loopFrom 0 or more and before the end; each note's pitch 0 to 127, loudness above "
                               "0 and at most 1, at least 1/960 of a beat long and over by the end; 15 parts at "
                               "most that aren't drums, each instrument 0 to 127 or drums; a sung line has a note "
                               "or more, each pitch 1 to 127",
        [TK_STOP_TWO_SEARCHES] = "a list has one search box at most",
        [TK_STOP_SHIFT] = "a shift moves 0 to 63 places",
        [TK_STOP_NOT_A_BYTE] = "a byte is 0 to 255",
    };
    const char *what = why > 0 && (usize)why < sizeof(words) / sizeof(words[0]) && words[why] ? words[why]
                                                                                            : "something went wrong";
    tk_rt_stopped(file, line, what, strlen(what));
}

void tk_rt_stop_here(i64 why)
{
    tk_rt_stop(tk_rt_where.file, tk_rt_where.line, why);
}

static struct tk_string *new_string(i64 len)
{
    struct tk_string *s = malloc(sizeof(*s) + (usize)len + 1);
    if (!s)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    s->count = 1;
    s->shape = &tk_rt_shape_string;
    s->len = len;
    s->bytes[len] = '\0';
    return s;
}

/* s[i]'s last place, so a loop walking a string doesn't start from the
 * front each time. A string never changes once made; one that's freed is
 * forgotten here, so its memory used again can't be mistaken for it. */
static struct {
    const struct tk_string *s;
    i64 index, offset;          /* character index, and where it starts */
} last_place;

/* Give up a reference to a counted value; the last one frees it, and
 * what it holds. 0 (an empty place) is passed over. */
void tk_rt_release(void *value)
{
    struct tk_counted *v = value;
    if (!v || v->count <= 0 || --v->count > 0)
        return;
    if (v->shape->kind == TK_SHAPE_LIST) {
        tk_rt_free_list(value);
        return;
    }
    if (v->shape->kind == TK_SHAPE_RECORD) {
        tk_rt_free_record(value);
        return;
    }
    if (v->shape->kind == TK_SHAPE_FUNCTION) {
        tk_rt_free_function(value);
        return;
    }
    if (v->shape->kind == TK_SHAPE_BOX) {
        tk_rt_free_box(value);
        return;
    }
    if (v->shape->kind == TK_SHAPE_MAP) {
        tk_rt_free_map(value);
        return;
    }
    if (v->shape->kind == TK_SHAPE_HANDLE) {
        struct tk_handle *h = value;
        if (h->give_up)
            h->give_up(h->c);
        free(h);
        return;
    }
    if (last_place.s == value)
        last_place.s = NULL;
    free(v);
}

bool tk_rt_counted(const struct tk_shape *shape)
{
    return shape && shape->kind != TK_SHAPE_FLOAT;
}

void tk_rt_release_as(i64 value, const struct tk_shape *shape)
{
    if (tk_rt_counted(shape))
        tk_rt_release((void *)value);
}

void tk_rt_retain_as(i64 value, const struct tk_shape *shape)
{
    struct tk_counted *v = (void *)value;
    if (tk_rt_counted(shape) && v && v->count > 0)
        v->count++;
}

/* A byte that carries on a character, rather than starting one. */
static bool carries_on(char c)
{
    return ((unsigned char)c & 0xC0) == 0x80;
}

i64 tk_rt_length(struct tk_string *s)
{
    i64 n = 0;
    for (i64 b = 0; b < s->len; b++)
        n += !carries_on(s->bytes[b]);
    tk_rt_release(s);
    return n;
}

i64 tk_rt_bytes(struct tk_string *s)
{
    i64 n = s->len;
    tk_rt_release(s);
    return n;
}

struct tk_string *tk_rt_char_at(struct tk_string *s, i64 i)
{
    i64 index = 0, at = 0;
    if (last_place.s == s && last_place.index <= i) {
        index = last_place.index;
        at = last_place.offset;
    }
    while (i >= 0 && at < s->len && index < i) {
        at++;
        while (at < s->len && carries_on(s->bytes[at]))
            at++;
        index++;
    }
    if (i < 0 || at >= s->len)
        tk_rt_stop_here(TK_STOP_OUTSIDE_STRING);
    last_place.s = s;
    last_place.index = index;
    last_place.offset = at;
    i64 end = at + 1;
    while (end < s->len && carries_on(s->bytes[end]))
        end++;
    struct tk_string *c = new_string(end - at);
    memcpy(c->bytes, s->bytes + at, (usize)(end - at));
    tk_rt_release(s);
    return c;
}

struct tk_string *tk_rt_join(struct tk_string *a, struct tk_string *b)
{
    if (a->len == 0) {
        tk_rt_release(a);
        return b;
    }
    if (b->len == 0) {
        tk_rt_release(b);
        return a;
    }
    struct tk_string *s = new_string(a->len + b->len);
    memcpy(s->bytes, a->bytes, (usize)a->len);
    memcpy(s->bytes + a->len, b->bytes, (usize)b->len);
    tk_rt_release(a);
    tk_rt_release(b);
    return s;
}

i64 tk_rt_compare(struct tk_string *a, struct tk_string *b)
{
    i64 n = a->len < b->len ? a->len : b->len;
    int d = memcmp(a->bytes, b->bytes, (usize)n);
    i64 r = d != 0 ? d : a->len - b->len;
    tk_rt_release(a);
    tk_rt_release(b);
    return r;
}

struct tk_string *tk_rt_string_int(i64 n)
{
    char buf[24], *p = buf + sizeof(buf);
    u64 v = n < 0 ? 0 - (u64)n : (u64)n;       /* safe for the most negative int */
    do
        *--p = (char)('0' + v % 10);
    while (v /= 10);
    if (n < 0)
        *--p = '-';
    i64 len = buf + sizeof(buf) - p;
    struct tk_string *s = new_string(len);
    memcpy(s->bytes, p, (usize)len);
    return s;
}

struct tk_string *tk_rt_string_bool(i64 b)
{
    const char *word = b ? "true" : "false";
    i64 len = (i64)strlen(word);
    struct tk_string *s = new_string(len);
    memcpy(s->bytes, word, (usize)len);
    return s;
}

/* A decimal as the shortest text that reads back exactly (Paul's choice),
 * laid out by Python's rule (Paul's choice A): plain from 0.0001 up to
 * just under 10^16, with at least one decimal place (1.0); otherwise one
 * digit, the rest after the point, and an exponent Tinker reads back
 * (1e16, 1.5e-7). Made code never hands it infinity or NaN. */
struct tk_string *tk_rt_string_float(double d)
{
    int decpt, sign;
    char *end;
    char *digits = dtoa(d, 0, 0, &decpt, &sign, &end);
    if (!digits)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    int len = (int)(end - digits);
    char buf[40], *p = buf;                 /* 17 digits, a sign, a point, zeros or an exponent */
    if (sign)
        *p++ = '-';
    int x = decpt - 1;                      /* the exponent, as in d.ddd times 10^x */
    if (x >= -4 && x < 16) {
        if (decpt <= 0) {                   /* 0.000ddd */
            *p++ = '0';
            *p++ = '.';
            for (int i = 0; i < -decpt; i++)
                *p++ = '0';
            for (int i = 0; i < len; i++)
                *p++ = digits[i];
        } else {                            /* ddd.ddd, or ddd00.0 */
            for (int i = 0; i < decpt; i++)
                *p++ = i < len ? digits[i] : '0';
            *p++ = '.';
            if (len <= decpt)
                *p++ = '0';
            for (int i = decpt; i < len; i++)
                *p++ = digits[i];
        }
    } else {
        *p++ = digits[0];
        if (len > 1) {
            *p++ = '.';
            for (int i = 1; i < len; i++)
                *p++ = digits[i];
        }
        *p++ = 'e';
        if (x < 0) {
            *p++ = '-';
            x = -x;
        }
        char tmp[4];
        int n = 0;
        do
            tmp[n++] = (char)('0' + x % 10);
        while (x /= 10);
        while (n)
            *p++ = tmp[--n];
    }
    freedtoa(digits);
    i64 n = p - buf;
    struct tk_string *s = new_string(n);
    memcpy(s->bytes, buf, (usize)n);
    return s;
}

/* A new counted string holding these bytes. */
struct tk_string *tk_rt_text(const char *bytes, i64 len)
{
    struct tk_string *s = new_string(len);
    memcpy(s->bytes, bytes, (usize)len);
    return s;
}

void tinker_print(struct tk_string *text)
{
    gs_write(GS_STDOUT, text->bytes, (u64)text->len);
    gs_write(GS_STDOUT, "\n", 1);
}

void tinker_exit(i64 code)
{
    gs_exit((int)code);
}

/* An error, "what: why": what went wrong (a file's name, say, `len`
 * bytes of it) and why, as GS/OS words it. */
struct tk_string *tk_rt_error_about(const char *what, usize len, const char *why)
{
    usize n = len + 2 + strlen(why);
    char *buf = malloc(n);
    if (!buf)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    memcpy(buf, what, len);
    memcpy(buf + len, ": ", 2);
    memcpy(buf + len + 2, why, strlen(why));
    struct tk_string *e = tk_rt_text(buf, (i64)n);
    free(buf);
    return e;
}

struct tk_string *tk_rt_gs_error(const char *what, usize len, int err)
{
    if (err == GS_ERR_NO_MEMORY)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    return tk_rt_error_about(what, len, gs_error_about(what, err));
}
