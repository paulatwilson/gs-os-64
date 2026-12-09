/* Mapping files into memory, for code we borrow (NetSurf's file: pages).
 * GS/OS has no mapped files: mmap reads the file (from `offset`) into new
 * memory, and munmap frees it. Reading only; nothing is written back. */
#ifndef GS_SYS_MMAN_H
#define GS_SYS_MMAN_H

#include <sys/types.h>

#define PROT_NONE   0
#define PROT_READ   1
#define PROT_WRITE  2
#define MAP_SHARED  1
#define MAP_PRIVATE 2
#define MAP_FAILED  ((void *)-1)

void *mmap(void *addr, size_t length, int prot, int flags, int fd, off_t offset);
int   munmap(void *addr, size_t length);

#endif
