/* Ink's own header: reading a whole file, for fonts and pictures. */
#ifndef INK_FILES_H
#define INK_FILES_H

#include "gs.h"

/* Reads all of `path` (at most `max` bytes) into a new block in *data
 * (the caller frees it). NULL if it worked, or a reason to show after
 * the file's name ("isn't there", "is too big (over 16 MB)"). */
const char *ink_read_file(const char *path, u64 max, u8 **data, u64 *length);

#endif
