/* Part of Beagle, the GS/OS 64 web browser: under the GNU General Public
 * License version 2 (NOTICES.md), as it is built on NetSurf.
 *
 * Beagle: NetSurf 3.11 (userland/third_party/netsurf) with a GS/OS
 * frontend (userland/beagle). This starts NetSurf, opens the window and
 * runs the loop: NetSurf's timers (which also fetch, through curl), then
 * the Toolbox's events, sleeping until whichever comes first. */
#include "toolbox.h"
#include "gs.h"
#include "../beagle/beagle.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "utils/nsoption.h"
#include "utils/log.h"
#include "utils/messages.h"
#include "utils/nsurl.h"
#include "netsurf/netsurf.h"
#include "netsurf/browser.h"
#include "netsurf/browser_window.h"
#include "netsurf/bitmap.h"

#define HOME_PAGE "https://example.org/"

static nserror set_defaults(struct nsoption_s *defaults)
{
    (void)defaults;
    char path[600];
    snprintf(path, sizeof path, "%s/roots.pem", beagle_resources);
    nsoption_set_charp(ca_bundle, strdup(path));
    nsoption_set_charp(homepage_url, strdup(HOME_PAGE));
    nsoption_set_charp(accept_language, strdup("en"));
    nsoption_set_bool(enable_javascript, false);
    nsoption_set_int(max_fetchers, 8);
    nsoption_set_int(max_fetchers_per_host, 4);
    return NSERROR_OK;
}

static bool find_resources(void)
{
    char package[512];
    struct gs_file_info info;
    if (gs_my_package(package, sizeof package) == GS_OK) {
        snprintf(beagle_resources, sizeof beagle_resources, "%s/Resources", package);
        if (gs_info(beagle_resources, &info) == 0)
            return true;
    }
    /* A copy run outside its package (for testing): the installed one's. */
    struct gs_volume_info vol;
    if (gs_volume(&vol) != GS_OK)
        return false;
    snprintf(beagle_resources, sizeof beagle_resources, "/%s/Apps/Beagle/Resources", vol.name);
    return gs_info(beagle_resources, &info) == 0;
}

static void fail(const char *why)
{
    tb_alert(0, why, "Quit");
    tb_end();
    exit(1);
}

int main(int argc, char **argv)
{
    /* -v: NetSurf's log to the program's output; -V file: to a file. */
    /* DEBUG */
    char *dbg_argv[] = { argv[0], "-V", "/Main Drive/Users/tester/beagle.log", NULL };
    int dbg_argc = 3;
    if (argc == 1) { argc = dbg_argc; argv = dbg_argv; }
    nslog_init(NULL, &argc, argv);
    if (!tb_start())
        return 1;
    if (!find_resources())
        fail("Beagle can't find its Resources folder.");
    if (!beagle_open_fonts())
        fail("Beagle can't open the system fonts.");

    struct netsurf_table table = {
        .misc = &beagle_misc_table,
        .window = &beagle_window_table,
        .fetch = &beagle_fetch_table,
        .bitmap = &beagle_bitmap_table,
        .layout = &beagle_layout_table,
    };
    if (netsurf_register(&table) != NSERROR_OK)
        fail("NetSurf wouldn't start (its tables).");
    if (nsoption_init(set_defaults, &nsoptions, &nsoptions_default) != NSERROR_OK)
        fail("NetSurf wouldn't start (its options).");
    char messages[600];
    snprintf(messages, sizeof messages, "%s/Messages", beagle_resources);
    messages_add_from_file(messages);
    if (netsurf_init(NULL) != NSERROR_OK)
        fail("NetSurf wouldn't start.");
    /* Pictures in Ink's own dot layout (beagle/bitmap.c). */
    bitmap_fmt_t format = { .layout = BITMAP_LAYOUT_B8G8R8A8, .pma = false };
    bitmap_set_format(&format);
    browser_set_dpi(96);

    nsurl *url;
    struct browser_window *bw = NULL;
    if (nsurl_create(argc > 1 ? argv[1] : HOME_PAGE, &url) != NSERROR_OK ||
        browser_window_create(BW_CREATE_HISTORY, url, NULL, NULL, &bw) != NSERROR_OK)
        fail("Beagle couldn't open its window.");
    nsurl_unref(url);

    while (!beagle_quitting()) {
        int wait = beagle_run_schedule();
        tb_event e;
        if (!tb_next_event(&e, wait < 0 ? TB_FOREVER : (u64)wait))
            break;
        if (e.kind != TB_EVENT_NONE)
            beagle_window_event(&e);
    }

    browser_window_destroy(bw);
    netsurf_exit();
    nslog_finalise();
    tb_end();
    return 0;
}
