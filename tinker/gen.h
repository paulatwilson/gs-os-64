/* Making code from checked Tinker (docs/tinker-spec.md, step 5).
 *
 * Straight from the tree, stack-based (Paul's choice, 8 Dec 2026): each
 * value is worked out into x0 (or x0 to x7 for several results), values
 * in between are pushed on the stack, and every variable has its own
 * place, in its function's frame or, at the top of a file, in the
 * program's globals. Simple and correct first; a middle form for faster
 * code can go between the tree and a64.c later.
 *
 * Everything goes into one "made" object for the linker: the code, the
 * strings and file names (read-only data), and the globals (zeroed data).
 * Calls to Tinker's runtime are left for the linker to fill in by name
 * (runtime.h). The program's loose code becomes main, after the top-level
 * code of every Tinkle file it uses, in the order the checker gives.
 *
 * Built a slice at a time (Paul's choice). What isn't made yet is said
 * plainly, with its line, never made wrongly. */
#ifndef TINKER_GEN_H
#define TINKER_GEN_H

#include "check.h"
#include "link.h"

struct tk_gen {
    struct tk_check_error *errors;  /* what can't be made yet, by file and line */
    usize error_count;
};

/* Set before tk_gen to make code for debugging (tinker -debug): a call
 * before each statement, and as each function starts and ends, with
 * tables of the variables, for Tinker Workshop (runtime/debug.c). */
extern bool tk_gen_debug;

/* Make the checked program's code into lk. NULL only if out of memory. */
struct tk_gen *tk_gen(const struct tk_check *c, struct linker *lk);
void tk_gen_free(struct tk_gen *g);

#endif
