/* Part of Beagle, the GS/OS 64 web browser: under the GNU General Public
 * License version 2 (NOTICES.md), as it is built on NetSurf.
 *
 * NetSurf's own pages and styles (resource: addresses, such as the
 * default style sheet and the welcome page) come from the Resources
 * folder in Beagle's package, read whole when asked for. */
#include "beagle.h"
#include "gs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "utils/nsurl.h"
#include "utils/file.h"
#include "netsurf/fetch.h"

char beagle_resources[512];

static bool ends(const char *s, const char *tail)
{
    size_t a = strlen(s), b = strlen(tail);
    return a >= b && !strcasecmp(s + a - b, tail);
}

/* The kind of a local file, by its name. */
static const char *filetype(const char *path)
{
    if (ends(path, ".css"))  return "text/css";
    if (ends(path, ".png"))  return "image/png";
    if (ends(path, ".gif"))  return "image/gif";
    if (ends(path, ".jpg") || ends(path, ".jpeg")) return "image/jpeg";
    if (ends(path, ".bmp"))  return "image/bmp";
    if (ends(path, ".ico"))  return "image/x-icon";
    if (ends(path, ".svg"))  return "image/svg+xml";
    if (ends(path, ".txt") || ends(path, "Messages")) return "text/plain";
    return "text/html";
}

/* A resource's place on the disk; false if the name tries to leave the folder. */
static bool resource_path(const char *name, char *out, size_t size)
{
    if (!*name || strstr(name, "..") || name[0] == '/')
        return false;
    if (!strcmp(name, "favicon.ico"))
        name = "favicon.png";
    return snprintf(out, size, "%s/%s", beagle_resources, name) < (int)size;
}

static nsurl *get_resource_url(const char *name)
{
    char path[600];
    nsurl *url = NULL;
    if (resource_path(name, path, sizeof path))
        netsurf_path_to_nsurl(path, &url);
    return url;
}

static nserror get_resource_data(const char *name, const uint8_t **data, size_t *length)
{
    char path[600];
    if (!resource_path(name, path, sizeof path))
        return NSERROR_NOT_FOUND;
    FILE *f = fopen(path, "r");
    if (!f)
        return NSERROR_NOT_FOUND;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *bytes = malloc(size > 0 ? (size_t)size : 1);
    if (!bytes) {
        fclose(f);
        return NSERROR_NOMEM;
    }
    size_t got = fread(bytes, 1, (size_t)size, f);
    fclose(f);
    *data = bytes;
    *length = got;
    return NSERROR_OK;
}

static nserror release_resource_data(const uint8_t *data)
{
    free((void *)data);
    return NSERROR_OK;
}

struct gui_fetch_table beagle_fetch_table = {
    .filetype = filetype,
    .get_resource_url = get_resource_url,
    .get_resource_data = get_resource_data,
    .release_resource_data = release_resource_data,
};
