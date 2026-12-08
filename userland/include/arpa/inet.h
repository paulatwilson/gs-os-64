#ifndef GS_ARPA_INET_H
#define GS_ARPA_INET_H

#include <netinet/in.h>

int         inet_pton(int family, const char *text, void *out);
const char *inet_ntop(int family, const void *addr, char *out, socklen_t size);
in_addr_t   inet_addr(const char *text);
int         inet_aton(const char *text, struct in_addr *out);
char       *inet_ntoa(struct in_addr addr);

#endif
