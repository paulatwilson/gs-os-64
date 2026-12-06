#ifndef HOST_EXCHANGE_H
#define HOST_EXCHANGE_H

#include "gs.h"

#define HOST_FILE_LIMIT (64UL * 1024 * 1024)
#define HOST_ERROR_REPORTED (-1000)
#define HOST_PATH_LIMIT 1024

bool host_valid_name(const char *name);
int host_transfer(int op, void *buffer, u64 length);
int host_reply(u64 *length);
/* On success, release the list with gs_free_memory. */
int host_type(char **type);
int host_list(const char *directory, char **data);
int host_get(const char *directory, const char *name, const char *destination);

#endif
