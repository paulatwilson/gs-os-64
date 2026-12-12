/* The device tree: the machine's own description of its hardware
 * (QEMU makes one; the Pi's firmware passes one). Read only, in place. */
#ifndef FDT_H
#define FDT_H

#include "types.h"

/* The tree at `address`, if it is one. Called once, early. */
bool fdt_init(u64 address);
bool fdt_present(void);

/* Calls `found` for each enabled node that lists `compatible`, with the
 * first address and size in its reg; stops when `found` returns true.
 * True if one did. */
bool fdt_each_compatible(const char *compatible,
                         bool (*found)(u64 base, u64 size, void *data), void *data);

/* The console's address, from /chosen's stdout-path ("/pl011@9000000"),
 * or 0 if the tree doesn't say. */
u64 fdt_console_base(void);

#endif
