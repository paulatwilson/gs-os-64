/* What other system programs tell the window server, through its
 * letterbox (only system programs may post there). */
#ifndef WINDOWSERVER_H
#define WINDOWSERVER_H

#include "types.h"

#define WINDOWSERVER_BOX "windowserver"

/* GS/Term (the CLI on the screen) asks for the screen. The window server
 * hides its pointer and gives the screen back to the kernel, so the asker
 * can open it; it keeps the keyboard, and types its keys into the front
 * console, as if from the serial line. When the asker ends, the window
 * server takes the screen back. Asking again while lent does nothing. */
#define WINDOWSERVER_LEND_SCREEN 1

struct windowserver_message {
    u32 kind;                  /* WINDOWSERVER_... */
};

#endif
