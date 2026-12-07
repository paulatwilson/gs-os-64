/* GS/Term on the desktop (desktop-spec, "Stage 8", question 107): one for
 * each person, a window for each of their shells. Login starts it with
 * `gsterm --window N...` and hands it each new shell after that in this
 * letter, posted to its app letterbox (gs_app_box_name_for, the person
 * and GS/Term's app id). It comes as TB_EVENT_LETTER. */

#ifndef GSTERM_H
#define GSTERM_H

#include "gs.h"

#define GSTERM_SHOW 0x4d524554u            /* "TERM": a window for `console` */

struct gsterm_letter {
    u32 kind;
    u32 console;
};

#endif
