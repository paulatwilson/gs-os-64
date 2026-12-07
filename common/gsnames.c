/* Names and aliases: the rules. See gsnames.h and docs/names-spec.md. */

#include <stdarg.h>
#include "gsnames.h"
#include "gs_api.h"
#include "format.h"

#if __STDC_HOSTED__
#include <stdlib.h>
#else
void *malloc(usize bytes);
void  free(void *p);
#endif

/* ---- Small text helpers (this file is built for programs and mkvol) ---- */

static usize text_len(const char *s)
{
    usize n = 0;
    while (s[n])
        n++;
    return n;
}

static char lower(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }

static bool same(const char *a, const char *b)
{
    for (; *a && *a == *b; a++, b++)
        ;
    return *a == *b;
}

static bool same_nocase(const char *a, const char *b)
{
    for (; *a && lower(*a) == lower(*b); a++, b++)
        ;
    return lower(*a) == lower(*b);
}

static void copy(char *out, usize size, const char *s, usize n)
{
    if (n >= size)
        n = size - 1;
    for (usize i = 0; i < n; i++)
        out[i] = s[i];
    out[n] = '\0';
}

static void number_text(u64 n, char out[24])
{
    char tmp[24];
    int i = 0;
    do {
        tmp[i++] = (char)('0' + n % 10);
        n /= 10;
    } while (n);
    int o = 0;
    while (i)
        out[o++] = tmp[--i];
    out[o] = '\0';
}

struct buf { char *p; usize size, at; };

static void put(char c, void *ctx)
{
    struct buf *b = ctx;
    if (b->at + 1 < b->size)
        b->p[b->at++] = c;
}

static void say(const struct gsnames_report *r, bool is_new, const char *fmt, ...)
{
    if (!r || !r->say)
        return;
    char text[1400];
    struct buf b = { text, sizeof(text), 0 };
    va_list ap;
    va_start(ap, fmt);
    vformat(put, &b, fmt, ap);
    va_end(ap);
    text[b.at] = '\0';
    r->say(r->ctx, text, is_new);
}

/* ---- The rules ---- */

static const char *const reserved[] = {
    "prefix", "pre", "home", "hom", "exit", "logout", "bye", NULL
};

bool gsnames_reserved(const char *name)
{
    for (int i = 0; reserved[i]; i++)
        if (same_nocase(name, reserved[i]))
            return true;
    return false;
}

bool gsnames_alias_ok(const char *a)
{
    usize n = text_len(a);
    if (n < 2 || n > GSNAMES_ALIAS_MAX || !(a[0] >= 'a' && a[0] <= 'z'))
        return false;
    for (usize i = 0; i < n; i++)
        if (!((a[i] >= 'a' && a[i] <= 'z') || (a[i] >= '0' && a[i] <= '9') || a[i] == '-'))
            return false;
    return !gsnames_reserved(a);
}

const char *gsnames_place_text(int place)
{
    return place == GSNAMES_COMMANDS ? "System/Commands" :
           place == GSNAMES_UTILITIES ? "System/Utilities" :
           place == GSNAMES_APPS ? "Apps" : "Home/Apps";
}

static bool id_ok(const char *v)
{
    usize n = 0;
    for (; (v[n] >= '0' && v[n] <= '9') || (lower(v[n]) >= 'a' && lower(v[n]) <= 'f'); n++)
        ;
    return n == 16 && !v[n];
}

/* ---- Reading package.info (the settings standard: name = value) ---- */

static bool is_space(char c) { return c == ' ' || c == '\t' || c == '\r'; }

/* Is this line "key = value"? Then point *v at the value (trimmed). */
static bool setting(const char *line, usize len, const char *key, const char **v, usize *vlen)
{
    usize i = 0;
    while (i < len && is_space(line[i]))
        i++;
    usize k = 0;
    for (; key[k]; k++, i++)
        if (i >= len || lower(line[i]) != key[k])
            return false;
    while (i < len && is_space(line[i]))
        i++;
    if (i >= len || line[i] != '=')
        return false;
    i++;
    while (i < len && is_space(line[i]))
        i++;
    while (len > i && is_space(line[len - 1]))
        len--;
    *v = line + i;
    *vlen = len - i;
    return true;
}

static void add_alias(struct gsnames_package *p, const char *a, usize n,
                      const struct gsnames_report *r)
{
    char alias[64];
    copy(alias, sizeof(alias), a, n);
    if (n >= sizeof(alias) || !gsnames_alias_ok(alias)) {
        say(r, true, "%s: alias \"%s\" skipped: use a-z, 0-9 and -, starting with a letter, "
            "2 to 16 characters, and not a shell command", p->path, alias);
        return;
    }
    for (int i = 0; i < p->alias_count; i++)
        if (same_nocase(p->aliases[i], alias))
            return;                     /* said twice */
    if (p->alias_count == GSNAMES_ALIASES_MAX) {
        say(r, true, "%s: alias \"%s\" skipped: at most %d aliases", p->path, alias,
            GSNAMES_ALIASES_MAX);
        return;
    }
    copy(p->aliases[p->alias_count++], GSNAMES_ALIAS_MAX + 1, alias, n);
}

bool gsnames_read_info(const char *text, usize len, const char *path, int place,
                       struct gsnames_package *out, const struct gsnames_report *r)
{
    out->place = place;
    out->alias_count = 0;
    out->id[0] = out->name[0] = '\0';
    copy(out->path, sizeof(out->path), path, text_len(path));

    bool binary = false;
    for (usize i = 0; i < len;) {
        usize e = i;
        while (e < len && text[e] != '\n')
            e++;
        const char *line = text + i, *v;
        usize n = e - i, vlen;
        i = e + 1;
        if (setting(line, n, "binary", &v, &vlen))
            binary = vlen > 0;
        else if (setting(line, n, "name", &v, &vlen))
            copy(out->name, sizeof(out->name), v, vlen);
        else if (setting(line, n, "id", &v, &vlen))
            copy(out->id, sizeof(out->id), v, vlen);
        else if (setting(line, n, "aliases", &v, &vlen)) {
            for (usize j = 0; j < vlen;) {
                while (j < vlen && (v[j] == ' ' || v[j] == ',' || v[j] == '\t'))
                    j++;
                usize s = j;
                while (j < vlen && v[j] != ' ' && v[j] != ',' && v[j] != '\t')
                    j++;
                if (j > s)
                    add_alias(out, v + s, j - s, r);
            }
        }
    }
    if (!binary) {
        say(r, true, "%s: package.info has no \"binary =\" line, so it can't run", path);
        return false;
    }
    if (!out->name[0]) {
        const char *slash = path;
        for (const char *c = path; *c; c++)
            if (*c == '/')
                slash = c + 1;
        copy(out->name, sizeof(out->name), slash, text_len(slash));
    }
    if (!id_ok(out->id)) {
        if (out->id[0])
            say(r, true, "%s: id \"%s\" isn't 16 hex digits, so its path is used instead",
                path, out->id);
        copy(out->id, sizeof(out->id), "path:", 5);
        copy(out->id + 5, sizeof(out->id) - 5, path, text_len(path));
    }
    return true;
}

bool gsnames_info_value(const char *text, usize len, const char *key, char *out, usize size)
{
    out[0] = '\0';
    for (usize i = 0; i < len;) {
        usize e = i;
        while (e < len && text[e] != '\n')
            e++;
        const char *v;
        usize vlen;
        bool found = setting(text + i, e - i, key, &v, &vlen);
        i = e + 1;
        if (found) {
            copy(out, size, v, vlen);
            return true;
        }
    }
    return false;
}

/* ---- Updating a list ---- */

struct update {
    struct gsdb *old, fresh;
    const struct gsdb *system;
    const struct gsnames_package *pkgs;
    usize count;
    u64 now;
    const struct gsnames_report *r;
    int new_clashes;
    int err;
};

/* Which line of list is item (from 0), or -1? (Clash fields hold one
 * id or path per line, as ids made from paths may have spaces.) */
static i64 line_index(const char *list, const char *item)
{
    usize n = text_len(item);
    i64 line = 0;
    for (const char *p = list; *p; line++) {
        const char *e = p;
        while (*e && *e != '\n')
            e++;
        if ((usize)(e - p) == n) {
            usize i = 0;
            while (i < n && p[i] == item[i])
                i++;
            if (i == n)
                return line;
        }
        p = *e ? e + 1 : e;
    }
    return -1;
}

bool gsnames_line(const char *list, usize n, char *out, usize size)
{
    out[0] = '\0';
    const char *p = list;
    for (usize line = 0; *p; line++) {
        const char *e = p;
        while (*e && *e != '\n')
            e++;
        if (line == n) {
            copy(out, size, p, (usize)(e - p));
            return true;
        }
        p = *e ? e + 1 : e;
    }
    return false;
}

/* When a clash was found, from an old record's "clash found" field:
 * "0" (not known) for a list from before step 8, or a missing line. */
static void old_found(const struct gsdb_record *o, usize line, char found[24])
{
    if (o->count <= GSNAMES_F_CLASH_FOUND ||
        !gsnames_line(o->field[GSNAMES_F_CLASH_FOUND], line, found, 24) || !found[0])
        copy(found, 24, "0", 1);
}

/* Was this clash already known at the last update? found says when it
 * was first found: then, or now if it's new. */
static bool clash_known(struct update *u, const char *name, const char *owner_id,
                        const char *other_id, char found[24])
{
    number_text(u->now, found);
    i64 at = gsdb_find(u->old, name);           /* the same name exactly, */
    if (at < 0)
        at = gsdb_find_nocase(u->old, name);    /* or in other capitals */
    if (at < 0)
        return false;
    struct gsdb_record o;
    gsdb_get(u->old, (usize)at, &o);
    if (!GSNAMES_RECORD_OK(o.count) || !same(o.field[GSNAMES_F_ID], owner_id))
        return false;
    i64 line = line_index(o.field[GSNAMES_F_CLASH_ID], other_id);
    if (line < 0)
        return false;
    old_found(&o, (usize)line, found);
    return true;
}

/* A line added to a clash field, if there's room. */
static bool add_line(char *out, usize size, const char *list, const char *item)
{
    usize a = text_len(list), b = text_len(item);
    if (a + b + 2 > size)
        return false;
    copy(out, size, list, a);
    if (a)
        out[a++] = '\n';
    copy(out + a, size - a, item, b);
    return true;
}

/* Give a package one of the names it wants, or note the clash. */
static void claim(struct update *u, const struct gsnames_package *p, const char *name,
                  bool is_alias)
{
    if (u->err)
        return;
    struct gsdb_record o;
    i64 at = gsdb_find(&u->fresh, name);        /* the same name exactly, */
    if (at < 0)
        at = gsdb_find_nocase(&u->fresh, name); /* or in other capitals */
    if (at >= 0) {
        gsdb_get(&u->fresh, (usize)at, &o);
        if (same(o.field[GSNAMES_F_ID], p->id)) {
            /* Its own name in other capitals ("defrag" for Defrag) is
             * fine: typing is case sensitive. */
            if (gsdb_find(&u->fresh, name) >= 0)
                return;                 /* it has it already */
            goto add;
        }
        /* Taken by a package that comes first. Every other package
         * that wants it is noted on the owner's record. */
        char found[24];
        bool known = clash_known(u, name, o.field[GSNAMES_F_ID], p->id, found);
        if (!known)
            u->new_clashes++;
        say(u->r, !known, "%s wants the name \"%s\", which %s already has", p->path, name,
            o.field[GSNAMES_F_PATH]);
        /* Records made below always have every field. */
        static char ids[GSDB_LINE_MAX], paths[GSDB_LINE_MAX], dates[GSDB_LINE_MAX];
        if (o.count == GSNAMES_FIELDS && line_index(o.field[GSNAMES_F_CLASH_ID], p->id) < 0 &&
            add_line(ids, sizeof(ids) / 2, o.field[GSNAMES_F_CLASH_ID], p->id) &&
            add_line(paths, sizeof(paths) / 2, o.field[GSNAMES_F_CLASH_PATH], p->path) &&
            add_line(dates, sizeof(dates) / 4, o.field[GSNAMES_F_CLASH_FOUND], found)) {
            struct gsdb_record c = o;
            c.field[GSNAMES_F_CLASH_ID] = ids;
            c.field[GSNAMES_F_CLASH_PATH] = paths;
            c.field[GSNAMES_F_CLASH_FOUND] = dates;
            if (gsdb_replace(&u->fresh, &c, NULL) == GS_ERR_NO_MEMORY)
                u->err = GS_ERR_NO_MEMORY;  /* too long: the clash is still reported */
        }
        return;
    }

add:;
    /* Kept from last time if it's the same package: when it was first
     * seen, and the person's answer. */
    char first[24], found[24] = "";
    const char *mine = "", *clash_id = "", *clash_path = "";
    number_text(u->now, first);
    at = gsdb_find_nocase(u->old, name);
    bool same_owner = false;
    if (at >= 0) {
        gsdb_get(u->old, (usize)at, &o);
        same_owner = GSNAMES_RECORD_OK(o.count) && same(o.field[GSNAMES_F_ID], p->id);
        if (same_owner)
            copy(first, sizeof(first), o.field[GSNAMES_F_FIRST_SEEN],
                 text_len(o.field[GSNAMES_F_FIRST_SEEN]));
    }

    /* A personal app wanting a name from the system list. */
    if (u->system && (at = gsdb_find_nocase(u->system, name)) >= 0) {
        struct gsdb_record s;
        gsdb_get(u->system, (usize)at, &s);
        if (GSNAMES_RECORD_OK(s.count)) {
            clash_id = s.field[GSNAMES_F_ID];
            clash_path = s.field[GSNAMES_F_PATH];
            bool known = same_owner && line_index(o.field[GSNAMES_F_CLASH_ID], clash_id) == 0;
            if (known) {
                mine = o.field[GSNAMES_F_MINE];
                old_found(&o, 0, found);
            } else {
                u->new_clashes++;
                number_text(u->now, found);
            }
            bool command = same(s.field[GSNAMES_F_PLACE], gsnames_place_text(GSNAMES_COMMANDS));
            bool utility = same(s.field[GSNAMES_F_PLACE], gsnames_place_text(GSNAMES_UTILITIES));
            say(u->r, !known, command ?
                "%s wants the name \"%s\", which the system command %s has" : utility ?
                "%s wants the name \"%s\", which the system app %s has" :
                "%s wants the name \"%s\", which %s in /Apps has for everyone",
                p->path, name, clash_path);
        }
    }

    struct gsdb_record rec = { GSNAMES_FIELDS, {
        name, is_alias ? "alias" : "name", p->id, p->path, gsnames_place_text(p->place),
        first, clash_id, clash_path, mine, found } };
    u->err = gsdb_add(&u->fresh, &rec, NULL);
}

/* Every name a package wants: its full name, then its aliases. With
 * `owned`, only those it had at the last update (so old owners keep
 * their names); without, the rest. */
static void claim_all(struct update *u, const struct gsnames_package *p, bool owned)
{
    for (int k = -1; k < p->alias_count; k++) {
        const char *name = k < 0 ? p->name : p->aliases[k];
        if (k >= 0 && same(name, p->name))
            continue;
        if (k < 0 && gsnames_reserved(name))
            continue;                   /* reported already */
        i64 at = gsdb_find_nocase(u->old, name);
        bool had = false;
        if (at >= 0) {
            struct gsdb_record o;
            gsdb_get(u->old, (usize)at, &o);
            had = GSNAMES_RECORD_OK(o.count) && same(o.field[GSNAMES_F_ID], p->id);
        }
        if (had == owned)
            claim(u, p, name, k >= 0);
    }
}

int gsnames_update(struct gsdb *list, const struct gsnames_package *pkgs, usize count,
                   const struct gsdb *system, u64 now, const struct gsnames_report *r)
{
    struct update u = { list, { NULL, 0, 0 }, system, pkgs, count, now, r, 0, GS_OK };
    bool *skip = count ? malloc(count) : NULL;
    if (count && !skip)
        return GS_ERR_NO_MEMORY;

    /* Two packages with the same id are one app: the first is used. */
    for (usize i = 0; i < count; i++) {
        skip[i] = false;
        for (usize j = 0; j < i && !skip[i]; j++)
            if (!skip[j] && same(pkgs[i].id, pkgs[j].id)) {
                skip[i] = true;
                say(r, true, "%s has the same id as %s, so it's left out", pkgs[i].path,
                    pkgs[j].path);
            }
        if (!skip[i] && gsnames_reserved(pkgs[i].name))
            say(r, true, "%s: its name \"%s\" is kept for the shell, so only its "
                "aliases are used", pkgs[i].path, pkgs[i].name);
    }

    /* Place by place, in priority order. In each, the packages that had
     * a name keep it first; then the rest, in order. */
    for (int place = GSNAMES_COMMANDS; place <= GSNAMES_HOME_APPS; place++)
        for (int owned = 1; owned >= 0; owned--)
            for (usize i = 0; i < count; i++)
                if (!skip[i] && pkgs[i].place == place)
                    claim_all(&u, &pkgs[i], owned);
    free(skip);

    if (u.err) {
        gsdb_free(&u.fresh);
        return u.err;
    }
    gsdb_free(list);
    *list = u.fresh;
    return u.new_clashes;
}
