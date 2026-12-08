/* Tinker's runtime: see runtime.h. */

#include "runtime.h"
#include "gs.h"
#include <stdlib.h>
#include <string.h>

void tk_rt_stop(const char *file, i64 line, i64 why)
{
    static const char *const words[] = {
        [TK_STOP_OVERFLOW] = "this whole number is too big for an int",
        [TK_STOP_DIVIDE_BY_ZERO] = "divided by zero",
        [TK_STOP_OUT_OF_MEMORY] = "out of memory",
    };
    const char *what = why > 0 && (usize)why < sizeof(words) / sizeof(words[0]) && words[why] ? words[why]
                                                                                            : "something went wrong";
    /* On screen and in the system log (Paul's rule: real bugs stop the
     * program with the file and line). */
    gs_log_printf(GS_LOG_WARNING, "%s, line %ld: stopped: %s\n", file, (long)line, what);
    gs_exit(1);
}

static struct tk_string *new_string(i64 len)
{
    struct tk_string *s = malloc(sizeof(*s) + (usize)len + 1);
    if (!s)
        tk_rt_stop("Tinker", 0, TK_STOP_OUT_OF_MEMORY);
    s->count = 1;
    s->len = len;
    s->bytes[len] = '\0';
    return s;
}

void tk_rt_release(void *value)
{
    struct tk_string *s = value;
    if (s && s->count > 0 && --s->count == 0)
        free(s);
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

void tinker_print(struct tk_string *text)
{
    gs_write(GS_STDOUT, text->bytes, (u64)text->len);
    gs_write(GS_STDOUT, "\n", 1);
}

void tinker_exit(i64 code)
{
    gs_exit((int)code);
}
