/* Letter tests, under the usual C names (ASCII only), for outside code
 * we borrow. In userland/lib/libc.c. */
#ifndef GS_CTYPE_H
#define GS_CTYPE_H

int isdigit(int c);
int isupper(int c);
int islower(int c);
int isalpha(int c);
int isalnum(int c);
int isxdigit(int c);
int isspace(int c);
int isprint(int c);
int toupper(int c);
int tolower(int c);

int iscntrl(int c);
int ispunct(int c);
int isgraph(int c);
int isblank(int c);
#define isascii(c) ((unsigned)(c) < 128)
#define toascii(c) ((c) & 0x7f)

#endif
