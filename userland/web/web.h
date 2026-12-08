/* Part of Beagle, the GS/OS 64 web browser: under the GNU General Public
 * License version 2 (NOTICES.md), as it is built on NetSurf. */
#ifndef GS_WEB_H
#define GS_WEB_H
#include "gs.h"

#define WEB_URL 2048
#define WEB_BODY_MAX (1024 * 1024)
#define WEB_ROWS 2048

struct web_url {
    char host[256], port[6], target[WEB_URL];
};
bool web_parse_url(const char *url, struct web_url *parts);
bool web_resolve(const char *base, const char *reference, char out[WEB_URL]);

struct web_response {
    char *body;
    usize length;
    char location[WEB_URL], type[80];
    int status;
};
/* body belongs to the caller on success. idle returns false to cancel. */
const char *web_get(const struct web_url *url, struct web_response *response, bool (*idle)(void));
struct web_row {
    char *text, *href;
    bool heading;
};
struct web_page {
    struct web_row rows[WEB_ROWS];
    int count;
};
bool web_render(struct web_page *page, const char *url, const struct web_response *response);
void web_clear(struct web_page *page);
#endif
