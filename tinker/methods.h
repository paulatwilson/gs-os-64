/* The string and list functions: s.NAME(...) and list.NAME(...), the
 * modern JavaScript ones, each giving a new value (docs/tinker-spec.md,
 * "Strings and lists"). One table, read by the checker for their types
 * and by the code maker for the runtime function each calls (methods.c,
 * which takes its inputs in this order, then how many were written).
 *
 * The letters in `inputs` and `output`:
 *   s string   i int   b bool
 *   T the list's item type   L the list's own type   N an item, or none
 *   S a list of strings
 *   F a test of an item, its place and the list: (item, index, list) => bool
 *   C a comparison of two items: (a, b) => int, below 0 if a goes first
 * Inputs after the first `required` may be left out. */
#ifndef TINKER_METHODS_H
#define TINKER_METHODS_H

#include "types.h"

struct tk_method {
    bool list;                  /* on a list (else on a string) */
    const char *name;
    const char *inputs;
    u8 required;
    char output;
    bool strings_only;          /* a list of strings only (join) */
    const char *symbol;
};

static const struct tk_method tk_methods[] = {
    { false, "includes", "s", 1, 'b', false, "tk_rt_text_includes" },
    { false, "startsWith", "s", 1, 'b', false, "tk_rt_text_startsWith" },
    { false, "endsWith", "s", 1, 'b', false, "tk_rt_text_endsWith" },
    { false, "indexOf", "s", 1, 'i', false, "tk_rt_text_indexOf" },
    { false, "slice", "ii", 1, 's', false, "tk_rt_text_slice" },
    { false, "trim", "", 0, 's', false, "tk_rt_text_trim" },
    { false, "trimStart", "", 0, 's', false, "tk_rt_text_trimStart" },
    { false, "trimEnd", "", 0, 's', false, "tk_rt_text_trimEnd" },
    { false, "toUpperCase", "", 0, 's', false, "tk_rt_text_toUpperCase" },
    { false, "toLowerCase", "", 0, 's', false, "tk_rt_text_toLowerCase" },
    { false, "split", "s", 1, 'S', false, "tk_rt_text_split" },
    { false, "replaceAll", "ss", 2, 's', false, "tk_rt_text_replaceAll" },
    { false, "repeat", "i", 1, 's', false, "tk_rt_text_repeat" },
    { false, "padStart", "is", 1, 's', false, "tk_rt_text_padStart" },
    { false, "padEnd", "is", 1, 's', false, "tk_rt_text_padEnd" },
    { true, "includes", "T", 1, 'b', false, "tk_rt_list_includes" },
    { true, "indexOf", "T", 1, 'i', false, "tk_rt_list_indexOf" },
    { true, "join", "s", 1, 's', true, "tk_rt_list_join" },
    { true, "slice", "ii", 1, 'L', false, "tk_rt_list_slice" },
    { true, "find", "F", 1, 'N', false, "tk_rt_list_find" },
    { true, "findIndex", "F", 1, 'i', false, "tk_rt_list_findIndex" },
    { true, "some", "F", 1, 'b', false, "tk_rt_list_some" },
    { true, "every", "F", 1, 'b', false, "tk_rt_list_every" },
    { true, "toReversed", "", 0, 'L', false, "tk_rt_list_toReversed" },
    { true, "toSorted", "C", 1, 'L', false, "tk_rt_list_toSorted" },
};

static inline const struct tk_method *tk_method_find(bool list, const char *name, usize len)
{
    for (usize i = 0; i < sizeof(tk_methods) / sizeof(tk_methods[0]); i++) {
        const struct tk_method *m = &tk_methods[i];
        if (m->list == list && __builtin_strlen(m->name) == len && __builtin_memcmp(m->name, name, len) == 0)
            return m;
    }
    return 0;
}

#endif
