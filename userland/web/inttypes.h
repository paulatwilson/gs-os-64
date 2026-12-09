#ifndef GS_TLS_INTTYPES_H
#define GS_TLS_INTTYPES_H
#include <stdint.h>
#define PRId64 __INT64_FMTd__
#define PRIuPTR __UINTPTR_FMTu__
#define PRId32 __INT32_FMTd__
#define PRIu32 __UINT32_FMTu__
#define PRIx32 __UINT32_FMTx__
#define PRIu64 __UINT64_FMTu__
#define PRIx64 __UINT64_FMTx__
#define PRIi32 __INT32_FMTi__
#define PRIX32 __UINT32_FMTX__
#define PRIo32 __UINT32_FMTo__
#define PRIi64 __INT64_FMTi__
#define PRIX64 __UINT64_FMTX__
#define PRId8  __INT8_FMTd__
#define PRIu8  __UINT8_FMTu__
#define PRIx8  __UINT8_FMTx__
#define PRId16 __INT16_FMTd__
#define PRIu16 __UINT16_FMTu__
#define PRIx16 __UINT16_FMTx__
#define PRIdPTR __INTPTR_FMTd__
#define PRIxPTR __UINTPTR_FMTx__
#define PRIdMAX __INTMAX_FMTd__
#define PRIuMAX __UINTMAX_FMTu__
#define SCNd32 "d"
#define SCNi32 "i"
#define SCNu32 "u"
#define SCNx32 "x"
#define SCNd64 "ld"
#define SCNu64 "lu"
#define SCNx64 "lx"
#endif
