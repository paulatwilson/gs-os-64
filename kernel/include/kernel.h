/* Shared kernel helpers. */
#ifndef KERNEL_H
#define KERNEL_H

#include "types.h"

/* Terminal colours: the six GS/OS 64 rainbow colours (256-colour codes). */
#define C_GREEN   "\x1b[38;5;70m"
#define C_YELLOW  "\x1b[38;5;214m"
#define C_ORANGE  "\x1b[38;5;208m"
#define C_RED     "\x1b[38;5;160m"
#define C_PURPLE  "\x1b[38;5;91m"
#define C_BLUE    "\x1b[38;5;38m"
#define C_GREY    "\x1b[38;5;245m"
#define C_WHITE   "\x1b[97m"
#define C_RESET   "\x1b[0m"

void kprintf(const char *fmt, ...);
void kputs(const char *s);

void *memset(void *dst, int c, usize n);
void *memcpy(void *dst, const void *src, usize n);
int memcmp(const void *a, const void *b, usize n);
usize strlen(const char *s);
void strlcpy(char *dst, const char *src, usize size);

/* Random bytes (syscall.c): GS_CALL_RANDOM, and new file ids. */
bool random_seed(void);
void random_fill(void *out, usize len);


#include "date.h"
#endif
