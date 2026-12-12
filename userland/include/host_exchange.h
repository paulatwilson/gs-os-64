/* The host computer's files, through GS/Bridge (docs/bridge-spec.md).
 * Paths are from the host's home folder ("" is the home). */
#ifndef HOST_EXCHANGE_H
#define HOST_EXCHANGE_H

#include "gs.h"

#define HOST_FILE_LIMIT (64UL * 1024 * 1024)
#define HOST_ERROR_REPORTED (-1000)          /* the host said why; it's printed */
#define HOST_PATH_LIMIT 1024

bool host_valid_name(const char *name);
/* Is there a host computer? (GS/Bridge runs only when there is.) */
bool host_there(void);
/* On success, release the text with gs_free_memory. */
int host_type(char **type);
int host_list(const char *folder, char **data);
/* Won't write over `destination`, nor over a file on the host. */
int host_get(const char *folder, const char *name, const char *destination);
int host_put(const char *source, const char *folder, const char *name);
/* Let `task` use the host's files until it ends. Needs admin on. */
int host_allow(int task);

#endif
