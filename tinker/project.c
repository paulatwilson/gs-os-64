/* Tinker projects: see project.h. Text only, no files. */

#include "project.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* One `key = value` line of the settings standard (editor-spec). False
 * for a blank line or a # comment. Spaces round both are dropped. */
static bool split(const char *line, usize len, const char **key, usize *klen, const char **val, usize *vlen)
{
    usize s = 0;
    while (s < len && (line[s] == ' ' || line[s] == '\t'))
        s++;
    if (s == len || line[s] == '#' || line[s] == '\r')
        return false;
    usize eq = s;
    while (eq < len && line[eq] != '=')
        eq++;
    if (eq == len)
        return false;
    usize ke = eq;
    while (ke > s && (line[ke - 1] == ' ' || line[ke - 1] == '\t'))
        ke--;
    usize v = eq + 1, ve = len;
    while (v < ve && (line[v] == ' ' || line[v] == '\t'))
        v++;
    while (ve > v && (line[ve - 1] == ' ' || line[ve - 1] == '\t' || line[ve - 1] == '\r'))
        ve--;
    *key = line + s;
    *klen = ke - s;
    *val = line + v;
    *vlen = ve - v;
    return true;
}

static bool is(const char *key, usize klen, const char *want)
{
    return strlen(want) == klen && memcmp(key, want, klen) == 0;
}

static void put(char *dst, usize size, const char *val, usize vlen)
{
    snprintf(dst, size, "%.*s", (int)vlen, val);
}

/* A whole number up to a million; false if it isn't one. */
static bool number(const char **at, const char *end, unsigned *out)
{
    const char *s = *at;
    unsigned n = 0;
    if (s == end || *s < '0' || *s > '9')
        return false;
    while (s < end && *s >= '0' && *s <= '9') {
        n = n * 10 + (unsigned)(*s++ - '0');
        if (n > 1000000)
            return false;
    }
    *at = s;
    *out = n;
    return true;
}

/* "licence 3 name": 3 and "name", or false. */
static bool licence_key(const char *key, usize klen, unsigned *n, const char **part, usize *plen)
{
    const char *end = key + klen, *s = key + 8;
    if (klen < 10 || memcmp(key, "licence ", 8) != 0 || !number(&s, end, n) || s == end || *s != ' ')
        return false;
    *part = s + 1;
    *plen = (usize)(end - s - 1);
    return true;
}

const char *tk_project_read(const char *text, usize len, struct tk_project *p, char *why, usize why_size)
{
    memset(p, 0, sizeof(*p));
    for (usize i = 0; i < len;) {
        usize e = i;
        while (e < len && text[e] != '\n')
            e++;
        const char *key, *val;
        usize klen, vlen;
        unsigned n;
        const char *part;
        usize plen;
        bool ok = split(text + i, e - i, &key, &klen, &val, &vlen);
        i = e < len ? e + 1 : e;
        if (!ok)
            continue;
        if (is(key, klen, "name")) {
            put(p->name, sizeof(p->name), val, vlen);
        } else if (is(key, klen, "id")) {
            put(p->id, sizeof(p->id), val, vlen);
        } else if (is(key, klen, "description")) {
            put(p->description, sizeof(p->description), val, vlen);
        } else if (is(key, klen, "copyright")) {
            put(p->copyright, sizeof(p->copyright), val, vlen);
        } else if (is(key, klen, "version")) {
            const char *s = val, *end = val + vlen;
            if (!number(&s, end, &p->major) || s == end || *s++ != '.' || !number(&s, end, &p->minor) ||
                s == end || *s++ != '.' || !number(&s, end, &p->build) || s != end) {
                snprintf(why, why_size, "project.info: the version must be three numbers, like 1.0.0 (it says %.*s)",
                         (int)(vlen > 40 ? 40 : vlen), val);
                return why;
            }
        } else if (licence_key(key, klen, &n, &part, &plen)) {
            if (n < 1 || n > TK_PROJECT_LICENCES)
                continue;
            struct tk_licence *l = &p->licence[n - 1];
            if (is(part, plen, "name"))
                put(l->name, sizeof(l->name), val, vlen);
            else if (is(part, plen, "file"))
                put(l->file, sizeof(l->file), val, vlen);
        }
    }
    if (!p->name[0])
        return "project.info has no name (name = Space Rocks, say)";
    if (strchr(p->name, '/'))
        return "project.info: the name can't have a / in it";
    while (p->licence_count < TK_PROJECT_LICENCES && p->licence[p->licence_count].name[0])
        p->licence_count++;
    return NULL;
}

void tk_project_bump(struct tk_project *p, enum tk_bump how)
{
    if (how == TK_BUMP_MAJOR) {
        p->major++;
        p->minor = p->build = 0;
    } else if (how == TK_BUMP_MINOR) {
        p->minor++;
        p->build = 0;
    } else if (how == TK_BUMP_BUILD) {
        p->build++;
    }
}

/* Writing text that might not fit: o goes past size if it doesn't. */
struct out {
    char *b;
    usize size, o;
};

static void add(struct out *w, const char *s, usize n)
{
    if (w->o + n < w->size)
        memcpy(w->b + w->o, s, n);
    w->o += n;
}

static void addf(struct out *w, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

static void addf(struct out *w, const char *fmt, ...)
{
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    if (n > 0)
        add(w, line, (usize)n < sizeof(line) ? (usize)n : sizeof(line) - 1);
}

static usize finish(struct out *w)
{
    if (w->o >= w->size)
        return 0;
    w->b[w->o] = '\0';
    return w->o;
}

usize tk_project_with_version(const char *text, usize len, const struct tk_project *p, char *out, usize size)
{
    struct out w = { out, size, 0 };
    bool done = false;
    for (usize i = 0; i < len;) {
        usize e = i;
        while (e < len && text[e] != '\n')
            e++;
        const char *key, *val;
        usize klen, vlen;
        bool setting = split(text + i, e - i, &key, &klen, &val, &vlen);
        if (setting && is(key, klen, "version")) {
            if (!done)
                addf(&w, "version = %u.%u.%u\n", p->major, p->minor, p->build);
            done = true;
        } else {
            add(&w, text + i, e - i);
            add(&w, "\n", 1);
            if (setting && is(key, klen, "id") && !done) {
                addf(&w, "version = %u.%u.%u\n", p->major, p->minor, p->build);
                done = true;
            }
        }
        i = e < len ? e + 1 : e;
    }
    if (!done)
        addf(&w, "version = %u.%u.%u\n", p->major, p->minor, p->build);
    return finish(&w);
}

usize tk_project_package_info(const struct tk_project *p, const char *binary, char *out, usize size)
{
    struct out w = { out, size, 0 };
    addf(&w, "# %s, made by tinker from its project.info\n", p->name);
    addf(&w, "binary = %s\n", binary);
    addf(&w, "name = %s\n", p->name);
    if (p->id[0])
        addf(&w, "id = %s\n", p->id);
    addf(&w, "version = %u.%u.%u\n", p->major, p->minor, p->build);
    if (p->description[0])
        addf(&w, "description = %s\n", p->description);
    if (p->copyright[0])
        addf(&w, "copyright = %s\n", p->copyright);
    for (unsigned i = 0; i < p->licence_count; i++) {
        addf(&w, "licence %u name = %s\n", i + 1, p->licence[i].name);
        if (p->licence[i].file[0])
            addf(&w, "licence %u file = Licences/Licence %u.txt\n", i + 1, i + 1);
    }
    return finish(&w);
}

usize tk_project_new_info(const char *name, const char *id, char *out, usize size)
{
    struct out w = { out, size, 0 };
    addf(&w, "# %s: a Tinker project (docs/workshop-spec.md, \"The project folder\")\n", name);
    addf(&w, "name = %s\n", name);
    addf(&w, "id = %s\n", id);
    addf(&w, "version = 1.0.0\n");
    addf(&w, "description = \n");
    addf(&w, "copyright = \n");
    return finish(&w);
}

bool tk_import_name_ok(const char *name)
{
    if (!name[0] || name[0] == '/')
        return false;
    for (const char *s = name; *s;) {
        const char *e = strchr(s, '/');
        usize n = e ? (usize)(e - s) : strlen(s);
        if (n == 0 || (n == 1 && s[0] == '.') || (n == 2 && s[0] == '.' && s[1] == '.'))
            return false;
        s += n;
        if (*s == '/')
            s++;
        if (e && !*s)
            return false;                   /* ends with / */
    }
    return true;
}
