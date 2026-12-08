/* Reading a Tinker file into a tree (docs/tinker-spec.md, step 3).
 *
 * Hand-written recursive descent, with Pratt parsing for values (Paul's
 * choice, 8 Dec 2026). It reads the whole file even after a mistake:
 * at a mistake it skips to the next ; or the end of the { } it's in,
 * and says nothing more until it's back on track, so one slip gives one
 * message (Paul's choice). Each message has its line and column, so
 * GS/Edit can jump to it.
 *
 * Only the text is used: it never reads files itself, so it runs the
 * same on the Mac, on Linux and inside GS/OS. */
#ifndef TINKER_PARSE_H
#define TINKER_PARSE_H

#include "tree.h"

/* How deeply things may sit inside each other: brackets, { }, calls
 * and operators like ! and -. Reading is recursive, and a GS/OS program
 * has a 64 KB stack (kernel/include/mmu.h, USER_STACK_PAGES). The worst
 * level, a call inside a call, takes about 450 bytes of it in the GS/OS
 * build (clang -fstack-usage), so 64 levels need about 29 KB. Reading,
 * checking and making code happen one after another, so each can use
 * that much. make test-tinker and QEMU both try the deepest file allowed. */
#define TK_MAX_DEPTH 64

struct tk_error {
    u32 line, col;
    const char *text;       /* e.g. "expected ';' at the end of this line" */
};

struct tk_parse {
    struct tk_node *program;        /* N_PROGRAM; NULL only if out of memory */
    struct tk_error *errors;
    usize error_count;
    struct tk_arena *arena;
};

/* A program (TNKR) may hold anything; a library (TNKL, a "Tinkle file")
 * only imports, functions, types and consts, and functions written with
 * ; for { }, which are made in C. NULL only if out of memory. */
struct tk_parse *tk_parse(const char *text, usize len, bool library);
void tk_parse_free(struct tk_parse *ps);

#endif
