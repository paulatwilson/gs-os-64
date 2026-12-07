/* Keyboard layouts: turning USB key numbers into letters.
 *
 * A keyboard sends a number for each key's place, not a letter: USB key
 * numbers (HID usages), so 0x04 is the key where A is on most keyboards.
 * Which letter that key types depends on the layout: on a British Mac,
 * Shift and 2 types @; on a British PC keyboard it types ". This is done
 * here, in libgs, as macOS and Linux desktops do it, not in the kernel.
 *
 * Layouts are JSON files in System/Keyboards (type JSON, no extension),
 * named as people see them: "British (Mac)", "British", "US". Admins can
 * add more. A layout looks like this:
 *
 *   {
 *     "name": "British (Mac)",
 *     "keys": {
 *       "0x04": ["a", "A", "å", "Å"],
 *       "0x08": ["e", "E", { "dead": "´" }, "‰"],
 *       "0x1F": ["2", "@", "€", "€"]
 *     },
 *     "dead keys": {
 *       "´": { "e": "é", "E": "É", " ": "´" }
 *     }
 *   }
 *
 *   - "keys": each key's USB number in hex, then what it types plain, with
 *     Shift, with Alt (Option, or AltGr) and with Alt and Shift. Each is
 *     one character, "" for nothing, or { "dead": "´" } for a dead key.
 *     Fewer than four is fine: the rest type nothing.
 *   - "dead keys": two-step accents. A dead key types nothing at first;
 *     the next key's letter is looked up in its list (Alt-E then E gives
 *     é on a Mac). Space types the accent on its own; a letter not in the
 *     list types the accent and then the letter.
 *   - Caps Lock gives a key's Shift letter when its plain letter is a
 *     small letter (a to z, and à to þ), and not otherwise, so it never
 *     changes 2 into @.
 *   - With Ctrl or the system key (Command) held, keys type nothing:
 *     they're shortcuts, and programs use the key number.
 *
 * Every program gets both the key number (for games and shortcuts) and
 * the letter (for typing). */
#ifndef KEYBOARD_H
#define KEYBOARD_H

#include "types.h"

#define GS_KEYBOARDS_FOLDER "System/Keyboards"
#define GS_KEYBOARD_DEFAULT "British (Mac)"

/* Keys held down: modifiers. */
#define GS_MOD_SHIFT   1
#define GS_MOD_CTRL    2
#define GS_MOD_ALT     4
#define GS_MOD_SYSTEM  8          /* Command on a Mac, the Pi key, the Windows key */
#define GS_MOD_CAPS   16          /* Caps Lock is on */

/* Some USB key numbers. */
#define GS_USB_RETURN     0x28
#define GS_USB_ESCAPE     0x29
#define GS_USB_BACKSPACE  0x2a
#define GS_USB_TAB        0x2b
#define GS_USB_SPACE      0x2c
#define GS_USB_CAPS_LOCK  0x39
#define GS_USB_RIGHT_ARROW 0x4f
#define GS_USB_LEFT_ARROW  0x50
#define GS_USB_DOWN_ARROW  0x51
#define GS_USB_UP_ARROW    0x52
#define GS_USB_KEYPAD_ENTER 0x58
#define GS_USB_LEFT_CTRL  0xe0
#define GS_USB_LEFT_SHIFT 0xe1
#define GS_USB_LEFT_ALT   0xe2
#define GS_USB_LEFT_SYSTEM 0xe3
#define GS_USB_RIGHT_CTRL 0xe4
#define GS_USB_RIGHT_SHIFT 0xe5
#define GS_USB_RIGHT_ALT  0xe6
#define GS_USB_RIGHT_SYSTEM 0xe7

typedef struct gs_keyboard gs_keyboard;

/* What's still waiting between keys: a dead key pressed, its letter to come. */
struct gs_typing {
    u32 dead;                 /* the accent waiting, 0 if none */
};

/* Open a layout by name (from System/Keyboards). NULL if it can't be
 * used, with the reason in why. */
gs_keyboard *gs_keyboard_open(const char *name, char *why, int why_size);
/* The computer's layout: the "keyboard" line in the system's settings
 * (settings.h, gs_settings_open_system), GS_KEYBOARD_DEFAULT if there's
 * none. Copied into name. */
void gs_keyboard_chosen(char *name, usize size);
/* The layouts there are: the names of the files in System/Keyboards, in
 * folder order, GS_KEYBOARD_DEFAULT first. Gives how many (up to max). */
#define GS_KEYBOARD_NAME_MAX 64
int  gs_keyboard_list(char names[][GS_KEYBOARD_NAME_MAX], int max);
/* The same from JSON text (for tests). */
gs_keyboard *gs_keyboard_from_json(const char *text, u64 length, char *why, int why_size);
void gs_keyboard_dispose(gs_keyboard *kb);
const char *gs_keyboard_name(const gs_keyboard *kb);

/* A key has gone down (or repeated) with these modifiers (GS_MOD_...).
 * Fills `out` with what it types: 0, 1 or 2 characters (Unicode). */
int gs_keyboard_type(const gs_keyboard *kb, struct gs_typing *t, u16 key, u32 mods, u32 out[2]);

/* Shift, Ctrl, Alt, the system key, Caps Lock. */
bool gs_key_is_modifier(u16 key);
/* The GS_MOD_ bit a modifier key holds down (Caps Lock gives 0: it toggles). */
u32  gs_key_modifier(u16 key);
/* A key's name, for messages: "Return", "Left Shift", "F5". "Key 0x87" if unknown. */
const char *gs_key_name(u16 key, char *buf, int size);

/* A character as UTF-8, with a 0 at the end. buf needs 5 bytes. */
int  gs_utf8(u32 c, char *buf);

/* The bytes a terminal sends for a key (xterm's codes, as the serial line
 * brings them and gs_get_key reads them): Ctrl and a letter is its control
 * code, arrows ESC [ A, Delete ESC [ 3 ~, and so on; otherwise the
 * characters it typed (`chars`, `n` of them) as UTF-8. `out` needs 16
 * bytes. Gives how many (0: nothing to send). GS/Term in a window. */
int  gs_key_terminal(u16 key, u32 mods, const u32 *chars, int n, char out[16]);

#endif
