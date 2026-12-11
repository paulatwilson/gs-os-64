/* login: who's using GS/OS 64?
 *
 * Runs as the system. If there are no accounts yet, it runs first-time
 * setup to create the first admin. Then it asks for a user name and
 * password (the user name is typed, never listed, so a future network
 * login gives nothing away). Once someone logs in, it starts, as them:
 *   - the task menu (Ctrl-T)
 *   - anything in their Home/Startup folder (like macOS LaunchAgents)
 *   - their shell
 *   - their first shell, on its own console
 * They can open more shells (newshell, Ctrl-E, the task menu); login
 * starts each one on a new console. `exit` closes one shell; when the
 * last closes, or one of them logs out, everything they started is
 * stopped. The task menu and start-up items use the system console.
 *
 * The login screen (Phase 4, stage 4): with a screen, login also starts
 * System/loginwindow, which draws the people as round icons and asks for
 * a password. It never checks passwords itself: it posts them here
 * (loginwindow.h), so serial and the screen share one check. Login waits
 * on serial keys and its letterbox at once (bells), and whichever is
 * used first wins; the session then shows on both (GS/Term on the
 * screen, whatever the person's mode, until the desktop exists). */

#include "gs.h"
#include "systemlog.h"
#include "accounts.h"
#include "settings.h"
#include "timezone.h"
#include "loginwindow.h"

static bool safe_mode;                /* no login screen, no session on the screen (desktop-spec, "Safe mode") */
#include "windowserver.h"
#include "gsterm.h"

/* Bells: login sleeps until a key comes on serial or a letter comes. */
#define BELL_KEY 0
#define BELL_BOX 1
#define BELL_STOPS 2          /* a program stopped (gs_log_stops_bell) */

static struct account accounts[MAX_ACCOUNTS];

static void rainbow(void)
{
    print("\n  \x1b[48;5;70m  \x1b[48;5;214m  \x1b[48;5;208m  "
          "\x1b[48;5;160m  \x1b[48;5;91m  \x1b[48;5;38m  " C_RESET);
}

/* The system badge (design-notes.md): a 3.5" disk with a rainbow label
 * and a round bite out of the top-right corner, cutting into the shutter.
 * One letter per dot; each character on screen is two dots, one above
 * the other (the top in the ▀'s own colour, the bottom behind it), so
 * the dots come out square. The label is white under the rainbow, with
 * GS/OS 64 written on it (Paul's choice, 5 Dec 2026); its greys match
 * the startup screen's disk. */
#define BADGE_COLS 16
#define BADGE_ROWS 16
#define BADGE_NAME "GS/OS 64"         /* written on the label's L dots */
static const char *const badge_dots[BADGE_ROWS] = {
    "DDDDSSSSSS......",
    "DDDDSSSHHSS.....",
    "DDDDSSSHHSS.....",
    "DDDDSSSHHSSD....",
    "DDDDSSSSSSSDDD..",
    "DDDDDDDDDDDDDDDD",
    "DDGGGGGGGGGGGGDD",
    "DDYYYYYYYYYYYYDD",
    "DDOOOOOOOOOOOODD",
    "DDRRRRRRRRRRRRDD",
    "DDPPPPPPPPPPPPDD",
    "DDBBBBBBBBBBBBDD",
    "DDLLLLLLLLLLLLDD",
    "DDLLLLLLLLLLLLDD",
    "DDDDDDDDDDDDDDDD",
    "DDDDDDDDDDDDDDDD",
};

/* A dot's colour on the 256-colour palette, or -1 for none. */
static int badge_colour(char dot)
{
    switch (dot) {
    case 'D': return 237;   /* the disk: #3A3A46 on the startup screen */
    case 'S': return 247;   /* the shutter: #9AA0A8 */
    case 'H': return 237;   /* the hole in it shows the disk */
    case 'L': return 254;   /* the label, under the rainbow */
    case 'G': return 70;    /* the rainbow, as in C_GREEN and the rest */
    case 'Y': return 214;
    case 'O': return 208;
    case 'R': return 160;
    case 'P': return 91;
    case 'B': return 38;
    default:  return -1;
    }
}

/* The badge, with GS/OS 64 on its label. */
static void badge(void)
{
    char line[BADGE_COLS * 32 + 16];
    print("\n");
    for (int r = 0; r < BADGE_ROWS; r += 2) {
        usize n = 0;
        n += snprintf(line + n, sizeof(line) - n, "  ");
        /* The label's row: where both dots are label, the name, centred. */
        int first = -1, width = 0;
        for (int c = 0; c < BADGE_COLS; c++)
            if (badge_dots[r][c] == 'L' && badge_dots[r + 1][c] == 'L') {
                if (first < 0)
                    first = c;
                width++;
            }
        int name_at = first + (width - (int)strlen(BADGE_NAME)) / 2;
        for (int c = 0; c < BADGE_COLS; c++) {
            if (first >= 0 && c >= first && c < first + width) {
                int i = c - name_at;
                char letter = i >= 0 && i < (int)strlen(BADGE_NAME) ? BADGE_NAME[i] : ' ';
                n += snprintf(line + n, sizeof(line) - n, "\x1b[38;5;236;48;5;%dm%c",
                              badge_colour('L'), letter);
                continue;
            }
            int top = badge_colour(badge_dots[r][c]);
            int bottom = badge_colour(badge_dots[r + 1][c]);
            if (top < 0 && bottom < 0)
                n += snprintf(line + n, sizeof(line) - n, C_RESET " ");
            else if (top < 0)
                n += snprintf(line + n, sizeof(line) - n, C_RESET "\x1b[38;5;%dm\xe2\x96\x84", bottom);  /* ▄ */
            else if (bottom < 0)
                n += snprintf(line + n, sizeof(line) - n, C_RESET "\x1b[38;5;%dm\xe2\x96\x80", top);     /* ▀ */
            else
                n += snprintf(line + n, sizeof(line) - n, "\x1b[38;5;%d;48;5;%dm\xe2\x96\x80", top, bottom);
        }
        snprintf(line + n, sizeof(line) - n, C_RESET "\n");
        print(line);
    }
}

static int ask(const char *label, char *buf, int max, bool hidden)
{
    printf(C_YELLOW "  %s" C_RESET, label);
    return gs_read_line(buf, max, hidden);
}

static void print_date(u64 secs)
{
    static const char *days[7] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
    static const char *months[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                       "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    struct gs_local_time l;                 /* the computer's time zone */
    gs_local_time(secs, &l);
    printf("%s %d %s %d, %02d:%02d", days[l.weekday], l.when.day, months[l.when.month - 1],
           l.when.year, l.when.hour, l.when.minute);
}

/* ---- First-time setup ----
 * On the screen (the login screen's setup assistant, Paul's choice, 7 Dec
 * 2026) or as text questions on serial. Either way the answers come here,
 * to apply_setup, so login stays the only program that writes accounts. */

struct setup_answers {
    struct account a;              /* name, colour and mode filled in */
    char password[64];
    char picture[GS_PICTURE_NAME_MAX];   /* "" for one at random */
    char keyboard[64];             /* "" to leave it */
    char computer[GS_COMPUTER_NAME_MAX];
    char drive[GS_DRIVE_NAME_MAX]; /* "" to keep drive 0's name */
};

static void forget_answers(struct setup_answers *s)
{
    memset(s, 0, sizeof(*s));
}

/* Runs a system program and waits for it. */
static void run_and_wait(const char *in_system, int argc, char **argv)
{
    char path[400];
    struct gs_volume_info v;
    gs_volume(&v);
    snprintf(path, sizeof(path), "/%s/System/%s", v.name, in_system);
    int id = gs_spawn(path, argc, argv);
    if (id >= 0)
        gs_wait(id);
}

/* Checks and saves the answers: drive 0's name, the computer's settings,
 * then the first admin and their home. GS_OK, or an error with the reason
 * for people in why. Passwords are wiped by the caller. */
static int apply_setup(struct setup_answers *s, char *why, usize why_size)
{
    struct account *a = &s->a;
    why[0] = '\0';
    if (!account_name_ok(a->name) || account_name_reserved(a->name)) {
        snprintf(why, why_size, "That name can't be used.");
        return GS_ERR_BAD_NAME;
    }
    if (strlen(s->password) < 4) {
        snprintf(why, why_size, "The password needs at least 4 characters.");
        return GS_ERR_BAD_NAME;
    }
    if (!gs_computer_name_ok(s->computer)) {
        snprintf(why, why_size, "That computer name can't be used.");
        return GS_ERR_BAD_NAME;
    }
    if (s->drive[0] && !gs_drive_name_ok(s->drive)) {
        snprintf(why, why_size, "That drive name can't be used.");
        return GS_ERR_BAD_NAME;
    }
    if (strcmp(a->mode, "desktop") != 0)
        strlcpy(a->mode, "cli", sizeof(a->mode));
    a->colour %= 6;

    /* Drive 0 first, so every path after this uses its new name. */
    struct gs_volume_info v;
    int err = gs_volume(&v);
    bool renamed = false;
    if (!err && s->drive[0] && strcmp(s->drive, v.name) != 0) {
        char root[300];
        snprintf(root, sizeof(root), "/%s", v.name);
        err = gs_rename_in_folder(root, s->drive);
        if (err) {
            snprintf(why, why_size, "The drive couldn't be renamed: %s.", gs_error_text(err));
            return err;
        }
        renamed = true;
    }

    /* The computer's own settings (System/Settings/System Settings.ini). */
    gs_settings *sys = gs_settings_open_system();
    if (!sys)
        return GS_ERR_NO_MEMORY;
    gs_settings_set_text(sys, GS_SET_COMPUTER_NAME, s->computer);
    if (s->keyboard[0] && !strchr(s->keyboard, '/'))
        gs_settings_set_text(sys, GS_SET_KEYBOARD, s->keyboard);
    err = gs_settings_save(sys);
    gs_settings_close(sys);
    if (err) {
        snprintf(why, why_size, "The computer's settings couldn't be saved: %s.", gs_error_text(err));
        return err;
    }
    if (s->keyboard[0]) {                  /* the window server reads it again */
        struct ws_keyboard k;
        memset(&k, 0, sizeof(k));
        k.kind = WINDOWSERVER_KEYBOARD;
        gs_box_post(WINDOWSERVER_BOX, &k, sizeof(k));
    }

    /* The first admin. */
    gs_new_id(&a->uid);
    a->group = *builtin_id(GS_ID_ADMIN_GROUP);
    account_set_password(a, s->password);
    err = accounts_save(a, 1);
    if (!err)
        err = account_make_home(a);
    if (err) {
        snprintf(why, why_size, "The account couldn't be saved: %s.", gs_error_text(err));
        return err;
    }
    /* Their picture: the one they chose, or one at random. None is fine. */
    if (!s->picture[0] || account_set_picture(a, s->picture) != GS_OK)
        account_give_picture(a, a, 1);

    /* The name lists hold full paths: after a rename, rebuild them. */
    if (renamed) {
        char *args[2] = { "nameupdate", "-full" };
        run_and_wait("nameupdate", 2, args);
    }
    return GS_OK;
}

static void ask_password(char *out, int max)
{
    char again[64];
    for (;;) {
        if (ask("Password: ", out, max, true) < 0)
            continue;
        if (strlen(out) < 4) {
            printf(C_RED "  Please use at least 4 characters." C_RESET "\n");
            continue;
        }
        ask("Type it again: ", again, sizeof(again), true);
        if (strcmp(out, again) == 0)
            return;
        printf(C_RED "  Those didn't match. Let's try again." C_RESET "\n");
    }
}

/* A name typed at a question: Return keeps the suggestion. */
static void ask_name(const char *label, char *out, usize size, const char *suggested,
                     bool (*ok)(const char *))
{
    char line[128], prompt[160];
    snprintf(prompt, sizeof(prompt), "%s (Return for %s): ", label, suggested);
    for (;;) {
        if (ask(prompt, line, sizeof(line), false) <= 0)
            strlcpy(line, suggested, sizeof(line));
        if (ok(line) && strlen(line) < size) {
            strlcpy(out, line, size);
            return;
        }
        printf(C_RED "  No / or control characters, and no spaces at either end, please." C_RESET "\n");
    }
}

/* The same questions as text, on serial. */
static void setup(void)
{
    struct setup_answers s;
    char line[64];
    memset(&s, 0, sizeof(s));
    struct account *a = &s.a;

    rainbow();
    printf("  " C_WHITE "Welcome to GS/OS 64" C_RESET "\n\n");
    printf("  Let's create the first account. This person is an admin:\n");
    printf("  they can do everything, including adding other users.\n\n");

    for (;;) {
        if (ask("User name: ", a->name, sizeof(a->name), false) < 0)
            continue;
        if (account_name_ok(a->name) && !account_name_reserved(a->name))
            break;
        if (account_name_reserved(a->name))
            printf(C_RED "  %s can't be a user name: typing it at the login prompt shuts down." C_RESET "\n", a->name);
        else
            printf(C_RED "  Use letters, numbers, - _ or . only, up to 31 of them." C_RESET "\n");
    }

    ask_password(s.password, sizeof(s.password));

    printf("\n  Pick a colour. It's used for your prompt and welcome.\n  ");
    for (int i = 0; i < 6; i++)
        printf("%s%d %s" C_RESET "   ", gs_colours[i], i + 1, gs_colour_names[i]);
    printf("\n");
    a->colour = 5;
    if (ask("Colour (1 to 6, Return for Blue): ", line, sizeof(line), false) > 0 &&
        line[0] >= '1' && line[0] <= '6')
        a->colour = (u32)(line[0] - '1');

    printf("\n  Start in:  1 CLI   2 Desktop\n");
    strlcpy(a->mode, "cli", sizeof(a->mode));
    if (ask("Mode (1 or 2, Return for CLI): ", line, sizeof(line), false) > 0 && line[0] == '2')
        strlcpy(a->mode, "desktop", sizeof(a->mode));

    printf("\n  Name this computer, and drive 0, the drive it starts from.\n");
    char suggested[GS_COMPUTER_NAME_MAX];
    snprintf(suggested, sizeof(suggested), "%s's Computer", a->name);
    if (suggested[0] >= 'a' && suggested[0] <= 'z')
        suggested[0] = (char)(suggested[0] - 'a' + 'A');
    if (!gs_computer_name_ok(suggested))
        strlcpy(suggested, "My Computer", sizeof(suggested));
    ask_name("Computer name", s.computer, sizeof(s.computer), suggested, gs_computer_name_ok);
    struct gs_volume_info v;
    gs_volume(&v);
    ask_name("Drive name", s.drive, sizeof(s.drive), v.name, gs_drive_name_ok);

    char why[120];
    int err = apply_setup(&s, why, sizeof(why));
    int colour = (int)a->colour;
    char name[ACCOUNT_NAME_MAX];
    strlcpy(name, a->name, sizeof(name));
    forget_answers(&s);
    if (err) {
        printf(C_RED "  Setup didn't finish. %s" C_RESET "\n", why);
        gs_sleep(2000);
        return;
    }
    printf("\n  " C_GREEN "All set." C_RESET " Log in as %s%s" C_RESET ".\n", gs_colours[colour], name);
}

/* ---- A session ---- */

/* Their colour and start mode, from their own System Settings
 * (settings.h). Accounts made before those moved to Home/Settings kept
 * them in System/Accounts: they're copied over once, into a file the
 * person owns, so System Settings shows what login uses. */
static int personal_settings(const struct account *a, const char *home, char *mode, usize max)
{
    char folder[600], file[64], path[700];
    path_join(folder, sizeof(folder), home, "Settings");
    snprintf(file, sizeof(file), "%s.ini", GS_SYSTEM_SETTINGS);
    path_join(path, sizeof(path), folder, file);

    gs_settings *s = gs_settings_open_file(path);
    char text[16];
    bool had_colour = gs_settings_text(s, GS_SET_COLOUR, text, sizeof(text), NULL);
    bool had_mode = gs_settings_text(s, GS_SET_START_IN, mode, max,
                                     strcmp(a->mode, "desktop") == 0 ? "desktop" : "cli");
    int colour = gs_settings_colour(s, GS_SET_COLOUR, (int)(a->colour % 6));
    if (s && (!had_colour || !had_mode)) {
        struct gs_file_info info;
        bool is_new = gs_info(path, &info) == GS_ERR_NOT_FOUND;
        if (!had_colour)
            gs_settings_set_colour(s, GS_SET_COLOUR, colour);
        if (!had_mode)
            gs_settings_set_text(s, GS_SET_START_IN, mode);
        if (gs_settings_save(s) == GS_OK && is_new)
            gs_set_owner(path, &a->uid, &a->group);    /* theirs, not the system's */
    }
    gs_settings_close(s);
    return colour;
}

static void start_as(const char *path, const char *name, const struct gs_identity *who)
{
    char *args[1] = { (char *)name };
    int id = gs_spawn_as(path, 1, args, who);
    if (id < 0)
        printf(C_RED "  Couldn't start %s: %s" C_RESET "\n", name, gs_error_text(id));
}

/* Stop everything a user left running. */
static void stop_all(const gs_id *uid)
{
    for (int tries = 0; tries < 50; tries++) {
        struct gs_task_info list[32];
        int n = gs_tasks(list, 32), left = 0;
        for (int i = 0; i < n; i++) {
            if (list[i].is_program && gs_id_same(&list[i].uid, uid) && strcmp(list[i].state, "Done") != 0) {
                gs_stop(list[i].id);
                left++;
            }
        }
        if (!left)
            return;
        gs_sleep(100);
    }
}

/* GS/Term ends by itself once the shells have closed; if it hasn't
 * after a second, it's stopped. */
static void end_term(int id)
{
    for (int tries = 0; tries < 20; tries++) {
        struct gs_task_info list[32];
        int n = gs_tasks(list, 32);
        bool alive = false;
        for (int i = 0; i < n; i++)
            if (list[i].id == id && strcmp(list[i].state, "Done") != 0)
                alive = true;
        if (!alive)
            break;
        gs_sleep(50);
        if (tries == 19)
            gs_stop(id);
    }
    gs_wait(id);
}

/* Task ids of the shells, by console; -1 = none. */
static int shells[GS_CONSOLES];
/* On the desktop, the shells with a GS/Term window, and those GS/Term
 * has been handed. */
static bool windows[GS_CONSOLES], handed[GS_CONSOLES];
/* The person's one GS/Term (desktop-spec, "Stage 8", question 107), and
 * its app letterbox; -1 = not running. */
static int gsterm = -1;
static char gsterm_box[GS_BOX_NAME];
static u64 gsterm_started;
static int gsterm_failures;
static bool gsterm_cli;               /* CLI mode: full-screen windows, today's look (gsterm --cli) */
static bool serial_loud_again;

static bool running(int id, const struct gs_task_info *list, int n)
{
    for (int i = 0; i < n; i++)
        if (list[i].id == id && strcmp(list[i].state, "Done") != 0)
            return true;
    return false;
}

/* Hands GS/Term the shells with windows it hasn't been given. If it isn't
 * running (none yet, or it ended with shells open), it's started with all
 * of them, as the person, with no console of its own (question 89);
 * otherwise each is handed over as `open` hands an app a file (`--shell=N`,
 * gsterm.h, question 116), tried again next time if its letterbox isn't
 * open yet. */
static void hand_windows(const char *root, struct gs_identity *who)
{
    struct gs_task_info list[32];
    int n = gs_tasks(list, 32);
    if (gsterm >= 0 && !running(gsterm, list, n)) {
        gs_wait(gsterm);
        gsterm = -1;
        /* Ended at once, three times running: it can't, so stop trying. */
        gsterm_failures = gs_uptime() - gsterm_started < 3000 ? gsterm_failures + 1 : 0;
        for (int c = 1; c < GS_CONSOLES; c++)
            handed[c] = false;
    }
    bool wanted = false;
    for (int c = 1; c < GS_CONSOLES; c++)
        wanted |= windows[c] && !handed[c];
    if (!wanted || gsterm_failures >= 3)
        return;
    if (gsterm < 0) {
        char path[400], words[GS_CONSOLES][16];
        char *args[GS_CONSOLES + 2] = { "gsterm", gsterm_cli ? "--cli" : "--window" };
        int count = 2;
        for (int c = 1; c < GS_CONSOLES; c++)
            if (windows[c]) {
                snprintf(words[c], sizeof(words[c]), GSTERM_SHELL "%d", c);
                args[count++] = words[c];
            }
        path_join(path, sizeof(path), root, "System/gsterm");
        who->console = GS_CONSOLE_DESKTOP;
        gsterm = gs_spawn_as(path, count, args, who);
        who->console = 0;
        if (gsterm < 0) {
            printf(C_RED "  Couldn't start GS/Term: %s" C_RESET "\n", gs_error_text(gsterm));
            gsterm_failures++;
            return;
        }
        gsterm_started = gs_uptime();
        gsterm_box[0] = '\0';
        for (int c = 1; c < GS_CONSOLES; c++)
            handed[c] = windows[c];
        return;
    }
    if (!gsterm_box[0])
        for (int i = 0; i < n; i++)
            if (list[i].id == gsterm)
                gs_app_box_name_for(gsterm_box, &who->uid, list[i].app);
    for (int c = 1; c < GS_CONSOLES && gsterm_box[0]; c++) {
        if (!windows[c] || handed[c])
            continue;
        char word[16];
        snprintf(word, sizeof(word), GSTERM_SHELL "%d", c);
        char *args[] = { "gsterm", word, NULL };
        handed[c] = gs_hand_over(gsterm_box, 2, args) == GS_OK;
    }
}

/* GS/Term in a window for console `c` (desktop-spec, piece 4 step 7). */
static void open_window(int c, const char *root, struct gs_identity *who)
{
    windows[c] = true;
    handed[c] = false;
    hand_windows(root, who);
}

/* Starts a shell on console `c`. */
/* since: the first shell gets your last login time, as "-since TIME", so
 * it can say which name clashes are new (NULL for the others). */
static char run_in_term[248];         /* a text app to open in a new GS/Term window */

static bool open_shell(struct gs_identity *who, int c, const char *root, const char *since)
{
    char path[400];
    path_join(path, sizeof(path), root, "System/shell");
    char *args[3] = { "shell", "-since", (char *)since };
    if (run_in_term[0]) {                /* shell -run APP (LOGIN_RUN_IN_TERM) */
        args[1] = "-run";
        args[2] = run_in_term;
    }
    who->console = (u32)c;
    int id = gs_spawn_as(path, since || run_in_term[0] ? 3 : 1, args, who);
    who->console = 0;
    if (id < 0) {
        printf(C_RED "  Couldn't start a shell: %s" C_RESET "\n", gs_error_text(id));
        return false;
    }
    shells[c] = id;
    return true;
}

static int box = -1;                  /* our letterbox, "login" */
static int power_after;               /* GS_POWER_... chosen from the desktop's badge menu, 0 if none */
static const char *switch_to;         /* "desktop" or "cli": the session starts again in that mode */
static char reopen_file[600];         /* the person's Home/Settings/Reopen.ini, "" outside a session */

/* Tell the window server a desktop session starts (d) or ends (NULL). */
static void tell_desktop(const struct account *a, const char *home, bool cli)
{
    struct ws_desktop d;
    memset(&d, 0, sizeof(d));
    d.kind = a ? WINDOWSERVER_DESKTOP : WINDOWSERVER_DESKTOP_END;
    if (a) {
        d.uid = a->uid;
        d.group = a->group;
        strlcpy(d.name, a->name, sizeof(d.name));
        strlcpy(d.home, home, sizeof(d.home));
        d.cli = cli;
    }
    gs_box_post(WINDOWSERVER_BOX, &d, sizeof(d));
}

/* ---- Reopening what was open (desktop-spec, "Reopening windows") ----
 * The Toolbox keeps each desktop program's windows in the person's
 * Reopen.ini as they change ("Program <tag> = how it was started", then
 * "Program <tag> file <n> = a file or folder"), and login keeps the
 * number of GS/Term windows there ("GS Term windows = 2"). At logout or
 * shutdown only the clean-up is done (clean_reopen). At a desktop login the list is read, a
 * fresh one is started, and everything in it is opened again: Scout's
 * folders go to the Scout login starts. */
#define REOPEN_PROGRAMS 16
#define REOPEN_FILES    32
#define TERM_WINDOWS    "GS Term windows"

struct reopen {
    char *program;
    char *files[REOPEN_FILES];
    int count;
};

static char *copy_of(const char *s)
{
    usize n = strlen(s) + 1;
    char *c = malloc(n);
    if (c)
        memcpy(c, s, n);
    return c;
}

static bool is_scout(const char *program, const char *scout)
{
    if (strcmp(program, scout) == 0)
        return true;
    const char *name = path_name(program);
    const char *want = "scout";
    for (; *name && *want; name++, want++)
        if ((*name | 0x20) != *want)
            return false;
    return !*name && !*want;
}

/* Reads the list: the programs (Scout's folders gathered into `scout_args`)
 * and the number of GS/Term windows. */
static int read_reopen(struct reopen *list, const char *scout, struct reopen *scout_args,
                       int *terms)
{
    int n = 0;
    *terms = 0;
    gs_settings *s = gs_settings_open_file(reopen_file);
    if (!s)
        return 0;
    i64 t = gs_settings_number(s, TERM_WINDOWS, 0);
    *terms = t < 0 ? 0 : t > GS_CONSOLES - 1 ? GS_CONSOLES - 1 : (int)t;
    char name[GS_SETTINGS_MAX_NAME + 1];
    static char value[GS_SETTINGS_MAX_VALUE + 1];
    for (int i = 0; gs_settings_name_at(s, i, name, sizeof(name)); i++) {
        if (strncmp(name, "Program ", 8) != 0 || strchr(name + 8, ' '))
            continue;                 /* not a program line ("... file 1") */
        if (!gs_settings_text(s, name, value, sizeof(value), NULL) || !value[0])
            continue;
        struct reopen *r = is_scout(value, scout) ? scout_args : n < REOPEN_PROGRAMS ? &list[n] : NULL;
        if (!r)
            continue;
        if (r != scout_args && !(r->program = copy_of(value)))
            continue;
        for (int f = 0; r->count < REOPEN_FILES; f++) {
            char key[GS_SETTINGS_MAX_NAME + 16];
            snprintf(key, sizeof(key), "%s file %d", name, f + 1);
            if (!gs_settings_text(s, key, value, sizeof(value), NULL))
                break;
            char *c = copy_of(value);
            if (c)
                r->files[r->count++] = c;
        }
        if (r != scout_args)
            n++;
    }
    gs_settings_close(s);
    return n;
}

/* A fresh, empty list, the person's own (login is the system, and the
 * person's programs must be able to write it). */
static void fresh_reopen(const struct account *a)
{
    gs_delete(reopen_file);
    if (gs_create(reopen_file, "INI") == GS_OK) {
        gs_set_owner(reopen_file, &a->uid, &a->group);
        gs_set_access(reopen_file, GS_ACCESS(GS_PERM_READ | GS_PERM_UPDATE | GS_PERM_DELETE, 0, 0));
    }
}

/* `open PROGRAM ARGS...` as the person, as Scout and the shell would. */
static void open_as(const struct gs_identity *who, const char *open_path, const char *program,
                    const char *first, struct reopen *r)
{
    char *args[REOPEN_FILES + 4];
    int argc = 0;
    args[argc++] = "open";
    args[argc++] = (char *)program;
    if (first)
        args[argc++] = (char *)first;
    for (int f = 0; f < r->count; f++)
        args[argc++] = r->files[f];
    args[argc] = NULL;
    int id = gs_spawn_as(open_path, argc, args, who);
    if (id < 0 || gs_wait(id) != 0) {     /* open returns at once; the program runs on */
        if (first) {                      /* Scout */
            gs_serial_loud();
            printf(C_RED "  Couldn't start Scout. Use open scout from the shell to try again."
                   C_RESET "\n");
        }
    }
}

static void free_reopen(struct reopen *r)
{
    free(r->program);
    for (int f = 0; f < r->count; f++)
        free(r->files[f]);
    memset(r, 0, sizeof(*r));
}

/* Keeps the number of GS/Term windows in the list, when it changes. */
static void note_terms(int count)
{
    static int noted = -1;
    if (!reopen_file[0] || count == noted)
        return;
    gs_settings *s = gs_settings_open_file(reopen_file);
    if (!s)
        return;
    gs_settings_set_number(s, TERM_WINDOWS, count);
    if (gs_settings_save(s) == GS_OK)
        noted = count;
    gs_settings_close(s);
}

/* Before the session ends (log out, restart, shut down), the list keeps
 * only programs still running. Each program's lines say its task id
 * ("Program <tag> task = 42"); a program with no id (built before the
 * ids), or whose task isn't running any more (stopped from outside, or
 * crashed), is taken out, so it isn't opened again. Done before the
 * programs are asked to quit: after that, none is running. A pulled
 * plug skips this, so everything that was open still comes back. */
#define REOPEN_TASKS 64

static bool task_running(int id, const struct gs_task_info *list, int n)
{
    for (int i = 0; i < n; i++)
        if (list[i].id == id && strcmp(list[i].state, "Done") != 0)
            return true;
    return false;
}

static void clean_reopen(void)
{
    if (!reopen_file[0])
        return;
    struct gs_task_info *list = malloc(REOPEN_TASKS * sizeof(*list));
    if (!list)
        return;
    int n = gs_tasks(list, REOPEN_TASKS);
    gs_settings *s = n > 0 ? gs_settings_open_file(reopen_file) : NULL;
    if (!s) {
        free(list);
        return;
    }
    char name[GS_SETTINGS_MAX_NAME + 1], key[GS_SETTINGS_MAX_NAME + 16];
    bool changed = false;
    for (int i = 0; gs_settings_name_at(s, i, name, sizeof(name)); ) {
        if (strncmp(name, "Program ", 8) != 0 || strchr(name + 8, ' ')) {
            i++;                         /* not a program line */
            continue;
        }
        snprintf(key, sizeof(key), "%s task", name);
        i64 task = gs_settings_number(s, key, -1);
        if (task > 0 && task_running((int)task, list, n)) {
            i++;
            continue;
        }
        gs_settings_remove(s, name);
        gs_settings_remove(s, key);
        for (int f = 1; f <= REOPEN_FILES; f++) {
            snprintf(key, sizeof(key), "%s file %d", name, f);
            gs_settings_remove(s, key);
        }
        changed = true;
        i = 0;                           /* the names moved: look again */
    }
    if (changed)
        gs_settings_save(s);
    gs_settings_close(s);
    free(list);
}

/* The screen saver asks: is this the session person's password? The
 * answer goes to the saver; a right one unlocks the desktop too. */
static void unlock(const struct account *a, struct login_message *l)
{
    l->password[sizeof(l->password) - 1] = '\0';
    bool ok = account_check_password(a, l->password);
    memset(l->password, 0, sizeof(l->password));
    if (!ok)
        gs_sleep(1000);                  /* slow down guessing, as on serial */
    u32 answer = ok ? LOGIN_OK : LOGIN_WRONG;
    if (ok) {
        u32 unlocked = WINDOWSERVER_UNLOCKED;
        gs_box_post(WINDOWSERVER_BOX, &unlocked, sizeof(unlocked));
    }
    gs_box_post(SCREENSAVER_BOX, &answer, sizeof(answer));
}

/* Letters during a session: the desktop's badge menu (from the window
 * server), and the screen saver's password. Returns true to end the
 * session. */
static int asker = -1;                 /* System/endsession, while it asks */

/* Restart or Shut Down from the desktop: ask the person first, with
 * System/endsession, as them and on the desktop. Not twice at once. */
static void ask_end(bool restart, const char *root, struct gs_identity *who)
{
    struct gs_task_info list[32];
    if (asker >= 0) {
        if (running(asker, list, gs_tasks(list, 32)))
            return;
        gs_wait(asker);
    }
    char path[400];
    char *args[] = { "endsession", restart ? "restart" : "shutdown", NULL };
    path_join(path, sizeof(path), root, "System/endsession");
    u32 was = who->console;
    who->console = GS_CONSOLE_DESKTOP;
    asker = gs_spawn_as(path, 2, args, who);
    who->console = was;
    if (asker < 0)
        printf(C_RED "  Couldn't ask about %s: %s" C_RESET "\n",
               restart ? "restarting" : "shutting down", gs_error_text(asker));
}

/* About GS/OS 64, from the badge menu: System/about, as the person and
 * on the desktop. One at a time. */
static int about = -1;

/* About GS/OS 64, one at a time; or, with app, About <App Name> (System/
 * about --app), which can be open beside it. */
static void show_about(const char *root, struct gs_identity *who, const char *app)
{
    struct gs_task_info list[32];
    char path[400];
    path_join(path, sizeof(path), root, "System/about");
    if (app) {
        char *args[] = { "about", "--app", (char *)app, NULL };
        u32 was = who->console;
        who->console = GS_CONSOLE_DESKTOP;
        int id = gs_spawn_as(path, 3, args, who);
        who->console = was;
        if (id < 0)
            printf(C_RED "  Couldn't show About: %s" C_RESET "\n", gs_error_text(id));
        return;
    }
    if (about >= 0) {
        if (running(about, list, gs_tasks(list, 32)))
            return;
        gs_wait(about);
    }
    char *args[] = { "about", NULL };
    u32 was = who->console;
    who->console = GS_CONSOLE_DESKTOP;
    about = gs_spawn_as(path, 1, args, who);
    who->console = was;
    if (about < 0)
        printf(C_RED "  Couldn't show About GS/OS 64: %s" C_RESET "\n", gs_error_text(about));
}

/* ---- Programs that stop (docs/system-log-spec.md, "Programs that stop") ----
 * A program the person opened on the desktop that stops (it crashed, or
 * gave up: gs_give_up) is named in a Stop alert, by System/stopnote, as
 * them and on the desktop (Paul's choice A, 9 Dec 2026). Stops from before
 * the session, or someone else's, aren't shown. */
static u64 next_stop;

/* The number after the newest report kept: where this session starts. */
static void stops_from_now(void)
{
    static struct gs_stop_report h;
    next_stop = 1;
    while (gs_log_stops(&h, sizeof(h), next_stop) >= (i64)sizeof(h))
        next_stop = h.number + 1;
}

static void tell_stops(const struct account *a, const char *root, struct gs_identity *who)
{
    static struct gs_stop_report h;
    while (gs_log_stops(&h, sizeof(h), next_stop) >= (i64)sizeof(h)) {
        next_stop = h.number + 1;
        if (!h.desktop || !gs_id_same(&h.uid, &a->uid))
            continue;
        char path[400], report[96];
        path_join(path, sizeof(path), root, "System/stopnote");
        gs_log_crash_name(h.time, h.program, report, sizeof(report));
        char *args[] = { "stopnote", h.program, h.reason, report, NULL };
        u32 was = who->console;
        who->console = GS_CONSOLE_DESKTOP;
        int id = gs_spawn_as(path, 4, args, who);
        who->console = was;
        if (id < 0)
            gs_log_warning("Couldn't say that %s stopped: %s", h.program, gs_error_text(id));
    }
}

static bool session_letters(const struct account *a, const char *root, struct gs_identity *who)
{
    struct gs_message m;
    bool end = false;
    while (box >= 0 && gs_box_collect(box, &m, 0) >= 0) {
        struct login_message l;
        if (!(m.from_who & GS_WHO_SYSTEM) || m.length < sizeof(u32))
            continue;
        memset(&l, 0, sizeof(l));
        memcpy(&l, m.data, m.length < sizeof(l) ? m.length : sizeof(l));
        struct login_run r;              /* LOGIN_RUN_IN_TERM's path */
        memset(&r, 0, sizeof(r));
        if ((l.kind == LOGIN_RUN_IN_TERM || l.kind == LOGIN_ABOUT_APP) && m.length >= sizeof(r))
            memcpy(&r, m.data, sizeof(r));
        memset(m.data, 0, sizeof(m.data));
        if (l.kind == LOGIN_UNLOCK) {
            unlock(a, &l);
            continue;
        }
        if (l.kind == LOGIN_ABOUT) {
            show_about(root, who, NULL);
            continue;
        }
        if (l.kind == LOGIN_ABOUT_APP) {
            r.path[sizeof(r.path) - 1] = '\0';
            if (r.path[0] == '/')
                show_about(root, who, r.path);
            continue;
        }
        if (l.kind == LOGIN_RUN_IN_TERM) {
            r.path[sizeof(r.path) - 1] = '\0';
            int c = r.path[0] == '/' ? gs_console_new(&a->uid) : -1;
            if (c >= 0) {
                strlcpy(run_in_term, r.path, sizeof(run_in_term));
                bool ok = open_shell(who, c, root, NULL);
                run_in_term[0] = '\0';
                if (ok) {
                    gs_console(GS_CONSOLE_SWITCH, c);
                    open_window(c, root, who);
                } else {
                    gs_console(GS_CONSOLE_CLOSE, c);
                }
            }
            continue;
        }
        if (l.kind == LOGIN_RESTART || l.kind == LOGIN_SHUT_DOWN) {
            ask_end(l.kind == LOGIN_RESTART, root, who);    /* yes comes back as _SURE */
            continue;
        }
        if (l.kind == LOGIN_RESTART_SURE)
            l.kind = LOGIN_RESTART;
        else if (l.kind == LOGIN_SHUT_DOWN_SURE)
            l.kind = LOGIN_SHUT_DOWN;
        else if (l.kind != LOGIN_LOG_OUT && l.kind != LOGIN_SWITCH_DESKTOP && l.kind != LOGIN_SWITCH_CLI)
            continue;
        /* Ask the session's programs first, as the shell's logout does,
         * so a program with unsaved work can ask "Save changes?" (its
         * Cancel keeps the session going). */
        char who[64];
        clean_reopen();                  /* while the programs are still running */
        if (gs_quit_programs(true, who, sizeof(who)) == GS_ERR_QUIT) {
            printf(C_RED "  %s cancelled by %s." C_RESET "\n",
                   l.kind == LOGIN_LOG_OUT ? "Log out" : l.kind == LOGIN_RESTART ? "Restart"
                   : l.kind == LOGIN_SHUT_DOWN ? "Shut down" : "Switching", who);
            continue;
        }
        end = true;
        if (l.kind == LOGIN_SWITCH_DESKTOP || l.kind == LOGIN_SWITCH_CLI)
            switch_to = l.kind == LOGIN_SWITCH_DESKTOP ? "desktop" : "cli";
        else if (l.kind != LOGIN_LOG_OUT)
            power_after = l.kind == LOGIN_RESTART ? GS_POWER_RESTART : GS_POWER_SHUTDOWN;
    }
    return end;
}

/* The kernel stopped last time and no admin has looked at its report
 * yet (logkeeper keeps the list: docs/system-log-spec.md). */
static void crash_note(void)
{
    char path[512];
    struct gs_file_info info;
    gs_log_path(GS_LOG_UNSEEN, path, sizeof(path));
    if (gs_info(path, &info) == GS_OK && info.size > 0)
        printf(C_YELLOW "  GS/OS 64 stopped last time: see System/Logs" C_RESET "\n");
}

/* mode: "desktop" or "cli" to start in that mode (a switch), NULL for the
 * person's own start mode. */
static void session(struct account *a, int index, int count, const char *mode_now)
{
    char home[512], root[300], path[700];
    struct gs_volume_info v;
    gs_volume(&v);
    strlcpy(root, "/", sizeof(root));
    strlcat(root, v.name, sizeof(root));
    accounts_home(a, home, sizeof(home));
    path_join(path, sizeof(path), home, "Settings/Reopen.ini");
    strlcpy(reopen_file, path, sizeof(reopen_file));

    /* Shell 1 gets its own console. Login moves onto it just long
     * enough to say welcome, so the welcome is part of that shell. */
    int first = gs_console_new(&a->uid);
    if (first < 0) {
        printf(C_RED "  Couldn't open a console: %s" C_RESET "\n", gs_error_text(first));
        return;
    }
    gs_console(GS_CONSOLE_ATTACH, first);
    gs_console(GS_CONSOLE_SWITCH, first);

    account_make_home(a);       /* adds any standard folders it's missing */
    account_give_picture(a, accounts, count);  /* accounts from before pictures get one now */
    char mode[16];
    int colour = personal_settings(a, home, mode, sizeof(mode));
    if (mode_now)                 /* a switch: this session only; Start In stays as it was */
        strlcpy(mode, mode_now, sizeof(mode));

    badge();
    printf("\n  %sWelcome%s, %s." C_RESET "\n", gs_colours[colour],
           a->last_login ? " back" : "", a->name);
    if (a->last_login) {
        printf(C_GREY "  Last login: ");
        print_date(a->last_login);
        printf(C_RESET "\n");
    }
    crash_note();
    /* Desktop mode shows Scout and leaves this shell on the serial line.
     * CLI mode uses GS/Term when there is a screen. */
    struct gs_screen_info display;
    /* With a screen, both modes are a session on the window server (desktop-
     * spec, "Stage 8", questions 103 and 104): CLI mode is the desktop
     * without Scout, each shell a full-screen GS/Term window. */
    bool screen_on = !safe_mode && gs_display_size(&display) == GS_OK;   /* safe mode: text only */
    bool desktop = strcmp(mode, "desktop") == 0 && screen_on;
    bool cli_screen = screen_on && !desktop;
    char since[24];
    snprintf(since, sizeof(since), "%lu", (unsigned long)a->last_login);
    a->last_login = gs_time();
    accounts_save(accounts, count);
    (void)index;

    struct gs_file_info info;

    struct gs_identity who;
    memset(&who, 0, sizeof(who));
    who.uid = a->uid;
    who.group = a->group;
    who.colour = (u32)colour;
    strlcpy(who.name, a->name, sizeof(who.name));
    strlcpy(who.home, home, sizeof(who.home));

    /* The task menu, waiting for Ctrl-T; in a Desktop session it opens
     * the Task Manager window instead (desktop-spec, question 101). CLI
     * mode is terminal mode, so there it's the text menu, inside the
     * shell (Paul, 8 Dec 2026, replacing question 113's window). */
    path_join(path, sizeof(path), root, "System/taskmenu");
    char *task_args[] = { "taskmenu", desktop ? "--desktop" : "--wait", NULL };
    int task_id = gs_spawn_as(path, 2, task_args, &who);
    if (task_id < 0)
        printf(C_RED "  Couldn't start taskmenu: %s" C_RESET "\n", gs_error_text(task_id));

    /* The Scrap, for copy and paste; logging out ends it, emptying it.
     * It has no console: it prints nothing and reads no keys. */
    path_join(path, sizeof(path), root, "System/Scrap");
    who.console = GS_CONSOLE_DESKTOP;
    start_as(path, "Scrap", &who);
    who.console = 0;

    /* Their own start-up items (not in safe mode). */
    char startup[600];
    path_join(startup, sizeof(startup), home, "Startup");
    int fd = safe_mode ? -1 : gs_open(startup, GS_OPEN_READ, NULL);
    if (fd >= 0) {
        while (gs_read_folder(fd, &info) == 1) {
            if (strcmp(info.type, "BIN") != 0 && strcmp(info.type, "SYS") != 0 &&
                strcmp(info.type, "APP") != 0)        /* programs and background tasks */
                continue;
            path_join(path, sizeof(path), startup, info.name);
            start_as(path, info.name, &who);
        }
        gs_close(fd);
    }

    /* The shells: the session lasts until the last one closes, or
     * until one of them logs out. */
    for (int i = 0; i < GS_CONSOLES; i++)
        shells[i] = -1, windows[i] = handed[i] = false;
    open_shell(&who, first, root, since);
    gs_console(GS_CONSOLE_ATTACH, 0);

    /* The session on the screen. In CLI mode every shell is a full-screen
     * GS/Term window, the first one too (question 103); GS/Term runs as
     * the person, with no console of its own (question 89). */
    if (screen_on)
        tell_desktop(a, home, cli_screen);
    gsterm_cli = cli_screen;
    serial_loud_again = false;
    if (cli_screen)
        open_window(first, root, &who);

    int reopen_terms = 0;
    if (desktop) {
        /* What was open last time, then a fresh list for this session. */
        char scout[sizeof(path)];
        path_join(scout, sizeof(scout), root, "System/Utilities/Scout");
        path_join(path, sizeof(path), root, "System/Commands/open");
        static struct reopen list[REOPEN_PROGRAMS], scout_args;
        int count = read_reopen(list, scout, &scout_args, &reopen_terms);
        fresh_reopen(a);
        /* Run the normal GUI launcher as the signed-in person so Scout
         * gets both their identity and the kernel's desktop launch flag. */
        open_as(&who, path, scout, "--desktop", &scout_args);
        free_reopen(&scout_args);
        for (int i = 0; i < count; i++) {
            open_as(&who, path, list[i].program, NULL, &list[i]);
            free_reopen(&list[i]);
        }
    }

    /* The GS/Term windows that were open: each a new shell, as GS Term
     * in Utilities would make. */
    for (int i = 0; i < reopen_terms; i++) {
        int c = gs_console_new(&a->uid);
        if (c < 0)
            break;
        if (open_shell(&who, c, root, NULL))
            open_window(c, root, &who);
        else
            gs_console(GS_CONSOLE_CLOSE, c);
    }

    /* Console 0 is behind the shell now: clearing it here wipes its
     * record (the login prompts), so nobody sees them after logout. */
    gs_clear_screen();

    bool logout = false;
    stops_from_now();
    if (screen_on)
        gs_log_stops_bell(BELL_STOPS);
    for (;;) {
        if (gs_bell_wait(GS_BELL(BELL_STOPS), 100))
            tell_stops(a, root, &who);

        /* New shells asked for (newshell, Ctrl-E, the task menu, GS Term
         * from Apps). On the desktop GS/Term shows each: in the window
         * Ctrl-E came from, or a new one. */
        int wanted = gs_console(GS_CONSOLE_REQUESTS, 0);
        for (int i = 0; i < wanted; i++) {
            int c = gs_console_new(&a->uid);
            if (c < 0)
                break;
            if (open_shell(&who, c, root, NULL)) {
                gs_console(GS_CONSOLE_SWITCH, c);
                if (screen_on)
                    open_window(c, root, &who);
            } else {
                gs_console(GS_CONSOLE_CLOSE, c);
            }
        }

        /* Shells that have ended (a window closed closes its shell:
         * GS/Term closes the console). */
        struct gs_task_info list[32];
        int n = gs_tasks(list, 32), left = 0;
        for (int c = 1; c < GS_CONSOLES; c++) {
            if (shells[c] < 0) {
                windows[c] = handed[c] = false;
                continue;
            }
            if (running(shells[c], list, n)) {
                left++;
                continue;
            }
            if (gs_wait(shells[c]) == GS_EXIT_LOGOUT)
                logout = true;
            shells[c] = -1;
            windows[c] = handed[c] = false;
            gs_console(GS_CONSOLE_CLOSE, c);    /* stops anything left on it */
        }
        if (desktop && !logout) {     /* the list keeps the number of GS/Term windows */
            int open = 0;
            for (int c = 1; c < GS_CONSOLES; c++)
                open += windows[c];
            note_terms(open);
            hand_windows(root, &who); /* any not handed yet, or GS/Term again if it ended */
        }
        if (session_letters(a, root, &who))
            logout = true;
        if (logout || !left)
            break;

        if (cli_screen && !logout)    /* GS/Term ended: started again (hand_windows) */
            hand_windows(root, &who);
        /* GS/Term can't run (it ended at once three times): the serial
         * line talks again, so the session isn't lost. */
        if (screen_on && gsterm_failures >= 3 && !serial_loud_again) {
            serial_loud_again = true;
            gs_serial_loud();
        }
    }

    gs_log_stops_bell(-1);

    /* Close the rest; the system console comes back to the front. A
     * window ends by itself once its console has closed. */
    for (int c = 1; c < GS_CONSOLES; c++) {
        if (shells[c] >= 0) {
            gs_console(GS_CONSOLE_CLOSE, c);
            gs_wait(shells[c]);
            shells[c] = -1;
        }
        windows[c] = handed[c] = false;
    }
    /* GS/Term first: it's the person's too, and ends by itself, tidily,
     * once the shells have closed. */
    if (gsterm >= 0) {
        end_term(gsterm);
        gsterm = -1;
    }
    gsterm_failures = 0;
    gsterm_cli = false;
    stop_all(&a->uid);
    if (asker >= 0) {                  /* stopped with the rest, if still asking */
        gs_wait(asker);
        asker = -1;
    }
    if (about >= 0) {
        gs_wait(about);
        about = -1;
    }
    reopen_file[0] = '\0';
    if (screen_on)
        tell_desktop(NULL, NULL, false);
    gs_clear_screen();          /* and anything the session printed on console 0 */
    if (switch_to)
        printf("\n  " C_GREY "Switching to %s mode." C_RESET "\n", strcmp(switch_to, "cli") == 0 ? "CLI" : "Desktop");
    else
        printf("\n  " C_GREY "Logged out." C_RESET "\n");
}

/* Is this login at the computer itself? Console 0 is the computer's
 * own screen and keyboard (the serial terminal, or the Pi's screen).
 * A login from elsewhere (SSH, one day) won't be on it, and there
 * "shutdown" is just a user name that doesn't match. */
static bool at_the_computer(void)
{
    int status = gs_console(GS_CONSOLE_STATUS, 0);
    return status >= 0 && GS_CONSOLE_MINE(status) == 0;
}

/* "shutdown" at the login prompt, or Shut Down and Restart in the login
 * screen's badge menu: no need to log in first. Programs still running
 * (start-up items, background tasks) are asked to quit first. */
static void shut_down(int what)
{
    bool restart = what == GS_POWER_RESTART;
    char who[64];
    if (gs_quit_programs(true, who, sizeof(who)) == GS_ERR_QUIT) {
        printf(C_RED "  %s cancelled by %s." C_RESET "\n", restart ? "Restart" : "Shut down", who);
        return;
    }
    printf(restart ? "  Restarting.\n" : "  Shutting down. Goodbye.\n");
    gs_power(what);
    printf(C_RED "  %s isn't available here." C_RESET "\n", restart ? "Restart" : "Shut down");
}

/* ---- The login screen ---- */

#define WINDOW_CHECK_MS 1000          /* how often the login screen is checked on */
static int window_id = -1;            /* System/loginwindow's task, or -1 */

static bool alive(int id)
{
    struct gs_task_info list[32];
    int n = gs_tasks(list, 32);
    return running(id, list, n);
}

/* Start the login screen if it isn't up. With no screen it ends at once,
 * quietly; that's fine. */
static void start_window(void)
{
    if (safe_mode)
        return;
    if (window_id >= 0 && alive(window_id))
        return;
    if (window_id >= 0)
        gs_wait(window_id);
    char path[400];
    struct gs_volume_info v;
    gs_volume(&v);
    snprintf(path, sizeof(path), "/%s/System/loginwindow", v.name);
    char *args[1] = { "loginwindow" };
    window_id = gs_spawn(path, 1, args);
    if (window_id < 0) {
        printf(C_RED "  Couldn't start the login screen: %s" C_RESET "\n", gs_error_text(window_id));
        window_id = -1;
    }
}

static void tell_window(u32 kind)
{
    struct login_message m;
    memset(&m, 0, sizeof(m));
    m.kind = kind;
    gs_box_post(LOGINWINDOW_BOX, &m, sizeof(m));
}

/* The login screen fades and ends by itself once told; stopped if it
 * hasn't after two seconds. Waited for, so GS/Term borrows the screen
 * after it. */
static void end_window(bool tell)
{
    if (window_id < 0)
        return;
    if (tell)
        tell_window(LOGIN_GO_AWAY);
    for (int tries = 0; tries < 40 && alive(window_id); tries++)
        gs_sleep(50);
    if (alive(window_id))
        gs_stop(window_id);
    gs_wait(window_id);
    window_id = -1;
}

/* ---- Waiting for someone, on serial or on the screen ---- */

/* A line typed on serial, a key at a time (as gs_read_line, but without
 * waiting, so letters from the login screen are seen meanwhile). */
struct typing {
    char buf[64];
    int  len;
    bool hidden;
};

/* Returns 1 when Return finishes the line, -1 for Ctrl-C, 0 otherwise. */
static int type_key(struct typing *t, int c)
{
    if (c == '\r' || c == '\n') {
        print("\n");
        t->buf[t->len] = '\0';
        return 1;
    }
    if (c == 3) {
        print("^C\n");
        t->len = 0;
        t->buf[0] = '\0';
        return -1;
    }
    if (c == 127 || c == 8) {
        if (t->len > 0) {
            t->len--;
            if (!t->hidden)
                print("\b \b");
        }
    } else if (c >= 32 && t->len < (int)sizeof(t->buf) - 1) {
        t->buf[t->len++] = (char)c;
        if (!t->hidden) {
            char ch = (char)c;
            gs_write(GS_STDOUT, &ch, 1);
        }
    }
    return 0;
}

enum { NOBODY, LOGGED_IN_SERIAL, LOGGED_IN_SCREEN };

/* While GS/OS is on the screen, the serial line keeps quiet: no login
 * there, no copy of the session (Paul's choice, 5 Dec 2026). It says so
 * once; Return typed there brings it back (the kernel does that). It
 * comes back by itself if the login screen or GS/Term stops unexpectedly. */
static void quiet_serial(void)
{
    gs_serial_quiet("\n\n  " C_GREY "GS/OS 64 is on the screen. Press Return here to use this terminal."
                    C_RESET "\n");
}

/* A letter from the login screen. Returns LOGGED_IN_SCREEN with *who set
 * when its password is right. */
static int letter(const struct gs_message *m, int count, int *who)
{
    if (!(m->from_who & GS_WHO_SYSTEM) || m->length < sizeof(struct login_message))
        return NOBODY;
    struct login_message l;
    memcpy(&l, m->data, sizeof(l));
    l.name[sizeof(l.name) - 1] = '\0';
    l.password[sizeof(l.password) - 1] = '\0';
    int result = NOBODY;
    switch (l.kind) {
    case LOGIN_CHECK: {
        int i = accounts_find(accounts, count, l.name);
        bool ok = i >= 0 && account_check_password(&accounts[i], l.password);
        if (ok) {
            *who = i;
            result = LOGGED_IN_SCREEN;
            tell_window(LOGIN_OK);
        } else {
            gs_sleep(1000);              /* slow down guessing, as on serial */
            tell_window(LOGIN_WRONG);
        }
        break;
    }
    case LOGIN_SHUT_DOWN:
        shut_down(GS_POWER_SHUTDOWN);
        break;
    case LOGIN_RESTART:
        shut_down(GS_POWER_RESTART);
        break;
    case LOGIN_ON_SCREEN:
        quiet_serial();
        break;
    }
    memset(&l, 0, sizeof(l));
    return result;
}

/* Before the serial prompt: if the login screen is starting, wait until it
 * says it's showing (serial then goes quiet, with no prompt left on it),
 * or until it ends (no screen, or it failed: serial is the way in). Not
 * for ever: after WINDOW_WAIT_MS the prompt comes anyway. At start-up the
 * login screen waits for the startup screen to finish (a few seconds). */
#define WINDOW_WAIT_MS 15000

static void wait_for_window(int count)
{
    u64 until = gs_uptime() + WINDOW_WAIT_MS;
    while (window_id >= 0 && gs_uptime() < until) {
        if (!alive(window_id)) {
            gs_wait(window_id);
            window_id = -1;
            return;
        }
        gs_bell_wait(GS_BELL(BELL_BOX), 200);
        struct gs_message m;
        while (gs_box_collect(box, &m, 0) >= 0) {
            struct login_message l;
            if (!(m.from_who & GS_WHO_SYSTEM) || m.length < sizeof(l))
                continue;
            memcpy(&l, m.data, sizeof(l));
            if (l.kind == LOGIN_ON_SCREEN) {
                quiet_serial();
                return;
            }
            int who;
            letter(&m, count, &who);         /* nothing else comes first, but be fair */
        }
    }
}

/* The serial prompts and the login screen at once. Returns who logged in
 * (an index into accounts), or -1 to start again (a wrong password, or
 * Ctrl-C). */
static int wait_for_someone(int count, bool here)
{
    struct typing name, password;
    memset(&name, 0, sizeof(name));
    memset(&password, 0, sizeof(password));
    password.hidden = true;
    struct typing *at = &name;
    printf(C_YELLOW "  User: " C_RESET);

    gs_console_key_bell(BELL_KEY);
    int who = -1, how = NOBODY;
    while (how == NOBODY) {
        u32 rang = gs_bell_wait(GS_BELL(BELL_KEY) | GS_BELL(BELL_BOX), WINDOW_CHECK_MS);

        /* The login screen gone by itself (no screen, or it failed): the
         * serial line is the way in, so it talks again. */
        if (window_id >= 0 && !alive(window_id)) {
            gs_wait(window_id);
            window_id = -1;
            gs_serial_loud();
        }

        if (rang & GS_BELL(BELL_BOX)) {
            struct gs_message m;
            while (how == NOBODY && gs_box_collect(box, &m, 0) >= 0)
                how = letter(&m, count, &who);
            memset(&m, 0, sizeof(m));
        }

        int c;
        while (how == NOBODY && (c = gs_read_key(0)) >= 0) {
            int done = type_key(at, c);
            if (done < 0)
                goto again;
            if (!done)
                continue;
            if (at == &name) {
                if (name.len == 0)
                    goto again;
                if (here && strcmp(name.buf, "shutdown") == 0) {
                    shut_down(GS_POWER_SHUTDOWN);
                    goto again;
                }
                at = &password;
                printf(C_YELLOW "  Password: " C_RESET);
                continue;
            }
            int i = accounts_find(accounts, count, name.buf);
            bool ok = i >= 0 && account_check_password(&accounts[i], password.buf);
            if (!ok) {
                gs_sleep(1000);          /* slow down guessing */
                printf(C_RED "  That user name and password don't match." C_RESET "\n");
                goto again;
            }
            who = i;
            how = LOGGED_IN_SERIAL;
        }
    }
    gs_console_key_bell(-1);
    memset(&password, 0, sizeof(password));
    if (how == LOGGED_IN_SCREEN) {
        print("\n");                     /* the serial prompt is left mid-line */
        printf(C_GREY "  %s logged in on the screen." C_RESET "\n", accounts[who].name);
    }
    end_window(how == LOGGED_IN_SERIAL);
    return who;

again:
    gs_console_key_bell(-1);
    memset(&password, 0, sizeof(password));
    return -1;
}

/* ---- First-time setup: on the screen or on serial ---- */

static void setup_reply(int err, const char *why)
{
    struct login_setup_reply r;
    memset(&r, 0, sizeof(r));
    r.kind = err ? LOGIN_SETUP_FAILED : LOGIN_SETUP_DONE;
    r.err = err;
    strlcpy(r.why, why, sizeof(r.why));
    gs_box_post(LOGINWINDOW_BOX, &r, sizeof(r));
}

/* The setup assistant's answers, in two letters. Returns true once the
 * first person is saved. */
static bool setup_letter(const struct gs_message *m, struct login_setup_computer *computer,
                         bool *have_computer)
{
    if (!(m->from_who & GS_WHO_SYSTEM) || m->length < sizeof(u32))
        return false;
    u32 kind;
    memcpy(&kind, m->data, sizeof(kind));
    if (kind == LOGIN_SETUP_COMPUTER && m->length >= sizeof(*computer)) {
        memcpy(computer, m->data, sizeof(*computer));
        computer->keyboard[sizeof(computer->keyboard) - 1] = '\0';
        computer->computer[sizeof(computer->computer) - 1] = '\0';
        computer->drive[sizeof(computer->drive) - 1] = '\0';
        *have_computer = true;
        return false;
    }
    if (kind != LOGIN_SETUP_PERSON || m->length < sizeof(struct login_setup_person)) {
        int who;
        letter(m, 0, &who);                  /* Shut Down, Restart, on screen */
        return false;
    }
    struct login_setup_person p;
    memcpy(&p, m->data, sizeof(p));
    if (!*have_computer) {
        memset(&p, 0, sizeof(p));
        setup_reply(GS_ERR_BAD_CALL, "Setup lost the computer's name. Please try again.");
        return false;
    }
    struct setup_answers s;
    memset(&s, 0, sizeof(s));
    memcpy(s.a.name, p.name, sizeof(s.a.name) - 1);
    memcpy(s.password, p.password, sizeof(s.password) - 1);
    memcpy(s.picture, p.picture, sizeof(s.picture) - 1);
    memcpy(s.a.mode, p.mode, sizeof(s.a.mode) - 1);
    s.a.colour = p.colour;
    strlcpy(s.keyboard, computer->keyboard, sizeof(s.keyboard));
    strlcpy(s.computer, computer->computer, sizeof(s.computer));
    strlcpy(s.drive, computer->drive, sizeof(s.drive));
    memset(&p, 0, sizeof(p));

    char why[120];
    int err = apply_setup(&s, why, sizeof(why));
    forget_answers(&s);
    setup_reply(err, why);
    return err == GS_OK;
}

/* No accounts yet. With a screen, the login screen's setup assistant asks
 * the questions; Return on serial asks them there instead (and the login
 * screen goes). With no screen, serial is the only way. */
static void first_time(void)
{
    if (window_id >= 0)
        printf("\n  " C_GREY "Setup is on the screen. Press Return here to set up in this terminal instead."
               C_RESET "\n");
    wait_for_window(0);
    if (window_id < 0) {
        setup();
        return;
    }

    struct login_setup_computer computer;
    bool have_computer = false;
    memset(&computer, 0, sizeof(computer));
    gs_console_key_bell(BELL_KEY);
    for (;;) {
        u32 rang = gs_bell_wait(GS_BELL(BELL_KEY) | GS_BELL(BELL_BOX), WINDOW_CHECK_MS);
        if (!alive(window_id)) {             /* no screen after all, or it failed */
            gs_wait(window_id);
            window_id = -1;
            gs_serial_loud();
            break;
        }
        if (rang & GS_BELL(BELL_BOX)) {
            struct gs_message m;
            bool done = false;
            while (!done && gs_box_collect(box, &m, 0) >= 0)
                done = setup_letter(&m, &computer, &have_computer);
            memset(&m, 0, sizeof(m));
            if (done) {
                gs_console_key_bell(-1);
                memset(&computer, 0, sizeof(computer));
                return;                      /* the login screen shows the welcome, then the person */
            }
        }
        if (gs_read_key(0) >= 0) {           /* someone on serial wants to do it there */
            end_window(true);
            break;
        }
    }
    gs_console_key_bell(-1);
    setup();
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    safe_mode = gs_safe_mode() == 1;
    box = gs_box_open(LOGIN_BOX, GS_POST_SYSTEM);
    if (box >= 0)
        gs_box_bell(box, BELL_BOX);

    for (;;) {
        int bad_line;
        int count = accounts_load(accounts, MAX_ACCOUNTS, &bad_line);
        if (count < 0 && count != GS_ERR_NOT_FOUND) {
            if (bad_line)
                printf("  Login stopped: damaged System/Accounts, line %d.\n", bad_line);
            else
                printf("  Login stopped: System/Accounts: %s.\n", gs_error_text(count));
            /* init restarts login if it exits. Keep the diagnostic visible. */
            for (;;)
                gs_sleep(60000);
        }
        start_window();               /* the setup assistant, or the people */
        if (count == GS_ERR_NOT_FOUND) {
            first_time();
            tell_window(LOGIN_PEOPLE_CHANGED);
            continue;
        }

        wait_for_window(count);
        rainbow();
        printf("  " C_WHITE "GS/OS 64" C_RESET "\n");
        bool here = at_the_computer();
        if (here)
            printf(C_GREY "  Type shutdown as the user to turn off." C_RESET "\n");
        printf("\n");

        int i = wait_for_someone(count, here);
        if (i < 0)
            continue;
        session(&accounts[i], i, count, NULL);
        while (switch_to) {              /* Switch to CLI or Desktop: the same person, again */
            const char *mode = switch_to;
            switch_to = NULL;
            session(&accounts[i], i, count, mode);
        }
        if (power_after) {               /* Restart or Shut Down from the desktop */
            int what = power_after;
            power_after = 0;
            shut_down(what);
        }
    }
}
