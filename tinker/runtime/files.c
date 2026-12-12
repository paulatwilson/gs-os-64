/* Tinker's files, input, the program's words and errors (docs/tinker-
 * spec.md, slice 4). An error is a counted string holding its words;
 * none (no error) is 0, as for any value that may be none. Names are
 * found as the shell finds them: from the program's current folder. */

#include "runtime.h"
#include "gs.h"
#include <stdlib.h>
#include <string.h>

/* name's text as a C string (Tinker strings end with a 0 for C's sake). */
static const char *c_text(const struct tk_string *s)
{
    return s->bytes;
}

/* An error saying what went wrong with name, as GS/OS words it:
 * "Notes: Not found". */
static struct tk_string *error_about(const struct tk_string *name, int err)
{
    return tk_rt_gs_error(c_text(name), (usize)name->len, err);
}

/* A list of strings' shape, for args(). */
const struct tk_shape tk_rt_shape_strings = { TK_SHAPE_LIST, 1, { &tk_rt_shape_string } };

/* The whole of a file, into *buf (malloc'd) and *len: 0, or GS/OS's
 * error, with nothing to free. */
static int read_whole(const struct tk_string *name, char **buf, usize *len)
{
    *buf = NULL;
    *len = 0;
    int fd = gs_open(c_text(name), GS_OPEN_READ, NULL);
    if (fd < 0)
        return fd;
    usize room = 4096;
    char *b = malloc(room);
    for (;;) {
        if (!b)
            tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
        i64 got = gs_read(fd, b + *len, room - *len);
        if (got < 0) {
            free(b);
            gs_close(fd);
            *len = 0;
            return (int)got;
        }
        if (got == 0)
            break;
        *len += (usize)got;
        if (*len == room) {
            room *= 2;
            char *more = realloc(b, room);
            if (!more)
                free(b);
            b = more;
        }
    }
    gs_close(fd);
    *buf = b;
    return 0;
}

/* bytes..len into the file `name`, of type `type` if it's new; one there
 * already keeps its own type (a TNKR stays a TNKR, as Tinker Workshop
 * needs). The error, or none. */
static struct tk_string *write_whole(const struct tk_string *name, const void *bytes, i64 len, const char *type)
{
    struct gs_file_info info;
    if (gs_info(c_text(name), &info) == GS_OK)
        type = info.type;
    int fd = gs_open(c_text(name), GS_OPEN_WRITE, type);
    if (fd < 0)
        return error_about(name, fd);
    i64 put = gs_write(fd, bytes, (u64)len);
    int closed = gs_close(fd);              /* the contents are saved here */
    if (put < 0)
        return error_about(name, (int)put);
    if (closed < 0)
        return error_about(name, closed);
    return NULL;
}

struct tk_two tinker_readFile(struct tk_string *name)
{
    struct tk_two r = { 0, 0 };
    char *buf;
    usize len;
    int err = read_whole(name, &buf, &len);
    if (err) {
        r.a = (i64)tk_rt_text("", 0);
        r.b = (i64)error_about(name, err);
        return r;
    }
    r.a = (i64)tk_rt_text(buf, (i64)len);
    free(buf);
    return r;
}

/* A new file is text. */
struct tk_string *tinker_writeFile(struct tk_string *name, struct tk_string *text)
{
    return write_whole(name, text->bytes, text->len, "TXT");
}

/* A file's bytes, exactly as they are. */
struct tk_two tinker_readBytes(struct tk_string *name)
{
    struct tk_two r = { 0, 0 };
    char *buf;
    usize len;
    int err = read_whole(name, &buf, &len);
    if (err) {
        r.a = (i64)tk_rt_bytes_new(0);
        r.b = (i64)error_about(name, err);
        return r;
    }
    struct tk_bytes *b = tk_rt_bytes_new((i64)len);
    memcpy(b->bytes, buf, len);
    free(buf);
    r.a = (i64)b;
    return r;
}

/* A new file is a program (BIN) if it starts as an ELF file does
 * (7F 45 4C 46: 0x7F, then "ELF"), so the compiler's output runs; any
 * other is data (DAT). */
struct tk_string *tinker_writeBytes(struct tk_string *name, struct tk_bytes *b)
{
    static const u8 elf[4] = { 0x7F, 'E', 'L', 'F' };
    bool program = b->len >= 4 && memcmp(b->bytes, elf, 4) == 0;
    return write_whole(name, b->bytes, b->len, program ? "BIN" : "DAT");
}

/* A line typed, without its Return. Ctrl-C ends the program, as it does
 * any program at a prompt. */
struct tk_string *tinker_input(struct tk_string *prompt)
{
    static char line[4096];
    gs_write(GS_STDOUT, prompt->bytes, (u64)prompt->len);
    int len = gs_read_line(line, sizeof(line), false);
    if (len < 0)
        gs_exit(1);
    return tk_rt_text(line, len);
}

static i64 word_count;
static char **words;

void tk_rt_start(i64 argc, char **argv)
{
    word_count = argc;
    words = argv;
}

/* The words typed after the program's name. */
struct tk_list *tinker_args(void)
{
    i64 n = word_count > 1 ? word_count - 1 : 0;
    struct tk_list *l = tk_rt_list_new(&tk_rt_shape_strings, n);
    for (i64 i = 0; i < n; i++)
        l->items[i] = (i64)tk_rt_text(words[i + 1], (i64)strlen(words[i + 1]));
    return l;
}

/* The folder this program's app is in (its package), wherever it's been
 * moved: gs_my_package. */
struct tk_two tinker_appFolder(void)
{
    char path[GS_PATH_MAX];
    struct tk_two r = { 0, 0 };
    int err = gs_my_package(path, sizeof(path));
    if (err != GS_OK) {
        r.a = (i64)tk_rt_text("", 0);
        r.b = (i64)tk_rt_gs_error("this app", strlen("this app"), err);
        return r;
    }
    r.a = (i64)tk_rt_text(path, (i64)strlen(path));
    return r;
}

/* string(err): its words, or "none" for no error. */
struct tk_string *tk_rt_string_error(struct tk_string *err)
{
    return err ? err : tk_rt_text("none", 4);
}

void tk_rt_stop_error(struct tk_string *err)
{
    tk_rt_stopped(tk_rt_where.file, tk_rt_where.line, err->bytes, (usize)err->len);
}

/* int("42") and float("1.5"): the text read as a number, spaces around it
 * allowed, as JavaScript's Number() allows them; anything else is an
 * error naming the text. Each takes the text's reference. */
static bool space(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

static struct tk_two not_a_number(struct tk_string *s, const char *what)
{
    usize n = (usize)s->len + strlen(what) + 2;
    char *buf = malloc(n + 1);
    if (!buf)
        tk_rt_stop_here(TK_STOP_OUT_OF_MEMORY);
    buf[0] = '"';
    memcpy(buf + 1, s->bytes, (usize)s->len);
    buf[s->len + 1] = '"';
    memcpy(buf + s->len + 2, what, strlen(what));
    struct tk_two r = { 0, (i64)tk_rt_text(buf, (i64)n) };
    free(buf);
    tk_rt_release(s);
    return r;
}

struct tk_two tk_rt_int_text(struct tk_string *s)
{
    const char *p = s->bytes, *end = s->bytes + s->len;
    while (p < end && space(*p))
        p++;
    while (end > p && space(end[-1]))
        end--;
    bool minus = p < end && *p == '-';
    p += p < end && (*p == '-' || *p == '+');
    if (p == end)
        return not_a_number(s, " isn't a whole number");
    for (const char *q = p; q < end; q++)          /* a number at all, before its size */
        if (*q < '0' || *q > '9')
            return not_a_number(s, " isn't a whole number");
    u64 n = 0, limit = minus ? (u64)1 << 63 : ((u64)1 << 63) - 1;
    for (; p < end; p++) {
        u64 d = (u64)(*p - '0');
        if (n > (limit - d) / 10)
            return not_a_number(s, " is too big for an int");
        n = n * 10 + d;
    }
    struct tk_two r = { minus ? (i64)(0 - n) : (i64)n, 0 };
    tk_rt_release(s);
    return r;
}

struct tk_two tk_rt_float_text(struct tk_string *s)
{
    const char *p = s->bytes, *end = s->bytes + s->len;
    while (p < end && space(*p))
        p++;
    while (end > p && space(end[-1]))
        end--;
    char *stop = NULL;
    double d = 0;
    if (p < end)
        d = strtod(p, &stop);
    if (p == end || stop != end || d != d)
        return not_a_number(s, " isn't a number");
    if (d > 1.7976931348623157e308 || d < -1.7976931348623157e308)
        return not_a_number(s, " is too big for a float");
    struct tk_two r = { 0, 0 };
    memcpy(&r.a, &d, sizeof(d));
    tk_rt_release(s);
    return r;
}
