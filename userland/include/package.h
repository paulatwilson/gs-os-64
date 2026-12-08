/* Making APP packages inside GS/OS (libgs; built 8 Dec 2026 for Tinker).
 *
 * The kernel only gives the pieces: a folder made with type APP
 * (gs_create_folder_type), files, the hidden flag. This puts them
 * together, as mkvol app does on the Mac, so any program can make a
 * package the same way (Paul's choice: the kernel stays small and does no
 * orchestration). Format: docs/names-spec.md, "package.info". */
#ifndef GS_PACKAGE_H
#define GS_PACKAGE_H

#include "gs.h"

/* An APP package at `path`, holding `program` (len bytes, saved as a BIN
 * named after the package, the last part of path).
 *   - Missing: it's made, with a hidden package.info giving binary, name
 *     and a new random id.
 *   - Already an APP: the program is replaced, and package.info keeps its
 *     id, its name and any other lines (aliases, run lists...), with its
 *     binary line set.
 *   - Something else: GS_ERR_EXISTS, and nothing is changed.
 * If it fails part way through a package it was making, what it made is
 * taken away again. GS_OK, or the error. */
int gs_make_package(const char *path, const void *program, usize len);

#endif
