/* lwIP's view of GS/OS: types, printing and stopping (lwIP's
 * src/include/lwip/arch.h lists the choices). */
#ifndef GS_LWIP_CC_H
#define GS_LWIP_CC_H

#include <stdio.h>
#include <stdlib.h>

/* clang's own stdint.h, stddef.h and limits.h are used; GS/OS has no
 * inttypes.h, ctype.h or unistd.h. */
#define LWIP_NO_INTTYPES_H 1
#define LWIP_NO_CTYPE_H    1
#define LWIP_NO_UNISTD_H   1

#define X8_F  "02x"
#define U16_F "u"
#define S16_F "d"
#define X16_F "x"
#define U32_F "u"
#define S32_F "d"
#define X32_F "x"
#define SZT_F "lu"

#define BYTE_ORDER LITTLE_ENDIAN
#define lwip_htons(x) __builtin_bswap16(x)
#define lwip_htonl(x) __builtin_bswap32(x)

#define LWIP_PLATFORM_DIAG(x) do { printf x; } while (0)
/* A failed check is logged, then netserver stops (init starts it again). */
void gs_lwip_assert(const char *what, const char *file, int line) __attribute__((noreturn));
#define LWIP_PLATFORM_ASSERT(x) gs_lwip_assert(x, __FILE__, __LINE__)

/* Random numbers, for port numbers and TCP's first sequence numbers. */
unsigned int gs_lwip_rand(void);
#define LWIP_RAND() gs_lwip_rand()

#endif
