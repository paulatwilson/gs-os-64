/* JSON: reading JSON text (RFC 8259), GS/OS 64's own reader.
 *
 * JSON is a standard plain-text way of writing data: objects { "name":
 * value, ... }, arrays [ value, ... ], strings, numbers, true, false and
 * null. Keyboard layouts are JSON (System/Keyboards), so the first user is
 * the window server.
 *
 * Files can come from anyone, so nothing in one is trusted: every string
 * is checked to be proper UTF-8, nesting is limited to GS_JSON_DEEPEST
 * levels, and anything that isn't exactly JSON is refused, with the line
 * and the reason ("line 12: expected , or ]"). Also refused, to keep
 * readers simple and safe: a key used twice in one object, and \u0000
 * (a zero character) inside a string.
 *
 * The whole text is read at once into a list of values ("nodes"),
 * numbered from 0, the outermost. Strings are given back already decoded
 * (\n, é and so on turned into their characters), as UTF-8. */
#ifndef JSON_H
#define JSON_H

#include "types.h"

#define GS_JSON_DEEPEST 64
#define GS_JSON_LONGEST (4u * 1024 * 1024)    /* bytes of text */

enum {
    GS_JSON_NULL = 1,
    GS_JSON_FALSE,
    GS_JSON_TRUE,
    GS_JSON_NUMBER,
    GS_JSON_STRING,
    GS_JSON_ARRAY,
    GS_JSON_OBJECT,
};

typedef struct gs_json gs_json;

/* Read `length` bytes of JSON text. NULL if it isn't JSON, or there's no
 * memory, with the reason in why (may be NULL). */
gs_json *gs_json_parse(const char *text, u64 length, char *why, int why_size);
/* The same for a file. */
gs_json *gs_json_read_file(const char *path, char *why, int why_size);
void gs_json_dispose(gs_json *j);

/* Nodes are numbers; -1 means "none". The outermost value is node 0. */
int  gs_json_type(const gs_json *j, int node);          /* GS_JSON_..., 0 for none */
int  gs_json_count(const gs_json *j, int node);         /* items in an array or object */
int  gs_json_first(const gs_json *j, int node);         /* its first item, or -1 */
int  gs_json_next(const gs_json *j, int node);          /* the item after this one, or -1 */
const char *gs_json_key(const gs_json *j, int node);    /* an object member's name, else NULL */
int  gs_json_member(const gs_json *j, int object, const char *key);   /* -1 if missing */
int  gs_json_item(const gs_json *j, int array, int index);            /* -1 if past the end */

const char *gs_json_string(const gs_json *j, int node); /* NULL if not a string */
/* A number as a decimal, or as a whole number (false if it isn't one, or
 * doesn't fit). */
bool gs_json_number(const gs_json *j, int node, double *out);
bool gs_json_whole(const gs_json *j, int node, i64 *out);

#endif
