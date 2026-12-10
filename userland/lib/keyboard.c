/* Keyboard layouts: USB key numbers into letters (see keyboard.h).
 *
 * A layout is read once from its JSON file into a table: for each of the
 * 256 USB key numbers, four characters (plain, Shift, Alt, Alt-Shift).
 * A dead key is its accent with DEAD set. The dead-key lists are kept as
 * a small list of (accent, letter, result). Anything in the file that
 * isn't as keyboard.h describes is refused with a reason, so a broken
 * layout never half-works. */

#include "gs.h"
#include "json.h"
#include "keyboard.h"
#include "settings.h"

#define DEAD      0x80000000u
#define MAX_TIES  512             /* dead key pairs in one layout */

struct tie { u32 dead, letter, result; };

struct gs_keyboard {
    char name[64];
    u32 keys[256][4];
    struct tie ties[MAX_TIES];
    int tie_count;
};

/* One UTF-8 character, all of the string. 0 if it isn't exactly one. */
static u32 one_char(const char *s)
{
    const u8 *p = (const u8 *)s;
    u32 c;
    int n;
    if (!p || !p[0])
        return 0;
    if (p[0] < 0x80)             { c = p[0]; n = 1; }
    else if ((p[0] & 0xe0) == 0xc0) { c = p[0] & 0x1f; n = 2; }
    else if ((p[0] & 0xf0) == 0xe0) { c = p[0] & 0x0f; n = 3; }
    else if ((p[0] & 0xf8) == 0xf0) { c = p[0] & 0x07; n = 4; }
    else return 0;
    for (int i = 1; i < n; i++)
        c = c << 6 | (p[i] & 0x3f);   /* the JSON reader has already checked it's proper UTF-8 */
    return p[n] == 0 ? c : 0;
}

static bool hex_key(const char *s, u16 *out)
{
    if (s[0] != '0' || (s[1] != 'x' && s[1] != 'X') || !s[2])
        return false;
    u32 v = 0;
    for (const char *p = s + 2; *p; p++) {
        int d;
        if (*p >= '0' && *p <= '9') d = *p - '0';
        else if (*p >= 'a' && *p <= 'f') d = *p - 'a' + 10;
        else if (*p >= 'A' && *p <= 'F') d = *p - 'A' + 10;
        else return false;
        v = v * 16 + (u32)d;
        if (v > 0xff)
            return false;
    }
    *out = (u16)v;
    return true;
}

static gs_keyboard *refuse(gs_keyboard *kb, gs_json *j, char *why, int size, const char *what, const char *detail)
{
    if (why && size > 0)
        snprintf(why, (usize)size, detail ? "%s: %s" : "%s", what, detail);
    free(kb);
    gs_json_dispose(j);
    return NULL;
}

static gs_keyboard *from_json(gs_json *j, char *why, int size)
{
    gs_keyboard *kb = calloc(1, sizeof(*kb));
    if (!kb)
        return refuse(NULL, j, why, size, "not enough memory", NULL);
    if (gs_json_type(j, 0) != GS_JSON_OBJECT)
        return refuse(kb, j, why, size, "a layout must be a JSON object", NULL);

    const char *name = gs_json_string(j, gs_json_member(j, 0, "name"));
    if (!name || !*name)
        return refuse(kb, j, why, size, "it has no \"name\"", NULL);
    strlcpy(kb->name, name, sizeof(kb->name));

    int keys = gs_json_member(j, 0, "keys");
    if (gs_json_type(j, keys) != GS_JSON_OBJECT)
        return refuse(kb, j, why, size, "it has no \"keys\" object", NULL);
    for (int k = gs_json_first(j, keys); k >= 0; k = gs_json_next(j, k)) {
        const char *num = gs_json_key(j, k);
        u16 usb;
        if (!hex_key(num, &usb))
            return refuse(kb, j, why, size, "a key isn't a USB number like \"0x04\"", num);
        if (gs_json_type(j, k) != GS_JSON_ARRAY || gs_json_count(j, k) > 4)
            return refuse(kb, j, why, size, "a key needs a list of up to 4 characters", num);
        int level = 0;
        for (int v = gs_json_first(j, k); v >= 0; v = gs_json_next(j, v), level++) {
            u32 c = 0;
            if (gs_json_type(j, v) == GS_JSON_STRING) {
                const char *s = gs_json_string(j, v);
                if (*s && !(c = one_char(s)))
                    return refuse(kb, j, why, size, "a key types more than one character", num);
            } else if (gs_json_type(j, v) == GS_JSON_OBJECT && gs_json_count(j, v) == 1) {
                const char *s = gs_json_string(j, gs_json_member(j, v, "dead"));
                if (!s || !(c = one_char(s)))
                    return refuse(kb, j, why, size, "a dead key needs { \"dead\": one character }", num);
                c |= DEAD;
            } else {
                return refuse(kb, j, why, size, "a key's entries must be characters or dead keys", num);
            }
            kb->keys[usb][level] = c;
        }
    }

    int dead = gs_json_member(j, 0, "dead keys");
    if (dead >= 0 && gs_json_type(j, dead) != GS_JSON_OBJECT)
        return refuse(kb, j, why, size, "\"dead keys\" must be an object", NULL);
    for (int d = gs_json_first(j, dead); d >= 0; d = gs_json_next(j, d)) {
        u32 accent = one_char(gs_json_key(j, d));
        if (!accent)
            return refuse(kb, j, why, size, "a dead key's name must be one character", gs_json_key(j, d));
        if (gs_json_type(j, d) != GS_JSON_OBJECT)
            return refuse(kb, j, why, size, "a dead key needs an object of letters", gs_json_key(j, d));
        for (int p = gs_json_first(j, d); p >= 0; p = gs_json_next(j, p)) {
            u32 letter = one_char(gs_json_key(j, p));
            const char *res = gs_json_string(j, p);
            u32 result = res ? one_char(res) : 0;
            if (!letter || !result)
                return refuse(kb, j, why, size, "a dead key's letters must each give one character",
                              gs_json_key(j, d));
            if (kb->tie_count == MAX_TIES)
                return refuse(kb, j, why, size, "too many dead key letters", NULL);
            kb->ties[kb->tie_count++] = (struct tie){ accent, letter, result };
        }
    }
    gs_json_dispose(j);
    return kb;
}

gs_keyboard *gs_keyboard_from_json(const char *text, u64 length, char *why, int why_size)
{
    gs_json *j = gs_json_parse(text, length, why, why_size);
    return j ? from_json(j, why, why_size) : NULL;
}

gs_keyboard *gs_keyboard_open(const char *name, char *why, int why_size)
{
    if (!name || !*name || strchr(name, '/')) {
        if (why && why_size > 0)
            snprintf(why, (usize)why_size, "not a layout name");
        return NULL;
    }
    struct gs_volume_info vol;
    char root[300] = "/";
    if (gs_volume(&vol) == GS_OK)
        strlcat(root, vol.name, sizeof(root));
    char folder[400], path[512];
    path_join(folder, sizeof(folder), root, GS_KEYBOARDS_FOLDER);
    path_join(path, sizeof(path), folder, name);
    gs_json *j = gs_json_read_file(path, why, why_size);
    return j ? from_json(j, why, why_size) : NULL;
}

void gs_keyboard_chosen(char *name, usize size)
{
    gs_settings *s = gs_settings_open_system();
    gs_settings_text(s, GS_SET_KEYBOARD, name, size, GS_KEYBOARD_DEFAULT);
    gs_settings_close(s);
    if (!name[0] || strchr(name, '/'))
        strlcpy(name, GS_KEYBOARD_DEFAULT, size);
}

int gs_keyboard_list(char names[][GS_KEYBOARD_NAME_MAX], int max)
{
    struct gs_volume_info vol;
    char root[300] = "/", folder[400];
    if (gs_volume(&vol) == GS_OK)
        strlcat(root, vol.name, sizeof(root));
    path_join(folder, sizeof(folder), root, GS_KEYBOARDS_FOLDER);
    int n = 0;
    if (max > 0)
        strlcpy(names[n++], GS_KEYBOARD_DEFAULT, GS_KEYBOARD_NAME_MAX);
    int fd = gs_open(folder, GS_OPEN_READ, NULL);
    if (fd < 0)
        return n;
    struct gs_file_info info;
    while (n < max && gs_read_folder(fd, &info) == 1) {
        if ((info.flags & GS_FLAG_FOLDER) || strcmp(info.name, GS_KEYBOARD_DEFAULT) == 0 ||
            strlen(info.name) >= GS_KEYBOARD_NAME_MAX)
            continue;
        strlcpy(names[n++], info.name, GS_KEYBOARD_NAME_MAX);
    }
    gs_close(fd);
    return n;
}

void gs_keyboard_dispose(gs_keyboard *kb) { free(kb); }

const char *gs_keyboard_name(const gs_keyboard *kb) { return kb ? kb->name : ""; }

static bool small_letter(u32 c)
{
    return (c >= 'a' && c <= 'z') || (c >= 0xe0 && c <= 0xfe && c != 0xf7);
}

static u32 tie(const gs_keyboard *kb, u32 accent, u32 letter)
{
    for (int i = 0; i < kb->tie_count; i++)
        if (kb->ties[i].dead == accent && kb->ties[i].letter == letter)
            return kb->ties[i].result;
    return 0;
}

int gs_keyboard_type(const gs_keyboard *kb, struct gs_typing *t, u16 key, u32 mods, u32 out[2])
{
    if (!kb || key > 0xff || gs_key_is_modifier(key))
        return 0;                                  /* a modifier on its own leaves a dead key waiting */
    if (mods & (GS_MOD_CTRL | GS_MOD_SYSTEM)) {
        t->dead = 0;
        return 0;                                  /* a shortcut */
    }
    int level = (mods & GS_MOD_ALT ? 2 : 0) | (mods & GS_MOD_SHIFT ? 1 : 0);
    if ((mods & GS_MOD_CAPS) && !(mods & GS_MOD_SHIFT) && small_letter(kb->keys[key][level]))
        level |= 1;
    u32 c = kb->keys[key][level];
    u32 waiting = t->dead;
    t->dead = 0;

    if (!c)
        return 0;                                  /* types nothing (an arrow, say): a waiting accent is dropped */
    if (c & DEAD) {
        c &= ~DEAD;
        if (!waiting) {
            t->dead = c;
            return 0;
        }
        out[0] = waiting;                          /* the same accent twice types it; another types the first */
        if (waiting == c)
            return 1;
        t->dead = c;
        return 1;
    }
    if (!waiting) {
        out[0] = c;
        return 1;
    }
    u32 joined = tie(kb, waiting, c);
    if (joined) {
        out[0] = joined;
        return 1;
    }
    if (c == ' ') {
        out[0] = waiting;
        return 1;
    }
    out[0] = waiting;
    out[1] = c;
    return 2;
}

bool gs_key_is_modifier(u16 key)
{
    return key == GS_USB_CAPS_LOCK || (key >= 0xe0 && key <= 0xe7);
}

u32 gs_key_modifier(u16 key)
{
    switch (key) {
    case GS_USB_LEFT_SHIFT: case GS_USB_RIGHT_SHIFT: return GS_MOD_SHIFT;
    case GS_USB_LEFT_CTRL:  case GS_USB_RIGHT_CTRL:  return GS_MOD_CTRL;
    case GS_USB_LEFT_ALT:   case GS_USB_RIGHT_ALT:   return GS_MOD_ALT;
    case GS_USB_LEFT_SYSTEM: case GS_USB_RIGHT_SYSTEM: return GS_MOD_SYSTEM;
    default: return 0;
    }
}

const char *gs_key_name(u16 key, char *buf, int size)
{
    static const struct { u16 key; const char *name; } names[] = {
        { 0x28, "Return" }, { 0x29, "Esc" }, { 0x2a, "Backspace" }, { 0x2b, "Tab" },
        { 0x2c, "Space" }, { 0x39, "Caps Lock" }, { 0x46, "Print Screen" },
        { 0x47, "Scroll Lock" }, { 0x48, "Pause" }, { 0x49, "Insert" }, { 0x4a, "Home" },
        { 0x4b, "Page Up" }, { 0x4c, "Delete" }, { 0x4d, "End" }, { 0x4e, "Page Down" },
        { 0x4f, "Right" }, { 0x50, "Left" }, { 0x51, "Down" }, { 0x52, "Up" },
        { 0x53, "Num Lock" }, { 0x58, "Keypad Enter" }, { 0x65, "Menu" }, { 0x66, "Power" },
        { 0x7f, "Mute" }, { 0x80, "Volume Up" }, { 0x81, "Volume Down" },
        { 0xe0, "Left Ctrl" }, { 0xe1, "Left Shift" }, { 0xe2, "Left Alt" },
        { 0xe3, "Left System" }, { 0xe4, "Right Ctrl" }, { 0xe5, "Right Shift" },
        { 0xe6, "Right Alt" }, { 0xe7, "Right System" },
    };
    for (usize i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        if (names[i].key == key)
            return names[i].name;
    /* Letters, figures and symbols are named as printed on a US
     * keyboard: the key's place, whatever the layout types there. */
    static const char symbols[] = "-=[]\\#;'`,./";    /* 0x2d to 0x38 */
    if (size >= 12) {
        if (key >= 0x04 && key <= 0x1d) {
            buf[0] = (char)('A' + key - 0x04);
            buf[1] = 0;
            return buf;
        }
        if (key >= 0x1e && key <= 0x27) {
            buf[0] = key == 0x27 ? '0' : (char)('1' + key - 0x1e);
            buf[1] = 0;
            return buf;
        }
        if (key >= 0x2d && key <= 0x38) {
            buf[0] = symbols[key - 0x2d];
            buf[1] = 0;
            return buf;
        }
        if (key >= 0x59 && key <= 0x62) {
            snprintf(buf, (usize)size, "Keypad %c", key == 0x62 ? '0' : '1' + key - 0x59);
            return buf;
        }
        if (key == 0x64)
            return "ISO key";
    }
    if (key >= 0x3a && key <= 0x45)
        snprintf(buf, (usize)size, "F%u", key - 0x3a + 1);
    else if (key >= 0x68 && key <= 0x73)
        snprintf(buf, (usize)size, "F%u", key - 0x68 + 13);
    else
        snprintf(buf, (usize)size, "Key 0x%02x", key);
    return buf;
}

int gs_utf8(u32 c, char *b)
{
    int n;
    if (c < 0x80)        { b[0] = (char)c; n = 1; }
    else if (c < 0x800)  { b[0] = (char)(0xc0 | c >> 6); b[1] = (char)(0x80 | (c & 0x3f)); n = 2; }
    else if (c < 0x10000) {
        b[0] = (char)(0xe0 | c >> 12); b[1] = (char)(0x80 | ((c >> 6) & 0x3f));
        b[2] = (char)(0x80 | (c & 0x3f)); n = 3;
    } else {
        b[0] = (char)(0xf0 | c >> 18); b[1] = (char)(0x80 | ((c >> 12) & 0x3f));
        b[2] = (char)(0x80 | ((c >> 6) & 0x3f)); b[3] = (char)(0x80 | (c & 0x3f)); n = 4;
    }
    b[n] = 0;
    return n;
}

/* ---- What a terminal sends for a key (keyboard.h) ----
 * The same codes the window server types into the consoles. */
static int special_bytes(u16 code, u32 m, char *b)
{
    int x = 1 + (m & GS_MOD_SHIFT ? 1 : 0) + (m & GS_MOD_ALT ? 2 : 0) + (m & GS_MOD_CTRL ? 4 : 0);
    char letter = 0;
    int tilde = 0;
    switch (code) {
    case 0x52: letter = 'A'; break;              /* Up */
    case 0x51: letter = 'B'; break;              /* Down */
    case 0x4f: letter = 'C'; break;              /* Right */
    case 0x50: letter = 'D'; break;              /* Left */
    case 0x4a: letter = 'H'; break;              /* Home */
    case 0x4d: letter = 'F'; break;              /* End */
    case 0x49: tilde = 2; break;                 /* Insert */
    case 0x4c: tilde = 3; break;                 /* Delete */
    case 0x4b: tilde = 5; break;                 /* Page Up */
    case 0x4e: tilde = 6; break;                 /* Page Down */
    case GS_USB_ESCAPE:    b[0] = 0x1b; return 1;
    case GS_USB_BACKSPACE: b[0] = 0x7f; return 1;   /* as a Mac's Terminal sends it */
    case GS_USB_TAB:
        if (m & GS_MOD_SHIFT) { memcpy(b, "\x1b[Z", 3); return 3; }
        b[0] = '\t';
        return 1;
    default:
        return 0;
    }
    if (letter)
        return x > 1 ? snprintf(b, 16, "\x1b[1;%d%c", x, letter) : snprintf(b, 16, "\x1b[%c", letter);
    return x > 1 ? snprintf(b, 16, "\x1b[%d;%d~", tilde, x) : snprintf(b, 16, "\x1b[%d~", tilde);
}

int gs_key_terminal(u16 key, u32 mods, const u32 *chars, int n, char out[16])
{
    int len = 0;
    if (mods & GS_MOD_CTRL) {
        /* Ctrl and a letter is its control code (Ctrl-C is 3), Ctrl-Space 0. */
        if (key >= 0x04 && key <= 0x1d && !(mods & (GS_MOD_ALT | GS_MOD_SYSTEM)))
            out[len++] = (char)(key - 0x04 + 1);
        else if (key == 0x2d && !(mods & (GS_MOD_ALT | GS_MOD_SYSTEM)))
            out[len++] = 0x1f;           /* Ctrl-minus, as terminals send it (the shell's history) */
        else if (key == GS_USB_SPACE)
            out[len++] = 0;
        else
            len = special_bytes(key, mods, out);
    } else if ((len = special_bytes(key, mods, out)) == 0) {
        for (int i = 0; i < n && len < 12; i++)
            len += gs_utf8(chars[i], out + len);
    }
    return len;
}
