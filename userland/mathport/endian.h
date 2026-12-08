/* What musl's maths (userland/third_party/musl-math) wants from endian.h:
 * GS/OS runs ARM64 with the lowest byte first. */
#ifndef GS_MATHPORT_ENDIAN_H
#define GS_MATHPORT_ENDIAN_H

#define __LITTLE_ENDIAN 1234
#define __BIG_ENDIAN 4321
#define __BYTE_ORDER __LITTLE_ENDIAN

#endif
