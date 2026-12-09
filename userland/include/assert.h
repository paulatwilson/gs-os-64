/* assert, for code we borrow (Mbed TLS, NetSurf, musl). */
#include <stdlib.h>
#undef assert
#ifdef NDEBUG
#define assert(test) ((void)0)
#else
#define assert(test) ((test) ? (void)0 : abort())
#endif
