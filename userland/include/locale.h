/* Locales, for code we borrow. GS/OS has one: text is UTF-8, numbers use
 * a full stop. setlocale accepts anything and changes nothing. */
#ifndef GS_LOCALE_H
#define GS_LOCALE_H

#ifndef NULL
#define NULL ((void *)0)
#endif

#define LC_CTYPE    0
#define LC_NUMERIC  1
#define LC_TIME     2
#define LC_COLLATE  3
#define LC_MONETARY 4
#define LC_MESSAGES 5
#define LC_ALL      6

char *setlocale(int category, const char *name);

#endif
