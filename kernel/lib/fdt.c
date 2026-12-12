/* The device tree reader (Paul's choice A, 12 Dec 2026: find hardware
 * from the tree the machine describes itself with, not fixed addresses).
 *
 * Small on purpose: it walks the flattened tree in place (big-endian,
 * version 17) and answers the few questions the kernel asks. Nothing is
 * copied; the tree sits below the kernel, in memory the memory manager
 * keeps for us. */

#include "fdt.h"
#include "kernel.h"

#define FDT_MAGIC      0xd00dfeedU
#define FDT_BEGIN_NODE 1
#define FDT_END_NODE   2
#define FDT_PROP       3
#define FDT_NOP        4
#define FDT_END        9
#define DEPTH_LIMIT    16              /* nesting the walk follows; deeper nodes are passed over */

static const u8 *tree;
static const u8 *structs, *strings;
static u32 structs_size;

static u32 be32(const u8 *p)
{
    return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3];
}

static u64 cells(const u8 *p, u32 count)
{
    u64 v = 0;
    for (u32 i = 0; i < count; i++)
        v = v << 32 | be32(p + 4 * i);
    return v;
}

static bool same(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

bool fdt_init(u64 address)
{
    const u8 *t = (const u8 *)address;
    if (!address || be32(t) != FDT_MAGIC || be32(t + 20) < 16)
        return false;
    tree = t;
    structs = t + be32(t + 8);
    strings = t + be32(t + 12);
    structs_size = be32(t + 36);
    return true;
}

bool fdt_present(void) { return tree != NULL; }

/* Does a "compatible" value (strings one after another) list `want`? */
static bool lists(const char *value, u32 length, const char *want)
{
    for (u32 at = 0; at < length;) {
        const char *s = value + at;
        if (same(s, want))
            return true;
        at += (u32)strlen(s) + 1;
    }
    return false;
}

/* What the walk learns about the node it's in. */
struct node {
    u32 address_cells, size_cells;     /* for its children's reg */
    const u8 *reg;
    u32 reg_length;
    bool matches, disabled;
    const char *name;
    const char *stdout_path;           /* /chosen only */
};

/* Walks the tree, calling `visit` as each node ends (with its parent
 * known), until `visit` returns true. */
static bool walk(const char *compatible, bool (*visit)(const struct node *n,
                 const struct node *parent, void *data), void *data)
{
    if (!tree)
        return false;
    struct node stack[DEPTH_LIMIT];
    int depth = -1;
    for (u32 at = 0; at + 4 <= structs_size;) {
        u32 token = be32(structs + at);
        at += 4;
        if (token == FDT_BEGIN_NODE) {
            const char *name = (const char *)structs + at;
            at = (at + (u32)strlen(name) + 1 + 3) & ~3U;
            if (++depth < DEPTH_LIMIT) {
                struct node *n = &stack[depth];
                memset(n, 0, sizeof(*n));
                n->address_cells = 2;      /* the spec's defaults */
                n->size_cells = 1;
                n->name = name;
            }
        } else if (token == FDT_END_NODE) {
            if (depth >= 0 && depth < DEPTH_LIMIT && visit &&
                visit(&stack[depth], depth ? &stack[depth - 1] : NULL, data))
                return true;
            if (--depth < -1)
                return false;
        } else if (token == FDT_PROP) {
            u32 length = be32(structs + at);
            const char *name = (const char *)strings + be32(structs + at + 4);
            const u8 *value = structs + at + 8;
            at = (at + 8 + length + 3) & ~3U;
            if (depth < 0 || depth >= DEPTH_LIMIT)
                continue;
            struct node *n = &stack[depth];
            if (same(name, "#address-cells") && length == 4)
                n->address_cells = be32(value);
            else if (same(name, "#size-cells") && length == 4)
                n->size_cells = be32(value);
            else if (same(name, "reg")) {
                n->reg = value;
                n->reg_length = length;
            } else if (same(name, "status"))
                n->disabled = !same((const char *)value, "okay") && !same((const char *)value, "ok");
            else if (same(name, "stdout-path") && length)
                n->stdout_path = (const char *)value;
            else if (compatible && same(name, "compatible"))
                n->matches = lists((const char *)value, length, compatible);
        } else if (token == FDT_END) {
            break;
        } else if (token != FDT_NOP) {
            break;                         /* not a tree we understand */
        }
    }
    return false;
}

struct each {
    bool (*found)(u64 base, u64 size, void *data);
    void *data;
};

static bool visit_compatible(const struct node *n, const struct node *parent, void *data)
{
    struct each *e = data;
    if (!n->matches || n->disabled || !parent || !n->reg)
        return false;
    u32 a = parent->address_cells, s = parent->size_cells;
    if (a > 2 || s > 2 || n->reg_length < 4 * (a + s))
        return false;
    return e->found(cells(n->reg, a), cells(n->reg + 4 * a, s), e->data);
}

bool fdt_each_compatible(const char *compatible,
                         bool (*found)(u64 base, u64 size, void *data), void *data)
{
    struct each e = { found, data };
    return walk(compatible, visit_compatible, &e);
}

/* /chosen's stdout-path ("/pl011@9000000"): the unit address after '@'. */
static bool visit_chosen(const struct node *n, const struct node *parent, void *data)
{
    if (!parent || !n->stdout_path || !same(n->name, "chosen"))
        return false;
    const char *p = n->stdout_path;
    while (*p && *p != '@')
        p++;
    if (!*p)
        return true;
    u64 base = 0;
    for (p++; *p && *p != ':'; p++) {
        int d = *p >= '0' && *p <= '9' ? *p - '0' :
                *p >= 'a' && *p <= 'f' ? *p - 'a' + 10 :
                *p >= 'A' && *p <= 'F' ? *p - 'A' + 10 : -1;
        if (d < 0)
            return true;
        base = base << 4 | (u64)d;
    }
    *(u64 *)data = base;
    return true;
}

u64 fdt_console_base(void)
{
    u64 base = 0;
    walk(NULL, visit_chosen, &base);
    return base;
}
