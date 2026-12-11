/* GS/OS 64 system call API.
 *
 * This is the contract between programs and the kernel, shared by both.
 * Like ProDOS and GS/OS, a program never touches the disk or hardware
 * itself: it asks the system by call number, with its parameters.
 *
 * How a call is made (64-bit ARM, the same convention as Linux):
 *   x8 = call number, x0 to x5 = parameters, "svc #0", result in x0.
 *   A negative result is an error code (GS_ERR_...).
 *
 * Programs normally use libgs (gs.h), which wraps these as C functions. */
#ifndef GS_API_H
#define GS_API_H

#include "types.h"
#include "gs_id.h"

/* ---- Call numbers ---- */
enum {
    GS_CALL_EXIT        = 0,    /* (code) */
    GS_CALL_WRITE       = 1,    /* (fd, buf, len) -> bytes */
    GS_CALL_READ        = 2,    /* (fd, buf, len) -> bytes */
    GS_CALL_OPEN        = 3,    /* (path, mode [| GS_OPEN_RESOURCE], type) -> fd */
    GS_CALL_CLOSE       = 4,    /* (fd) */
    GS_CALL_INFO        = 5,    /* (path, struct gs_file_info *), or an open file's: see below */
    GS_CALL_READ_FOLDER = 6,    /* (fd, struct gs_file_info *) -> 1 item, 0 end */
    GS_CALL_CREATE      = 7,    /* (path, type, is_folder) */
    GS_CALL_DELETE      = 8,    /* (path) */
    GS_CALL_RENAME      = 9,    /* (old path, new path or name, mode) */
    GS_CALL_SET_LOCK    = 10,   /* (path, locked) */
    GS_CALL_SET_PREFIX  = 11,   /* (path) */
    GS_CALL_GET_PREFIX  = 12,   /* (buf, len) */
    GS_CALL_GET_HOME    = 13,   /* (buf, len) */
    GS_CALL_SPAWN       = 14,   /* (path, argc, argv, GS_SPAWN_...) -> task id */
    GS_CALL_WAIT        = 15,   /* (task id) -> exit code */
    GS_CALL_SLEEP       = 16,   /* (milliseconds) */
    GS_CALL_TIME        = 17,   /* () -> seconds since 1970 */
    GS_CALL_UPTIME      = 18,   /* () -> milliseconds since start-up */
    GS_CALL_TASKS       = 19,   /* (struct gs_task_info *, max) -> count */
    GS_CALL_VOLUME      = 20,   /* (struct gs_volume_info *) */
    GS_CALL_DEFRAG_FILE = 21,   /* (path): rewrite a file as one piece */
    GS_CALL_POWER       = 22,   /* (GS_POWER_...) */
    GS_CALL_COMPACT     = 23,   /* (path) -> bytes given back by a folder */
    GS_CALL_SYSTEM      = 24,   /* (struct gs_system_info *): memory and CPU */
    GS_CALL_SPAWN_AS    = 25,   /* (path, argc, argv, struct gs_identity *): system only */
    GS_CALL_GET_USER    = 26,   /* (struct gs_user_info *) */
    GS_CALL_SET_OWNER   = 27,   /* (path, gs_id *owner, gs_id *group): admin only */
    GS_CALL_SET_ACCESS  = 28,   /* (path, permissions): owner or admin */
    GS_CALL_STOP        = 29,   /* (task id) */
    GS_CALL_RANDOM      = 30,   /* (buf, len) */
    GS_CALL_CONSOLE     = 31,   /* (GS_CONSOLE_..., argument): see below */
    GS_CALL_WAIT_HOTKEY = 32,   /* () waits for the task menu key, Ctrl-T -> GS_HOTKEY_... */
    GS_CALL_READ_KEY    = 33,   /* (timeout ms) -> a key 0-255, or GS_ERR_NO_KEY if none came */
    GS_CALL_NEW_MEMORY  = 34,   /* (bytes) -> address of a block of zeroed memory */
    GS_CALL_FREE_MEMORY = 35,   /* (address): give a block back */
    GS_CALL_SET_TYPE    = 36,   /* (path, type): needs U; not folders or locked files */
    GS_CALL_QUIT        = 37,   /* (GS_QUIT_..., argument): a polite "please quit", see below */
    GS_CALL_CLAIM       = 38,   /* (path, GS_CLAIM_...): "I'm using this file", see below */
    GS_CALL_SET_HIDDEN  = 39,   /* (path, hidden): needs U */
    GS_CALL_SCREEN      = 40,   /* (GS_SCREEN_..., argument): system programs only, see below */
    GS_CALL_LETTERBOX   = 41,   /* (GS_BOX_..., ...): messages between programs, see below */
    GS_CALL_SOUND       = 42,   /* (GS_SOUND_..., argument): system programs only, see below */
    GS_CALL_INPUT       = 43,   /* (GS_INPUT_..., ...): keyboard and pointer, system programs only, see below */
    GS_CALL_BELL        = 44,   /* (GS_BELL_..., ...): wait for any of several things, see below */
    GS_CALL_SHARE       = 45,   /* (GS_SHARE_..., ...): memory two programs can both see, see below */
    GS_CALL_EXCHANGE    = 46,   /* optional host serial byte stream */
    GS_CALL_JUMPLINK    = 47,   /* (target, new path) */
    GS_CALL_READLINK    = 48,   /* (path, buffer, size) */
    GS_CALL_ENTRY_INFO  = 49,   /* inspect the final directory entry */
    GS_CALL_REAL_PATH   = 50,   /* (path, buffer, size), following JumpLinks */
    GS_CALL_GPU         = 51,   /* (GS_GPU_..., ...): the graphics card's 3D engine, see below */
    GS_CALL_LOG         = 52,   /* (GS_LOG_..., ...): the system log, see below */
    GS_CALL_SECURE_RANDOM = 54, /* random bytes only after a hardware seed */
    GS_CALL_NET         = 53,   /* (GS_NET_..., ...): the network card's raw frames, system programs only, see below */
    GS_CALL_GIVE_UP     = 55,   /* (reason, length): end this program as stopped, with its reason: a
                                   crash report is kept (GS_LOG_STOPS). See "Programs that stop" below */
    GS_CALL_TASKS_SWAP  = 56,   /* (task list, max, swapped bytes for each returned task) */
    GS_CALL_SWAP_INFO   = 57,   /* (struct gs_swap_info *) */
    GS_CALL_SWAP_AREA   = 58,   /* (MiB to reserve, or zero to query) -> configured MiB */
    GS_CALL_COUNT
};

/* Optional host serial transport. The task owns it until it exits. */
#define GS_EXCHANGE_OPEN  0
#define GS_EXCHANGE_READ  1
#define GS_EXCHANGE_WRITE 2
#define GS_EXCHANGE_CLOSE 3
#define GS_EXCHANGE_ALLOW 4   /* (task id): admin only. Lets that task use the
                                 exchange until it ends, without admin on; how
                                 Scout opens the host drive after the addo box */

/* ---- Starting programs (GS_CALL_SPAWN) ----
 * GS_SPAWN_DESKTOP launches it in the GUI (the `open` command, the Finder
 * later): it gets no console, so what it prints goes nowhere, and the
 * Toolbox gives it real windows (desktop-spec, stage 6, Paul's choice A).
 * Only the launcher can ask for it, and it isn't passed on to programs
 * that one starts. */
#define GS_SPAWN_DESKTOP 1
/* GS_SPAWN_KEEP_OUTPUT: on the desktop too, but what it prints is kept
 * (up to 16 KiB not yet read) for the task that started it, and only that
 * task, to read with GS_CONSOLE_MIRROR naming it: GS_MIRROR_TASK below.
 * An access rule, not a new call: how Tinker Workshop shows a program's
 * print output in its console (workshop-spec, step 1; Paul, 10 Dec 2026). */
#define GS_SPAWN_KEEP_OUTPUT 2

/* ---- Standard file numbers ---- */
#define GS_STDIN   0
#define GS_STDOUT  1
#define GS_STDERR  2

/* ---- Open modes ---- */
#define GS_OPEN_READ   1
#define GS_OPEN_WRITE  2     /* contents are replaced when the file is closed */
#define GS_OPEN_RESOURCE 0x100 /* add to either: use the resource fork, not the data fork */
#define GS_OPEN_BY_ID  0x200 /* add to either: the path argument points to a file's
                                16-byte id instead; found wherever it is now, with
                                the same access checks as its path; for writing,
                                only a file that's there */
#define GS_OPEN_OWNED  0x400 /* with GS_OPEN_READ: the path argument points to a person's
                                16-byte id; read everything they own, anywhere, with
                                GS_CALL_READ_FOLDER. An admin (admin on), or the person.
                                GS_INFO_OPEN_FILE on it: the item just read (itself, even
                                a JumpLink) and where it is */

/* ---- Where an open file is now (GS_CALL_INFO with GS_INFO_OPEN_FILE) ----
 * (fd, struct gs_file_info *, GS_INFO_OPEN_FILE, path buffer or 0): the
 * file found again by its id, so a move or rename since it was opened is
 * followed. The path buffer holds GS_PATH_MAX bytes. Checked like a path:
 * moved where the program may not look, GS_ERR_DENIED; deleted, or a new
 * file not saved yet, GS_ERR_NOT_FOUND. */
#define GS_INFO_OPEN_FILE 1
#define GS_PATH_MAX     512

/* ---- File flags (match the disk format) ---- */
#define GS_FLAG_JUMPLINK   0x10
#define GS_FLAG_FOLDER     0x02
#define GS_FLAG_INVISIBLE  0x04
#define GS_FLAG_LOCKED     0x08

#define GS_RENAME_IN_FOLDER 1        /* second argument is a name in the same folder */

/* ---- People and groups ----
 * Each is an id (gs_id.h). The system's own and the built-in groups'
 * are made fresh for each disk and kept in its header (gs_volume gives
 * them). Programs needn't compare against them: the kernel says whether
 * someone is the system or an admin with these bits. */
#define GS_WHO_SYSTEM       0x01       /* the system itself: init, login, tidy */
#define GS_WHO_ADMIN        0x02       /* the system, or the admin group with admin on
                                          (addo): can do everything */
#define GS_WHO_CAN_ADMIN    0x04       /* in the admin group: addo can turn admin on */

/* ---- Access: C R U D X for the owner, the group and everyone ----
 * (see gsfs_format.h). GS_PERM_ values are one person's five letters. */
#define GS_PERM_CREATE      0x10       /* folder: add things inside */
#define GS_PERM_READ        0x08       /* open; look inside a folder */
#define GS_PERM_UPDATE      0x04       /* change; rename */
#define GS_PERM_DELETE      0x02       /* delete it */
#define GS_PERM_RUN         0x01       /* run a program or APP */
#define GS_PERM_ALL         0x1f
#define GS_PERM_OWNER_SHIFT 10
#define GS_PERM_GROUP_SHIFT 5
#define GS_PERM_RUN_AS_OWNER 0x8000    /* program acts as its file's owner */
#define GS_ACCESS(owner, group, everyone) \
    (((owner) << GS_PERM_OWNER_SHIFT) | ((group) << GS_PERM_GROUP_SHIFT) | (everyone))

/* ---- Console ----
 * There are GS_CONSOLES consoles, each with its own keys and its own
 * record of what was printed. Console 0 is the system's (init, login);
 * each shell gets one of the others. Only the front one is on screen. */
#define GS_CONSOLES         8
#define GS_CONSOLE_DESKTOP  GS_CONSOLES   /* no console: a program launched on the desktop
                                          (GS_SPAWN_DESKTOP), or given this as
                                          gs_identity.console; CONSOLE_STATUS says so */
#define GS_CONSOLE_GRAB     1          /* only this task may use the screen */
#define GS_CONSOLE_RELEASE  2
#define GS_CONSOLE_STATUS   3          /* () -> open bits 0-7, front << 8, mine << 16 */
#define GS_CONSOLE_SWITCH   4          /* (console): bring it to the front */
#define GS_CONSOLE_REQUEST  5          /* (): ask login for another shell */
#define GS_CONSOLE_NEW      6          /* (gs_id *person) -> console: system only (login) */
#define GS_CONSOLE_CLOSE    7          /* (console): stops what's on it; system only,
                                          or the person's program holding its window */
#define GS_CONSOLE_ATTACH   8          /* (console): move the caller to it; system only */
#define GS_CONSOLE_REQUESTS 9          /* () -> new-shell requests waiting; clears them */
#define GS_CONSOLE_FULL_SCREEN 10      /* (1 on, 0 off): see below */
#define GS_CONSOLE_SIZE     11         /* () -> rows << 16 | columns */
#define GS_CONSOLE_MIRROR   12         /* (buffer, length | named) -> bytes: a console's window's
                                          copy, for its owner (below) */
#define GS_CONSOLE_SET_SIZE 13         /* (rows << 16 | columns, 0 = ask): system only;
                                          naming a console, also its owner */
#define GS_CONSOLE_TYPE     14         /* (bytes, length up to 256): type them, as if from the
                                          serial line, into the front console: system only;
                                          naming a console, also its owner's window */
#define GS_CONSOLE_KEY_BELL 15         /* (bell 0-31, or -1 for none): ring it when a key comes
                                          on the caller's console (login waits on serial and its
                                          letterbox at once) */
#define GS_CONSOLE_QUIET    16         /* (note, length up to 256): write the note to the serial
                                          line only, then stop sending the consoles there (GS/Term's
                                          windows still get them); Return typed on it undoes this.
                                          System only. -> 1 if it was quiet already */
#define GS_CONSOLE_LOUD     17         /* (): send the consoles to the serial line again,
                                          redrawing the front one there. System only.
                                          -> 1 if it was quiet */
/* 18 was GS_CONSOLE_TERMINAL (CLI mode's GS/Term reading the screen's
 * copy), gone with stage 8's bit 5: not to be used again. */
/* GS_CONSOLE_MIRROR (buffer, length | GS_MIRROR_TASK(id)): what task `id`
 * printed since the last read, if the caller started it with
 * GS_SPAWN_KEEP_OUTPUT. 0 = nothing new yet; GS_ERR_NO_TASK = it has ended
 * and everything was read (the keeping is then let go). */
#define GS_MIRROR_TASK(id)  ((1ull << 63) | ((unsigned long long)(unsigned)(id) << 32))
#define GS_CONSOLE_OPEN(s)  ((s) & 0xff)
#define GS_CONSOLE_FRONT(s) (((s) >> 8) & 0xff)
#define GS_CONSOLE_MINE(s)  (((s) >> 16) & 0xff)
#define GS_SIZE_ROWS(s)     (((s) >> 16) & 0xffff)
#define GS_SIZE_COLUMNS(s)  ((s) & 0xffff)

/* Full-screen programs (an editor, say) draw the whole screen themselves.
 * While one is full-screen, what it prints isn't kept in its console's
 * record. When its console comes back to the front, the screen is
 * cleared and the program is sent GS_KEY_REDRAW, so it draws itself
 * again. When it leaves full-screen (or ends), the console is redrawn
 * from its record, as if the program had never covered it. */
/* The screen's size for the consoles: the system may say it
 * (GS_CONSOLE_SET_SIZE), and GS_CONSOLE_SIZE then answers with it
 * instead of asking the serial terminal; 0 asks the terminal again. */
/* GS/Term in a window (desktop-spec, piece 4 step 7): three calls,
 * naming a shell console as (console + 1) << 32 in the second
 * argument, give that console a window of its own. GS_CONSOLE_SET_SIZE
 * (size, named) makes the caller its window (GS_ERR_BUSY if another has
 * it) with that size, which GS_CONSOLE_SIZE then answers on it; a new
 * size sends a full-screen program GS_KEY_REDRAW; size 0 ends the
 * window. GS_CONSOLE_MIRROR (buffer, length | named) reads everything
 * printed on that console, in front or not, starting with its record
 * (as a redraw does) and starting again from it if the copy fills up;
 * GS_ERR_NOT_FOUND once the console has closed. GS_CONSOLE_TYPE (keys,
 * length | named) types into it: Ctrl-T and Ctrl-E act as ever, Ctrl-N
 * goes to it. Nothing on a windowed console waits for the front.
 * GS/Term runs as the person (desktop-spec, question 89): these named
 * calls are allowed for the console's owner, reading and typing only
 * by the program holding its window. A terminal (a console's window, or
 * the mirror's reader) isn't asked to quit (GS_QUIT_ASK says
 * GS_ERR_BUSY): it ends with its shells. */
#define GS_KEY_REDRAW       0x0c       /* Ctrl-L: please draw the screen again */

#define GS_KEY_TASK_MENU    0x14       /* Ctrl-T */
/* Where the last Ctrl-T came from (GS_CALL_WAIT_HOTKEY's answer). */
#define GS_HOTKEY_SERIAL    1          /* the serial line */
#define GS_HOTKEY_SCREEN    2          /* typed by the window server (a key on the screen) */
#define GS_HOTKEY_TERMINAL  3          /* typed into a shell's window (GS/Term): terminal mode */
#define GS_KEY_NEXT_SHELL   0x0e       /* Ctrl-N, until the Pi keyboard brings Ctrl-Tab */
#define GS_KEY_NEW_SHELL    0x05       /* Ctrl-E */

/* A shell ending with this code ends the whole session (logout);
 * any other code closes just that shell (exit). */
#define GS_EXIT_LOGOUT      0x4c4f

/* ---- Asking a program to quit (GS_CALL_QUIT) ----
 * Logout and shutdown ask programs to quit before stopping them, so an
 * editor can ask "Save changes?". Only programs that listen are asked
 * (the Toolbox listens for its programs); the rest are stopped as before.
 * When asked, the program's next key reads give GS_ERR_QUIT until it
 * replies. The kernel only keeps the state; libgs's gs_quit_programs
 * does the asking and waiting. */
/* ---- Claims (GS_CALL_CLAIM, kernel/core/claim.c) ----
 * Only one program at a time may claim a file; others get GS_ERR_BUSY.
 * Binding: while it's held, every other program (admins and the system
 * too) gets GS_ERR_BUSY for anything needing U or D on the file: saving
 * over it, renaming, moving, deleting, setting its type. Reading works.
 * A claim is on the file itself (its id), whatever path names it.
 * Needs U on the file. Up to 64 per program. Freed on release or when
 * the program ends. libgs gs_claim waits; the call itself never does. */
#define GS_CLAIM_TRY      1          /* claim it, or GS_ERR_BUSY */
#define GS_CLAIM_RELEASE  2          /* give it back */
#define GS_CLAIM_HOLDER   3          /* -> the task id holding it, 0 if none
                                        (needs only to find the file) */

#define GS_QUIT_LISTEN      1          /* (1 on, 0 off): this program answers quit requests */
#define GS_QUIT_ASK         2          /* (task id): ask it to quit; GS_ERR_NOT_LISTENING if it doesn't listen */
#define GS_QUIT_REPLY       3          /* (GS_QUIT_SEEN, _ASKING or _CANCELLED): about the request to me */
#define GS_QUIT_STATUS      4          /* (task id, 0 = me) -> state | listening | ms in that state << 8 */
#define GS_QUIT_BELL        5          /* (bell 0-31, or -1 for none): ring it when I'm asked to quit */

#define GS_QUIT_NONE        0          /* not asked */
#define GS_QUIT_ASKED       1          /* asked, not yet seen: key reads give GS_ERR_QUIT */
#define GS_QUIT_SEEN        2          /* seen and working on it: 5 seconds, then stopped */
#define GS_QUIT_ASKING      3          /* asking the user (Save changes?): no time limit */
#define GS_QUIT_CANCELLED   4          /* the user said Cancel */
#define GS_QUIT_LISTENING   0x80       /* in a status: the program listens */
#define GS_QUIT_STATE(s)    ((s) & 0x0f)
#define GS_QUIT_MS(s)       ((u64)(s) >> 8)

/* ---- The screen (GS_CALL_SCREEN, kernel/core/screen.c) ----
 * One system program at a time may use the screen: System/bootscreen
 * now, the window server later. It's lent the screen's memory (the
 * framebuffer), draws straight into it, then says which area changed.
 * The screen is given back when the program closes it or ends.
 * Each dot is a u32, 0xAARRGGBB; on screen the AA byte is ignored. */
#define GS_SCREEN_OPEN    1          /* (struct gs_screen_info *): GS_ERR_NOT_FOUND if there's no screen,
                                        GS_ERR_BUSY if another program has it */
#define GS_SCREEN_SHOW    2          /* (struct gs_rect *): send this area to the screen */
#define GS_SCREEN_CLOSE   3          /* (): give it back */
/* The pointer, drawn by the display itself on top of the screen. Its
 * picture is GS_POINTER_SIZE by GS_POINTER_SIZE dots, 0xAARRGGBB with
 * real see-through. It belongs to whoever holds the keyboard and pointer
 * (GS_CALL_INPUT: the window server), even while another program has the
 * screen, and is hidden when they let go of input. With nobody holding
 * input it's the screen owner's, hidden when the screen is given back. */
#define GS_SCREEN_POINTER    4       /* (struct gs_pointer *): set its picture and show it; NULL hides it */
#define GS_SCREEN_POINTER_AT 5       /* (x | y << 32): move its hot spot there, in dots */
#define GS_SCREEN_BELL    6          /* (bell 0-31): ring it once, when the screen is next given back;
                                        opening the screen yourself ends the watch. One watcher. */
#define GS_SCREEN_SIZE    7          /* (struct gs_screen_info *): its size and scale, pixels 0.
                                        Any program may ask; GS_ERR_NOT_FOUND with no screen */
#define GS_SCREEN_TUCKED   8         /* (task id): all its windows are tucked */
#define GS_SCREEN_UNTUCKED 9         /* (task id): cancel the tuck hint */
#define GS_POINTER_SIZE   64

/* ---- Letterboxes (GS_CALL_LETTERBOX, kernel/core/letterbox.c) ----
 * A program opens a letterbox by name; others post short messages to that
 * name, and it picks them up when it's ready.
 *   - Names: up to 65 letters, digits, '.', '-' or '_'. A plain name
 *     (bootscreen, windowserver) is the system's: only system programs may
 *     open one. Anyone else's start with their id, as 32 lowercase hex
 *     digits with no hyphens, and a '/'. Programs name theirs after their
 *     app, PERSON/APP (gs_app_box_name), so each person has one letterbox
 *     an app, and one copy (desktop-spec, step 5, bit 5). A name is free
 *     again when its program closes it or ends.
 *   - Who may post is set when it's opened (GS_POST_...). The kernel
 *     refuses anyone else, and stamps each message with the sender's task
 *     and user, which the sender can't fake.
 *   - A message is up to GS_MESSAGE_MAX bytes; bigger things go through
 *     shared memory. Each letterbox holds up to GS_BOX_HOLDS messages;
 *     posting to a full one gives GS_ERR_BOX_FULL. */
#define GS_BOX_OPEN       1          /* (name, GS_POST_...) -> box number */
#define GS_BOX_CLOSE      2          /* (box number) */
#define GS_BOX_POST       3          /* (struct gs_post *) */
#define GS_BOX_COLLECT    4          /* (box number, struct gs_message *, wait ms) -> bytes;
                                        GS_ERR_NO_MESSAGE if none came in time */
#define GS_BOX_BELL       5          /* (box number, bell 0-31, or -1 for none): ring it on each post */
#define GS_BOX_OWNER      6          /* (name) -> the task id of the program that opened it */

/* ---- Sound (GS_CALL_SOUND, kernel/core/sound.c) ----
 * One sound at a time, played by a system program (System/bootscreen's
 * chime now; a sound server that mixes everyone's sounds later). The
 * kernel copies the samples and plays them while the program carries on.
 * Samples are 16-bit, signed, little-endian (as in a WAV file), mono or
 * stereo, at a rate the sound card supports (44,100 and 48,000 always).
 * A sound plays to the end even if its program ends.
 * To stream (make a sound a bit at a time), hand each bit over with
 * GS_SOUND_MORE in flags: it follows the sound playing now with no gap,
 * if that sound is the same program's, at the same rate and channels
 * (else GS_ERR_BAD_FORMAT). If nothing is playing it just starts. While
 * more than 2 seconds (or 8 bits) wait, it says GS_ERR_BUSY: try again a
 * little later. GS_SOUND_LEFT counts all the bits; GS_SOUND_STOP drops
 * them all. */
#define GS_SOUND_PLAY     1          /* (struct gs_sound *): GS_ERR_NOT_FOUND if there's no sound card,
                                        GS_ERR_BUSY if a sound is playing (see GS_SOUND_MORE above),
                                        GS_ERR_BAD_FORMAT if the card can't play it,
                                        GS_ERR_TOO_BIG over GS_SOUND_MAX bytes */
#define GS_SOUND_LEFT     2          /* () -> ms still to play, 0 when quiet */
#define GS_SOUND_STOP     3          /* (): stop now */
#define GS_SOUND_MAX      (16u * 1024 * 1024)   /* about 87 seconds of CD-quality stereo */
#define GS_SOUND_MORE     1          /* struct gs_sound flags: add to the end of the sound playing */

#define GS_POST_SAME_USER 0          /* the box's own user, and the system (the default) */
#define GS_POST_ANYONE    1
#define GS_POST_SYSTEM    2          /* system programs only */

#define GS_MESSAGE_MAX    256
#define GS_BOX_HOLDS      16
#define GS_BOX_NAME       66         /* bytes, with the ending 0: 32 + 1 + 32 and the 0 */

/* ---- Keyboard and pointer (GS_CALL_INPUT, kernel/core/input.c) ----
 * One system program at a time (the window server) takes every key
 * press, pointer move and click from the keyboards, mice and tablets.
 * Others get them from it. Keys are USB key numbers (HID usages): 0x04
 * is A, 0x28 Return, 0xE1 left Shift; turning them into letters is
 * libgs's job, from the person's keyboard layout. Only real presses and
 * releases come: repeats are the window server's to make.
 * Events wait in a queue of GS_INPUT_QUEUE. If it's nearly full, pointer
 * moves are merged into the last one, so keys and clicks aren't lost. */
#define GS_INPUT_OPEN     1          /* (struct gs_input_info *): GS_ERR_NOT_FOUND if there are no devices,
                                        GS_ERR_BUSY if another program has them */
#define GS_INPUT_COLLECT  2          /* (struct gs_input_event *, max, wait ms) -> how many, up to 32 at a time
                                        (0 if none came in time) */
#define GS_INPUT_CLOSE    3          /* (): give them back */
#define GS_INPUT_BELL     4          /* (bell 0-31, or -1 for none): ring it when events come */
#define GS_INPUT_SAFE_MODE 5         /* () -> 1 in safe mode, else 0: the system key (or Ctrl and
                                        Option) and Esc were down together during start-up, before
                                        anyone opened the input. The first asking decides; keys
                                        pressed after it don't count (desktop-spec, "Safe mode") */
#define GS_INPUT_QUEUE    256

#define GS_INPUT_KEY_DOWN    1       /* code: USB key number */
#define GS_INPUT_KEY_UP      2
#define GS_INPUT_BUTTON_DOWN 3       /* code: 1 left, 2 right, 3 middle */
#define GS_INPUT_BUTTON_UP   4
#define GS_INPUT_MOVE        5       /* x, y: a mouse moved by this much */
#define GS_INPUT_AT          6       /* x, y: a tablet is here, 0 to 65535 across and down the screen */
#define GS_INPUT_WHEEL       7       /* x: across, y: down, in clicks */

#define GS_INPUT_HAS_KEYBOARD 1
#define GS_INPUT_HAS_MOUSE    2
#define GS_INPUT_HAS_TABLET   4

/* ---- Network card (GS_CALL_NET, kernel/core/net.c) ----
 * The kernel only moves raw Ethernet frames (Paul's choice, 8 Dec 2026:
 * the Minix and QNX way). One system program at a time opens the card:
 * netserver, which runs TCP/IP (lwIP) and gives everyone else their
 * connections. A frame is the whole Ethernet frame, from the destination
 * address to the end of the data, without the checksum: 14 to
 * GS_NET_FRAME_MAX bytes. Frames that come while nobody has the card
 * open, or when its queue is full, are dropped and counted. */
#define GS_NET_OPEN       1          /* (struct gs_net_info *): GS_ERR_NOT_FOUND if there's no card,
                                        GS_ERR_BUSY if another program has it */
#define GS_NET_CLOSE      2          /* (): give it back */
#define GS_NET_SEND       3          /* (frame, bytes): GS_ERR_BUSY if the card's send queue is full */
#define GS_NET_RECEIVE    4          /* (buffer, room) -> the next frame's size, 0 if none waits (never waits).
                                        GS_ERR_TOO_BIG if room is less than GS_NET_FRAME_MAX */
#define GS_NET_BELL       5          /* (bell 0-31, or -1 for none): ring it when frames come */
#define GS_NET_INFO       6          /* (struct gs_net_info *): anyone; GS_ERR_NOT_FOUND with no card */
#define GS_NET_FRAME_MAX  1514

/* ---- Bells (GS_CALL_BELL, kernel/core/sched.c) ----
 * Each program has 32 bells, so it can sleep until any of several things
 * happens (Paul's choice, like the Amiga's signals). It gives each thing
 * it waits on a bell (GS_BOX_BELL, GS_INPUT_BELL, GS_SCREEN_BELL), then
 * waits for any of them. A bell stays rung until it's waited for, so
 * nothing is missed between looking and sleeping. The program then
 * collects from whatever rang, without waiting. */
#define GS_BELL(n)        (1u << (n))
#define GS_BELL_WAIT      1          /* (bells, wait ms) -> the bells rung (and taken), 0 if none in time */
#define GS_BELL_RING      2          /* (task id, bells): another program of the same user, or any for the system */
#define GS_BELL_ON_END    3          /* (task id, bell 0-31, or -1 to stop): ring my bell once, when that task ends.
                                        GS_ERR_NO_TASK if it has ended already. Any task may be watched */

/* ---- Shares (GS_CALL_SHARE, kernel/core/share.c) ----
 * A share is a block of memory two or more programs can all see (Paul's
 * choices, 6 Dec 2026). The program that makes it gives it to another
 * program by task id, then tells it the share's number (by letterbox);
 * that program opens it, and the same memory appears in its map. A
 * window's pictures go to the window server this way.
 *   - The maker pays: it counts against the maker's memory, and only the
 *     maker may give it. It can be given read-only (GS_SHARE_READ_ONLY).
 *   - A share lasts until everyone holding it (or given it) has dropped
 *     it or ended; then its memory goes back to the system.
 *   - Each program may hold up to GS_SHARE_HOLDS shares, made, given or
 *     open, with room for every program's, so the table never fills.
 *     A share may be held by up to 4 programs, the maker included.
 *   - Numbers aren't reused soon, so an old number won't reach a new share.
 *   - gs_free_memory refuses a share's address: drop it instead. */
#define GS_SHARE_MAKE      1         /* (bytes, struct gs_share_info *) -> share number; it's opened for you */
#define GS_SHARE_GIVE      2         /* (number, task id, flags): maker only; GS_ERR_EXISTS if already open there */
#define GS_SHARE_OPEN      3         /* (number, struct gs_share_info *): only if it was given to you */
#define GS_SHARE_DROP      4         /* (number): let go of it (and unmap it) */
#define GS_SHARE_READ_ONLY 1         /* GIVE: the other program can read it but not change it */
#define GS_SHARE_MAX       (64ull * 1024 * 1024)   /* bytes: a 4K window's picture is about 33 MB */
#define GS_SHARE_HOLDS     64

/* ---- The GPU (GS_CALL_GPU, kernel/core/gpu.c; docs/gpu-spec.md) ----
 * Any program may use the GPU, apps included (Paul, 7 Dec 2026: games).
 * The kernel never reads the command lists: Foundry, the library, writes
 * them in the card's own language (GS_GPU_INFO says which). It only
 * looks after pictures and passes the lists on.
 *   - A picture is made from a share the program holds, so its dots are
 *     in memory the program can draw into with Ink too. The share's
 *     memory stays until the picture is dropped, even if the share is.
 *   - A picture's number is the card's own name for it, for command
 *     lists. Another program's numbers don't work in your lists.
 *   - UPLOAD: "I drew this area with the CPU, let the GPU see it".
 *     DOWNLOAD: "copy what the GPU drew back into memory", and wait for
 *     it. On a card that reads memory directly (the Pi) both do little.
 *   - SHOW: the screen's owner (the window server) puts a picture it
 *     drew with the GPU on the screen, with no copy through memory.
 *   - Lending: if a program makes a picture of a share to draw into
 *     and from (GS_GPU_DRAW_INTO | GS_GPU_DRAW_FROM), and another
 *     program holding that share makes a picture of it (same offset and
 *     size, GS_GPU_DRAW_FROM only), it gets the same
 *     picture, not a copy. So a program draws its window with the GPU,
 *     and the window server stacks it with no copy through memory. The
 *     borrower can only draw from it: its UPLOAD and DOWNLOAD say
 *     GS_ERR_DENIED. Make the picture before the window's first SHOW.
 *   - Everything is let go when the program ends. */
#define GS_GPU_INFO        1         /* (struct gs_gpu_info *): anyone; GS_ERR_NOT_FOUND with no GPU */
#define GS_GPU_OPEN        2         /* (): make this program's context; again is fine */
#define GS_GPU_PICTURE     3         /* (struct gs_gpu_picture *) -> picture number */
#define GS_GPU_DROP        4         /* (picture) */
#define GS_GPU_UPLOAD      5         /* (picture, struct gs_rect *) */
#define GS_GPU_DOWNLOAD    6         /* (picture, struct gs_rect *): waits until it's in memory */
#define GS_GPU_SUBMIT      7         /* (list, bytes, GS_GPU_FINISH or 0) */
#define GS_GPU_FINISH      1         /* SUBMIT: return only once the GPU has finished the list */
#define GS_GPU_SHOW        8         /* (picture, struct gs_rect *): put the picture on the screen
                                        and show this area of it. Only the screen's owner, and
                                        only a picture the size of the screen. The screen goes
                                        back to its own memory at the next GS_SCREEN_SHOW, or
                                        when the picture is dropped. */

#define GS_GPU_NONE        0         /* gs_gpu_info.kind */
#define GS_GPU_VIRGL       1         /* QEMU's virtio-gpu in 3D: virgl command lists */
#define GS_GPU_V3D         2         /* the Pi's VideoCore (later) */

#define GS_GPU_BGRX        1         /* formats: 4 bytes a dot, a u32 reads 0xXXRRGGBB */
#define GS_GPU_BGRA        2         /* the same with see-through in the top byte */
#define GS_GPU_DEPTH       3         /* 3D (step 6): how far each dot is, 4 bytes a dot. Use:
                                        GS_GPU_DRAW_INTO only; no UPLOAD or DOWNLOAD. The
                                        share holds its room, but the GPU keeps the depths */
#define GS_GPU_DATA        4         /* 3D (step 6): plain data the GPU reads (corners of
                                        triangles, lists of corners). width is in 4-byte words
                                        (up to GS_GPU_DATA_MAX), height 1, row_bytes width * 4.
                                        Use: GS_GPU_DRAW_FROM only. UPLOAD and DOWNLOAD areas
                                        are in words too */

#define GS_GPU_DRAW_FROM   1         /* picture uses: the GPU reads it (a texture) */
#define GS_GPU_DRAW_INTO   2         /* the GPU draws into it */

#define GS_GPU_PICTURES    64        /* pictures one program may hold */
#define GS_GPU_LIST_MAX    (64u * 1024)   /* bytes in one command list */
#define GS_GPU_SIZE_MAX    8192      /* widest or tallest picture */
#define GS_GPU_DATA_MAX    (4u * 1024 * 1024)   /* words in one GS_GPU_DATA picture (16 MB) */

/* ---- The system log (GS_CALL_LOG, kernel/core/log.c; docs/system-log-spec.md) ----
 * The kernel keeps the last 64 KB of lines in memory: its own start-up
 * lines (everything kprintf prints, colour codes taken out), programs'
 * lines (GS_LOG_WRITE) and programs that crashed. Each line has a number
 * that only goes up, so a reader asks for the lines from a number on and
 * misses nothing (a jump in the numbers means the oldest were pushed out).
 * logkeeper copies them to System/Logs/System Log.
 *   - WRITE: any program. A program that isn't a system program has
 *     GS_LOG_APP set on its lines, so it can't pass as the system.
 *   - READ, CRASH: system programs, and admins with admin on (addo).
 *   - TAKE, TEST: system programs only. */
#define GS_LOG_WRITE      1          /* (text, length, GS_LOG_INFO or _WARNING): one line; longer
                                        than GS_LOG_TEXT_MAX is cut; newlines become spaces */
#define GS_LOG_READ       2          /* (buffer, size, from): whole struct gs_log_line records,
                                        numbers from `from` on -> bytes given (0: none yet) */
#define GS_LOG_CRASH      3          /* (buffer, size): the crash report waiting from the
                                        last time the kernel stopped (struct gsfs_crash_head,
                                        then its text) -> bytes given, 0 if none waits */
#define GS_LOG_TAKE       4          /* (): the report is saved, clear its mark on the disk */
#define GS_LOG_CRASH_TEST 5          /* (): stop the kernel on purpose, to test crash reports */
#define GS_LOG_STOPS      6          /* (buffer, size, from): the next report of a program that
                                        stopped, numbered `from` or after (struct gs_stop_report,
                                        then its text) -> bytes given, 0 if none. System only */
#define GS_LOG_STOPS_BELL 7          /* (bell 0-31, or -1 to stop): ring my bell when a program
                                        stops. System only */

#define GS_LOG_INFO       0          /* gs_log_line.kind */
#define GS_LOG_WARNING    1
#define GS_LOG_CRASHED    2          /* a program crashed (written by the kernel only) */

#define GS_LOG_KERNEL     0x01       /* gs_log_line.flags: from the kernel itself */
#define GS_LOG_APP        0x02       /* from a program that isn't a system program */

#define GS_LOG_TEXT_MAX   400
#define GS_LOG_RING       (64u * 1024)

struct gs_log_line {         /* records follow each other, each `size` bytes (a multiple of 8) */
    u16  size;
    u8   kind;               /* GS_LOG_INFO, _WARNING, _CRASHED */
    u8   flags;              /* GS_LOG_KERNEL, GS_LOG_APP */
    i32  task;               /* the task's id; 0 for the kernel */
    u64  number;             /* 1, 2, 3...: never reused this start-up */
    u64  ms;                 /* milliseconds since start-up */
    char from[24];           /* "kernel", or the task's name */
    char text[];             /* ends with a 0 */
};

/* ---- Programs that stop (GS_CALL_GIVE_UP; docs/system-log-spec.md, "Programs
 * that stop", Paul's choices 9 Dec 2026) ----
 * A program stops when it crashes (the kernel ends it), or when it gives
 * up with a reason of its own (GS_CALL_GIVE_UP, libgs gs_give_up): Tinker's stops
 * do. Either way the kernel logs a crash line and keeps a report: who, why,
 * where (registers and call chain) and the last lines of the log. It keeps
 * the newest GS_STOP_KEPT; logkeeper saves each as a Crash Log, and login
 * tells the person in a Stop alert when it was opened on the desktop. A
 * program that only ends with an error code (exit 1) hasn't stopped. */
#define GS_STOP_KEPT      4
#define GS_STOP_TEXT_MAX  (12u * 1024)

struct gs_stop_report {
    u64   number;            /* 1, 2, 3...: never reused this start-up */
    u64   time;              /* when, seconds since 1970 */
    u32   length;            /* bytes of text after this header */
    i32   task;
    gs_id uid;               /* who ran it */
    u8    desktop;           /* opened on the desktop */
    u8    crashed;           /* the kernel ended it (not GS_CALL_GIVE_UP) */
    u8    reserved[6];
    char  program[24];       /* the task's name */
    char  person[32];        /* who ran it, by name */
    char  reason[GS_LOG_TEXT_MAX];
};

/* ---- Power ---- */
#define GS_POWER_SHUTDOWN  1
#define GS_POWER_RESTART   2
#define GS_POWER_CHECK     3   /* GS_OK if this program may shut down or restart,
                                  else GS_ERR_DENIED: nothing happens */

/* ---- Errors ---- */
enum {
    GS_OK                =  0,
    GS_ERR_IO            = -1,
    GS_ERR_NOT_FOUND     = -2,
    GS_ERR_EXISTS        = -3,
    GS_ERR_NO_SPACE      = -4,
    GS_ERR_NOT_FOLDER    = -5,
    GS_ERR_BAD_NAME      = -6,
    GS_ERR_NOT_EMPTY     = -7,
    GS_ERR_LOCKED        = -8,
    GS_ERR_BAD_VOLUME    = -9,
    GS_ERR_TOO_SMALL     = -10,
    GS_ERR_FOLDER_FULL   = -11,
    GS_ERR_NO_GAP        = -12,
    GS_ERR_BAD_ADDRESS   = -20,
    GS_ERR_TOO_MANY      = -21,
    GS_ERR_NOT_PROGRAM   = -22,
    GS_ERR_BAD_FILE      = -23,
    GS_ERR_NO_MEMORY     = -24,
    GS_ERR_NO_TASK       = -25,
    GS_ERR_BAD_CALL      = -26,
    GS_ERR_IS_FOLDER     = -27,
    GS_ERR_TOO_BIG       = -28,
    GS_ERR_DENIED        = -29,
    GS_ERR_NO_KEY        = -30,   /* READ_KEY: no key came in time */
    GS_ERR_QUIT          = -31,   /* READ_KEY: the system asks this program to quit */
    GS_ERR_NOT_LISTENING = -32,   /* QUIT: the program doesn't answer quit requests */
    GS_ERR_BUSY          = -33,   /* another program has claimed the file */
    GS_ERR_NO_MESSAGE    = -34,   /* LETTERBOX: nothing came in time */
    GS_ERR_BOX_FULL      = -35,   /* LETTERBOX: the letterbox is full */
    GS_ERR_BAD_FORMAT    = -36,   /* SOUND: the sound card can't play that kind of sound */
    GS_ERR_LINK_LOOP     = -37,   /* JumpLinks lead round in a circle, or 32 in a row */
};

/* ---- Structures ---- */

struct gs_file_info {
    char name[256];
    char type[8];
    u32  flags;
    u16  permissions;
    u16  reserved;
    gs_id owner;
    gs_id group;
    u64  size;               /* data fork */
    u64  resource_size;
    u64  created;            /* seconds since 1970 */
    u64  modified;
    u64  pieces;             /* files: how many runs of blocks it's in */
    u64  items;              /* folders: how many items */
    u64  blocks;             /* folders: blocks it uses */
    u8   id[16];             /* the file's own id, a UUID (version 7): kept on
                                renaming and moving, new for a copy */
};

struct gs_task_info {
    int  id;
    gs_id uid;               /* who it runs as (the person who started it) */
    u32  who;                /* GS_WHO_...: about uid */
    char name[24];
    char state[12];          /* "Active", "Background", "Waiting" */
    u64  ticks;              /* CPU used, in heartbeats */
    int  is_program;         /* 1 = a program, 0 = part of the system */
    int  console;            /* which console it uses (0 = the system's) */
    u8   app[16];            /* which app it is: its APP folder's id, or a plain
                                program's own; all 0 for the system's tasks */
    gs_id runs_as;           /* who it acts as: uid, or a "run as owner"
                                program's owner */
    u64  memory;             /* resident bytes: code, data, stack, its blocks
                                (0 for the system's tasks) */
    u64  gpu_us;             /* time the GPU has spent on its work, in us */
    int  starter;            /* the task that started it with
                                GS_SPAWN_KEEP_OUTPUT, or 0: that task may also
                                show its windows inside its own (the Workshop) */
};

struct gs_identity {         /* for GS_CALL_SPAWN_AS */
    gs_id uid;
    gs_id group;
    u32  colour;             /* 0 to 5: green, yellow, orange, red, purple, blue */
    char name[32];
    char home[256];
    u32  console;            /* the console it uses */
    u32  flags;              /* GS_IDENTITY_... */
};
#define GS_IDENTITY_ADMIN   0x01       /* start with admin on (addo); login never sets it */

struct gs_user_info {
    gs_id uid;               /* who the program is acting as */
    gs_id group;
    gs_id real_uid;          /* who started it */
    u32  who;                /* GS_WHO_...: about uid and group */
    u32  colour;
    char name[32];
    char home[256];
    u32  real_who;           /* GS_WHO_ADMIN: started with admin on (addo), even
                                if it now runs as its owner (run as owner) */
    int  task;               /* this program's own task id */
};

struct gs_system_info {
    u64  memory_total;       /* bytes */
    u64  memory_free;
    u64  ticks;              /* heartbeats since start-up (100 a second) */
    u64  idle_ticks;         /* of those, how many the CPU was idle */
    u32  task_count;
};

struct gs_swap_info {
    u64 total_bytes;         /* zero when swap is disabled */
    u64 used_bytes;          /* slots reserved, including I/O in flight */
};

struct gs_screen_info {      /* for GS_SCREEN_OPEN */
    u64  pixels;             /* the program's address of the top-left dot */
    u32  width, height;      /* in dots */
    u32  row_bytes;          /* from the start of one row to the next */
    u32  scale;              /* dots per point: what the machine says (2 on a Mac), else 2 from 2560 by 1440 up */
};

struct gs_share_info {       /* for GS_SHARE_MAKE and GS_SHARE_OPEN */
    i32  number;
    u32  writable;           /* 1 if you may change it */
    u64  address;            /* where it is in your memory */
    u64  bytes;              /* whole pages */
};

struct gs_gpu_info {         /* for GS_GPU_INFO */
    u32  kind;               /* GS_GPU_... */
    u32  max_size;           /* widest or tallest picture */
    u64  busy_us;            /* microseconds the GPU has spent on programs' work since start-up */
};

struct gs_gpu_picture {      /* for GS_GPU_PICTURE */
    i32  share;              /* a share you hold; its memory holds the dots */
    u32  offset;             /* bytes from the share's start to the top-left dot */
    u32  width, height;      /* in dots */
    u32  row_bytes;          /* from one row to the next: at least width * 4 */
    u32  format;             /* GS_GPU_BGRX or GS_GPU_BGRA */
    u32  use;                /* GS_GPU_DRAW_FROM and/or GS_GPU_DRAW_INTO */
};

struct gs_pointer {          /* for GS_SCREEN_POINTER */
    const u32 *pixels;       /* GS_POINTER_SIZE * GS_POINTER_SIZE dots, 0xAARRGGBB, straight (not premultiplied) */
    u32  hot_x, hot_y;       /* the dot that points */
};

struct gs_input_info {       /* for GS_INPUT_OPEN */
    u32  devices;            /* GS_INPUT_HAS_... */
    u32  lost;               /* events lost since start-up because the queue was full */
};

struct gs_input_event {      /* for GS_INPUT_COLLECT */
    u16  kind;               /* GS_INPUT_... */
    u16  code;
    i32  x, y;
    u32  ms;                 /* when it came, in ms since start-up */
};

struct gs_net_info {         /* for GS_NET_OPEN and GS_NET_INFO */
    u8   mac[6];             /* the card's own Ethernet address */
    u16  mtu;                /* the most data a frame carries: 1500 */
    u32  owner;              /* the task with the card open, 0 if none */
    u64  frames_in, frames_out;
    u64  bytes_in, bytes_out;
    u64  dropped;            /* frames lost: nobody listening, or the queue full */
};

struct gs_post {             /* for GS_BOX_POST */
    const char *to;          /* the letterbox's name */
    const void *data;
    u32  length;             /* up to GS_MESSAGE_MAX */
};

struct gs_message {          /* filled in by GS_BOX_COLLECT */
    int  from_task;          /* stamped by the kernel */
    u32  from_who;           /* GS_WHO_...: about the sender */
    u32  length;
    u32  reserved;
    gs_id from_user;         /* the person the sender acts as */
    u8   data[GS_MESSAGE_MAX];
};

struct gs_sound {             /* for GS_SOUND_PLAY */
    const void *samples;     /* 16-bit, signed, little-endian, channels interleaved */
    u32  bytes;
    u32  rate;               /* samples a second, e.g. 48000 */
    u32  channels;           /* 1 or 2 */
    u32  flags;              /* GS_SOUND_MORE, or 0 */
};

struct gs_rect {
    u32  x, y, width, height;
};

struct gs_volume_info {
    char name[256];
    u64  total_bytes;
    u64  free_bytes;
    struct gs_builtin_ids builtin;   /* this disk's system and built-in group ids */
};


#endif
