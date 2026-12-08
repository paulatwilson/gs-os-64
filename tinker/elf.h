/* Writing GS/OS 64 program files, for Tinker's back end.
 *
 * A program is a static 64-bit ARM ELF file, laid out as
 * userland/user.ld lays out programs built by clang:
 *
 *   0x100000000   code and read-only data   read + run
 *   next page     data, then zeroed data    read + write, never run
 *
 * The file holds the ELF header and program headers, then the code from
 * file offset 4096, then the data from its next page, so every part sits
 * at the same place within a page in the file as in memory. There are no
 * section headers: the kernel doesn't need them.
 *
 * Only bytes are made here; saving them is the caller's job, so the same
 * code runs on the Mac, on Linux and inside GS/OS. */
#ifndef TINKER_ELF_H
#define TINKER_ELF_H

#include "types.h"

#define ELF_TEXT_BASE  0x100000000ULL    /* where code starts, as user.ld */

struct elf_program {
    const u8 *text;         /* code and read-only data */
    usize text_len;
    const u8 *data;         /* data with starting values (may be NULL) */
    usize data_len;
    usize zero_len;         /* zeroed data after it (bss) */
    u64 entry;              /* where to start, an address in the code */
};

/* Where the data will be, for a given amount of code: the first page
 * after it. Code that uses the data needs this before the file is made. */
u64 elf_data_base(usize text_len);

/* The program file, in memory from malloc (the caller frees it). NULL if
 * there's no room, or the program doesn't fit below the heap. */
u8 *elf_write(const struct elf_program *p, usize *len);

#endif
