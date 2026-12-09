/* The libraries every Tinker program is linked with, from the tinker
 * command's own package (System/Commands/tinker/Libraries; on the Mac,
 * build/tinker-libs). One list, read by the tinker command and by
 * tkbuild. The linker takes only the members a program reaches, so a
 * program that opens no windows carries none of the Toolbox. */
#ifndef TINKER_LIBRARIES_H
#define TINKER_LIBRARIES_H

#include "types.h"

struct tk_library {
    const char *name;
    bool archive;               /* a LIB (ar archive); else an OBJ */
};

static const struct tk_library tk_libraries[] = {
    { "crt0", false },          /* where a program starts */
    { "libtinker", true },      /* Tinker's runtime (tinker/runtime) */
    { "libtb", true },          /* the Toolbox, for /Libraries/Toolbox */
    { "libink", true },         /* Ink, which the Toolbox draws with */
    { "libfoundry", true },     /* Foundry, the Toolbox's GPU drawing */
    { "libgs", true },
};

#define TK_LIBRARY_COUNT (sizeof(tk_libraries) / sizeof(tk_libraries[0]))

#endif
