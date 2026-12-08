/* Part of Beagle, the GS/OS 64 web browser: under the GNU General Public
 * License version 2 (NOTICES.md), as it is built on NetSurf. */
/* Native HTTPS reading view. Open a URL with File > Open Location or Ctrl-L.
 * Arrow keys select rows, Return or a double-click follows a link. */
#include "toolbox.h"
#include "../web/web.h"
#include <string.h>

static tb_window *window, *dialog;
static tb_control *rows, *address, *open_button, *back_button;
static struct web_page page, next_page;
static char current[WEB_URL], history[12][WEB_URL];
static int previous;
static bool stopping, cancelled;
static int quit_item;

static bool during_load(void)
{
    tb_event event;
    if (!tb_next_event(&event, 0) || event.kind == TB_EVENT_QUIT || event.kind == TB_EVENT_CLOSE ||
        (event.kind == TB_EVENT_MENU && event.item == quit_item)) {
        stopping = true;
        return false;
    }
    if (event.kind == TB_EVENT_KEY && event.key == GS_KEY_ESCAPE)
        cancelled = true;
    return !cancelled;
}

static void visit(const char *location, bool back)
{
    cancelled = false;
    char url[WEB_URL];
    if (!web_resolve(current, location, url)) {
        tb_set_info(window, "Enter a valid https:// address.");
        return;
    }
    const char *error = "Too many redirects";
    for (int hop = 0; hop < 8; ++hop) {
        struct web_url target;
        if (!web_parse_url(url, &target)) {
            error = "Invalid address";
            break;
        }
        char status[320];
        snprintf(status, sizeof(status), "Connecting to %s...", target.host);
        tb_set_info(window, status);
        struct web_response reply;
        error = web_get(&target, &reply, during_load);
        if (error)
            break;
        if (reply.status == 301 || reply.status == 302 || reply.status == 303 ||
            reply.status == 307 || reply.status == 308) {
            free(reply.body);
            if (!reply.location[0] || !web_resolve(url, reply.location, url)) {
                error = "Redirect requires a valid HTTPS address";
                break;
            }
            error = "Too many redirects";
            continue;
        }
        if (reply.status != 200) {
            snprintf(status, sizeof(status), "Server returned HTTP %d", reply.status);
            tb_set_info(window, status);
            free(reply.body);
            return;
        }
        if (*reply.type && strcasecmp(reply.type, "text/html") &&
            strcasecmp(reply.type, "text/plain")) {
            free(reply.body);
            error = "This reader opens HTML and plain text";
            break;
        }
        bool ok = web_render(&next_page, url, &reply);
        free(reply.body);
        if (!ok) {
            web_clear(&next_page);
            error = "Could not display this page";
            break;
        }
        web_clear(&page);
        page = next_page;
        next_page.count = 0;
        if (back)
            --previous;
        else if (current[0] && strcmp(current, url)) {
            if (previous == 12) {
                memmove(history, history + 1, 11 * sizeof(*history));
                --previous;
            }
            strcpy(history[previous++], current);
        }
        tb_enable(back_button, previous > 0);
        strcpy(current, url);
        tb_set_info(window, current);
        tb_list_set_count(rows, page.count);
        for (int i = 0; i < page.count; ++i) {
            struct web_row *line = &page.rows[i];
            tb_list_set_row(rows, i, line->text);
            int colour = TB_DEFAULT;
            if (line->href)
                colour = TB_BLUE;
            else if (line->heading)
                colour = TB_PURPLE;
            tb_list_set_colour(rows, i, 0, colour);
        }
        if (page.count)
            tb_set_value(rows, 0);
        tb_focus(rows);
        return;
    }
    tb_set_info(window, cancelled ? "Navigation cancelled" : error);
}

int main(int argc, char **argv)
{
    if (!tb_start())
        return 1;
    window = tb_new_window("Beagle", 0, 0, TB_WINDOW_CLOSE);
    back_button = tb_new_button(window, 0, 0, "Back", 0);
    open_button = tb_new_button(window, 0, 10, "Open Location...", 0);
    tb_enable(back_button, false);
    rows = tb_new_list(window, 2, 0, 0, 0, NULL, NULL);
    tb_list_double_click(rows, true);
    tb_set_key_bar(window, "^L Open Location   Return Follow Link   ^B Back   ^Q Quit");
    tb_menu *file = tb_new_menu("File");
    int open = tb_add_item(file, "Open Location...", 'L', 0);
    int back = tb_add_item(file, "Back", 'B', 0);
    quit_item = tb_add_item(file, "Quit", 'Q', 0);
    tb_set_menu_bar(window, &file, 1);
    dialog = tb_new_dialog("Open Location", 1, 56);
    address = tb_new_field(dialog, 0, 0, 56, "https://");
    tb_new_button(dialog, TB_BUTTON_ROW, 0, "Cancel", 0);
    tb_new_button(dialog, TB_BUTTON_ROW, 0, "Open", TB_BUTTON_DEFAULT);
    tb_set_info(window, "Open Location to enter an HTTPS address.");
    tb_list_set_count(rows, 1);
    tb_list_set_row(rows, 0, "Open the example.org page");
    tb_list_set_colour(rows, 0, 0, TB_BLUE);
    tb_focus(rows);
    if (argc > 1)
        visit(argv[1], false);
    tb_event e;
    while (!stopping && tb_next_event(&e, TB_FOREVER)) {
        if (e.kind == TB_EVENT_CLOSE || e.kind == TB_EVENT_QUIT ||
            (e.kind == TB_EVENT_MENU && e.item == quit_item))
            break;
        if ((e.kind == TB_EVENT_MENU && e.item == open) ||
            (e.kind == TB_EVENT_CONTROL && e.control == open_button)) {
            char url[WEB_URL];
            tb_set_text(address, current[0] ? current : "https://");
            tb_focus(address);
            if (tb_run_dialog(dialog) == 1) {
                tb_get_text(address, url, sizeof(url));
                visit(url, false);
            }
        } else if (previous && ((e.kind == TB_EVENT_MENU && e.item == back) ||
                                (e.kind == TB_EVENT_CONTROL && e.control == back_button))) {
            visit(history[previous - 1], true);
        } else if (e.kind == TB_EVENT_CONTROL && e.control == rows) {
            int i = tb_get_value(rows);
            if (!current[0])
                visit("https://example.org/", false);
            else if (i >= 0 && i < page.count && page.rows[i].href)
                visit(page.rows[i].href, false);
        }
    }
    web_clear(&page);
    tb_end();
    return 0;
}
