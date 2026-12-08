# musl's maths

The maths functions libgs uses from musl (https://musl.libc.org), borrowed
unchanged: `sin`, `cos`, `tan`, `atan`, `atan2`, `acos`, `log`, `exp`, `pow`
and `scalbn`, with the pieces they share. Within a unit in the last place,
and exact where the answer is exact.

From musl at commit 77eea77896d23fe8fb8455c5057d349267974a4f (26 Nov 2026),
taken from the GitHub mirror https://github.com/kraj/musl (git.musl-libc.org
couldn't be reached from where this was done). Files keep musl's own
layout: `src/math`, `src/internal/libm.h`, `arch/aarch64/fp_arch.h`.

musl is under the MIT licence: see `COPYRIGHT`, which must go with every
copy. The maths files carry their own notices too (Sun Microsystems,
FreeBSD's contributors, Arm Limited), all as permissive, and each file
keeps its own.

Two small headers musl's build would give are ours, in `userland/mathport`
(`endian.h`, `features.h`). libgs's `math.h` gained the C standard pieces
they use (`double_t`, `INFINITY`, `isnan` and so on). See the Makefile.
