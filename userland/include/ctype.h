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

#endif
