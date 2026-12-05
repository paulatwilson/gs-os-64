/* JSON: GS/OS 64's own reader (see json.h).
 *
 * A plain "recursive descent" reader: one small function per kind of
 * value, each reading its own part of the text and calling the others for
 * what's inside, no deeper than GS_JSON_DEEPEST. Every step checks it's
 * still inside the text before looking, so a file cut short or full of
 * rubbish is refused, never read past.
 *
 * Values go into one growing list of nodes. Decoded strings (and the
 * text of numbers) go into one buffer, made big enough for the whole text
 * at the start: decoding only ever shortens a string, so it can't run
 * out. Built to the standard, RFC 8259. */

#include "gs.h"
#include "json.h"

struct node {
    u8  type;
    int first, last, next;     /* children and the next sibling, -1 if none */
    int count;
    u32 key;                   /* in strings, for an object's members; 0 if none */
    u32 value;                 /* in strings: a string's text, or a number's */
};

struct gs_json {
    struct node *nodes;
    int count, room;
    char *strings;             /* offset 0 is an empty string, standing for "none" */
    u32 used, size;
};

struct reader {
    const char *text;
    u64 at, length;
    int depth;
    gs_json *j;
    char *why;
    int why_size;
    bool failed;
};

static int line_of(const struct reader *r)
{
    int line = 1;
    for (u64 i = 0; i < r->at && i < r->length; i++)
        if (r->text[i] == '\n')
            line++;
    return line;
}

static int fail(struct reader *r, const char *what)
{
    if (!r->failed && r->why && r->why_size > 0)
        snprintf(r->why, (usize)r->why_size, "line %d: %s", line_of(r), what);
    r->failed = true;
    return -1;
}

static void skip_space(struct reader *r)
{
    while (r->at < r->length) {
        char c = r->text[r->at];
        if (c != ' ' && c != '\t' && c != '\n' && c != '\r')
            break;
        r->at++;
    }
}

static int peek(struct reader *r)
{
    return r->at < r->length ? (u8)r->text[r->at] : -1;
}

static int new_node(struct reader *r, u8 type)
{
    gs_json *j = r->j;
    if (j->count == j->room) {
        int room = j->room ? j->room * 2 : 64;
        struct node *n = realloc(j->nodes, (usize)room * sizeof(struct node));
        if (!n)
            return fail(r, "not enough memory");
        j->nodes = n;
        j->room = room;
    }
    struct node *n = &j->nodes[j->count];
    *n = (struct node){ type, -1, -1, -1, 0, 0, 0 };
    return j->count++;
}

static void add_child(gs_json *j, int parent, int child)
{
    struct node *p = &j->nodes[parent];
    if (p->last < 0)
        p->first = child;
    else
        j->nodes[p->last].next = child;
    p->last = child;
    p->count++;
}

static void put_byte(gs_json *j, u8 c)
{
    j->strings[j->used++] = (char)c;      /* room was made at the start */
}

static void put_utf8(gs_json *j, u32 c)
{
    if (c < 0x80)
        put_byte(j, (u8)c);
    else if (c < 0x800) {
        put_byte(j, (u8)(0xc0 | c >> 6));
        put_byte(j, (u8)(0x80 | (c & 0x3f)));
    } else if (c < 0x10000) {
        put_byte(j, (u8)(0xe0 | c >> 12));
        put_byte(j, (u8)(0x80 | ((c >> 6) & 0x3f)));
        put_byte(j, (u8)(0x80 | (c & 0x3f)));
    } else {
        put_byte(j, (u8)(0xf0 | c >> 18));
        put_byte(j, (u8)(0x80 | ((c >> 12) & 0x3f)));
        put_byte(j, (u8)(0x80 | ((c >> 6) & 0x3f)));
        put_byte(j, (u8)(0x80 | (c & 0x3f)));
    }
}

/* Four hex digits after \u. -1 if they aren't. */
static i64 hex4(struct reader *r)
{
    if (r->length - r->at < 4)
        return -1;
    u32 v = 0;
    for (int i = 0; i < 4; i++) {
        char c = r->text[r->at++];
        v <<= 4;
        if (c >= '0' && c <= '9') v |= (u32)(c - '0');
        else if (c >= 'a' && c <= 'f') v |= (u32)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') v |= (u32)(c - 'A' + 10);
        else return -1;
    }
    return v;
}

/* How long the UTF-8 character starting here is, if it's a proper one
 * (no overlong forms, no surrogates, nothing past U+10FFFF); 0 if not. */
static int utf8_ok(const u8 *s, u64 left)
{
    u8 c = s[0];
    if (c < 0x80)
        return 1;
    int n;
    u32 v, least;
    if ((c & 0xe0) == 0xc0)      { n = 2; v = c & 0x1f; least = 0x80; }
    else if ((c & 0xf0) == 0xe0) { n = 3; v = c & 0x0f; least = 0x800; }
    else if ((c & 0xf8) == 0xf0) { n = 4; v = c & 0x07; least = 0x10000; }
    else return 0;
    if (left < (u64)n)
        return 0;
    for (int i = 1; i < n; i++) {
        if ((s[i] & 0xc0) != 0x80)
            return 0;
        v = v << 6 | (s[i] & 0x3f);
    }
    if (v < least || v > 0x10ffff || (v >= 0xd800 && v <= 0xdfff))
        return 0;
    return n;
}

/* A string, at its opening quote. Returns its offset in strings, or -1. */
static i64 read_string(struct reader *r)
{
    gs_json *j = r->j;
    r->at++;                               /* the opening " */
    u32 start = j->used;
    for (;;) {
        if (r->at >= r->length)
            return fail(r, "a string has no closing \"");
        u8 c = (u8)r->text[r->at];
        if (c == '"') {
            r->at++;
            put_byte(j, 0);
            return start;
        }
        if (c < 0x20)
            return fail(r, "a string has a control character in it (write \\n, \\t and so on)");
        if (c != '\\') {
            int n = utf8_ok((const u8 *)r->text + r->at, r->length - r->at);
            if (!n)
                return fail(r, "a string isn't proper UTF-8");
            for (int i = 0; i < n; i++)
                put_byte(j, (u8)r->text[r->at++]);
            continue;
        }
        r->at++;                           /* the backslash */
        if (r->at >= r->length)
            return fail(r, "a string has no closing \"");
        char e = r->text[r->at++];
        switch (e) {
        case '"':  put_byte(j, '"'); break;
        case '\\': put_byte(j, '\\'); break;
        case '/':  put_byte(j, '/'); break;
        case 'b':  put_byte(j, '\b'); break;
        case 'f':  put_byte(j, '\f'); break;
        case 'n':  put_byte(j, '\n'); break;
        case 'r':  put_byte(j, '\r'); break;
        case 't':  put_byte(j, '\t'); break;
        case 'u': {
            i64 u = hex4(r);
            if (u < 0)
                return fail(r, "\\u needs four hex digits");
            if (u >= 0xd800 && u <= 0xdbff) {          /* the first half of a pair */
                if (r->length - r->at < 2 || r->text[r->at] != '\\' || r->text[r->at + 1] != 'u')
                    return fail(r, "a \\u character is missing its second half");
                r->at += 2;
                i64 low = hex4(r);
                if (low < 0xdc00 || low > 0xdfff)
                    return fail(r, "a \\u character is missing its second half");
                u = 0x10000 + ((u - 0xd800) << 10) + (low - 0xdc00);
            } else if (u >= 0xdc00 && u <= 0xdfff) {
                return fail(r, "a \\u character is only a second half");
            }
            if (u == 0)
                return fail(r, "\\u0000 (a zero character) isn't allowed");
            put_utf8(j, (u32)u);
            break;
        }
        default:
            return fail(r, "a string has an unknown \\ code");
        }
    }
}

static bool is_digit(int c) { return c >= '0' && c <= '9'; }

/* A number: -? (0 | 1-9 digits) (. digits)? ((e|E) (+|-)? digits)?
 * Its text is kept, to be worked out when asked for. */
static int read_number(struct reader *r)
{
    u64 start = r->at;
    if (peek(r) == '-')
        r->at++;
    if (peek(r) == '0')
        r->at++;
    else if (is_digit(peek(r)))
        while (is_digit(peek(r)))
            r->at++;
    else
        return fail(r, "expected a value");
    if (peek(r) == '.') {
        r->at++;
        if (!is_digit(peek(r)))
            return fail(r, "a number needs digits after its .");
        while (is_digit(peek(r)))
            r->at++;
    }
    if (peek(r) == 'e' || peek(r) == 'E') {
        r->at++;
        if (peek(r) == '+' || peek(r) == '-')
            r->at++;
        if (!is_digit(peek(r)))
            return fail(r, "a number needs digits after its e");
        while (is_digit(peek(r)))
            r->at++;
    }
    int n = new_node(r, GS_JSON_NUMBER);
    if (n < 0)
        return -1;
    gs_json *j = r->j;
    j->nodes[n].value = j->used;
    for (u64 i = start; i < r->at; i++)
        put_byte(j, (u8)r->text[i]);
    put_byte(j, 0);
    return n;
}

static bool word(struct reader *r, const char *w)
{
    usize n = strlen(w);
    if (r->length - r->at < n || memcmp(r->text + r->at, w, n) != 0)
        return false;
    r->at += n;
    return true;
}

static int read_value(struct reader *r);

static int read_array(struct reader *r)
{
    int a = new_node(r, GS_JSON_ARRAY);
    if (a < 0)
        return -1;
    r->at++;                               /* [ */
    skip_space(r);
    if (peek(r) == ']') {
        r->at++;
        return a;
    }
    for (;;) {
        int v = read_value(r);
        if (v < 0)
            return -1;
        add_child(r->j, a, v);
        skip_space(r);
        int c = peek(r);
        r->at++;
        if (c == ']')
            return a;
        if (c != ',') {
            r->at--;
            return fail(r, "expected , or ]");
        }
    }
}

static int read_object(struct reader *r)
{
    int o = new_node(r, GS_JSON_OBJECT);
    if (o < 0)
        return -1;
    r->at++;                               /* { */
    skip_space(r);
    if (peek(r) == '}') {
        r->at++;
        return o;
    }
    for (;;) {
        skip_space(r);
        if (peek(r) != '"')
            return fail(r, "expected a name in quotes");
        u64 key_at = r->at;
        i64 key = read_string(r);
        if (key < 0)
            return -1;
        gs_json *j = r->j;
        for (int c = j->nodes[o].first; c >= 0; c = j->nodes[c].next)
            if (strcmp(j->strings + j->nodes[c].key, j->strings + key) == 0) {
                r->at = key_at;
                return fail(r, "a name is used twice in one object");
            }
        skip_space(r);
        if (peek(r) != ':')
            return fail(r, "expected : after a name");
        r->at++;
        int v = read_value(r);
        if (v < 0)
            return -1;
        r->j->nodes[v].key = (u32)key;
        add_child(r->j, o, v);
        skip_space(r);
        int c = peek(r);
        r->at++;
        if (c == '}')
            return o;
        if (c != ',') {
            r->at--;
            return fail(r, "expected , or }");
        }
    }
}

static int read_value(struct reader *r)
{
    skip_space(r);
    int c = peek(r);
    if (c < 0)
        return fail(r, "the text ends where a value should be");
    int n;
    switch (c) {
    case '{':
    case '[':
        if (++r->depth > GS_JSON_DEEPEST)
            return fail(r, "nested too deeply");
        n = c == '{' ? read_object(r) : read_array(r);
        r->depth--;
        return n;
    case '"': {
        i64 s = read_string(r);
        if (s < 0)
            return -1;
        n = new_node(r, GS_JSON_STRING);
        if (n >= 0)
            r->j->nodes[n].value = (u32)s;
        return n;
    }
    case 't':
        if (word(r, "true")) return new_node(r, GS_JSON_TRUE);
        break;
    case 'f':
        if (word(r, "false")) return new_node(r, GS_JSON_FALSE);
        break;
    case 'n':
        if (word(r, "null")) return new_node(r, GS_JSON_NULL);
        break;
    default:
        return read_number(r);
    }
    return fail(r, "expected a value");
}

gs_json *gs_json_parse(const char *text, u64 length, char *why, int why_size)
{
    if (why && why_size > 0)
        why[0] = 0;
    if (length > GS_JSON_LONGEST) {
        if (why && why_size > 0)
            snprintf(why, (usize)why_size, "too big (over %u bytes)", GS_JSON_LONGEST);
        return NULL;
    }
    gs_json *j = calloc(1, sizeof(*j));
    if (!j) {
        if (why && why_size > 0)
            snprintf(why, (usize)why_size, "not enough memory");
        return NULL;
    }
    /* Decoded strings and numbers are never longer than their text, plus
     * a 0 at the end of each: twice the length always has room. */
    j->size = (u32)(length * 2 + 16);
    j->strings = malloc(j->size);
    if (!j->strings) {
        free(j);
        if (why && why_size > 0)
            snprintf(why, (usize)why_size, "not enough memory");
        return NULL;
    }
    j->strings[0] = 0;
    j->used = 1;

    struct reader r = { text, 0, length, 0, j, why, why_size, false };
    /* A UTF-8 mark at the start is allowed and skipped (RFC 8259 8.1). */
    if (length >= 3 && (u8)text[0] == 0xef && (u8)text[1] == 0xbb && (u8)text[2] == 0xbf)
        r.at = 3;
    int root = read_value(&r);
    if (root == 0) {
        skip_space(&r);
        if (r.at < r.length)
            fail(&r, "there's more after the end");
    }
    if (root != 0 || r.failed) {
        gs_json_dispose(j);
        return NULL;
    }
    return j;
}

gs_json *gs_json_read_file(const char *path, char *why, int why_size)
{
    struct gs_file_info info;
    int err = gs_info(path, &info);
    if (!err && info.size > GS_JSON_LONGEST)
        err = GS_ERR_TOO_BIG;
    char *text = NULL;
    if (!err) {
        text = malloc(info.size ? info.size : 1);
        if (!text)
            err = GS_ERR_NO_MEMORY;
    }
    if (!err) {
        int fd = gs_open(path, GS_OPEN_READ, NULL);
        if (fd < 0)
            err = fd;
        else {
            u64 got = 0;
            while (got < info.size) {
                i64 n = gs_read(fd, text + got, info.size - got);
                if (n <= 0) {
                    err = n < 0 ? (int)n : GS_ERR_IO;
                    break;
                }
                got += (u64)n;
            }
            gs_close(fd);
        }
    }
    if (err) {
        free(text);
        if (why && why_size > 0)
            snprintf(why, (usize)why_size, "%s", gs_error_text(err));
        return NULL;
    }
    gs_json *j = gs_json_parse(text, info.size, why, why_size);
    free(text);
    return j;
}

void gs_json_dispose(gs_json *j)
{
    if (!j)
        return;
    free(j->nodes);
    free(j->strings);
    free(j);
}

static const struct node *node_of(const gs_json *j, int n)
{
    return j && n >= 0 && n < j->count ? &j->nodes[n] : NULL;
}

int gs_json_type(const gs_json *j, int n)
{
    const struct node *x = node_of(j, n);
    return x ? x->type : 0;
}

int gs_json_count(const gs_json *j, int n)
{
    const struct node *x = node_of(j, n);
    return x ? x->count : 0;
}

int gs_json_first(const gs_json *j, int n)
{
    const struct node *x = node_of(j, n);
    return x ? x->first : -1;
}

int gs_json_next(const gs_json *j, int n)
{
    const struct node *x = node_of(j, n);
    return x ? x->next : -1;
}

const char *gs_json_key(const gs_json *j, int n)
{
    const struct node *x = node_of(j, n);
    return x && x->key ? j->strings + x->key : NULL;
}

int gs_json_member(const gs_json *j, int object, const char *key)
{
    if (gs_json_type(j, object) != GS_JSON_OBJECT || !key)
        return -1;
    for (int c = j->nodes[object].first; c >= 0; c = j->nodes[c].next)
        if (strcmp(j->strings + j->nodes[c].key, key) == 0)
            return c;
    return -1;
}

int gs_json_item(const gs_json *j, int array, int index)
{
    if (gs_json_type(j, array) != GS_JSON_ARRAY || index < 0)
        return -1;
    int c = j->nodes[array].first;
    while (c >= 0 && index-- > 0)
        c = j->nodes[c].next;
    return c;
}

const char *gs_json_string(const gs_json *j, int n)
{
    const struct node *x = node_of(j, n);
    return x && x->type == GS_JSON_STRING ? j->strings + x->value : NULL;
}

bool gs_json_number(const gs_json *j, int n, double *out)
{
    const struct node *x = node_of(j, n);
    if (!x || x->type != GS_JSON_NUMBER)
        return false;
    const char *s = j->strings + x->value;     /* already checked to be a JSON number */
    bool minus = *s == '-';
    if (minus)
        s++;
    double v = 0;
    while (is_digit(*s))
        v = v * 10 + (*s++ - '0');
    if (*s == '.') {
        s++;
        double place = 0.1;
        while (is_digit(*s)) {
            v += (*s++ - '0') * place;
            place /= 10;
        }
    }
    if (*s == 'e' || *s == 'E') {
        s++;
        bool down = *s == '-';
        if (*s == '+' || *s == '-')
            s++;
        int e = 0;
        while (is_digit(*s)) {
            if (e < 10000)
                e = e * 10 + (*s - '0');
            s++;
        }
        for (; e > 0 && v != 0; e--) {            /* stop once it overflows (past 10^308) or reaches 0 */
            v = down ? v / 10 : v * 10;
            if (v > 1e308 || v == 0)
                break;
        }
    }
    *out = minus ? -v : v;
    return true;
}

bool gs_json_whole(const gs_json *j, int n, i64 *out)
{
    const struct node *x = node_of(j, n);
    if (!x || x->type != GS_JSON_NUMBER)
        return false;
    const char *s = j->strings + x->value;
    bool minus = *s == '-';
    if (minus)
        s++;
    u64 v = 0;
    while (is_digit(*s)) {
        u64 d = (u64)(*s++ - '0');
        if (v > (0x7fffffffffffffffULL - d) / 10)
            return false;                          /* doesn't fit */
        v = v * 10 + d;
    }
    if (*s)
        return false;                              /* has a . or an e */
    *out = minus ? -(i64)v : (i64)v;
    return true;
}
