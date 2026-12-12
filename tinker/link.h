/* Tinker's linker: joins pieces of code into one GS/OS 64 program.
 *
 * It takes object files and libraries made by clang (libgs, Tinker's
 * runtime, the Toolbox) and pieces made by Tinker itself, and:
 *
 *   1. finds where every name is defined, pulling in only the library
 *      members that are needed;
 *   2. keeps only the sections the program can reach from its start;
 *   3. lays them out as userland/user.ld does (code, then read-only data;
 *      data from the next page, then zeroed data);
 *   4. fills in every fix-up (relocation);
 *   5. hands the result to elf.c to make the program file.
 *
 * Only what's handed in is used: it never reads files itself, so it runs
 * the same on the Mac, on Linux and inside GS/OS. Input files are checked
 * as they're read; a damaged one is refused, never trusted.
 *
 * Mistakes are reported in words in `lk_error`, e.g.
 *   "gs.c.o: undefined: gs_frobnicate (used by catalog.c.o)". */
#ifndef TINKER_LINK_H
#define TINKER_LINK_H

#include "types.h"

struct linker;

/* Where a piece made by Tinker goes. */
enum lk_kind { LK_CODE, LK_RODATA, LK_DATA, LK_ZERO };

/* Fix-up kinds: the standard ARM64 ELF numbers. */
enum {
    LK_ABS64 = 257, LK_ABS32 = 258, LK_PREL64 = 260, LK_PREL32 = 261,
    LK_ADR_PREL_LO21 = 274, LK_ADR_PREL_PG_HI21 = 275, LK_ADD_ABS_LO12_NC = 277,
    LK_LDST8_ABS_LO12_NC = 278, LK_TSTBR14 = 279, LK_CONDBR19 = 280,
    LK_JUMP26 = 282, LK_CALL26 = 283, LK_LDST16_ABS_LO12_NC = 284,
    LK_LDST32_ABS_LO12_NC = 285, LK_LDST64_ABS_LO12_NC = 286,
    LK_LDST128_ABS_LO12_NC = 299,
};

struct linker *lk_new(void);
void lk_free(struct linker *lk);
const char *lk_error(const struct linker *lk);

/* Inputs. `name` is only used in messages. The bytes must stay as they
 * are until lk_free (they're read, never changed or copied). */
bool lk_add_object(struct linker *lk, const char *name, const u8 *data, usize len);
bool lk_add_archive(struct linker *lk, const char *name, const u8 *data, usize len);

/* Pieces made by Tinker: a "made" object, built a section at a time.
 * The bytes are copied. Symbol and fix-up names may name anything,
 * in this object or another. */
int  lk_made_object(struct linker *lk, const char *name);
int  lk_made_section(struct linker *lk, int obj, enum lk_kind kind, const char *name,
                     const void *bytes, usize len, u32 align);
bool lk_made_symbol(struct linker *lk, int obj, const char *name, int section, u64 offset, bool global);
bool lk_made_fixup(struct linker *lk, int obj, int section, u64 offset, u32 type,
                   const char *symbol, i64 addend);

/* For tests (tkbuild -made, tk's code maker): made object obj as it was
 * handed in, a line at a time, numbers in hex: each section ("section 0
 * code .text.tinker align 4 size 8"), then its bytes (code an instruction
 * a line, "4 d65f03c0"; others 16 bytes a line, "10 ff ff 0 0"); each
 * symbol defined ("symbol main section 0 at 0 global"); each fix-up, by
 * section, in the order handed in ("fixup section 0 at 4 type 113
 * tinker.data 18"). */
void lk_made_lines(const struct linker *lk, int obj, void (*fn)(void *ctx, const char *line), void *ctx);

/* For tests: keep every section, as ld.lld does without --gc-sections,
 * instead of only those reachable from the start. */
void lk_keep_all(struct linker *lk);

/* Link, starting at `entry` (usually "_start"). Returns the program file
 * (from malloc; the caller frees it), or NULL with the reason in lk_error. */
u8 *lk_link(struct linker *lk, const char *entry, usize *len);

/* After a link: where a name ended up (0 if nowhere), and every kept
 * global name with its address, for a map or a debugger. */
u64  lk_address(const struct linker *lk, const char *name);
void lk_each_symbol(const struct linker *lk, void (*fn)(void *ctx, const char *name, u64 addr), void *ctx);

/* After a link: how big each part is, for a message like "12 KB". */
void lk_sizes(const struct linker *lk, usize *code, usize *data, usize *zero);

#endif
