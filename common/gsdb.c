/* A small database: records found by a key, kept sorted. See gsdb.h. */

#include "gsdb.h"
#include "gs_api.h"

#if __STDC_HOSTED__
#include <stdlib.h>
#else
void *malloc(usize bytes);
void *realloc(void *p, usize bytes);
void  free(void *p);
#endif

/* One stored record: the fields' text follows, each ended by a 0. */
struct gsdb_rec {
    int count;
    char *field[GSDB_FIELDS_MAX];
};

static usize text_len(const char *s)
{
    usize n = 0;
    while (s[n])
        n++;
    return n;
}

static char lower(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }

/* Ignoring capitals; for clashes and for the sort order. */
static int compare_nocase(const char *a, const char *b)
{
    for (;; a++, b++) {
        unsigned char x = (unsigned char)lower(*a), y = (unsigned char)lower(*b);
        if (x != y)
            return x < y ? -1 : 1;
        if (!x)
            return 0;
    }
}

static int compare_exact(const char *a, const char *b)
{
    for (;; a++, b++) {
        unsigned char x = (unsigned char)*a, y = (unsigned char)*b;
        if (x != y)
            return x < y ? -1 : 1;
        if (!x)
            return 0;
    }
}

/* The sort order: ignoring capitals, then exactly. */
static int compare_keys(const char *a, const char *b)
{
    int c = compare_nocase(a, b);
    return c ? c : compare_exact(a, b);
}

/* Where a key is, or would go: the first place whose key isn't less. */
static usize place_for(const struct gsdb *db, const char *key, bool nocase)
{
    usize lo = 0, hi = db->count;
    while (lo < hi) {
        usize mid = lo + (hi - lo) / 2;
        const char *k = db->recs[mid]->field[0];
        int c = nocase ? compare_nocase(k, key) : compare_keys(k, key);
        if (c < 0)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo;
}

void gsdb_init(struct gsdb *db)
{
    db->recs = NULL;
    db->count = db->room = 0;
}

void gsdb_free(struct gsdb *db)
{
    for (usize i = 0; i < db->count; i++)
        free(db->recs[i]);
    free(db->recs);
    gsdb_init(db);
}

/* How long a field is once written, with \t, \n, \r and \\ escaped. */
static usize written_len(const char *s)
{
    usize n = 0;
    for (; *s; s++)
        n += (*s == '\t' || *s == '\n' || *s == '\r' || *s == '\\') ? 2 : 1;
    return n;
}

/* A copy of a record, in one block. */
static int make_rec(const struct gsdb_record *r, struct gsdb_rec **out)
{
    if (r->count < 1 || r->count > GSDB_FIELDS_MAX || !r->field[0] || !r->field[0][0])
        return GS_ERR_BAD_NAME;
    usize size = sizeof(struct gsdb_rec), line = 0;
    for (int i = 0; i < r->count; i++) {
        const char *f = r->field[i] ? r->field[i] : "";
        size += text_len(f) + 1;
        line += written_len(f) + 1;
    }
    if (line > GSDB_LINE_MAX)
        return GS_ERR_BAD_NAME;
    struct gsdb_rec *rec = malloc(size);
    if (!rec)
        return GS_ERR_NO_MEMORY;
    char *p = (char *)(rec + 1);
    rec->count = r->count;
    for (int i = 0; i < r->count; i++) {
        const char *f = r->field[i] ? r->field[i] : "";
        usize n = text_len(f);
        rec->field[i] = p;
        for (usize j = 0; j <= n; j++)
            p[j] = f[j];
        p += n + 1;
    }
    *out = rec;
    return GS_OK;
}

static int insert_at(struct gsdb *db, usize place, struct gsdb_rec *rec)
{
    if (db->count == db->room) {
        usize room = db->room ? db->room * 2 : 32;
        struct gsdb_rec **bigger = realloc(db->recs, room * sizeof(*bigger));
        if (!bigger)
            return GS_ERR_NO_MEMORY;
        db->recs = bigger;
        db->room = room;
    }
    for (usize i = db->count; i > place; i--)
        db->recs[i] = db->recs[i - 1];
    db->recs[place] = rec;
    db->count++;
    return GS_OK;
}

int gsdb_add(struct gsdb *db, const struct gsdb_record *r, usize *place)
{
    struct gsdb_rec *rec;
    int err = make_rec(r, &rec);
    if (err)
        return err;
    usize at = place_for(db, rec->field[0], false);
    if (at < db->count && !compare_exact(db->recs[at]->field[0], rec->field[0])) {
        free(rec);
        return GS_ERR_EXISTS;
    }
    if ((err = insert_at(db, at, rec))) {
        free(rec);
        return err;
    }
    if (place)
        *place = at;
    return GS_OK;
}

int gsdb_replace(struct gsdb *db, const struct gsdb_record *r, usize *place)
{
    struct gsdb_rec *rec;
    int err = make_rec(r, &rec);
    if (err)
        return err;
    i64 at = gsdb_find(db, rec->field[0]);
    if (at < 0) {
        free(rec);
        return GS_ERR_NOT_FOUND;
    }
    free(db->recs[at]);
    db->recs[at] = rec;
    if (place)
        *place = (usize)at;
    return GS_OK;
}

void gsdb_remove(struct gsdb *db, usize place)
{
    if (place >= db->count)
        return;
    free(db->recs[place]);
    for (usize i = place; i + 1 < db->count; i++)
        db->recs[i] = db->recs[i + 1];
    db->count--;
}

i64 gsdb_find(const struct gsdb *db, const char *key)
{
    usize at = place_for(db, key, false);
    return at < db->count && !compare_exact(db->recs[at]->field[0], key) ? (i64)at : -1;
}

i64 gsdb_find_nocase(const struct gsdb *db, const char *key)
{
    usize at = place_for(db, key, true);
    return at < db->count && !compare_nocase(db->recs[at]->field[0], key) ? (i64)at : -1;
}

i64 gsdb_find_field(const struct gsdb *db, int n, const char *value, usize from)
{
    for (usize i = from; i < db->count; i++)
        if (n >= 0 && n < db->recs[i]->count && !compare_exact(db->recs[i]->field[n], value))
            return (i64)i;
    return -1;
}

void gsdb_get(const struct gsdb *db, usize place, struct gsdb_record *out)
{
    out->count = 0;
    if (place >= db->count)
        return;
    const struct gsdb_rec *rec = db->recs[place];
    out->count = rec->count;
    for (int i = 0; i < rec->count; i++)
        out->field[i] = rec->field[i];
}

/* ---- The file ---- */

static const char header[] =
    "# GS/OS 64 database: one record per line, fields between tabs\n";

int gsdb_parse(struct gsdb *db, const char *text, usize len)
{
    char *line = malloc(GSDB_LINE_MAX + 1);
    if (!line)
        return GS_ERR_NO_MEMORY;
    int err = GS_OK;
    for (usize i = 0; i < len && !err;) {
        usize end = i;
        while (end < len && text[end] != '\n')
            end++;
        usize n = end - i;
        const char *src = text + i;
        i = end + 1;
        if (n && src[n - 1] == '\r')
            n--;
        if (!n || src[0] == '#')
            continue;
        if (n > GSDB_LINE_MAX) {
            err = GS_ERR_BAD_FILE;
            break;
        }

        /* Split at tabs, undoing the escapes, in place in `line`. */
        struct gsdb_record r = { 1, { line } };
        usize o = 0;
        for (usize j = 0; j < n; j++) {
            char c = src[j];
            if (c == '\t') {
                line[o++] = '\0';
                if (r.count == GSDB_FIELDS_MAX) {
                    err = GS_ERR_BAD_FILE;
                    break;
                }
                r.field[r.count++] = line + o;
                continue;
            }
            if (c == '\\' && j + 1 < n) {
                c = src[++j];
                c = c == 't' ? '\t' : c == 'n' ? '\n' : c == 'r' ? '\r' : c;
            }
            line[o++] = c;
        }
        line[o] = '\0';
        if (err)
            break;
        err = gsdb_add(db, &r, NULL);
        if (err == GS_ERR_EXISTS || err == GS_ERR_BAD_NAME)
            err = GS_ERR_BAD_FILE;
    }
    free(line);
    if (err)
        gsdb_free(db);
    return err;
}

char *gsdb_text(const struct gsdb *db, usize *len)
{
    usize size = sizeof(header) - 1;
    for (usize i = 0; i < db->count; i++)
        for (int f = 0; f < db->recs[i]->count; f++)
            size += written_len(db->recs[i]->field[f]) + 1;
    char *text = malloc(size + 1);
    if (!text)
        return NULL;
    usize o = 0;
    for (usize i = 0; header[i]; i++)
        text[o++] = header[i];
    for (usize i = 0; i < db->count; i++) {
        const struct gsdb_rec *rec = db->recs[i];
        for (int f = 0; f < rec->count; f++) {
            for (const char *s = rec->field[f]; *s; s++) {
                char c = *s;
                if (c == '\t' || c == '\n' || c == '\r' || c == '\\') {
                    text[o++] = '\\';
                    c = c == '\t' ? 't' : c == '\n' ? 'n' : c == '\r' ? 'r' : '\\';
                }
                text[o++] = c;
            }
            text[o++] = f + 1 < rec->count ? '\t' : '\n';
        }
    }
    text[o] = '\0';
    *len = o;
    return text;
}
