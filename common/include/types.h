/* Basic types, shared by the kernel, the boot loader, programs and the
 * Mac disk tool.
 *
 * GS/OS 64 code is built "freestanding" (no system library), so it
 * defines everything itself. The Mac tool is built "hosted", with the
 * Mac's own library, so it uses the system's definitions instead of
 * clashing with them. */
#ifndef TYPES_H
#define TYPES_H

#if __STDC_HOSTED__

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int64_t  i64;
typedef int32_t  i32;
typedef size_t   usize;

#else

typedef unsigned char      u8;
typedef unsigned short     u16;
typedef unsigned int       u32;
typedef unsigned long long u64;
typedef signed long long   i64;
typedef signed int         i32;
typedef unsigned long      usize;
typedef _Bool              bool;

#define true  1
#define false 0
#define NULL  ((void *)0)

#endif

#ifndef PAGE_SIZE
#define PAGE_SIZE 4096UL
#endif

#endif
