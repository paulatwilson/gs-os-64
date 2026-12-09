/* Tinker's runtime (libtinker): the C that Tinker programs are linked
 * with, on libgs (docs/tinker-spec.md, step 6, built slice by slice with
 * step 5).
 *
 * Two kinds of name:
 *   tinker_NAME  a function a Tinkle file declares with ; in place of { }
 *                (made in C): Tinker's print is tinker_print.
 *   tk_rt_NAME   helpers that made code calls itself.
 *
 * Calls follow the ARM64 C rules: values in x0 to x7, the result in x0. */
#ifndef TINKER_RUNTIME_H
#define TINKER_RUNTIME_H

#include "types.h"

/* Counted values: strings, lists and records. Each starts with its count
 * and its shape, so one release frees any of them, and what they hold.
 * count < 0 marks one that's part of the program file itself (a literal),
 * which is never freed; a literal's shape is never read. */
struct tk_shape;
struct tk_counted {
    i64 count;
    const struct tk_shape *shape;
};

/* What a value is, so a list knows how to free and compare its items.
 * An int or bool needs none: its shape is NULL. Made by gen.c in the
 * program's read-only data; a string's and a float's are the runtime's. */
enum tk_shape_kind {
    TK_SHAPE_STRING = 1,
    TK_SHAPE_FLOAT,
    TK_SHAPE_LIST,              /* parts[0]: the shape of each item */
    TK_SHAPE_RECORD,            /* parts: each field's shape, in order */
};
struct tk_shape {
    i64 kind;
    i64 count;                  /* how many parts */
    const struct tk_shape *parts[];
};
extern const struct tk_shape tk_rt_shape_string, tk_rt_shape_float;

#define TK_SHAPE_KIND  0        /* offsets, for code made by gen.c */
#define TK_SHAPE_COUNT 8
#define TK_SHAPE_PARTS 16

/* A string: counted, so copies share it. */
struct tk_string {
    i64 count;
    const struct tk_shape *shape;   /* &tk_rt_shape_string */
    i64 len;
    char bytes[];       /* len bytes, then a 0 for C's sake */
};

#define TK_STRING_COUNT 0       /* offsets, for code made by gen.c */
#define TK_STRING_SHAPE 8
#define TK_STRING_LEN   16
#define TK_STRING_BYTES 24

/* A list: counted, so copies share it until one changes: a change to a
 * shared list copies it first (Paul's choice: values, not shared). Each
 * item is 8 bytes: an int, a bool, a float's bits or a counted value. */
struct tk_list {
    i64 count;
    const struct tk_shape *shape;   /* TK_SHAPE_LIST */
    i64 len;
    i64 items[];
};

#define TK_LIST_LEN   16        /* offsets, for code made by gen.c */
#define TK_LIST_ITEMS 24

/* A record: counted like a list, its fields 8 bytes each, in the order
 * of their names (so two records with the same fields are laid out alike,
 * whatever order they were written in). Its shape gives each field's. */
struct tk_record {
    i64 count;
    const struct tk_shape *shape;   /* TK_SHAPE_RECORD */
    i64 fields[];
};

#define TK_RECORD_FIELDS 16     /* offset, for code made by gen.c */

/* Why a program stopped (tk_rt_stop). */
enum tk_stop_why {
    TK_STOP_OVERFLOW = 1,       /* a whole number went past an int's limits */
    TK_STOP_DIVIDE_BY_ZERO,
    TK_STOP_OUT_OF_MEMORY,
    TK_STOP_DECIMAL_TOO_BIG,    /* a decimal went to infinity */
    TK_STOP_NOT_A_NUMBER,       /* a decimal isn't a real number (NaN) */
    TK_STOP_OUTSIDE_STRING,     /* s[i] with i not one of s's characters */
    TK_STOP_OUTSIDE_LIST,       /* list[i] with i not one of its places */
};

/* Where the program is: made code notes its file and line here before
 * every call into C (Paul's choice), so C can stop with the caller's
 * line (tk_rt_stop_here). */
struct tk_where {
    const char *file;
    i64 line;
};
extern struct tk_where tk_rt_where;

#define TK_WHERE_FILE 0                 /* offsets, for code made by gen.c */
#define TK_WHERE_LINE 8

/* Built in (Tinker.tnkl) */
void tinker_print(struct tk_string *text);
void tinker_exit(i64 code);

/* For made code */
struct tk_string *tk_rt_string_int(i64 n);
struct tk_string *tk_rt_string_bool(i64 b);
struct tk_string *tk_rt_string_float(double d);
void tk_rt_release(void *value);

/* Strings. Each string value made code holds is its own reference: a
 * literal (count -1) or a counted one. These take their strings' references
 * and give them up (they release them). */
struct tk_string *tk_rt_join(struct tk_string *a, struct tk_string *b);    /* a + b */
i64 tk_rt_compare(struct tk_string *a, struct tk_string *b);  /* <0, 0, >0: byte by byte, which
                                                                * for UTF-8 is by Unicode number */
i64 tk_rt_length(struct tk_string *s);        /* s.length: its characters (UTF-8 code points) */
i64 tk_rt_bytes(struct tk_string *s);         /* s.bytes */
struct tk_string *tk_rt_char_at(struct tk_string *s, i64 i);   /* s[i], one character; outside stops */
void tk_rt_stop(const char *file, i64 line, i64 why);
void tk_rt_stop_here(i64 why);          /* at tk_rt_where */

/* Lists, in lists.c. Like strings, these take their values' references.
 * An item goes in and comes out as 8 bytes; a counted one is a reference. */
struct tk_list *tk_rt_list_new(const struct tk_shape *shape, i64 len);   /* len empty items, to fill */
struct tk_list *tk_rt_list_add(struct tk_list *l, i64 item);     /* [...l, item] */
struct tk_list *tk_rt_list_join(struct tk_list *a, struct tk_list *b);    /* [...a, ...b] */
i64 tk_rt_list_get(struct tk_list *l, i64 i);                   /* l[i]; outside stops */
struct tk_list *tk_rt_list_with(struct tk_list *l, i64 i, i64 item);      /* l.with(i, item) */
i64 *tk_rt_list_slot(struct tk_list **holder, i64 i);    /* where l[i] is kept, *holder held only there */
struct tk_list *tk_rt_list_spliced(struct tk_list *l, i64 start, i64 skip, struct tk_list *in);
i64 tk_rt_list_length(struct tk_list *l);
i64 tk_rt_equal(void *a, void *b);      /* lists and records, item by item */

/* Records, in records.c. */
struct tk_record *tk_rt_record_new(const struct tk_shape *shape);      /* every field empty (0) */
struct tk_record *tk_rt_record_put(struct tk_record *r, i64 i, i64 value);   /* field i = value, r only here */
i64 tk_rt_record_get(struct tk_record *r, i64 i);
i64 *tk_rt_record_slot(struct tk_record **holder, i64 i);    /* where field i is kept, as list_slot */
void tk_rt_free_record(struct tk_record *r);

/* For lists.c: free a counted value whose count reached 0. */
void tk_rt_free_list(struct tk_list *l);
void tk_rt_release_as(i64 value, const struct tk_shape *shape);
void tk_rt_retain_as(i64 value, const struct tk_shape *shape);
bool tk_rt_counted(const struct tk_shape *shape);

/* The Maths library (Maths.tnkl, in /Libraries), in maths.c. floor, ceil
 * and round give an int (Paul's choice); one too big stops. */
double tinker_sqrt(double x);
double tinker_abs(double x);
i64 tinker_floor(double x);
i64 tinker_ceil(double x);
i64 tinker_round(double x);
double tinker_pow(double x, double y);
double tinker_sin(double x);
double tinker_cos(double x);
double tinker_tan(double x);
double tinker_atan2(double y, double x);
double tinker_log(double x);
double tinker_exp(double x);

#endif
