/* What init tells System/bootscreen as start-up goes on.
 *
 * bootscreen opens a letterbox called "bootscreen" that only the system
 * may post to (GS_POST_SYSTEM), so only init moves the bar. Each message
 * says how far start-up has got; only the latest matters, so a message
 * that couldn't be delivered is simply replaced by the next. When `step`
 * reaches `steps`, start-up is done and the screen fades to black (in
 * safe mode it shows its note instead: bootscreen.c). */
#ifndef BOOTSCREEN_H
#define BOOTSCREEN_H

#include "types.h"

#define BOOTSCREEN_BOX "bootscreen"

struct bootscreen_progress {
    u32 step;      /* steps done so far */
    u32 steps;     /* steps in all: the name list (the rest waits for the fade) */
};

#endif
