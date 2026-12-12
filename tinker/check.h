/* Checking types (docs/tinker-spec.md, step 4).
 *
 * The checker reads a program and every Tinkle file (TNKL) it imports,
 * works out the type of every value and each let, and checks Paul's rules:
 * a record fits a type by its shape, exactly; none only where a type
 * lists it; an error is never dropped without try; functions and types
 * can be used from anywhere, a variable only after its let; conditions
 * are bool; no quiet conversions to text; / always gives a float.
 *
 * It never reads files itself: the caller hands it the program and the
 * built-in Tinkle file, and a finder for imports, which holds the rule
 * for where to look (own folder, Home/Libraries, /Libraries in GS/OS).
 * So it runs the same on the Mac, on Linux and inside GS/OS.
 *
 * Each value's type is left in its node (tk_node.type), and each name
 * points at what it names (tk_node.decl), ready for making code. */
#ifndef TINKER_CHECK_H
#define TINKER_CHECK_H

#include "parse.h"

enum tk_type_kind {
    T_BAD,          /* after a mistake: fits anything, so one slip gives one message */
    T_NOTHING,      /* what a function with no results gives back */
    T_INT, T_FLOAT, T_BOOL, T_STRING,
    T_ERROR,        /* an error, or none for no error */
    T_NONE,
    T_TEXT,         /* one exact string, as in type Mode = "text" | "desktop" */
    T_LIST,         /* of: each item's type; NULL for [], which fits any list */
    T_RECORD,       /* fields */
    T_UNION,        /* items: the choices */
    T_NAMED,        /* a type's name: of is what it stands for */
    T_RESULTS,      /* items: what a function with several results gives back */
    T_FUNCTION,     /* fields: the inputs (names and types); items: the outputs */
    T_PRINTABLE,    /* an input of a function made in C: a string, int, float or bool,
                     * handed over as its text, as string() makes it (print) */
    T_HANDLE,       /* a type made in C (type Window; in a Tinkle file): text its
                     * name. Underneath, a pointer C made, never looked inside;
                     * each declaration is its own type, fitting only itself */
    T_BYTES,        /* raw bytes, a list of 0 to 255 kept one byte each (runtime.h) */
    T_MAP,          /* Map<K, V>: key the keys' type (string or int), of the values' */
    T_BOXED,        /* never made by the checker: how the code maker keeps a value
                     * that may be none and is otherwise an int, float or bool
                     * (int | none), in a counted box, so none can be 0 */
};

struct tk_field {
    const char *name;
    usize len;
    struct tk_type *type;
};

struct tk_type {
    enum tk_type_kind kind;
    const char *text;           /* T_TEXT: the string; T_NAMED, T_HANDLE: the type's name */
    usize len;
    struct tk_type *of;
    struct tk_type *key;        /* T_MAP: the keys' type */
    struct tk_type **items;
    usize count;
    struct tk_field *fields;
    usize field_count;
    struct tk_node *def;        /* T_NAMED: its N_TYPEDEF */
};

/* A Tinker file's text. `name` is used in messages, `key` tells two files
 * apart (a full path), `folder` is where its own imports are looked for
 * first. All are copied, so they need only last for the call. */
struct tk_source {
    const char *name, *key, *folder;
    const char *text;
    usize len;
    bool library;
};

/* Find the Tinkle file `name`, imported by a file in `folder`. Fills *src
 * and returns NULL, or returns why not ("can't find ..."). */
typedef const char *(*tk_find_fn)(void *ctx, const char *folder, const char *name, struct tk_source *src);

struct tk_check_error {
    const char *file;
    u32 line, col;
    const char *text;
};

/* A file that was checked: its name for messages, and its tree. */
struct tk_checked_file {
    const char *name;
    struct tk_node *tree;
    bool library;
};

struct tk_check {
    struct tk_node *program;        /* the program's tree, checked */
    /* Every file checked, Tinkle files before the files that import them
     * (so in the order their top-level code must run), the program last. */
    struct tk_checked_file *files;
    usize file_count;
    struct tk_check_error *errors;  /* reading mistakes in any file, else type mistakes */
    usize error_count;
    struct tk_check_impl *impl;
};

/* NULL only if out of memory. The built-in Tinkle file is visible to
 * every file without importing it. */
struct tk_check *tk_check(const struct tk_source *program, const struct tk_source *builtin,
                          tk_find_fn find, void *ctx);
void tk_check_free(struct tk_check *c);

/* What a type stands for, past any names (BAD for one not worked out). */
struct tk_type *tk_type_real(struct tk_type *t);

/* A type in words, for messages and tests: int, string[], Player,
 * "text" | "desktop", { name: string; lives: int; }. */
void tk_type_name(const struct tk_type *t, char *buf, usize size);

#endif
