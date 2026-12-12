/* The string, list, bytes and map functions: s.NAME(...), list.NAME(...),
 * b.NAME(...) and m.NAME(...), the modern JavaScript ones, each giving a
 * new value (docs/tinker-spec.md, "Strings and lists"). One table, read by
 * the checker for their types and by the code maker for the runtime
 * function each calls (methods.c, bytes.c and maps.c, which take their
 * inputs in this order, then how many were written).
 *
 * The letters in `inputs` and `output`:
 *   s string   i int   b bool
 *   T the list's item type (a byte, an int, for bytes; a map's value type)
 *   L the list's own type (the bytes', the map's)   N an item, or none
 *   S a list of strings   k a map's key type
 *   K a list of a map's keys   V a list of its values
 *   F a test of an item, its place and the list: (item, index, list) => bool
 *   C a comparison of two items: (a, b) => int, below 0 if a goes first
 * Inputs after the first `required` may be left out. */
#ifndef TINKER_METHODS_H
#define TINKER_METHODS_H

#include "types.h"

enum tk_method_on { TK_ON_STRING, TK_ON_LIST, TK_ON_BYTES, TK_ON_MAP };

struct tk_method {
    enum tk_method_on on;
    const char *name;
    const char *inputs;
    u8 required;
    char output;
    bool strings_only;          /* a list of strings only (join) */
    const char *symbol;
};

static const struct tk_method tk_methods[] = {
    { TK_ON_STRING, "includes", "s", 1, 'b', false, "tk_rt_text_includes" },
    { TK_ON_STRING, "startsWith", "s", 1, 'b', false, "tk_rt_text_startsWith" },
    { TK_ON_STRING, "endsWith", "s", 1, 'b', false, "tk_rt_text_endsWith" },
    { TK_ON_STRING, "indexOf", "s", 1, 'i', false, "tk_rt_text_indexOf" },
    { TK_ON_STRING, "slice", "ii", 1, 's', false, "tk_rt_text_slice" },
    { TK_ON_STRING, "trim", "", 0, 's', false, "tk_rt_text_trim" },
    { TK_ON_STRING, "trimStart", "", 0, 's', false, "tk_rt_text_trimStart" },
    { TK_ON_STRING, "trimEnd", "", 0, 's', false, "tk_rt_text_trimEnd" },
    { TK_ON_STRING, "toUpperCase", "", 0, 's', false, "tk_rt_text_toUpperCase" },
    { TK_ON_STRING, "toLowerCase", "", 0, 's', false, "tk_rt_text_toLowerCase" },
    { TK_ON_STRING, "split", "s", 1, 'S', false, "tk_rt_text_split" },
    { TK_ON_STRING, "replaceAll", "ss", 2, 's', false, "tk_rt_text_replaceAll" },
    { TK_ON_STRING, "repeat", "i", 1, 's', false, "tk_rt_text_repeat" },
    { TK_ON_STRING, "padStart", "is", 1, 's', false, "tk_rt_text_padStart" },
    { TK_ON_STRING, "padEnd", "is", 1, 's', false, "tk_rt_text_padEnd" },
    { TK_ON_LIST, "includes", "T", 1, 'b', false, "tk_rt_list_includes" },
    { TK_ON_LIST, "indexOf", "T", 1, 'i', false, "tk_rt_list_indexOf" },
    { TK_ON_LIST, "join", "s", 1, 's', true, "tk_rt_list_join" },
    { TK_ON_LIST, "slice", "ii", 1, 'L', false, "tk_rt_list_slice" },
    { TK_ON_LIST, "find", "F", 1, 'N', false, "tk_rt_list_find" },
    { TK_ON_LIST, "findIndex", "F", 1, 'i', false, "tk_rt_list_findIndex" },
    { TK_ON_LIST, "some", "F", 1, 'b', false, "tk_rt_list_some" },
    { TK_ON_LIST, "every", "F", 1, 'b', false, "tk_rt_list_every" },
    { TK_ON_LIST, "toReversed", "", 0, 'L', false, "tk_rt_list_toReversed" },
    { TK_ON_LIST, "toSorted", "C", 1, 'L', false, "tk_rt_list_toSorted" },
    { TK_ON_BYTES, "includes", "i", 1, 'b', false, "tk_rt_bytes_includes" },
    { TK_ON_BYTES, "indexOf", "i", 1, 'i', false, "tk_rt_bytes_indexOf" },
    { TK_ON_BYTES, "slice", "ii", 1, 'L', false, "tk_rt_bytes_slice" },
    { TK_ON_BYTES, "with", "ii", 2, 'L', false, "tk_rt_bytes_with" },
    { TK_ON_MAP, "has", "k", 1, 'b', false, "tk_rt_map_has" },
    { TK_ON_MAP, "keys", "", 0, 'K', false, "tk_rt_map_keys" },
    { TK_ON_MAP, "values", "", 0, 'V', false, "tk_rt_map_values" },
    { TK_ON_MAP, "without", "k", 1, 'L', false, "tk_rt_map_without" },
};

static inline const struct tk_method *tk_method_find(enum tk_method_on on, const char *name, usize len)
{
    for (usize i = 0; i < sizeof(tk_methods) / sizeof(tk_methods[0]); i++) {
        const struct tk_method *m = &tk_methods[i];
        if (m->on == on && __builtin_strlen(m->name) == len && __builtin_memcmp(m->name, name, len) == 0)
            return m;
    }
    return 0;
}

#endif
