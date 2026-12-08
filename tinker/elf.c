/* Writing GS/OS 64 program files: see elf.h.
 *
 * Every number is written byte by byte, least significant first, so the
 * file is the same whichever computer makes it. */

#include "elf.h"
#include <stdlib.h>
#include <string.h>

#define PAGE        4096ULL
#define TEXT_OFFSET PAGE                    /* code's place in the file */
#define HEADER_SIZE 64
#define PHDR_SIZE   56
#define MAX_PROGRAM 0x10000000ULL           /* 256 MB, up to HEAP_BASE (kernel mmu.h) */

static u64 page_up(u64 n)
{
    return (n + PAGE - 1) & ~(PAGE - 1);
}

static void put16(u8 *p, u16 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); }
static void put32(u8 *p, u32 v) { for (int i = 0; i < 4; i++) p[i] = (u8)(v >> (8 * i)); }
static void put64(u8 *p, u64 v) { for (int i = 0; i < 8; i++) p[i] = (u8)(v >> (8 * i)); }

u64 elf_data_base(usize text_len)
{
    return ELF_TEXT_BASE + page_up(text_len ? text_len : 1);
}

static void phdr(u8 *p, u32 flags, u64 offset, u64 vaddr, u64 filesz, u64 memsz)
{
    put32(p + 0, 1);                        /* PT_LOAD */
    put32(p + 4, flags);                    /* 1 run, 2 write, 4 read */
    put64(p + 8, offset);
    put64(p + 16, vaddr);
    put64(p + 24, vaddr);                   /* physical: the same, unused */
    put64(p + 32, filesz);
    put64(p + 40, memsz);
    put64(p + 48, PAGE);
}

u8 *elf_write(const struct elf_program *p, usize *len)
{
    bool has_data = p->data_len || p->zero_len;
    u64 data_vaddr = elf_data_base(p->text_len);
    u64 data_offset = TEXT_OFFSET + (data_vaddr - ELF_TEXT_BASE);
    u64 end = has_data ? data_vaddr + p->data_len + p->zero_len : ELF_TEXT_BASE + p->text_len;
    if (!p->text_len || end - ELF_TEXT_BASE > MAX_PROGRAM ||
        p->entry < ELF_TEXT_BASE || p->entry >= ELF_TEXT_BASE + p->text_len)
        return NULL;

    usize size = (usize)(has_data ? data_offset + p->data_len : TEXT_OFFSET + p->text_len);
    u8 *f = calloc(1, size);
    if (!f)
        return NULL;

    /* The ELF header */
    memcpy(f, "\x7f" "ELF", 4);
    f[4] = 2;                               /* 64-bit */
    f[5] = 1;                               /* least significant byte first */
    f[6] = 1;                               /* ELF version 1 */
    put16(f + 16, 2);                       /* a program (not an object file) */
    put16(f + 18, 183);                     /* 64-bit ARM */
    put32(f + 20, 1);
    put64(f + 24, p->entry);
    put64(f + 32, HEADER_SIZE);             /* program headers follow at once */
    put64(f + 40, 0);                       /* no section headers */
    put32(f + 48, 0);
    put16(f + 52, HEADER_SIZE);
    put16(f + 54, PHDR_SIZE);
    put16(f + 56, has_data ? 2 : 1);
    put16(f + 58, 64);                      /* section header size, though there are none */

    phdr(f + HEADER_SIZE, 5, TEXT_OFFSET, ELF_TEXT_BASE, p->text_len, p->text_len);
    memcpy(f + TEXT_OFFSET, p->text, p->text_len);
    if (has_data) {
        phdr(f + HEADER_SIZE + PHDR_SIZE, 6, data_offset, data_vaddr,
             p->data_len, p->data_len + p->zero_len);
        if (p->data_len)
            memcpy(f + data_offset, p->data, p->data_len);
    }
    *len = size;
    return f;
}
