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
    TK_SHAPE_FUNCTION,
    TK_SHAPE_BOX,
    TK_SHAPE_HANDLE,
    TK_SHAPE_BYTES,
    TK_SHAPE_MAP,               /* parts[0]: the keys' shape, parts[1]: the values' */
};
struct tk_shape {
    i64 kind;
    i64 count;                  /* how many parts */
    const struct tk_shape *parts[];
};
extern const struct tk_shape tk_rt_shape_string, tk_rt_shape_float, tk_rt_shape_function, tk_rt_shape_box,
    tk_rt_shape_strings, tk_rt_shape_handle, tk_rt_shape_bytes;

/* A thing made in C (a type made in C: `export type Path;` in a Tinkle
 * file), counted as Tinker's own values are. C keeps the thing itself,
 * `c`; when the last reference goes, `give_up(c)` is called (NULL: there's
 * nothing to give up, as the library keeps it: a window lives on the
 * screen until closed), then the record is freed. One record for each
 * thing, so two are the same thing when they're the same record. */
struct tk_handle {
    i64 count;
    const struct tk_shape *shape;   /* &tk_rt_shape_handle */
    void *c;
    void (*give_up)(void *c);
};
/* A new record for a thing C made (count 1); NULL (no memory) stops. */
struct tk_handle *tk_rt_handle(void *c, void (*give_up)(void *c));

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

/* Bytes: a list of 0 to 255, kept one byte each (Paul's choice A, 12 Dec
 * 2026), counted and copied on change as a list is. Laid out as a string
 * is, less the 0 at the end. */
struct tk_bytes {
    i64 count;
    const struct tk_shape *shape;   /* &tk_rt_shape_bytes */
    i64 len;
    u8 bytes[];
};

#define TK_BYTES_LEN   16       /* offsets, for code made by gen.c */
#define TK_BYTES_ITEMS 24

/* A map, Map<K, V> (Paul's choices, 12 Dec 2026): a value, counted and
 * copied on change as a list is, keys strings or ints. Its entries are
 * kept in the order their keys were first added (keys() gives them so,
 * as JavaScript's Map), with a table of where each key is, by its hash.
 * Its shape's parts: the keys' shape (a string's, or NULL for ints), the
 * values', then a list of each, for keys() and values(). */
struct tk_entry {
    i64 key, value;
    u64 hash;
};
struct tk_map {
    i64 count;
    const struct tk_shape *shape;   /* TK_SHAPE_MAP */
    i64 len;                        /* how many keys */
    i64 room;                       /* entries there's room for */
    struct tk_entry *entries;
    i64 slots;                      /* the table's size, a power of two, at least twice len */
    i64 *table;                     /* each an entry's place + 1, or 0 for none */
};

/* A record: counted like a list, its fields 8 bytes each, in the order
 * of their names (so two records with the same fields are laid out alike,
 * whatever order they were written in). Its shape gives each field's. */
struct tk_record {
    i64 count;
    const struct tk_shape *shape;   /* TK_SHAPE_RECORD */
    i64 fields[];
};

#define TK_RECORD_FIELDS 16     /* offset, for code made by gen.c */

/* A variable an arrow sees from around it lives in a box, shared by its
 * own function and every arrow that sees it, so each sees it live. A box
 * is counted; giving up its last reference gives up its value. */
struct tk_box {
    i64 count;
    const struct tk_shape *shape;   /* &tk_rt_shape_box */
    i64 value;
    const struct tk_shape *of;      /* the value's shape */
};

#define TK_BOX_VALUE 16         /* offset, for code made by gen.c */

/* A function as a value: counted like the rest. A named function, or an
 * arrow that sees nothing around it, is made by gen.c in the program's
 * read-only data (count -1); an arrow that sees variables around it is
 * made by tk_rt_function_new each time it's met, holding their boxes.
 * Made code calls one with its inputs in x0 up and the value itself in
 * x9, which is how an arrow reaches its boxes. */
struct tk_function {
    i64 count;
    const struct tk_shape *shape;   /* &tk_rt_shape_function */
    void *code;
    i64 inputs;                     /* how many it takes, for tk_rt_hand */
    i64 box_count;
    struct tk_box *boxes[];
};

#define TK_FUNCTION_CODE   16   /* offsets, for code made by gen.c */
#define TK_FUNCTION_INPUTS 24
#define TK_FUNCTION_BOXES  40
#define TK_FUNCTION_SELF  9     /* the register that holds it in a call */

/* Why a program stopped (tk_rt_stop). */
enum tk_stop_why {
    TK_STOP_OVERFLOW = 1,       /* a whole number went past an int's limits */
    TK_STOP_DIVIDE_BY_ZERO,
    TK_STOP_OUT_OF_MEMORY,
    TK_STOP_DECIMAL_TOO_BIG,    /* a decimal went to infinity */
    TK_STOP_NOT_A_NUMBER,       /* a decimal isn't a real number (NaN) */
    TK_STOP_OUTSIDE_STRING,     /* s[i] with i not one of s's characters */
    TK_STOP_OUTSIDE_LIST,       /* list[i] with i not one of its places */
    TK_STOP_BELOW_ZERO,         /* a count below 0, as in s.repeat(-1) */
    TK_STOP_NO_SCREEN,          /* the Toolbox couldn't start: the shell's screen is taken */
    TK_STOP_NEEDS_DESKTOP,      /* a window placed in points (newWindowAt), run in text */
    TK_STOP_NOT_A_SHORTCUT,     /* a menu item's shortcut isn't one letter or "" */
    TK_STOP_NOT_PAINTING,       /* drawing on a canvas outside its window's onPaint handler */
    TK_STOP_NOT_A_COLOUR,       /* a colour outside 0x00000000 to 0xFFFFFFFF */
    TK_STOP_NO_FONT,            /* a font name that isn't in System/Fonts, or won't open */
    TK_STOP_NOT_A_KEY,          /* isKeyDown given a code the Toolbox doesn't follow */
    TK_STOP_NOT_A_CAP,          /* stroke given a line end that isn't capButt, capRound or capSquare */
    TK_STOP_NOT_A_JOIN,         /* stroke given a corner that isn't joinMiter, joinRound or joinBevel */
    TK_STOP_SAME_PATH,          /* stroke given one path as both out and line */
    TK_STOP_TOO_MANY_WITHIN,    /* filling within more paths than Ink takes (4) */
    TK_STOP_NOT_A_GRADIENT,     /* a gradient's stops or spread aren't ones Ink can draw */
    TK_STOP_NOT_A_LAYER_KIND,   /* newLayer given a kind that isn't layerRedrawn or layerKept */
    TK_STOP_OTHER_WINDOW,       /* a layer drawn on another window's canvas */
    TK_STOP_LAYER_TOO_FAR,      /* a layer's dots in view past an int's 32 bits */
    TK_STOP_NOT_A_MESH,         /* newMesh's triangles not in threes, or naming a corner it hasn't */
    TK_STOP_NEEDS_GPU,          /* draw3d on a canvas the GPU doesn't draw */
    TK_STOP_NOT_IN_3D,          /* drawMesh with a scene draw3d has finished with */
    TK_STOP_NOT_A_CAMERA,       /* a camera's fov not between 0 and 180, or near and far not 0 < near < far */
    TK_STOP_TOO_MANY_LAMPS,     /* more lamps than Foundry takes (16) */
    TK_STOP_TOO_MANY_3D,        /* more windows drawn in 3D than Foundry has depth pictures for (8) */
    TK_STOP_NOT_A_VOICE,        /* a Voice with a number out of range */
    TK_STOP_NOT_A_SONG,         /* a Song whose tempo, times, notes or parts MIDI can't hold */
    TK_STOP_TWO_SEARCHES,       /* a second search box over one list */
    TK_STOP_SHIFT,              /* a << >> or >>> by less than 0 or more than 63 places */
    TK_STOP_NOT_A_BYTE,         /* a byte set to less than 0 or more than 255 */
};

/* A window's canvas (Ink.tnkl's Canvas): Ink's canvas while the window
 * paints, NULL otherwise, so drawing on it at any other time stops
 * rather than drawing into dots that are gone. One per window, made by
 * onPaint, a thing made in C (a tk_handle) freed once nothing holds it
 * (toolbox.c; drawn on in ink.c). */
/* A font by its name in System/Fonts, opened once and kept, and a
 * colour checked (0xAARRGGBB): stops as Ink's calls do (ink.c). */
struct ink_font;
struct tk_string;
struct ink_font *tk_font_named(const struct tk_string *name);
u32 tk_colour(i64 colour);

struct ink_canvas;
struct tk_canvas {
    void *window;
    struct ink_canvas *ink;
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

/* Two results from C, in x0 and x1 (the ARM64 C rule for a 16-byte
 * struct), as a Tinker function with two results gives them back. */
struct tk_two {
    i64 a, b;
};

/* Built in (Tinker.tnkl). An error is a string underneath (its words);
 * none is 0, as for any value that may be none. */
void tinker_print(struct tk_string *text);
void tinker_exit(i64 code);
struct tk_string *tinker_input(struct tk_string *prompt);
struct tk_two tinker_readFile(struct tk_string *name);         /* text, error */
struct tk_string *tinker_writeFile(struct tk_string *name, struct tk_string *text);   /* error */
struct tk_list *tinker_args(void);

/* For made code: main hands over its argc and argv first; an error's
 * words (or "none"); a program stopped by try in loose code. */
void tk_rt_start(i64 argc, char **argv);
struct tk_string *tk_rt_string_error(struct tk_string *err);
struct tk_string *tk_rt_error_about(const char *what, usize len, const char *why);   /* "what: why" */
/* An error for a GS/OS call that went wrong with `what`, as GS/OS words
 * it; but no memory left stops the program, as it does anywhere in
 * Tinker, rather than coming back as an error to be passed over. */
struct tk_string *tk_rt_gs_error(const char *what, usize len, int err);
void tk_rt_stop_error(struct tk_string *err);
struct tk_string *tk_rt_text(const char *bytes, i64 len);
struct tk_two tk_rt_int_text(struct tk_string *s);      /* int("42"): the number and an error */
struct tk_two tk_rt_float_text(struct tk_string *s);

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
void tk_rt_stopped(const char *file, i64 line, const char *what, usize len);   /* the one way out */
extern void (*tk_rt_before_stop)(void);    /* set while something has the screen (toolbox.c) */
void tk_rt_stop_here(i64 why);          /* at tk_rt_where */
/* Set while a Workshop debugs the program (debug.c): told before it stops. */
extern void (*tk_rt_debug_crashed)(const char *file, i64 line);

/* Lists, in lists.c. Like strings, these take their values' references.
 * An item goes in and comes out as 8 bytes; a counted one is a reference. */
struct tk_list *tk_rt_list_new(const struct tk_shape *shape, i64 len);   /* len empty items, to fill */
struct tk_list *tk_rt_list_add(struct tk_list *l, i64 item);     /* [...l, item] */
struct tk_list *tk_rt_list_concat(struct tk_list *a, struct tk_list *b);    /* [...a, ...b] */
struct tk_list *tk_rt_list_take(struct tk_list *l, struct tk_list **place);    /* v = [...v, x]: v lets go */
i64 tk_rt_list_get(struct tk_list *l, i64 i);                   /* l[i]; outside stops */
struct tk_list *tk_rt_list_with(struct tk_list *l, i64 i, i64 item);      /* l.with(i, item) */
i64 *tk_rt_list_slot(struct tk_list **holder, i64 i);    /* where l[i] is kept, *holder held only there */
struct tk_list *tk_rt_list_spliced(struct tk_list *l, i64 start, i64 skip, struct tk_list *in);
i64 tk_rt_list_length(struct tk_list *l);
i64 tk_rt_equal(void *a, void *b);      /* lists and records, item by item */
bool tk_rt_same(i64 a, i64 b, const struct tk_shape *shape);     /* without taking references */

/* Bytes, in bytes.c, as lists are: they take their values' references.
 * A byte going in that isn't 0 to 255 stops (TK_STOP_NOT_A_BYTE). */
struct tk_bytes *tk_rt_bytes_new(i64 len);                          /* len zeros */
struct tk_bytes *tk_rt_bytes_put(struct tk_bytes *b, i64 i, i64 x);  /* b[i] = x, b held only here */
struct tk_bytes *tk_rt_bytes_add(struct tk_bytes *b, i64 x);         /* [...b, x] */
struct tk_bytes *tk_rt_bytes_concat(struct tk_bytes *a, struct tk_bytes *b);   /* [...a, ...b] */
struct tk_bytes *tk_rt_bytes_take(struct tk_bytes *b, struct tk_bytes **place);  /* b = [...b, x]: b lets go */
i64 tk_rt_bytes_get(struct tk_bytes *b, i64 i);                     /* b[i]; outside stops */
i64 tk_rt_bytes_length(struct tk_bytes *b);
u8 *tk_rt_bytes_slot(struct tk_bytes **holder, i64 i);    /* where b[i] is kept, *holder held only there */
i64 tk_rt_bytes_includes(struct tk_bytes *b, i64 x, i64 given);
i64 tk_rt_bytes_indexOf(struct tk_bytes *b, i64 x, i64 given);
struct tk_bytes *tk_rt_bytes_slice(struct tk_bytes *b, i64 start, i64 end, i64 given);
struct tk_bytes *tk_rt_bytes_with(struct tk_bytes *b, i64 i, i64 x, i64 given);
struct tk_bytes *tk_rt_bytes_text(struct tk_string *s);     /* bytes(s): its UTF-8 */
struct tk_string *tk_rt_text_bytes(struct tk_bytes *b);     /* string(b): bad bytes as U+FFFD */
struct tk_two tinker_readBytes(struct tk_string *name);     /* bytes, error */
struct tk_string *tinker_writeBytes(struct tk_string *name, struct tk_bytes *b);   /* error */

/* Maps, in maps.c. They take their values' references, keys' too. */
struct tk_map *tk_rt_map_new(const struct tk_shape *shape);         /* empty */
struct tk_two tk_rt_map_get(struct tk_map *m, i64 key);    /* m[k]: its value (a reference), and 1 if there */
i64 *tk_rt_map_slot(struct tk_map **holder, i64 key, i64 empty);    /* where m[k] is kept, added holding empty
                                                                      * if it isn't there; *holder held only there */
i64 tk_rt_map_size(struct tk_map *m);
i64 tk_rt_map_has(struct tk_map *m, i64 key, i64 given);
struct tk_list *tk_rt_map_keys(struct tk_map *m, i64 given);       /* in the order added */
struct tk_list *tk_rt_map_values(struct tk_map *m, i64 given);
struct tk_map *tk_rt_map_without(struct tk_map *m, i64 key, i64 given);
bool tk_rt_map_same(const struct tk_map *a, const struct tk_map *b);    /* the same keys and values */
void tk_rt_free_map(struct tk_map *m);

/* Records, in records.c. */
struct tk_record *tk_rt_record_new(const struct tk_shape *shape);      /* every field empty (0) */
struct tk_record *tk_rt_record_put(struct tk_record *r, i64 i, i64 value);   /* field i = value, r only here */
i64 tk_rt_record_get(struct tk_record *r, i64 i);
i64 *tk_rt_record_slot(struct tk_record **holder, i64 i);    /* where field i is kept, as list_slot */
void tk_rt_free_record(struct tk_record *r);

/* Functions and boxes, in functions.c. */
struct tk_box *tk_rt_box_new(const struct tk_shape *of, i64 value);     /* takes value's reference */
struct tk_function *tk_rt_function_new(const struct tk_function *made, i64 boxes);  /* made's code, boxes to fill */
/* The most values C hands a Tinker function: its 8 registers, less the
 * one C names the function in. */
#define TK_HAND_MOST 7
i64 tk_rt_call(const struct tk_function *f, const i64 v[TK_HAND_MOST]);   /* f(v...) from C; f takes them over */
i64 tk_rt_hand(const struct tk_function *f, const i64 *values, const struct tk_shape *const *shapes, i64 count);
i64 tk_rt_ask(const struct tk_function *f, struct tk_list *l, i64 i);  /* f(item i, i, l) */
i64 tk_rt_list_reduce(struct tk_list *l, struct tk_function *f, i64 start, const struct tk_shape *sum_shape);
struct tk_list *tk_rt_list_filter(struct tk_list *l, struct tk_function *f);
struct tk_list *tk_rt_list_map(struct tk_list *l, struct tk_function *f, const struct tk_shape *shape);
void tk_rt_free_box(struct tk_box *b);

/* String and list functions, in methods.c: tk_rt_text_NAME and
 * tk_rt_list_NAME for s.NAME(...) and list.NAME(...). Each takes its
 * values' references; the last input is how many were written. */
void tk_rt_free_function(struct tk_function *f);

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
i64 tinker_floatBits(double x);
double tinker_bitsFloat(i64 bits);

#endif
