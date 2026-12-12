/* Tinker's linker: see link.h.
 *
 * Everything is kept in plain arrays, indexed by number: objects, each
 * with its sections and symbols (an ELF object's symbols keep their ELF
 * numbers, so fix-ups can name them directly). One table of global names
 * says where each is defined.
 *
 * Messages use only %s, %d, %lu and %lx, which libgs's formatter has. */

#include "link.h"
#include "elf.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SEC_UNDEF   (-1)            /* a symbol defined elsewhere */
#define SEC_ABS     (-2)            /* a symbol with a fixed value */
#define SEC_DROPPED (-3)            /* in a section we don't load (debug) */

enum bind { LOCAL, GLOBAL, WEAK };

struct reloc {
    u64 offset;
    u32 type;
    u32 sym;                        /* in the same object */
    i64 addend;
};

struct section {
    const char *name;
    enum lk_kind kind;
    const u8 *bytes;                /* NULL for zeroed data */
    u8 *owned;                      /* made sections own their bytes */
    char *owned_name;               /* ... and their name */
    u64 size, align;
    struct reloc *relocs;
    usize nrelocs, rroom;
    bool keep;
    u64 addr;                       /* after layout */
};

struct sym {
    const char *name;
    char *owned;
    int section;                    /* index, or SEC_ */
    u64 value;
    enum bind bind;
};

struct object {
    const char *name;
    char *owned;
    struct section *secs;
    usize nsecs, sroom;
    struct sym *syms;
    usize nsyms, yroom;
    bool loaded;                    /* part of the program (library members wait) */
};

/* A global name: where it's defined, and whether anyone needs it. */
enum gstate { G_UNDEF, G_WEAK, G_STRONG };
struct global {
    const char *name;               /* NULL: an empty slot */
    enum gstate state;
    int obj;                        /* where defined (G_WEAK, G_STRONG) */
    u32 sym;
    int user;                       /* an object that uses it, for messages */
    bool needed;                    /* a non-weak use */
};

struct linker {
    struct object *objs;
    usize nobjs, oroom;
    struct global *globals;         /* open addressing, a power of two */
    usize gcount, groom;
    char error[300];
    bool linked, keep_all;
    u64 data_base;
    usize code_len, data_len, zero_len;
};

/* ---- Small helpers ---- */

static bool fail(struct linker *lk, const char *what, const char *a, const char *b)
{
    if (!lk->error[0])
        snprintf(lk->error, sizeof(lk->error), what, a ? a : "", b ? b : "");
    return false;
}

static bool grow(struct linker *lk, void **items, usize *room, usize need, usize size)
{
    if (need <= *room)
        return true;
    usize n = *room ? *room * 2 : 16;
    while (n < need)
        n *= 2;
    void *p = realloc(*items, n * size);
    if (!p)
        return fail(lk, "out of memory%s%s", NULL, NULL);
    memset((u8 *)p + *room * size, 0, (n - *room) * size);
    *items = p;
    *room = n;
    return true;
}

static char *copy_text(const char *s)
{
    usize n = strlen(s) + 1;
    char *c = malloc(n);
    if (c)
        memcpy(c, s, n);
    return c;
}

static u16 rd16(const u8 *p) { return (u16)(p[0] | p[1] << 8); }
static u32 rd32(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }
static u64 rd64(const u8 *p) { return (u64)rd32(p) | (u64)rd32(p + 4) << 32; }
static void wr32(u8 *p, u32 v) { for (int i = 0; i < 4; i++) p[i] = (u8)(v >> (8 * i)); }
static void wr64(u8 *p, u64 v) { for (int i = 0; i < 8; i++) p[i] = (u8)(v >> (8 * i)); }

/* A string inside [base, base + size) that ends before the edge, or NULL. */
static const char *safe_string(const u8 *base, u64 size, u64 at)
{
    if (at >= size)
        return NULL;
    for (u64 i = at; i < size; i++)
        if (base[i] == 0)
            return (const char *)base + at;
    return NULL;
}

/* ---- The global table ---- */

static u32 hash(const char *s)
{
    u32 h = 2166136261u;                    /* FNV-1a */
    while (*s)
        h = (h ^ (u8)*s++) * 16777619u;
    return h;
}

/* The slot for a name: found, or (with add) made. NULL only when full and adding failed. */
static struct global *global(struct linker *lk, const char *name, bool add)
{
    if (add && (lk->gcount + 1) * 4 > lk->groom * 3) {
        usize n = lk->groom ? lk->groom * 2 : 256;
        struct global *t = calloc(n, sizeof(*t));
        if (!t) {
            fail(lk, "out of memory%s%s", NULL, NULL);
            return NULL;
        }
        for (usize i = 0; i < lk->groom; i++) {
            if (!lk->globals[i].name)
                continue;
            usize j = hash(lk->globals[i].name) & (n - 1);
            while (t[j].name)
                j = (j + 1) & (n - 1);
            t[j] = lk->globals[i];
        }
        free(lk->globals);
        lk->globals = t;
        lk->groom = n;
    }
    if (!lk->groom)
        return NULL;
    usize j = hash(name) & (lk->groom - 1);
    while (lk->globals[j].name) {
        if (strcmp(lk->globals[j].name, name) == 0)
            return &lk->globals[j];
        j = (j + 1) & (lk->groom - 1);
    }
    if (!add)
        return NULL;
    lk->globals[j] = (struct global){ .name = name, .state = G_UNDEF, .obj = -1, .user = -1 };
    lk->gcount++;
    return &lk->globals[j];
}

/* ---- Making a linker ---- */

struct linker *lk_new(void)
{
    return calloc(1, sizeof(struct linker));
}

void lk_free(struct linker *lk)
{
    if (!lk)
        return;
    for (usize i = 0; i < lk->nobjs; i++) {
        struct object *o = &lk->objs[i];
        for (usize s = 0; s < o->nsecs; s++) {
            free(o->secs[s].owned);
            free(o->secs[s].owned_name);
            free(o->secs[s].relocs);
        }
        for (usize s = 0; s < o->nsyms; s++)
            free(o->syms[s].owned);
        free(o->secs);
        free(o->syms);
        free(o->owned);
    }
    free(lk->objs);
    free(lk->globals);
    free(lk);
}

const char *lk_error(const struct linker *lk)
{
    return lk->error[0] ? lk->error : NULL;
}

void lk_keep_all(struct linker *lk)
{
    lk->keep_all = true;
}

static int new_object(struct linker *lk, const char *name, bool loaded)
{
    if (!grow(lk, (void **)&lk->objs, &lk->oroom, lk->nobjs + 1, sizeof(struct object)))
        return -1;
    struct object *o = &lk->objs[lk->nobjs];
    memset(o, 0, sizeof(*o));
    o->owned = copy_text(name);
    if (!o->owned) {
        fail(lk, "out of memory%s%s", NULL, NULL);
        return -1;
    }
    o->name = o->owned;
    o->loaded = loaded;
    return (int)lk->nobjs++;
}

static bool add_reloc(struct linker *lk, struct section *s, struct reloc r)
{
    if (!grow(lk, (void **)&s->relocs, &s->rroom, s->nrelocs + 1, sizeof(struct reloc)))
        return false;
    s->relocs[s->nrelocs++] = r;
    return true;
}

/* ---- Reading clang's object files (ELF, relocatable) ---- */

#define SHT_PROGBITS 1
#define SHT_SYMTAB   2
#define SHT_RELA     4
#define SHT_NOBITS   8
#define SHT_REL      9
#define SHF_WRITE    1
#define SHF_ALLOC    2
#define SHF_EXEC     4
#define SHN_ABS      0xfff1
#define SHN_COMMON   0xfff2
#define SHN_LORESERVE 0xff00

static bool read_object(struct linker *lk, int index, const u8 *d, usize len)
{
    struct object *o = &lk->objs[index];
    const char *n = o->name;
    if (len < 64 || memcmp(d, "\x7f" "ELF", 4) != 0 || d[4] != 2 || d[5] != 1)
        return fail(lk, "%s: not a 64-bit ELF file%s", n, NULL);
    if (rd16(d + 16) != 1 || rd16(d + 18) != 183)
        return fail(lk, "%s: not an ARM64 object file%s", n, NULL);
    u64 shoff = rd64(d + 40);
    u16 shentsize = rd16(d + 58), shnum = rd16(d + 60), shstrndx = rd16(d + 62);
    if (shentsize != 64 || shoff > len || (u64)shnum * 64 > len - shoff || shstrndx >= shnum)
        return fail(lk, "%s: damaged section table%s", n, NULL);

    /* Every section's place must be inside the file. */
    const u8 *sh = d + shoff;
    for (u16 i = 0; i < shnum; i++) {
        const u8 *h = sh + (usize)i * 64;
        u64 off = rd64(h + 24), size = rd64(h + 32);
        if (rd32(h + 4) != SHT_NOBITS && (off > len || size > len - off))
            return fail(lk, "%s: a section runs off the end%s", n, NULL);
    }
    const u8 *strs_h = sh + (usize)shstrndx * 64;
    const u8 *names = d + rd64(strs_h + 24);
    u64 names_size = rd64(strs_h + 32);

    /* Sections we load: their number in our list, or -1. */
    int *map = calloc(shnum ? shnum : 1, sizeof(int));
    if (!map)
        return fail(lk, "out of memory%s%s", NULL, NULL);
    int symtab = -1;
    for (u16 i = 0; i < shnum; i++) {
        const u8 *h = sh + (usize)i * 64;
        u32 type = rd32(h + 4);
        u64 flags = rd64(h + 8), align = rd64(h + 48);
        map[i] = -1;
        const char *sname = safe_string(names, names_size, rd32(h));
        if (!sname) {
            free(map);
            return fail(lk, "%s: a section with a damaged name%s", n, NULL);
        }
        if (type == SHT_SYMTAB) {
            if (symtab >= 0) {
                free(map);
                return fail(lk, "%s: two symbol tables%s", n, NULL);
            }
            symtab = i;
        }
        if (type == SHT_REL) {
            free(map);
            return fail(lk, "%s: REL fix-ups aren't supported (only RELA)%s", n, NULL);
        }
        if (!(flags & SHF_ALLOC))
            continue;                       /* debug information and the like */
        if (strncmp(sname, ".note", 5) == 0 || strcmp(sname, ".comment") == 0)
            continue;                       /* as user.ld: thrown away */
        if (type != SHT_PROGBITS && type != SHT_NOBITS) {
            free(map);                      /* e.g. .init_array: never silently dropped */
            return fail(lk, "%s: section %s is of a kind we don't load", n, sname);
        }
        if (align == 0)
            align = 1;
        if (align & (align - 1) || align > 4096) {
            free(map);
            return fail(lk, "%s: section %s has an alignment we can't keep", n, sname);
        }
        if (!grow(lk, (void **)&o->secs, &o->sroom, o->nsecs + 1, sizeof(struct section))) {
            free(map);
            return false;
        }
        struct section *s = &o->secs[o->nsecs];
        s->name = sname;
        s->kind = type == SHT_NOBITS ? LK_ZERO : flags & SHF_EXEC ? LK_CODE :
                  flags & SHF_WRITE ? LK_DATA : LK_RODATA;
        s->bytes = type == SHT_NOBITS ? NULL : d + rd64(h + 24);
        s->size = rd64(h + 32);
        s->align = align;
        map[i] = (int)o->nsecs++;
    }

    /* Symbols, keeping their ELF numbers. */
    if (symtab < 0) {
        free(map);
        return true;                        /* nothing named: nothing to link to */
    }
    const u8 *st_h = sh + (usize)symtab * 64;
    u32 strtab = rd32(st_h + 40);
    if (rd64(st_h + 56) != 24 || rd64(st_h + 32) % 24 || strtab >= shnum) {
        free(map);
        return fail(lk, "%s: damaged symbol table%s", n, NULL);
    }
    const u8 *syms = d + rd64(st_h + 24);
    usize nsyms = (usize)(rd64(st_h + 32) / 24);
    const u8 *str_h = sh + (usize)strtab * 64;
    const u8 *strs = d + rd64(str_h + 24);
    u64 strs_size = rd64(str_h + 32);
    if (!grow(lk, (void **)&o->syms, &o->yroom, nsyms ? nsyms : 1, sizeof(struct sym))) {
        free(map);
        return false;
    }
    o->nsyms = nsyms;
    for (usize i = 0; i < nsyms; i++) {
        const u8 *e = syms + i * 24;
        struct sym *y = &o->syms[i];
        y->name = safe_string(strs, strs_size, rd32(e));
        if (!y->name) {
            free(map);
            return fail(lk, "%s: a symbol with a damaged name%s", n, NULL);
        }
        u8 info = e[4];
        u16 shndx = rd16(e + 6);
        y->value = rd64(e + 8);
        y->bind = info >> 4 == 1 ? GLOBAL : info >> 4 == 2 ? WEAK : LOCAL;
        if (i == 0 || shndx == 0)
            y->section = SEC_UNDEF;
        else if (shndx == SHN_ABS)
            y->section = SEC_ABS;
        else if (shndx == SHN_COMMON) {
            free(map);
            return fail(lk, "%s: %s is a common symbol: build with -fno-common", n, y->name);
        } else if (shndx >= SHN_LORESERVE || shndx >= shnum) {
            free(map);
            return fail(lk, "%s: symbol %s is in no section we know", n, y->name);
        } else
            y->section = map[shndx] >= 0 ? map[shndx] : SEC_DROPPED;
        if (y->section >= 0 && y->value > o->secs[y->section].size) {
            free(map);
            return fail(lk, "%s: symbol %s is past the end of its section", n, y->name);
        }
    }

    /* Fix-ups, for the sections we load. */
    for (u16 i = 0; i < shnum; i++) {
        const u8 *h = sh + (usize)i * 64;
        if (rd32(h + 4) != SHT_RELA)
            continue;
        u32 target = rd32(h + 44);
        if (target >= shnum || map[target] < 0)
            continue;                       /* fix-ups for debug information */
        if (rd32(h + 40) != (u32)symtab || rd64(h + 56) != 24 || rd64(h + 32) % 24) {
            free(map);
            return fail(lk, "%s: damaged fix-up table%s", n, NULL);
        }
        struct section *s = &o->secs[map[target]];
        const u8 *r = d + rd64(h + 24);
        for (u64 k = 0; k < rd64(h + 32) / 24; k++, r += 24) {
            u64 info = rd64(r + 8);
            struct reloc rel = { rd64(r), (u32)info, (u32)(info >> 32), (i64)rd64(r + 16) };
            if (rel.sym >= nsyms || rel.offset > s->size || s->size - rel.offset < 4) {
                free(map);
                return fail(lk, "%s: a fix-up in %s points outside", n, s->name);
            }
            if (!add_reloc(lk, s, rel)) {
                free(map);
                return false;
            }
        }
    }
    free(map);
    return true;
}

bool lk_add_object(struct linker *lk, const char *name, const u8 *data, usize len)
{
    if (lk->linked)
        return fail(lk, "already linked%s%s", NULL, NULL);
    int i = new_object(lk, name, true);
    return i >= 0 && read_object(lk, i, data, len);
}

/* ---- Libraries (ar archives, as llvm-ar makes them) ---- */

static u64 decimal(const u8 *p, int n, bool *ok)
{
    u64 v = 0;
    int i = 0;
    for (; i < n && p[i] >= '0' && p[i] <= '9'; i++)
        v = v * 10 + (u64)(p[i] - '0');
    for (; i < n; i++)
        if (p[i] != ' ')
            *ok = false;
    return v;
}

bool lk_add_archive(struct linker *lk, const char *name, const u8 *d, usize len)
{
    if (lk->linked)
        return fail(lk, "already linked%s%s", NULL, NULL);
    if (len < 8 || memcmp(d, "!<arch>\n", 8) != 0)
        return fail(lk, "%s: not a library (ar archive)%s", name, NULL);
    const u8 *longnames = NULL;
    u64 longnames_size = 0;
    usize pos = 8;
    while (pos < len) {
        if (len - pos < 60 || d[pos + 58] != '`' || d[pos + 59] != '\n')
            return fail(lk, "%s: damaged library%s", name, NULL);
        const u8 *h = d + pos;
        bool ok = true;
        u64 size = decimal(h + 48, 10, &ok);
        usize body = pos + 60;
        if (!ok || size > len - body)
            return fail(lk, "%s: damaged library%s", name, NULL);

        char member[128];
        member[0] = 0;
        if (h[0] == '/' && h[1] == '/') {
            longnames = d + body;
            longnames_size = size;
        } else if (h[0] == '/' && h[1] >= '0' && h[1] <= '9') {
            bool ok2 = true;
            u64 at = decimal(h + 1, 15, &ok2);
            if (!ok2 || !longnames || at >= longnames_size)
                return fail(lk, "%s: damaged library names%s", name, NULL);
            usize k = 0;
            while (at + k < longnames_size && longnames[at + k] != '/' && longnames[at + k] != '\n' &&
                   k < sizeof(member) - 1) {
                member[k] = (char)longnames[at + k];
                k++;
            }
            member[k] = 0;
        } else if (h[0] != '/') {
            usize k = 0;
            while (k < 16 && h[k] != '/' && h[k] != ' ') {
                member[k] = (char)h[k];
                k++;
            }
            member[k] = 0;
        }
        /* Members that are object files wait until something needs them. */
        if (member[0] && size >= 4 && memcmp(d + body, "\x7f" "ELF", 4) == 0) {
            char full[300];
            snprintf(full, sizeof(full), "%s(%s)", name, member);
            int i = new_object(lk, full, false);
            if (i < 0 || !read_object(lk, i, d + body, (usize)size))
                return false;
        }
        pos = body + (usize)size + (size & 1);
    }
    return true;
}

/* ---- Pieces made by Tinker ---- */

int lk_made_object(struct linker *lk, const char *name)
{
    return lk->linked ? -1 : new_object(lk, name, true);
}

static struct object *made(struct linker *lk, int obj)
{
    if (obj < 0 || (usize)obj >= lk->nobjs || lk->linked) {
        fail(lk, "no such made object%s%s", NULL, NULL);
        return NULL;
    }
    return &lk->objs[obj];
}

int lk_made_section(struct linker *lk, int obj, enum lk_kind kind, const char *name,
                    const void *bytes, usize len, u32 align)
{
    struct object *o = made(lk, obj);
    if (!o)
        return -1;
    if (align == 0)
        align = 1;
    if (align & (align - 1) || align > 4096) {
        fail(lk, "section %s: bad alignment%s", name, NULL);
        return -1;
    }
    if (!grow(lk, (void **)&o->secs, &o->sroom, o->nsecs + 1, sizeof(struct section)))
        return -1;
    struct section *s = &o->secs[o->nsecs];
    memset(s, 0, sizeof(*s));
    char *nm = copy_text(name);
    if (!nm) {
        fail(lk, "out of memory%s%s", NULL, NULL);
        return -1;
    }
    s->owned = NULL;
    if (kind != LK_ZERO && len) {
        s->owned = malloc(len);
        if (!s->owned) {
            free(nm);
            fail(lk, "out of memory%s%s", NULL, NULL);
            return -1;
        }
        memcpy(s->owned, bytes, len);
    }
    s->name = s->owned_name = nm;
    s->kind = kind;
    s->bytes = s->owned;
    s->size = len;
    s->align = align;
    return (int)o->nsecs++;
}

/* A symbol in a made object by name, or a new undefined one. -1 if out of memory. */
static int made_sym(struct linker *lk, struct object *o, const char *name)
{
    for (usize i = 0; i < o->nsyms; i++)
        if (o->syms[i].name[0] && strcmp(o->syms[i].name, name) == 0)
            return (int)i;
    if (!grow(lk, (void **)&o->syms, &o->yroom, o->nsyms + 1, sizeof(struct sym)))
        return -1;
    char *nm = copy_text(name);
    if (!nm) {
        fail(lk, "out of memory%s%s", NULL, NULL);
        return -1;
    }
    o->syms[o->nsyms] = (struct sym){ .name = nm, .owned = nm, .section = SEC_UNDEF, .bind = GLOBAL };
    return (int)o->nsyms++;
}

bool lk_made_symbol(struct linker *lk, int obj, const char *name, int section, u64 offset, bool global)
{
    struct object *o = made(lk, obj);
    if (!o)
        return false;
    if (!name[0] || section < 0 || (usize)section >= o->nsecs || offset > o->secs[section].size)
        return fail(lk, "symbol %s: no such place%s", name, NULL);
    int i = made_sym(lk, o, name);
    if (i < 0)
        return false;
    struct sym *y = &o->syms[i];
    if (y->section != SEC_UNDEF)
        return fail(lk, "%s: defined twice in %s", name, o->name);
    y->section = section;
    y->value = offset;
    y->bind = global ? GLOBAL : LOCAL;
    return true;
}

bool lk_made_fixup(struct linker *lk, int obj, int section, u64 offset, u32 type,
                   const char *symbol, i64 addend)
{
    struct object *o = made(lk, obj);
    if (!o)
        return false;
    if (!symbol[0] || section < 0 || (usize)section >= o->nsecs ||
        offset > o->secs[section].size || o->secs[section].size - offset < 4)
        return fail(lk, "fix-up for %s: no such place%s", symbol, NULL);
    int i = made_sym(lk, o, symbol);
    return i >= 0 && add_reloc(lk, &o->secs[section], (struct reloc){ offset, type, (u32)i, addend });
}

/* A line of lk_made_lines: 16 bytes of hex, or a few numbers past a name. */
#define MADE_LINE 160

void lk_made_lines(const struct linker *lk, int obj, void (*fn)(void *ctx, const char *line), void *ctx)
{
    static const char *const kinds[] = { "code", "rodata", "data", "zero" };
    char line[MADE_LINE];
    if (obj < 0 || (usize)obj >= lk->nobjs)
        return;
    const struct object *o = &lk->objs[obj];
    for (usize i = 0; i < o->nsecs; i++) {
        const struct section *s = &o->secs[i];
        snprintf(line, sizeof(line), "section %lx %s %s align %lx size %lx", (unsigned long)i, kinds[s->kind],
                 s->name, (unsigned long)s->align, (unsigned long)s->size);
        fn(ctx, line);
        /* Code an instruction a line; other bytes 16 a line. */
        u64 step = s->kind == LK_CODE ? 4 : 16;
        for (u64 at = 0; s->bytes && at < s->size; at += step) {
            usize n = (usize)snprintf(line, sizeof(line), "%lx", (unsigned long)at);
            if (s->kind == LK_CODE && s->size - at >= 4) {
                snprintf(line + n, sizeof(line) - n, " %lx", (unsigned long)rd32(s->bytes + at));
                fn(ctx, line);
                continue;
            }
            for (u64 b = at; b < at + step && b < s->size && n + 4 < sizeof(line); b++)
                n += (usize)snprintf(line + n, sizeof(line) - n, " %lx", (unsigned long)s->bytes[b]);
            fn(ctx, line);
        }
    }
    for (usize i = 0; i < o->nsyms; i++) {
        const struct sym *y = &o->syms[i];
        if (y->section < 0)
            continue;
        usize room = strlen(y->name) + MADE_LINE;
        char *text = malloc(room);
        if (!text)
            return;
        snprintf(text, room, "symbol %s section %lx at %lx %s", y->name, (unsigned long)y->section,
                 (unsigned long)y->value, y->bind == LOCAL ? "local" : "global");
        fn(ctx, text);
        free(text);
    }
    for (usize i = 0; i < o->nsecs; i++) {
        const struct section *s = &o->secs[i];
        for (usize j = 0; j < s->nrelocs; j++) {
            const struct reloc *r = &s->relocs[j];
            usize room = strlen(o->syms[r->sym].name) + MADE_LINE;
            char *text = malloc(room);
            if (!text)
                return;
            snprintf(text, room, "fixup section %lx at %lx type %lx %s %lx", (unsigned long)i,
                     (unsigned long)r->offset, (unsigned long)r->type, o->syms[r->sym].name,
                     (unsigned long)r->addend);
            fn(ctx, text);
            free(text);
        }
    }
}

/* ---- Finding where names are defined ---- */

static bool add_globals(struct linker *lk, int index)
{
    struct object *o = &lk->objs[index];
    for (usize i = 0; i < o->nsyms; i++) {
        struct sym *y = &o->syms[i];
        if (y->bind == LOCAL || !y->name[0])
            continue;
        struct global *g = global(lk, y->name, true);
        if (!g)
            return false;
        if (y->section == SEC_UNDEF) {
            if (y->bind == GLOBAL)
                g->needed = true;
            if (g->user < 0)
                g->user = index;
            continue;
        }
        if (y->section == SEC_DROPPED)
            return fail(lk, "%s: %s is defined in a section that isn't loaded", o->name, y->name);
        bool strong = y->bind == GLOBAL;
        if (g->state == G_STRONG && strong)
            return fail(lk, "%s is defined twice (and in %s)", y->name, o->name);
        if (g->state == G_STRONG || (g->state == G_WEAK && !strong))
            continue;
        g->state = strong ? G_STRONG : G_WEAK;
        g->obj = index;
        g->sym = (u32)i;
    }
    return true;
}

/* Does this waiting library member define a name that's needed? */
static bool wanted(struct linker *lk, struct object *o)
{
    for (usize i = 0; i < o->nsyms; i++) {
        struct sym *y = &o->syms[i];
        bool defined = y->section >= 0 || y->section == SEC_ABS;
        if (y->bind == LOCAL || !defined)
            continue;
        struct global *g = global(lk, y->name, false);
        if (g && g->state == G_UNDEF && g->needed)
            return true;
    }
    return false;
}

static bool resolve(struct linker *lk)
{
    for (usize i = 0; i < lk->nobjs; i++)
        if (lk->objs[i].loaded && !add_globals(lk, (int)i))
            return false;
    for (bool more = true; more;) {
        more = false;
        for (usize i = 0; i < lk->nobjs; i++) {
            struct object *o = &lk->objs[i];
            if (o->loaded || !wanted(lk, o))
                continue;
            o->loaded = true;
            if (!add_globals(lk, (int)i))
                return false;
            more = true;
        }
    }
    for (usize j = 0; j < lk->groom; j++) {
        struct global *g = &lk->globals[j];
        if (g->name && g->state == G_UNDEF && g->needed)
            return fail(lk, "undefined: %s (used by %s)", g->name,
                        g->user >= 0 ? lk->objs[g->user].name : "?");
    }
    return true;
}

/* Where a symbol really is: its object and section, or a fixed value.
 * Returns false for a weak name nobody defined (its value is 0). */
static bool target(struct linker *lk, int obj, u32 sym, int *tobj, int *tsec, u64 *value)
{
    struct sym *y = &lk->objs[obj].syms[sym];
    if (y->bind != LOCAL && y->name[0]) {
        struct global *g = global(lk, y->name, false);
        if (g && g->state != G_UNDEF) {
            obj = g->obj;
            y = &lk->objs[obj].syms[g->sym];
        } else {
            *tobj = -1;
            *tsec = SEC_ABS;
            *value = 0;
            return false;
        }
    }
    *tobj = obj;
    *tsec = y->section;
    *value = y->value;
    return true;
}

/* ---- Keeping only what's reachable ---- */

static bool keep_from(struct linker *lk, int obj, int sec)
{
    /* A list of sections still to look through. */
    usize room = 64, count = 0;
    int (*todo)[2] = malloc(room * sizeof(*todo));
    if (!todo)
        return fail(lk, "out of memory%s%s", NULL, NULL);
    lk->objs[obj].secs[sec].keep = true;
    todo[count][0] = obj;
    todo[count][1] = sec;
    count++;
    while (count) {
        count--;
        int o = todo[count][0], s = todo[count][1];
        struct section *x = &lk->objs[o].secs[s];
        for (usize r = 0; r < x->nrelocs; r++) {
            int to, ts;
            u64 v;
            target(lk, o, x->relocs[r].sym, &to, &ts, &v);
            if (ts == SEC_DROPPED) {
                free(todo);
                return fail(lk, "%s: %s uses something in a section that isn't loaded",
                            lk->objs[o].name, x->name);
            }
            if (ts < 0 || lk->objs[to].secs[ts].keep)
                continue;
            lk->objs[to].secs[ts].keep = true;
            if (count == room) {
                room *= 2;
                void *p = realloc(todo, room * sizeof(*todo));
                if (!p) {
                    free(todo);
                    return fail(lk, "out of memory%s%s", NULL, NULL);
                }
                todo = p;
            }
            todo[count][0] = to;
            todo[count][1] = ts;
            count++;
        }
    }
    free(todo);
    return true;
}

/* ---- Laying out and filling in ---- */

static u64 align_up(u64 v, u64 a)
{
    return (v + a - 1) & ~(a - 1);
}

static bool is_start(const struct section *s)
{
    return strcmp(s->name, ".text.start") == 0;
}

/* Place every kept section of one kind (pass 0: .text.start only). */
static u64 place(struct linker *lk, enum lk_kind kind, int pass, u64 addr)
{
    for (usize i = 0; i < lk->nobjs; i++) {
        struct object *o = &lk->objs[i];
        if (!o->loaded)
            continue;
        for (usize s = 0; s < o->nsecs; s++) {
            struct section *x = &o->secs[s];
            if (!x->keep || x->kind != kind || (kind == LK_CODE && is_start(x) != (pass == 0)))
                continue;
            addr = align_up(addr, x->align);
            x->addr = addr;
            addr += x->size;
        }
    }
    return addr;
}

static u32 field(u32 insn, u32 value, int lo, int bits)
{
    u32 mask = (bits == 32 ? ~0u : (1u << bits) - 1) << lo;
    return (insn & ~mask) | ((value << lo) & mask);
}

static bool fits_signed(i64 v, int bits)
{
    return v >= -((i64)1 << (bits - 1)) && v < ((i64)1 << (bits - 1));
}

static bool apply(struct linker *lk, struct object *o, struct section *x, struct reloc *r, u8 *at, u64 P)
{
    int to, ts;
    u64 value;
    target(lk, (int)(o - lk->objs), r->sym, &to, &ts, &value);
    if (ts == SEC_DROPPED)
        return fail(lk, "%s: a fix-up in %s uses a section that isn't loaded", o->name, x->name);
    u64 S = ts >= 0 ? lk->objs[to].secs[ts].addr + value : value;
    u64 SA = S + (u64)r->addend;
    i64 rel = (i64)(SA - P);
    u32 insn = rd32(at);
    const char *what = lk->objs[(int)(o - lk->objs)].syms[r->sym].name;
    if (!what[0])
        what = x->name;

    switch (r->type) {
    case LK_ABS64:
        wr64(at, SA);
        return true;
    case LK_ABS32:
        if (SA > 0xffffffffULL)
            return fail(lk, "%s: a 32-bit address can't hold %s", o->name, what);
        wr32(at, (u32)SA);
        return true;
    case LK_PREL64:
        wr64(at, (u64)rel);
        return true;
    case LK_PREL32:
        if (!fits_signed(rel, 32))
            return fail(lk, "%s: too far to %s", o->name, what);
        wr32(at, (u32)rel);
        return true;
    case LK_ADR_PREL_LO21:
        if (!fits_signed(rel, 21))
            return fail(lk, "%s: too far for adr to %s", o->name, what);
        insn = field(insn, (u32)rel & 3, 29, 2);
        wr32(at, field(insn, (u32)(rel >> 2) & 0x7ffff, 5, 19));
        return true;
    case LK_ADR_PREL_PG_HI21: {
        i64 pages = (i64)((SA & ~0xfffULL) - (P & ~0xfffULL)) >> 12;
        if (!fits_signed(pages, 21))
            return fail(lk, "%s: too far for adrp to %s", o->name, what);
        insn = field(insn, (u32)pages & 3, 29, 2);
        wr32(at, field(insn, (u32)(pages >> 2) & 0x7ffff, 5, 19));
        return true;
    }
    case LK_ADD_ABS_LO12_NC:
        wr32(at, field(insn, (u32)(SA & 0xfff), 10, 12));
        return true;
    case LK_LDST8_ABS_LO12_NC:
    case LK_LDST16_ABS_LO12_NC:
    case LK_LDST32_ABS_LO12_NC:
    case LK_LDST64_ABS_LO12_NC:
    case LK_LDST128_ABS_LO12_NC: {
        int shift = r->type == LK_LDST8_ABS_LO12_NC ? 0 : r->type == LK_LDST16_ABS_LO12_NC ? 1 :
                    r->type == LK_LDST32_ABS_LO12_NC ? 2 : r->type == LK_LDST64_ABS_LO12_NC ? 3 : 4;
        u32 lo = (u32)(SA & 0xfff);
        if (lo & ((1u << shift) - 1))
            return fail(lk, "%s: %s isn't aligned for its load or store", o->name, what);
        wr32(at, field(insn, lo >> shift, 10, 12));
        return true;
    }
    case LK_TSTBR14:
        if (rel & 3 || !fits_signed(rel, 16))
            return fail(lk, "%s: too far for tbz to %s", o->name, what);
        wr32(at, field(insn, (u32)(rel >> 2) & 0x3fff, 5, 14));
        return true;
    case LK_CONDBR19:
        if (rel & 3 || !fits_signed(rel, 21))
            return fail(lk, "%s: too far for a conditional branch to %s", o->name, what);
        wr32(at, field(insn, (u32)(rel >> 2) & 0x7ffff, 5, 19));
        return true;
    case LK_JUMP26:
    case LK_CALL26:
        if (rel & 3 || !fits_signed(rel, 28))
            return fail(lk, "%s: too far for a branch to %s", o->name, what);
        wr32(at, field(insn, (u32)(rel >> 2) & 0x3ffffff, 0, 26));
        return true;
    }
    char num[24];
    snprintf(num, sizeof(num), "%lu", (unsigned long)r->type);
    return fail(lk, "%s: fix-up kind %s isn't supported", o->name, num);
}

u8 *lk_link(struct linker *lk, const char *entry, usize *len)
{
    if (lk->linked || lk->error[0])
        return NULL;
    lk->linked = true;
    if (!resolve(lk))
        return NULL;

    struct global *g = global(lk, entry, false);
    if (!g || g->state == G_UNDEF) {
        fail(lk, "no %s to start from%s", entry, NULL);
        return NULL;
    }
    struct sym *start = &lk->objs[g->obj].syms[g->sym];
    if (start->section < 0) {
        fail(lk, "%s isn't in a section%s", entry, NULL);
        return NULL;
    }
    if (lk->keep_all) {
        for (usize i = 0; i < lk->nobjs; i++)
            for (usize s = 0; s < lk->objs[i].nsecs; s++)
                lk->objs[i].secs[s].keep = lk->objs[i].loaded;
    } else if (!keep_from(lk, g->obj, start->section))
        return NULL;
    if (lk->objs[g->obj].secs[start->section].kind != LK_CODE) {
        fail(lk, "%s isn't code%s", entry, NULL);
        return NULL;
    }

    /* As user.ld: .text.start, the rest of the code, read-only data;
     * then data from the next page, then zeroed data. */
    u64 addr = place(lk, LK_CODE, 0, ELF_TEXT_BASE);
    addr = place(lk, LK_CODE, 1, addr);
    addr = place(lk, LK_RODATA, 1, addr);
    lk->code_len = (usize)(addr - ELF_TEXT_BASE);
    if (!lk->code_len) {
        fail(lk, "no code%s%s", NULL, NULL);
        return NULL;
    }
    lk->data_base = elf_data_base(lk->code_len);
    addr = place(lk, LK_DATA, 1, lk->data_base);
    lk->data_len = (usize)(addr - lk->data_base);
    addr = place(lk, LK_ZERO, 1, addr);
    lk->zero_len = (usize)(addr - lk->data_base) - lk->data_len;

    u8 *code = calloc(1, lk->code_len);
    u8 *data = lk->data_len ? calloc(1, lk->data_len) : NULL;
    if (!code || (lk->data_len && !data)) {
        free(code);
        free(data);
        fail(lk, "out of memory%s%s", NULL, NULL);
        return NULL;
    }
    bool ok = true;
    for (usize i = 0; i < lk->nobjs && ok; i++) {
        struct object *o = &lk->objs[i];
        if (!o->loaded)
            continue;
        for (usize s = 0; s < o->nsecs && ok; s++) {
            struct section *x = &o->secs[s];
            if (!x->keep)
                continue;
            u8 *out = x->kind == LK_ZERO ? NULL :
                      x->kind == LK_DATA ? data + (x->addr - lk->data_base) :
                      code + (x->addr - ELF_TEXT_BASE);
            if (out && x->size)
                memcpy(out, x->bytes, (usize)x->size);
            for (usize r = 0; r < x->nrelocs && ok; r++) {
                struct reloc *rl = &x->relocs[r];
                usize width = rl->type == LK_ABS64 || rl->type == LK_PREL64 ? 8 : 4;
                if (!out)
                    ok = fail(lk, "%s: a fix-up in zeroed data (%s)", o->name, x->name);
                else if (x->size - rl->offset < width)
                    ok = fail(lk, "%s: a fix-up in %s runs off its end", o->name, x->name);
                else
                    ok = apply(lk, o, x, rl, out + rl->offset, x->addr + rl->offset);
            }
        }
    }

    u8 *file = NULL;
    if (ok) {
        u64 entry_at = lk->objs[g->obj].secs[start->section].addr + start->value;
        struct elf_program p = { code, lk->code_len, data, lk->data_len, lk->zero_len, entry_at };
        file = elf_write(&p, len);
        if (!file)
            fail(lk, "the program is too big, or out of memory%s%s", NULL, NULL);
    }
    free(code);
    free(data);
    return file;
}

/* ---- After a link ---- */

u64 lk_address(const struct linker *lk, const char *name)
{
    struct global *g = global((struct linker *)lk, name, false);
    if (!lk->linked || !g || g->state == G_UNDEF)
        return 0;
    struct sym *y = &lk->objs[g->obj].syms[g->sym];
    if (y->section == SEC_ABS)
        return y->value;
    if (y->section < 0 || !lk->objs[g->obj].secs[y->section].keep)
        return 0;
    return lk->objs[g->obj].secs[y->section].addr + y->value;
}

void lk_each_symbol(const struct linker *lk, void (*fn)(void *ctx, const char *name, u64 addr), void *ctx)
{
    for (usize j = 0; j < lk->groom; j++) {
        const struct global *g = &lk->globals[j];
        if (!g->name || g->state == G_UNDEF)
            continue;
        u64 a = lk_address(lk, g->name);
        if (a)
            fn(ctx, g->name, a);
    }
}

void lk_sizes(const struct linker *lk, usize *code, usize *data, usize *zero)
{
    *code = lk->code_len;
    *data = lk->data_len;
    *zero = lk->zero_len;
}
