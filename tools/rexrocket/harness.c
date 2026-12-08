/* Rex Rocket test harness: plays the real game from a script, on Linux,
 * under the address and undefined-behaviour checkers.
 *
 *     harness LEVELS-FOLDER SCRIPT [PICTURES-FOLDER]
 *
 * A script is one command a line ('#' starts a note):
 *
 *     level 1                start level 1
 *     norobots               take every robot out (to test moving alone)
 *     put 10 11              stand Rex in tile 10,11 (his feet on its floor)
 *     set 50 9 .             change tile 50,9 of the map
 *     hold right jump        hold these keys, let go of the rest
 *     hold                   let go of everything
 *     run 30                 run 30 steps of 1/60 s
 *     shot name [w h]        save the picture as name.png (640 by 400, or w by h)
 *     show                   print where Rex is
 *     row 5                  print a row of the map (Rex as @)
 *     expect rex 12 11       fail unless Rex stands in tile 12,11
 *     expect tile 13 11 C    fail unless tile 13,11 is C
 *     expect scene play      play, dead or clear
 *
 * Keys: left right up down jump (Z) space fire (X).
 * Exit status 0 if every expect held. */
#include "game.h"

static const char *pictures = ".";
static int line_no, failures;

static void fail(const char *what)
{
    printf("line %d: %s\n", line_no, what);
    failures++;
}

static int key_code(const char *name)
{
    static const struct { const char *name; int usb; } keys[] = {
        {"left", GS_USB_LEFT_ARROW}, {"right", GS_USB_RIGHT_ARROW}, {"up", GS_USB_UP_ARROW},
        {"down", GS_USB_DOWN_ARROW}, {"jump", K_Z}, {"space", GS_USB_SPACE}, {"fire", K_X},
    };
    for (unsigned i = 0; i < sizeof keys / sizeof keys[0]; i++)
        if (!strcmp(name, keys[i].name))
            return keys[i].usb;
    return -1;
}

static int rex_tx(void) { return ((rex.x >> 8) + REX_W / 2) >> 4; }
static int rex_ty(void) { return ((rex.y >> 8) + (rex.duck ? DUCK_H : REX_H) - 1) >> 4; }

static void command(char *s)
{
    char *words[8];
    int n = 0;
    for (char *w = strtok(s, " \t\r\n"); w && n < 8; w = strtok(NULL, " \t\r\n"))
        words[n++] = w;
    if (!n || words[0][0] == '#')
        return;
    const char *c = words[0];
    if (!strcmp(c, "level") && n == 2) {
        if (!rr_start(atoi(words[1])))
            printf("line %d: bad level file: %s\n", line_no, bad_line), failures++;
    } else if (!strcmp(c, "norobots")) {
        for (int i = 0; i < thing_count; i++)
            if (things[i].kind != ITEM)
                things[i].kind = NOTHING;
    } else if (!strcmp(c, "put") && n == 3) {
        rex.x = (atoi(words[1]) * T + (T - REX_W) / 2) * FP;
        rex.y = ((atoi(words[2]) + 1) * T - REX_H) * FP;
        rex.vx = rex.vy = 0;
        rex.duck = false;
        step_camera(true);
    } else if (!strcmp(c, "set") && n == 4) {
        int x = atoi(words[1]), y = atoi(words[2]);
        if (x < 0 || x >= map_w || y < 0 || y >= map_h)
            fail("off the map");
        else
            map[y][x] = words[3][0];
    } else if (!strcmp(c, "place") && n == 4) {       /* a robot or pick-up, by its letter */
        if (!place(words[1][0], atoi(words[2]) * T, atoi(words[3]) * T))
            fail("not a robot or a pick-up");
    } else if (!strcmp(c, "give") && n == 2) {        /* a weapon, by number, in hand */
        kit.found |= 1 << (atoi(words[1]) - 1);
        kit.hand = atoi(words[1]) - 1;
    } else if (!strcmp(c, "charge") && n == 3) {      /* the meter and the pocket */
        kit.charge = atoi(words[1]);
        kit.pocket = atoi(words[2]);
    } else if (!strcmp(c, "gifts") && n == 2) {       /* Maddox's gifts given, a bit a level */
        kit.gifts = atoi(words[1]);
    } else if (!strcmp(c, "type") && n == 2) {        /* a key as typed: tab, or a letter or digit */
        input(!strcmp(words[1], "tab") ? GS_KEY_TAB : words[1][0]);
    } else if (!strcmp(c, "hold")) {
        memset(rr_keys, 0, sizeof rr_keys);
        for (int i = 1; i < n; i++) {
            int k = key_code(words[i]);
            if (k < 0)
                fail("no such key");
            else
                rr_keys[k] = true;
        }
    } else if (!strcmp(c, "run") && n == 2) {
        for (int i = atoi(words[1]); i > 0; i--) {
            rr_clock += 16;
            step();
        }
    } else if (!strcmp(c, "shot") && (n == 2 || n == 4)) {
        char path[512];
        snprintf(path, sizeof path, "%s/%s.png", pictures, words[1]);
        if (!rr_save_png(path, n == 4 ? atoi(words[2]) : 640, n == 4 ? atoi(words[3]) : 400))
            fail("can't save the picture");
    } else if (!strcmp(c, "show")) {
        printf("line %d: rex tile %d,%d at %d,%d%s hp %d scene %d\n", line_no, rex_tx(), rex_ty(), rex.x >> 8,
               rex.y >> 8, rex.ground ? " on the ground" : " in the air", rex.hp, scene);
    } else if (!strcmp(c, "row") && n == 2) {
        int y = atoi(words[1]);
        printf("line %d: row %2d ", line_no, y);
        for (int x = 0; x < map_w; x++)
            putchar(x == rex_tx() && y == rex_ty() ? '@' : at(x, y));
        putchar('\n');
    } else if (!strcmp(c, "expect") && n >= 2) {
        char why[96];
        if (!strcmp(words[1], "rex") && n == 4) {
            if (!rex.ground || rex_tx() != atoi(words[2]) || rex_ty() != atoi(words[3])) {
                snprintf(why, sizeof why, "Rex is in tile %d,%d%s, not %s,%s", rex_tx(), rex_ty(),
                         rex.ground ? "" : " (in the air)", words[2], words[3]);
                fail(why);
            }
        } else if (!strcmp(words[1], "tile") && n == 5) {
            char t = at(atoi(words[2]), atoi(words[3]));
            if (t != words[4][0]) {
                snprintf(why, sizeof why, "tile %s,%s is '%c', not '%c'", words[2], words[3], t, words[4][0]);
                fail(why);
            }
        } else if (!strcmp(words[1], "robots") && n == 3) {
            int left = 0;
            for (int i = 0; i < thing_count; i++)
                left += things[i].kind == WALKER || things[i].kind == DRONE || things[i].kind == TURRET;
            if (left != atoi(words[2])) {
                snprintf(why, sizeof why, "%d robots left, not %s", left, words[2]);
                fail(why);
            }
        } else if (!strcmp(words[1], "frozen") && n == 3) {
            int still = 0;
            for (int i = 0; i < thing_count; i++)
                still += things[i].kind != NOTHING && things[i].frozen > 0;
            if (still != atoi(words[2])) {
                snprintf(why, sizeof why, "%d frozen, not %s", still, words[2]);
                fail(why);
            }
        } else if (!strcmp(words[1], "kit") && n == 6) {    /* found, hand (1 to 6, 0 none), charge, pocket */
            if (kit.found != atoi(words[2]) || kit.hand + 1 != atoi(words[3]) || kit.charge != atoi(words[4]) ||
                kit.pocket != atoi(words[5])) {
                snprintf(why, sizeof why, "the kit is %d %d %d %d", kit.found, kit.hand + 1, kit.charge, kit.pocket);
                fail(why);
            }
        } else if (!strcmp(words[1], "scene") && n == 3) {
            const char *names[] = {"title", "play", "dead", "clear", "boss_down", "win", "bad_file"};
            if (strcmp(names[scene], words[2])) {
                snprintf(why, sizeof why, "the scene is %s, not %s", names[scene], words[2]);
                fail(why);
            }
        } else
            fail("expect what?");
    } else
        fail("unknown command");
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: harness LEVELS-FOLDER SCRIPT [PICTURES-FOLDER]\n");
        return 2;
    }
    rr_levels = argv[1];
    if (argc > 3)
        pictures = argv[3];
    FILE *f = fopen(argv[2], "r");
    if (!f) {
        perror(argv[2]);
        return 2;
    }
    char buf[256];
    while (fgets(buf, sizeof buf, f)) {
        line_no++;
        command(buf);
    }
    fclose(f);
    printf("%s: %s\n", argv[2], failures ? "FAILED" : "ok");
    return failures != 0;
}
