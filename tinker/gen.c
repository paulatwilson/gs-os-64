/* Making code from checked Tinker: see gen.h and docs/tinker-spec.md, step 5.
 *
 * A function's frame (fp points at its bottom):
 *
 *   fp + frame + 8   the caller's lr   } saved by the first instruction
 *   fp + frame       the caller's fp   }
 *   fp + 0 ...       this function's variables, 8 bytes each
 *
 * Values pushed while working something out go below, at sp, 16 bytes
 * each (sp must stay a multiple of 16). x0 to x7 carry inputs and
 * results; x16 and x17 are scratch. Nothing is kept in a register across
 * a call, so a call never needs to save anything.
 *
 * A decimal travels as its 64 bits in an x register, like any value, and
 * goes into d0 and d1 only to be worked on. Calls to C follow C's rule:
 * decimals go in d0 up, and come back in d0. Every decimal worked out is
 * checked: infinity or NaN stops the program (Paul's choice).
 *
 * A string is a pointer to a struct tk_string, and every string value in a
 * register or a place is its own reference: a literal (count -1, never
 * freed) or one counted reference. Loading a variable adds one; storing
 * gives up the place's old value; a call to C gives up the strings handed
 * to it afterwards, while a Tinker function takes them over and gives
 * them up at its one way out (ret), with every string variable it has.
 * So a function's string places start empty (0): its first instructions
 * clear its frame, when it has any. */

#include "gen.h"
#include "methods.h"
#include "a64.h"
#include "parse.h"
#include "runtime/runtime.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool tk_gen_debug;

/* Where values go between functions: x0 to x7 (the ARM64 C rule). */
#define MAX_REGISTERS 8

struct fixup {
    usize at;               /* instruction number */
    u32 kind;
    const char *symbol;
    i64 addend;
};

struct stop {
    int label;
    usize file;             /* the file's name, in the read-only data */
    u32 line;
    int why;
};

struct loop {
    int breaks, continues;
};

/* A function as a value in the read-only data: where its code's address
 * goes, filled in once the code is placed. */
struct literal {
    int label;
    usize at;
};

/* An arrow met while making other code, made after it. */
struct pending {
    struct tk_node *arrow;
    const char *file_name;
    usize file_name_at;
};

struct gen {
    struct a64 a;
    struct tk_gen *out;
    usize error_room;
    bool out_of_memory;
    const char *file_name;
    usize file_name_at;     /* its C string in the read-only data */

    u8 *data;               /* read-only data: strings, file names */
    usize data_len, data_room;
    usize globals;          /* bytes of globals so far */

    struct fixup *fixups;
    usize fixup_count, fixup_room;
    struct fixup *data_fixups;      /* at: a byte in the read-only data (a shape's parts) */
    usize data_fixup_count, data_fixup_room;
    struct stop *stops;
    usize stop_count, stop_room;
    struct literal *literals;
    usize literal_count, literal_room;
    struct pending *pending;
    usize pending_count, pending_room;

    /* The function being made */
    i64 frame;              /* bytes of variables so far */
    int ret;
    int failed;             /* where a try that met an error goes (-1: none yet) */
    usize frame_at[3];      /* the instructions that make the frame, drop it, and clear it */
    i64 *strings;           /* the frame places that hold strings, given up at ret */
    usize string_count, string_room;
    struct loop *loops;
    usize loop_count, loop_room;
    bool top;               /* at the top of a file: variables are globals */
    struct tk_node *fn;     /* the function or arrow being made; NULL for loose code */
    i64 self;               /* an arrow's frame place holding itself (x9 when called) */
    const struct tk_node *here;     /* the value or statement being made, for a stop's line */
    /* v = f(v): the call whose inputs, by bit, are handed over from their
     * variables rather than copied (`moves`, before assignment or return). */
    const struct tk_node *move_call;
    u32 move_inputs;

    /* Debugging (tk_gen_debug): the variables placed in the function being
     * made, and the program's globals, for their tables (runtime/debug.c);
     * and the fixups of the address of the function's table, filled in
     * once it's made. */
    struct tk_node **dvars;
    usize dvar_count, dvar_room;
    struct tk_node **dglobals;
    usize dglobal_count, dglobal_room;
    usize table_fix;
};

/* Growing arrays */

static bool grow(struct gen *g, void **items, usize *room, usize need, usize size)
{
    if (need <= *room)
        return true;
    usize n = *room ? *room * 2 : 16;
    while (n < need)
        n *= 2;
    void *p = realloc(*items, n * size);
    if (!p) {
        g->out_of_memory = true;
        return false;
    }
    *items = p;
    *room = n;
    return true;
}

/* Messages */

static void later(struct gen *g, const struct tk_node *at, const char *fmt, ...)
{
    struct tk_gen *o = g->out;
    if (!grow(g, (void **)&o->errors, &g->error_room, o->error_count + 1, sizeof(*o->errors)))
        return;
    va_list ap, again;
    va_start(ap, fmt);
    va_copy(again, ap);
    int n = vsnprintf(NULL, 0, fmt, ap);
    char *text = malloc((usize)n + 1);
    if (text)
        vsnprintf(text, (usize)n + 1, fmt, again);
    va_end(again);
    va_end(ap);
    if (!text) {
        g->out_of_memory = true;
        return;
    }
    o->errors[o->error_count++] = (struct tk_check_error){ g->file_name, at ? at->line : 1, at ? at->col : 1, text };
}

/* Types */

static bool counted(enum tk_type_kind k);
static enum tk_type_kind kind(struct tk_type *t);

/* What a type stands for, past names, and past none: a value that may
 * be none is kept as the other type is, with none as 0 (Player | none is
 * a record, or 0). Only counted values can be none so far: int | none
 * stays a choice, which isn't made yet, and says so. */
static struct tk_type *solid(struct tk_type *t)
{
    struct tk_type *r = tk_type_real(t), *one = NULL;
    if (r->kind != T_UNION)
        return r;
    usize n = 0;
    for (usize i = 0; i < r->count; i++)
        if (tk_type_real(r->items[i])->kind != T_NONE) {
            one = r->items[i];
            n++;
        }
    return n == 1 && counted(kind(one)) ? solid(one) : r;
}

/* Can a value of this type be none (0)? An error can (no error). */
static bool may_be_none(struct tk_type *t)
{
    struct tk_type *r = tk_type_real(t);
    if (r->kind == T_ERROR || r->kind == T_NONE)
        return true;
    for (usize i = 0; r->kind == T_UNION && i < r->count; i++)
        if (may_be_none(r->items[i]))
            return true;
    return false;
}

/* What a value of type t is underneath. A choice of texts ("text" |
 * "desktop") is a string, like each text in it; a choice of types made
 * in C (Button | Label) is a pointer C made, like each of them. */
/* int | none, float | none, bool | none: kept in a box (T_BOXED). */
static bool boxed_kind(struct tk_type *t)
{
    struct tk_type *r = tk_type_real(t), *one = NULL;
    usize n = 0;
    for (usize i = 0; r->kind == T_UNION && i < r->count; i++)
        if (tk_type_real(r->items[i])->kind != T_NONE) {
            one = r->items[i];
            n++;
        }
    if (n != 1 || !may_be_none(t))
        return false;
    enum tk_type_kind k = tk_type_real(one)->kind;
    return k == T_INT || k == T_FLOAT || k == T_BOOL;
}

static enum tk_type_kind kind(struct tk_type *t)
{
    if (!t)
        return T_BAD;
    if (boxed_kind(t))
        return T_BOXED;
    t = solid(t);
    if (t->kind != T_UNION || !t->count)
        return t->kind;
    bool texts = true, handles = true;
    for (usize i = 0; i < t->count; i++) {
        enum tk_type_kind k = kind(t->items[i]);
        texts = texts && (k == T_TEXT || k == T_NONE);
        handles = handles && k == T_HANDLE;
    }
    return texts ? T_TEXT : handles ? T_HANDLE : T_UNION;
}

static enum tk_type_kind kind_of(const struct tk_node *n)
{
    return n ? kind(n->type) : T_BAD;
}

static bool is_text(enum tk_type_kind k)
{
    return k == T_STRING || k == T_TEXT;
}

/* An input that's handed a string: a string, a text choice, or printable. */
static bool gives_text(const struct tk_node *input)
{
    enum tk_type_kind k = kind(input->type);
    return k == T_STRING || k == T_TEXT || k == T_PRINTABLE;
}

static bool counted(enum tk_type_kind k);

/* An input of a function made in C that's handed a counted value, which C
 * borrows: a string (or text made for a printable), a function, a list... */
static bool borrowed(const struct tk_node *input)
{
    return gives_text(input) || counted(kind(input->type));
}

static bool is_number(enum tk_type_kind k)
{
    return k == T_INT || k == T_FLOAT;
}

/* The kind of the i-th value n gives: a call can give several. */
static enum tk_type_kind kind_at(const struct tk_node *n, usize i)
{
    struct tk_type *t = n && n->type ? solid(n->type) : NULL;
    if (t && t->kind == T_RESULTS)
        return i < t->count ? kind(t->items[i]) : T_BAD;
    return kind(t);
}

static bool keepable(struct tk_type *t, int depth)
{
    enum tk_type_kind k = kind(t);
    if (k == T_INT || k == T_FLOAT || k == T_BOOL || k == T_STRING || k == T_TEXT || k == T_FUNCTION ||
        k == T_ERROR || k == T_BOXED || k == T_HANDLE || k == T_BYTES)
        return true;
    if (depth >= 64)
        return false;
    struct tk_type *r = solid(t);
    if (k == T_LIST)
        return r->of && keepable(r->of, depth + 1);
    if (k == T_MAP)
        return r->key && r->of && keepable(r->key, depth + 1) && keepable(r->of, depth + 1);
    if (k != T_RECORD)
        return false;
    for (usize i = 0; i < r->field_count; i++)
        if (!keepable(r->fields[i].type, depth + 1))
            return false;
    return true;
}

/* Can this slice keep a value of this kind in a variable? */
static bool storable(struct gen *g, const struct tk_node *at, struct tk_type *t)
{
    if (keepable(t, 0) && (!may_be_none(t) || counted(kind(t))))
        return true;
    char buf[128];
    tk_type_name(t, buf, sizeof(buf));
    later(g, at, "variables holding %s aren't made yet (so far: int, float, bool, string, bytes, functions, and lists, records and maps of them)", buf);
    return false;
}

/* A counted value (runtime.h): a string, a list, a record, a function,
 * bytes, a map... */
static bool counted(enum tk_type_kind k)
{
    return k == T_STRING || k == T_TEXT || k == T_LIST || k == T_RECORD || k == T_FUNCTION || k == T_ERROR ||
           k == T_BOXED || k == T_HANDLE || k == T_BYTES || k == T_MAP;
}

/* A function's outputs, from its type (named functions and arrows alike). */
static usize output_count(const struct tk_node *fn)
{
    struct tk_type *t = fn && fn->type ? solid(fn->type) : NULL;
    return t && t->kind == T_FUNCTION ? t->count : 0;
}

static struct tk_type *output_type(const struct tk_node *fn, usize i)
{
    return solid(fn->type)->items[i];
}

/* Where a record's field is kept: its fields go in the order of their
 * names (runtime.h), so this is how many names come before it. */
static i64 field_place(struct tk_type *t, const char *name, usize len)
{
    struct tk_type *r = solid(t);
    i64 n = 0;
    for (usize i = 0; i < r->field_count; i++) {
        usize m = r->fields[i].len < len ? r->fields[i].len : len;
        int d = memcmp(r->fields[i].name, name, m);
        n += d < 0 || (d == 0 && r->fields[i].len < len);
    }
    return n;
}

/* The field kept at place p. */
static struct tk_field *field_at(struct tk_type *t, i64 p)
{
    struct tk_type *r = solid(t);
    for (usize i = 0; i < r->field_count; i++)
        if (field_place(t, r->fields[i].name, r->fields[i].len) == p)
            return &r->fields[i];
    return NULL;
}

static bool holds_counted(const struct tk_node *var)
{
    return counted(kind(var->type));
}

#define DATA "tinker.data"
#define GLOBALS "tinker.globals"
#define CODE "tinker.code"

/* Read-only data */

static usize add_data(struct gen *g, const void *bytes, usize len, usize align)
{
    usize at = (g->data_len + align - 1) & ~(align - 1);
    if (!grow(g, (void **)&g->data, &g->data_room, at + len, 1))
        return 0;
    memset(g->data + g->data_len, 0, at - g->data_len);
    memcpy(g->data + at, bytes, len);
    g->data_len = at + len;
    return at;
}

/* A string as runtime.h lays it out, never freed (count -1). */
static usize add_string(struct gen *g, const char *text, usize len)
{
    i64 head[3] = { -1, 0, (i64)len };      /* count, shape (never read), len */
    usize at = add_data(g, head, sizeof(head), 8);
    add_data(g, text, len, 1);
    add_data(g, "", 1, 1);
    return at;
}

/* A shape (runtime.h): where it is, as a symbol and an addend; no symbol
 * for an int or a bool, which need none. */
struct shape {
    const char *symbol;
    i64 addend;
};

static void data_fixup(struct gen *g, usize at, const char *symbol, i64 addend);

/* A shape of this kind with these parts, in the read-only data. */
static struct shape made_shape(struct gen *g, i64 kind, const struct shape *parts, usize count)
{
    i64 head[2] = { kind, (i64)count };
    usize at = add_data(g, head, sizeof(head), 8);
    for (usize i = 0; i < count; i++) {
        i64 zero = 0;
        usize part = add_data(g, &zero, 8, 8);
        if (parts[i].symbol)
            data_fixup(g, part, parts[i].symbol, parts[i].addend);
    }
    return (struct shape){ DATA, (i64)at };
}

static struct shape shape_of(struct gen *g, struct tk_type *t)
{
    enum tk_type_kind k = kind(t);
    if (k == T_STRING || k == T_TEXT || k == T_ERROR)        /* an error is its words */
        return (struct shape){ "tk_rt_shape_string", 0 };
    if (k == T_FLOAT)
        return (struct shape){ "tk_rt_shape_float", 0 };
    if (k == T_FUNCTION)
        return (struct shape){ "tk_rt_shape_function", 0 };
    if (k == T_BOXED)
        return (struct shape){ "tk_rt_shape_box", 0 };
    if (k == T_HANDLE)                                          /* a thing made in C, counted */
        return (struct shape){ "tk_rt_shape_handle", 0 };
    if (k == T_BYTES)
        return (struct shape){ "tk_rt_shape_bytes", 0 };
    if (k == T_MAP) {
        /* Its keys', its values', then a list of each, for keys() and values(). */
        struct shape parts[4] = { shape_of(g, solid(t)->key), shape_of(g, solid(t)->of) };
        parts[2] = made_shape(g, TK_SHAPE_LIST, parts, 1);
        parts[3] = made_shape(g, TK_SHAPE_LIST, parts + 1, 1);
        return made_shape(g, TK_SHAPE_MAP, parts, 4);
    }
    if (k != T_LIST && k != T_RECORD)
        return (struct shape){ NULL, 0 };
    /* Its parts' shapes first, so each is laid out before it. */
    usize count = k == T_LIST ? 1 : solid(t)->field_count;
    struct shape parts[count ? count : 1];
    for (usize i = 0; i < count; i++)
        parts[i] = shape_of(g, k == T_LIST ? solid(t)->of : field_at(t, (i64)i)->type);
    return made_shape(g, k == T_LIST ? TK_SHAPE_LIST : TK_SHAPE_RECORD, parts, count);
}

/* Do values of types a and b have the same shape (as shape_of makes
 * them)? Then a list of a's can become a list of b's as it is. Types that
 * hold themselves, past a few levels, are taken as different, which is
 * only slower. */
static bool same_layout(struct tk_type *a, struct tk_type *b, int depth)
{
    if (a == b)
        return true;
    enum tk_type_kind ka = kind(a), kb = kind(b);
    bool text_a = ka == T_STRING || ka == T_TEXT || ka == T_ERROR, text_b = kb == T_STRING || kb == T_TEXT || kb == T_ERROR;
    if (text_a || text_b)
        return text_a && text_b;
    if (ka != kb || depth > 8)
        return false;
    if (ka == T_LIST)
        return same_layout(solid(a)->of, solid(b)->of, depth + 1);
    if (ka == T_MAP)
        return same_layout(solid(a)->key, solid(b)->key, depth + 1) && same_layout(solid(a)->of, solid(b)->of, depth + 1);
    if (ka != T_RECORD)
        return true;
    if (solid(a)->field_count != solid(b)->field_count)
        return false;
    for (usize i = 0; i < solid(a)->field_count; i++)
        if (!same_layout(field_at(a, (i64)i)->type, field_at(b, (i64)i)->type, depth + 1))
            return false;
    return true;
}

/* Instructions the linker fills in */

static void fixup(struct gen *g, u32 kind, const char *symbol, i64 addend)
{
    if (!grow(g, (void **)&g->fixups, &g->fixup_room, g->fixup_count + 1, sizeof(*g->fixups)))
        return;
    g->fixups[g->fixup_count++] = (struct fixup){ a64_here(&g->a), kind, symbol, addend };
}

/* reg = the address of symbol + addend */
static void address(struct gen *g, int reg, const char *symbol, i64 addend)
{
    fixup(g, LK_ADR_PREL_PG_HI21, symbol, addend);
    a64_word(&g->a, 0x90000000 | (u32)reg);                     /* adrp reg, symbol */
    fixup(g, LK_ADD_ABS_LO12_NC, symbol, addend);
    a64_word(&g->a, 0x91000000 | (u32)reg << 5 | (u32)reg);     /* add reg, reg, :lo12:symbol */
}

static void link_call(struct gen *g, const char *symbol)
{
    fixup(g, LK_CALL26, symbol, 0);
    a64_word(&g->a, 0x94000000);                                /* bl symbol */
}

static void data_fixup(struct gen *g, usize at, const char *symbol, i64 addend)
{
    if (grow(g, (void **)&g->data_fixups, &g->data_fixup_room, g->data_fixup_count + 1, sizeof(*g->data_fixups)))
        g->data_fixups[g->data_fixup_count++] = (struct fixup){ at, LK_ABS64, symbol, addend };
}

/* reg = the function whose code is at label, taking `inputs` inputs, as a
 * value (runtime.h): one kept in the read-only data, never freed, made
 * once for each function. */
static void function_value(struct gen *g, int reg, int label, usize inputs)
{
    usize i = 0;
    while (i < g->literal_count && g->literals[i].label != label)
        i++;
    if (i == g->literal_count) {
        if (!grow(g, (void **)&g->literals, &g->literal_room, i + 1, sizeof(*g->literals)))
            return;
        i64 head[5] = { -1, 0, 0, (i64)inputs, 0 };     /* count, shape, code, inputs, no boxes */
        usize at = add_data(g, head, sizeof(head), 8);
        data_fixup(g, at + 8, "tk_rt_shape_function", 0);
        data_fixup(g, at + TK_FUNCTION_CODE, CODE, 0);      /* its addend once the code is placed */
        g->literals[g->literal_count++] = (struct literal){ label, at };
    }
    address(g, reg, DATA, (i64)g->literals[i].at);
}

/* A call into C: first the file and line go into tk_rt_where (Paul's
 * choice), so anything in C that stops names the caller's line. x16 and
 * x17 are free here: the values are already in x0 up and d0 up. */
static void call_c(struct gen *g, const struct tk_node *at, const char *symbol)
{
    struct a64 *a = &g->a;
    address(g, A64_X16, DATA, (i64)g->file_name_at);
    address(g, A64_X17, "tk_rt_where", 0);
    a64_str(a, A64_X16, A64_X17, TK_WHERE_FILE);
    a64_mov_imm(a, A64_X16, at ? at->line : 0);
    a64_str(a, A64_X16, A64_X17, TK_WHERE_LINE);
    link_call(g, symbol);
}

/* The stack */

static void push(struct gen *g, int reg)
{
    a64_stp_pre(&g->a, reg, A64_X16, A64_SP, -16);
}

static void pop(struct gen *g, int reg)
{
    a64_ldp_post(&g->a, reg, A64_X16, A64_SP, 16);
}

/* sp += or -= any multiple of 16, in at most two instructions. */
static void move_sp(struct a64 *a, int to, int from, i64 by)
{
    u64 n = (u64)(by < 0 ? -by : by), high = n & ~(u64)4095, low = n & 4095;
    if (by < 0) {
        if (high)
            a64_sub_imm(a, to, from, (u32)high);
        a64_sub_imm(a, to, high ? to : from, (u32)low);
    } else {
        if (high)
            a64_add_imm(a, to, from, (u32)high);
        a64_add_imm(a, to, high ? to : from, (u32)low);
    }
}

/* A stop site: a branch here goes to a call of tk_rt_stop with this line. */
static int stop_label(struct gen *g, const struct tk_node *at, int why)
{
    if (!grow(g, (void **)&g->stops, &g->stop_room, g->stop_count + 1, sizeof(*g->stops)))
        return a64_label(&g->a);
    int label = a64_label(&g->a);
    g->stops[g->stop_count++] = (struct stop){ label, g->file_name_at, at ? at->line : 0, why };
    return label;
}

/* Decimals */

/* reg = reg as a decimal (it holds an int). */
static void to_decimal(struct gen *g, int reg)
{
    a64_scvtf(&g->a, 0, reg);
    a64_fmov_to_x(&g->a, reg, 0);
}

/* reg holds a value of kind `from`, going where `to` is wanted: an int
 * where a float is wanted becomes a decimal there. */
static void load_shape(struct gen *g, int reg, struct shape sh);

/* What a boxed type holds: int for int | none. */
static struct tk_type *boxed_of(struct tk_type *t)
{
    struct tk_type *r = tk_type_real(t);
    for (usize i = 0; i < r->count; i++)
        if (tk_type_real(r->items[i])->kind != T_NONE)
            return r->items[i];
    return r;
}

/* reg = a new box holding reg, a value of type `inner`; every other
 * register is kept, as the box is made in C. */
static void wrap(struct gen *g, int reg, struct tk_type *inner)
{
    struct a64 *a = &g->a;
    for (int r = 0; r < MAX_REGISTERS; r += 2)
        a64_stp_pre(a, r, r + 1, A64_SP, -16);
    i64 kept = (i64)(MAX_REGISTERS / 2 - 1 - reg / 2) * 16 + (reg % 2) * 8;   /* where reg was saved */
    a64_ldr(a, A64_X1, A64_SP, kept);
    load_shape(g, A64_X0, shape_of(g, inner));
    call_c(g, g->here, "tk_rt_box_new");
    a64_str(a, A64_X0, A64_SP, kept);
    for (int r = MAX_REGISTERS - 2; r >= 0; r -= 2)
        a64_ldp_post(a, r, r + 1, A64_SP, 16);
}

/* x0 = what the box in x0 holds; the box's reference is given up. */
static void unwrap(struct gen *g, const struct tk_node *at)
{
    a64_ldr(&g->a, A64_X1, A64_X0, TK_BOX_VALUE);
    push(g, A64_X1);
    call_c(g, at, "tk_rt_release");
    pop(g, A64_X0);
}

/* reg holds a value of kind `from`, going where `to` is wanted: an int
 * where a float is wanted becomes a decimal there, and an int, float or
 * bool where one may be none goes into a box. */
static void fit(struct gen *g, int reg, enum tk_type_kind from, struct tk_type *to)
{
    if (!to)
        return;
    enum tk_type_kind k = kind(to);
    if (from == T_INT && k == T_FLOAT)
        to_decimal(g, reg);
    if (k == T_BOXED && (from == T_INT || from == T_FLOAT || from == T_BOOL)) {
        struct tk_type *inner = boxed_of(to);
        if (from == T_INT && kind(inner) == T_FLOAT)
            to_decimal(g, reg);
        wrap(g, reg, inner);
    }
}

/* d0 holds a decimal just worked out: stop if it isn't a real number, or
 * went to infinity (Paul's choice). Infinity less itself is NaN. */
static void check_decimal(struct gen *g, const struct tk_node *at)
{
    struct a64 *a = &g->a;
    a64_fcmp(a, 0, 0);
    a64_b_cond(a, A64_VS, stop_label(g, at, TK_STOP_NOT_A_NUMBER));
    a64_fsub(a, 1, 0, 0);
    a64_fcmp(a, 1, 1);
    a64_b_cond(a, A64_VS, stop_label(g, at, TK_STOP_DECIMAL_TOO_BIG));
}

/* Variables */

/* A frame place of a function's own, given up at ret if it holds a string. */
static i64 frame_place(struct gen *g, bool string)
{
    i64 slot = g->frame;
    g->frame += 8;
    if (string && grow(g, (void **)&g->strings, &g->string_room, g->string_count + 1, sizeof(*g->strings)))
        g->strings[g->string_count++] = slot;
    return slot;
}

/* A variable's own place holds a counted value: a string, list, record or
 * function, or the box of one an arrow sees (given up at ret). */
static bool slot_counted(const struct tk_node *var)
{
    return var->boxed || holds_counted(var);
}

static void place_var(struct gen *g, struct tk_node *var)
{
    if (g->top) {
        var->global = true;
        var->slot = (i64)g->globals;
        g->globals += 8;
        if (tk_gen_debug && grow(g, (void **)&g->dglobals, &g->dglobal_room, g->dglobal_count + 1, sizeof(var)))
            g->dglobals[g->dglobal_count++] = var;
    } else {
        var->global = false;
        var->slot = frame_place(g, slot_counted(var));
        if (tk_gen_debug && grow(g, (void **)&g->dvars, &g->dvar_room, g->dvar_count + 1, sizeof(var)))
            g->dvars[g->dvar_count++] = var;
    }
}

/* ---- Debugging (tk_gen_debug, runtime/debug.c) ---- */

/* A variable's kind, as debug.c shows it. */
static i64 debug_kind(struct tk_node *var)
{
    switch (kind(var->type)) {
    case T_INT:      return 1;
    case T_FLOAT:    return 2;
    case T_BOOL:     return 3;
    case T_STRING:
    case T_TEXT:     return 4;
    case T_LIST:     return 5;
    case T_RECORD:   return 6;
    case T_HANDLE:   return 7;
    case T_FUNCTION: return 8;
    default:         return 0;
    }
}

/* A type, as debug.c reads it to look inside a value: i f b s h F (int,
 * float, bool, string, handle, function), [X a list of X, {name:X,...} a
 * record, BX an X kept in a box (int | none...), ? anything else. Deeper than 4 is ?. */
static void debug_type(struct tk_type *t, char *out, usize room, usize *n, int depth)
{
    enum tk_type_kind k = kind(t);
    char c = k == T_INT ? 'i' : k == T_FLOAT ? 'f' : k == T_BOOL ? 'b' : k == T_STRING || k == T_TEXT ? 's'
           : k == T_HANDLE ? 'h' : k == T_FUNCTION ? 'F' : 0;
    struct tk_type *r = t ? solid(t) : NULL;
    if (k == T_BOXED && *n + 2 < room) {        /* int | none...: a box, or none */
        out[(*n)++] = 'B';
        debug_type(boxed_of(t), out, room, n, depth);
        return;
    }
    if (!c && depth < 4 && k == T_LIST && r->of && *n + 2 < room) {
        out[(*n)++] = '[';
        debug_type(r->of, out, room, n, depth + 1);
        return;
    }
    if (!c && depth < 4 && k == T_RECORD && *n + 2 < room) {
        out[(*n)++] = '{';
        for (usize i = 0; i < r->field_count; i++) {
            if (*n + r->fields[i].len + 4 >= room)
                break;
            if (i)
                out[(*n)++] = ',';
            memcpy(out + *n, r->fields[i].name, r->fields[i].len);
            *n += r->fields[i].len;
            out[(*n)++] = ':';
            debug_type(r->fields[i].type, out, room, n, depth + 1);
        }
        if (*n + 1 < room)
            out[(*n)++] = '}';
        return;
    }
    if (*n + 1 < room)
        out[(*n)++] = c ? c : '?';
}

/* Before a statement: debug.c may stop here (at its line, in tk_rt_where). */
static void debug_line(struct gen *g, struct tk_node *n)
{
    if (tk_gen_debug && n->kind != N_BLOCK)
        call_c(g, n, "tk_rt_debug_line");
}

/* x0 = the address of the table made later for this function (or the
 * globals), its fixups noted in table_fix. */
static void debug_table_address(struct gen *g, int reg)
{
    g->table_fix = g->fixup_count;
    address(g, reg, DATA, 0);
}

/* A function starting: x0 its table (made at its end), x1 its frame. */
static usize debug_enter(struct gen *g, const struct tk_node *at)
{
    if (!tk_gen_debug)
        return 0;
    debug_table_address(g, A64_X0);
    usize fix = g->table_fix;
    a64_mov(&g->a, A64_X1, A64_FP);
    call_c(g, at, "tk_rt_debug_enter");
    return fix;
}

/* The table: the name and file, then each variable's name, kind, where
 * it's kept (0 a global, 1 the frame, 2 a box in the frame), its place
 * and line, and its type (debug_type); its address filled in where
 * debug_table_address asked. */
static void debug_table(struct gen *g, const char *name, usize len, struct tk_node **vars, usize count, usize fix,
                        const struct tk_node *arrow)
{
    /* An arrow's variables from around it come after its own: kept in the
     * arrow's boxes, the arrow itself at g->self in the frame. */
    usize own = count;
    struct tk_node **all = NULL;
    if (arrow && arrow->capture_count) {
        all = calloc(count + arrow->capture_count, sizeof(*all));
        if (!all) {
            g->out_of_memory = true;
            return;
        }
        memcpy(all, vars, count * sizeof(*all));
        for (usize i = 0; i < arrow->capture_count; i++)
            all[count + i] = arrow->captures[i];
        vars = all;
        count += arrow->capture_count;
    }
    /* The names first, so the table itself is in one piece. */
    i64 name_at = (i64)add_data(g, name, len, 1);
    add_data(g, "", 1, 1);
    i64 *names = calloc(count ? count : 1, sizeof(i64));
    if (!names) {
        g->out_of_memory = true;
        return;
    }
    i64 *types = calloc(count ? count : 1, sizeof(i64));
    if (!types) {
        free(names);
        g->out_of_memory = true;
        return;
    }
    for (usize i = 0; i < count; i++) {
        names[i] = (i64)add_data(g, vars[i]->text, vars[i]->len, 1);
        add_data(g, "", 1, 1);
        char desc[512];
        usize n = 0;
        debug_type(vars[i]->type, desc, sizeof(desc) - 1, &n, 0);
        desc[n] = '\0';
        types[i] = (i64)add_data(g, desc, n + 1, 1);
    }
    i64 head[3] = { name_at, (i64)g->file_name_at, (i64)count };
    usize at = add_data(g, head, sizeof(head), 8);
    for (usize i = 0; i < count; i++) {
        struct tk_node *v = vars[i];
        i64 entry[6] = { names[i], debug_kind(v), v->global ? 0 : v->boxed ? 2 : 1, v->slot, v->line, types[i] };
        if (i >= own && !v->global) {           /* from around it: box i - own of the arrow */
            entry[2] = 3;
            entry[3] = g->self | (i64)(i - own) << 32;
            entry[4] = 0;
        }
        add_data(g, entry, sizeof(entry), 8);
    }
    free(names);
    free(types);
    free(all);
    if (fix + 1 < g->fixup_count) {
        g->fixups[fix].addend = (i64)at;
        g->fixups[fix + 1].addend = (i64)at;
    }
}

/* reg holds a counted value: one more reference to it (a literal stays as it is). */
static void retain(struct gen *g, int reg)
{
    struct a64 *a = &g->a;
    int done = a64_label(a);
    a64_cbz(a, reg, done);                      /* none */
    a64_ldr(a, A64_X16, reg, 0);                /* its count */
    a64_cmp(a, A64_X16, A64_XZR);
    a64_b_cond(a, A64_LT, done);                /* -1: a literal */
    a64_add_imm(a, A64_X16, A64_X16, 1);
    a64_str(a, A64_X16, reg, 0);
    a64_place(a, done);
}

/* Where the arrow being made keeps var's box, from around it. */
static i64 capture_at(struct gen *g, const struct tk_node *var)
{
    for (usize i = 0; g->fn && i < g->fn->capture_count; i++)
        if (g->fn->captures[i] == var)
            return TK_FUNCTION_BOXES + (i64)i * 8;
    later(g, var, "%.*s can't be reached here (a bug in Tinker)", (int)var->len, var->text);
    return TK_FUNCTION_BOXES;
}

/* reg = var's box: its own, or, from around an arrow, the arrow's. */
static void box_of(struct gen *g, int reg, const struct tk_node *var)
{
    if (var->owner == g->fn) {
        a64_ldr(&g->a, reg, A64_FP, var->slot);
    } else {
        a64_ldr(&g->a, reg, A64_FP, g->self);
        a64_ldr(&g->a, reg, reg, capture_at(g, var));
    }
}

/* reg = the address where var's value is kept: a global, a frame place,
 * or inside its box. */
static void value_place(struct gen *g, int reg, const struct tk_node *var)
{
    if (var->global) {
        address(g, reg, GLOBALS, var->slot);
    } else if (var->boxed) {
        box_of(g, reg, var);
        a64_add_imm(&g->a, reg, reg, TK_BOX_VALUE);
    } else {
        move_sp(&g->a, reg, A64_FP, var->slot);
    }
}

static void load_var(struct gen *g, int reg, const struct tk_node *var)
{
    value_place(g, A64_X17, var);
    a64_ldr(&g->a, reg, A64_X17, 0);
    if (holds_counted(var))
        retain(g, reg);
}

/* Straight into the place, for one known to be empty. */
static void store_var(struct gen *g, int reg, const struct tk_node *var)
{
    value_place(g, A64_X17, var);
    a64_str(&g->a, reg, A64_X17, 0);
}

static void load_shape(struct gen *g, int reg, struct shape sh);

/* x0 = a new box holding x0, a value of var's type. */
static void new_box(struct gen *g, const struct tk_node *at, const struct tk_node *var)
{
    a64_mov(&g->a, A64_X1, A64_X0);
    load_shape(g, A64_X0, shape_of(g, var->type));
    call_c(g, at, "tk_rt_box_new");
}

/* x0 goes into var's own place, which gives up what it held. */
static void swap_into(struct gen *g, const struct tk_node *at, i64 slot)
{
    a64_ldr(&g->a, A64_X1, A64_FP, slot);
    a64_str(&g->a, A64_X0, A64_FP, slot);
    a64_mov(&g->a, A64_X0, A64_X1);
    call_c(g, at, "tk_rt_release");
}

/* The values in x0 up go into vars. A counted value's place gives up the
 * value it had (0 at first, which tk_rt_release passes over). `fresh`
 * for a let (and each round of a for ... of): as in JavaScript, each is a
 * new variable, so a boxed one gets a new box, and an arrow made before
 * keeps the old one. */
static void store_vars(struct gen *g, const struct tk_node *at, usize count, struct tk_node *const *vars, bool fresh)
{
    struct a64 *a = &g->a;
    bool work = false;
    for (usize i = 0; i < count; i++)
        work |= holds_counted(vars[i]) || vars[i]->boxed;
    if (!work) {
        for (usize i = 0; i < count; i++)
            store_var(g, (int)i, vars[i]);
        return;
    }
    for (usize i = 0; i < count; i++)
        push(g, (int)i);
    for (usize i = 0; i < count; i++) {
        a64_ldr(a, A64_X0, A64_SP, (i64)(count - 1 - i) * 16);
        if (vars[i]->boxed && fresh) {
            new_box(g, at, vars[i]);
            swap_into(g, at, vars[i]->slot);
        } else if (holds_counted(vars[i])) {
            value_place(g, A64_X17, vars[i]);
            a64_ldr(a, A64_X1, A64_X17, 0);
            a64_str(a, A64_X0, A64_X17, 0);
            a64_mov(a, A64_X0, A64_X1);
            call_c(g, at, "tk_rt_release");
        } else {
            store_var(g, A64_X0, vars[i]);
        }
    }
    move_sp(a, A64_SP, A64_SP, (i64)count * 16);
}

/* A for loop's boxed variable before each step: a new box with its value,
 * as JavaScript gives each round its own (an arrow made in a round keeps
 * that round's). */
static void rebox(struct gen *g, const struct tk_node *at, const struct tk_node *var)
{
    load_var(g, A64_X0, var);
    new_box(g, at, var);
    swap_into(g, at, var->slot);
}

/* Values */

static void value(struct gen *g, struct tk_node *n);

/* x0 = an arrow, as a value. Its code is made after the code it's in. */
static void arrow(struct gen *g, struct tk_node *n)
{
    if (!grow(g, (void **)&g->pending, &g->pending_room, g->pending_count + 1, sizeof(*g->pending)))
        return;
    n->slot = a64_label(&g->a);
    g->pending[g->pending_count++] = (struct pending){ n, g->file_name, g->file_name_at };
    function_value(g, A64_X0, (int)n->slot, n->count);
    if (!n->capture_count)
        return;
    /* One that sees variables around it: a new value holding their boxes. */
    a64_mov_imm(&g->a, A64_X1, n->capture_count);
    call_c(g, n, "tk_rt_function_new");
    push(g, A64_X0);
    for (usize i = 0; i < n->capture_count; i++) {
        box_of(g, A64_X1, n->captures[i]);
        retain(g, A64_X1);
        a64_ldr(&g->a, A64_X0, A64_SP, 0);
        a64_str(&g->a, A64_X1, A64_X0, TK_FUNCTION_BOXES + (i64)i * 8);
    }
    pop(g, A64_X0);
}

/* x0 = x0 op x1, for whole numbers and bools, stopping on overflow. */
static void operate(struct gen *g, enum tk_tok op, const struct tk_node *at)
{
    struct a64 *a = &g->a;
    static const struct { enum tk_tok op; enum a64_cond cond; } compares[] = {
        { TK_EQ, A64_EQ }, { TK_NE, A64_NE }, { TK_LT, A64_LT },
        { TK_LE, A64_LE }, { TK_GT, A64_GT }, { TK_GE, A64_GE },
    };
    for (usize i = 0; i < sizeof(compares) / sizeof(compares[0]); i++) {
        if (compares[i].op == op) {
            a64_cmp(a, A64_X0, A64_X1);
            a64_cset(a, A64_X0, compares[i].cond);
            return;
        }
    }
    op = tk_plain_op(op);
    switch (op) {
    case TK_PLUS:
        a64_adds(a, A64_X0, A64_X0, A64_X1);
        a64_b_cond(a, A64_VS, stop_label(g, at, TK_STOP_OVERFLOW));
        break;
    case TK_MINUS:
        a64_subs(a, A64_X0, A64_X0, A64_X1);
        a64_b_cond(a, A64_VS, stop_label(g, at, TK_STOP_OVERFLOW));
        break;
    case TK_STAR:
        /* The full answer is 128 bits: it fits if the top half is just
         * the bottom half's sign, repeated. */
        a64_smulh(a, A64_X2, A64_X0, A64_X1);
        a64_mul(a, A64_X0, A64_X0, A64_X1);
        a64_mov_imm(a, A64_X3, 63);
        a64_asr(a, A64_X3, A64_X0, A64_X3);
        a64_cmp(a, A64_X2, A64_X3);
        a64_b_cond(a, A64_NE, stop_label(g, at, TK_STOP_OVERFLOW));
        break;
    case TK_PERCENT:
        a64_cbz(a, A64_X1, stop_label(g, at, TK_STOP_DIVIDE_BY_ZERO));
        a64_sdiv(a, A64_X2, A64_X0, A64_X1);
        a64_msub(a, A64_X0, A64_X2, A64_X1, A64_X0);
        break;
    /* Bits never overflow: what goes past the top is dropped. */
    case TK_AMP:
        a64_and(a, A64_X0, A64_X0, A64_X1);
        break;
    case TK_BAR:
        a64_orr(a, A64_X0, A64_X0, A64_X1);
        break;
    case TK_CARET:
        a64_eor(a, A64_X0, A64_X0, A64_X1);
        break;
    case TK_SHL:
    case TK_SHR:
    case TK_USHR:
        /* 0 to 63 places. A number written out was checked by the checker;
         * any other is checked here (below 0 is a big number, unsigned). */
        if (!at->b || at->b->kind != N_INT) {
            a64_cmp_imm(a, A64_X1, 63);
            a64_b_cond(a, A64_HI, stop_label(g, at, TK_STOP_SHIFT));
        }
        if (op == TK_SHL)
            a64_lsl(a, A64_X0, A64_X0, A64_X1);
        else if (op == TK_SHR)
            a64_asr(a, A64_X0, A64_X0, A64_X1);
        else
            a64_lsr(a, A64_X0, A64_X0, A64_X1);
        break;
    default:
        later(g, at, "%s isn't made yet", tk_tok_name(op));
    }
}

/* x0 = x0 op x1, for decimals: compared, or worked out and checked.
 * Dividing by zero (or -0.0) stops, as for whole numbers. */
static void decimal_operate(struct gen *g, enum tk_tok op, const struct tk_node *at)
{
    struct a64 *a = &g->a;
    static const struct { enum tk_tok op; enum a64_cond cond; } compares[] = {
        { TK_EQ, A64_EQ }, { TK_NE, A64_NE }, { TK_LT, A64_MI },
        { TK_LE, A64_LS }, { TK_GT, A64_GT }, { TK_GE, A64_GE },
    };
    a64_fmov_from_x(a, 0, A64_X0);
    a64_fmov_from_x(a, 1, A64_X1);
    for (usize i = 0; i < sizeof(compares) / sizeof(compares[0]); i++) {
        if (compares[i].op == op) {
            a64_fcmp(a, 0, 1);
            a64_cset(a, A64_X0, compares[i].cond);
            return;
        }
    }
    switch (op) {
    case TK_PLUS:
    case TK_PLUS_EQ:
        a64_fadd(a, 0, 0, 1);
        break;
    case TK_MINUS:
    case TK_MINUS_EQ:
        a64_fsub(a, 0, 0, 1);
        break;
    case TK_STAR:
    case TK_STAR_EQ:
        a64_fmul(a, 0, 0, 1);
        break;
    case TK_SLASH:
    case TK_SLASH_EQ:
    case TK_PERCENT:
    case TK_PERCENT_EQ:
        a64_fmov_from_x(a, 2, A64_XZR);
        a64_fcmp(a, 1, 2);
        a64_b_cond(a, A64_EQ, stop_label(g, at, TK_STOP_DIVIDE_BY_ZERO));
        if (op == TK_SLASH || op == TK_SLASH_EQ)
            a64_fdiv(a, 0, 0, 1);
        else
            call_c(g, at, "fmod");                  /* exact, with the left side's sign, as % on ints */
        break;
    default:
        later(g, at, "%s isn't made yet", tk_tok_name(op));
        return;
    }
    check_decimal(g, at);
    a64_fmov_to_x(a, A64_X0, 0);
}

/* x0 = x0 op x1, for strings: joined, or compared. The runtime takes both
 * strings' references. */
static void string_operate(struct gen *g, enum tk_tok op, const struct tk_node *at)
{
    struct a64 *a = &g->a;
    static const struct { enum tk_tok op; enum a64_cond cond; } compares[] = {
        { TK_EQ, A64_EQ }, { TK_NE, A64_NE }, { TK_LT, A64_LT },
        { TK_LE, A64_LE }, { TK_GT, A64_GT }, { TK_GE, A64_GE },
    };
    if (op == TK_PLUS || op == TK_PLUS_EQ) {
        call_c(g, at, "tk_rt_join");
        return;
    }
    for (usize i = 0; i < sizeof(compares) / sizeof(compares[0]); i++) {
        if (compares[i].op == op) {
            call_c(g, at, "tk_rt_compare");
            a64_cmp(a, A64_X0, A64_XZR);
            a64_cset(a, A64_X0, compares[i].cond);
            return;
        }
    }
    later(g, at, "%s on strings isn't made yet", tk_tok_name(op));
}

static void binary(struct gen *g, struct tk_node *n)
{
    struct a64 *a = &g->a;
    if (n->op == TK_NONE_OR) {                  /* a ?? b: b only when a is none (0) */
        int other = a64_label(a), end = a64_label(a);
        value(g, n->a);
        a64_cbz(a, A64_X0, other);
        if (kind_of(n->a) == T_BOXED && kind(n->type) != T_BOXED) {
            unwrap(g, n);
            fit(g, A64_X0, kind(boxed_of(n->a->type)), n->type);
        }
        a64_b(a, end);
        a64_place(a, other);
        value(g, n->b);
        fit(g, A64_X0, kind_of(n->b), n->type);
        a64_place(a, end);
        return;
    }
    if (n->op == TK_AND || n->op == TK_OR) {
        int end = a64_label(a);
        value(g, n->a);
        if (n->op == TK_AND)
            a64_cbz(a, A64_X0, end);
        else
            a64_cbnz(a, A64_X0, end);
        value(g, n->b);
        a64_place(a, end);
        return;
    }
    enum tk_type_kind ka = kind_of(n->a), kb = kind_of(n->b);
    if ((ka == T_NONE || kb == T_NONE) && (n->op == TK_EQ || n->op == TK_NE)) {
        /* x == none: is it 0? The other side's reference is given up. */
        struct tk_node *other = ka == T_NONE ? n->b : n->a;
        value(g, other);
        a64_mov(a, A64_X1, A64_X0);
        a64_cmp(a, A64_X1, A64_XZR);
        a64_cset(a, A64_X0, n->op == TK_EQ ? A64_EQ : A64_NE);
        if (counted(kind_of(other))) {
            push(g, A64_X0);
            a64_mov(a, A64_X0, A64_X1);
            call_c(g, n, "tk_rt_release");
            pop(g, A64_X0);
        }
        return;
    }
    bool whole = (ka == T_INT || ka == T_BOOL) && (kb == T_INT || kb == T_BOOL) && n->op != TK_SLASH;
    bool decimal = is_number(ka) && is_number(kb) && !whole;    /* a float on either side, or / */
    bool text = is_text(ka) && is_text(kb);
    bool lists = ((ka == T_LIST && kb == T_LIST) || (ka == T_RECORD && kb == T_RECORD) ||
                  (ka == T_BYTES && kb == T_BYTES) || (ka == T_MAP && kb == T_MAP) ||
                  (ka == T_HANDLE && kb == T_HANDLE)) &&      /* the same window: the same one */
                 (n->op == TK_EQ || n->op == TK_NE);
    if (lists) {                                /* item by item; the runtime takes both */
        value(g, n->a);
        push(g, A64_X0);
        value(g, n->b);
        a64_mov(a, A64_X1, A64_X0);
        pop(g, A64_X0);
        call_c(g, n, "tk_rt_equal");
        if (n->op == TK_NE) {
            a64_cmp_imm(a, A64_X0, 0);
            a64_cset(a, A64_X0, A64_EQ);
        }
        return;
    }
    if (!whole && !decimal && !text) {
        later(g, n, "%s on these isn't made yet", tk_tok_name(n->op));
        return;
    }
    value(g, n->a);
    if (decimal && ka == T_INT)
        to_decimal(g, A64_X0);
    push(g, A64_X0);
    value(g, n->b);
    if (decimal && kb == T_INT)
        to_decimal(g, A64_X0);
    a64_mov(a, A64_X1, A64_X0);
    pop(g, A64_X0);
    if (decimal)
        decimal_operate(g, n->op, n);
    else if (text)
        string_operate(g, n->op, n);
    else
        operate(g, n->op, n);
}

/* A call: values worked out left to right and pushed, then loaded into
 * x0 up, so each sees the values before it unchanged. Strings handed to
 * the runtime are released after the call (each was made for it, or is
 * a literal, which release leaves alone). */
/* x0 holds a value of kind k: x0 = its text, as string() makes it. */
static void to_text(struct gen *g, enum tk_type_kind k, const struct tk_node *at)
{
    if (k == T_INT) {
        call_c(g, at, "tk_rt_string_int");
    } else if (k == T_BOOL) {
        call_c(g, at, "tk_rt_string_bool");
    } else if (k == T_FLOAT) {
        a64_fmov_from_x(&g->a, 0, A64_X0);
        call_c(g, at, "tk_rt_string_float");
    } else if (k == T_ERROR) {
        call_c(g, at, "tk_rt_string_error");    /* its words, or "none" */
    } else if (k == T_BYTES) {
        call_c(g, at, "tk_rt_text_bytes");      /* string(b): bad bytes as U+FFFD */
    } else if (!is_text(k)) {
        later(g, at, "this conversion isn't made yet");
    }
}

/* `text ${value} text`: each part as its text, joined in order. */
static void template(struct gen *g, struct tk_node *n)
{
    for (usize i = 0; i < n->count; i++) {
        value(g, n->items[i]);
        to_text(g, kind_of(n->items[i]), n->items[i]);
        if (i > 0) {
            a64_mov(&g->a, A64_X1, A64_X0);
            pop(g, A64_X0);
            call_c(g, n, "tk_rt_join");
        }
        if (i + 1 < n->count)
            push(g, A64_X0);
    }
}

static bool named(const struct tk_node *n, const char *word)
{
    return strlen(word) == n->len && memcmp(word, n->text, n->len) == 0;
}

static void load_shape(struct gen *g, int reg, struct shape sh)
{
    if (sh.symbol)
        address(g, reg, sh.symbol, sh.addend);
    else
        a64_mov_imm(&g->a, reg, 0);
}

/* m[k] into x0: its value, or none (0) if k isn't there. An int, float or
 * bool that may be none goes into a box, as everywhere (T_BOXED). */
static void map_get(struct gen *g, struct tk_node *n)
{
    struct a64 *a = &g->a;
    struct tk_type *of = solid(n->a->type)->of;
    value(g, n->a);
    push(g, A64_X0);
    value(g, n->b);
    a64_mov(a, A64_X1, A64_X0);
    pop(g, A64_X0);
    call_c(g, n, "tk_rt_map_get");              /* the value, and whether it was there */
    if (kind(n->type) == T_BOXED && kind(of) != T_BOXED) {
        int none = a64_label(a), done = a64_label(a);
        a64_cbz(a, A64_X1, none);
        wrap(g, A64_X0, of);
        a64_b(a, done);
        a64_place(a, none);
        a64_mov_imm(a, A64_X0, 0);
        a64_place(a, done);
    }
}

/* s.length, s.bytes, s[i], list.length, list[i], b.length, b[i], m.size
 * and m[k]: the runtime takes the string's, list's, bytes' or map's
 * reference. */
static void part(struct gen *g, struct tk_node *n)
{
    enum tk_type_kind k = kind_of(n->a);
    if (n->kind == N_INDEX && k == T_MAP) {
        map_get(g, n);
        return;
    }
    value(g, n->a);
    if (n->kind == N_INDEX) {
        push(g, A64_X0);
        value(g, n->b);
        a64_mov(&g->a, A64_X1, A64_X0);
        pop(g, A64_X0);
        call_c(g, n, k == T_LIST ? "tk_rt_list_get" : k == T_BYTES ? "tk_rt_bytes_get" : "tk_rt_char_at");
        return;
    }
    static const struct { enum tk_type_kind kind; const char *field, *helper; } fields[] = {
        { T_STRING, "length", "tk_rt_length" }, { T_STRING, "bytes", "tk_rt_bytes" },
        { T_LIST, "length", "tk_rt_list_length" }, { T_BYTES, "length", "tk_rt_bytes_length" },
        { T_MAP, "size", "tk_rt_map_size" },
    };
    if (k == T_TEXT)
        k = T_STRING;
    for (usize i = 0; i < sizeof(fields) / sizeof(fields[0]); i++) {
        if (fields[i].kind == k && named(n, fields[i].field)) {
            call_c(g, n, fields[i].helper);
            return;
        }
    }
    later(g, n, "this isn't made yet");
}

static bool grows_from(const struct tk_node *spread, struct tk_type *t);
static void list_from(struct gen *g, struct tk_type *t, struct tk_node **items, usize count,
                      const struct tk_node *taking);

/* A new list of type t from these values (and ...lists) into x0. Each
 * int going where a float is kept becomes a decimal. `taking`, or NULL:
 * the variable being set to this list, for v = [...v, x]. */
/* The runtime's functions for building a list, or bytes (lists.c, bytes.c). */
struct builder {
    const char *add, *concat, *take;
};

static struct builder builder(struct tk_type *t)
{
    if (kind(t) == T_BYTES)
        return (struct builder){ "tk_rt_bytes_add", "tk_rt_bytes_concat", "tk_rt_bytes_take" };
    return (struct builder){ "tk_rt_list_add", "tk_rt_list_concat", "tk_rt_list_take" };
}

/* A new list (or bytes) of type t from these values (and ...lists) into
 * x0. Each int going where a float is kept becomes a decimal; each byte is
 * checked by the runtime. `taking`, or NULL: the variable being set to
 * this list, for v = [...v, x]. */
static void list_of(struct gen *g, const struct tk_node *at, struct tk_type *t, struct tk_node **items, usize count,
                    const struct tk_node *taking)
{
    struct a64 *a = &g->a;
    bool raw = kind(t) == T_BYTES;
    struct tk_type *of = raw ? NULL : solid(t)->of;
    struct builder b = builder(t);
    if (count && grows_from(items[0], t)) {
        list_from(g, t, items, count, taking);
        return;
    }
    bool spreads = false;
    for (usize i = 0; i < count; i++)
        spreads |= items[i]->kind == N_SPREAD;
    if (raw) {
        a64_mov_imm(a, A64_X0, spreads ? 0 : count);
        call_c(g, at, "tk_rt_bytes_new");
    } else {
        load_shape(g, A64_X0, shape_of(g, t));
        a64_mov_imm(a, A64_X1, spreads ? 0 : count);
        call_c(g, at, "tk_rt_list_new");
    }
    push(g, A64_X0);
    for (usize i = 0; i < count; i++) {
        struct tk_node *item = items[i];
        if (item->kind == N_SPREAD) {
            value(g, item->a);
        } else {
            value(g, item);
            fit(g, A64_X0, kind_of(item), of);
        }
        if (spreads) {
            a64_mov(a, A64_X1, A64_X0);
            pop(g, A64_X0);
            call_c(g, item, item->kind == N_SPREAD ? b.concat : b.add);
            push(g, A64_X0);
        } else if (raw) {                       /* checked: 0 to 255 */
            a64_mov(a, A64_X2, A64_X0);
            a64_mov_imm(a, A64_X1, i);
            a64_ldr(a, A64_X0, A64_SP, 0);
            call_c(g, item, "tk_rt_bytes_put");
        } else {
            a64_ldr(a, A64_X1, A64_SP, 0);
            a64_str(a, A64_X0, A64_X1, TK_LIST_ITEMS + (i64)i * 8);
        }
    }
    pop(g, A64_X0);
}

/* Can [...a, x] grow a itself? Only if a's items are laid out as the
 * new list's are; bytes always are. */
static bool grows_from(const struct tk_node *spread, struct tk_type *t)
{
    if (spread->kind != N_SPREAD || !spread->a)
        return false;
    if (kind(t) == T_BYTES)
        return kind_of(spread->a) == T_BYTES;
    return kind_of(spread->a) == T_LIST && same_layout(spread->a->type, t, 0);
}

/* [...a, x, ...b] into x0, starting from a itself rather than an empty
 * list: one held only here grows where it is (lists.c, `longer`), and a
 * shared one is copied first, as any change to a list is. Every value is
 * worked out first, in order, and kept on the stack; then, for
 * v = [...v, x], v lets go of its list if nobody else holds it
 * (tk_rt_list_take), and the rest are added. So v = [...v, x] adds one
 * item without copying the list. */
static void list_values(struct gen *g, struct tk_type *t, struct tk_node **items, usize count);
static void list_finish(struct gen *g, struct tk_type *t, struct tk_node **items, usize count,
                        const struct tk_node *taking, bool place_on_top);

static void list_from(struct gen *g, struct tk_type *t, struct tk_node **items, usize count,
                      const struct tk_node *taking)
{
    list_values(g, t, items, count);
    list_finish(g, t, items, count, taking, false);
}

/* The first half: a's list, then each value after it, pushed in order. */
static void list_values(struct gen *g, struct tk_type *t, struct tk_node **items, usize count)
{
    struct tk_type *of = kind(t) == T_BYTES ? NULL : solid(t)->of;
    value(g, items[0]->a);
    push(g, A64_X0);
    for (usize i = 1; i < count; i++) {
        struct tk_node *item = items[i];
        if (item->kind == N_SPREAD) {
            value(g, item->a);
        } else {
            value(g, item);
            fit(g, A64_X0, kind_of(item), of);
        }
        push(g, A64_X0);
    }
}

/* The second half: the place being set lets go of the list if nobody
 * else holds it, and the rest are added, giving the list in x0. The place
 * is `taking`'s, or with place_on_top, an address pushed after the
 * values, which ends in x1. */
static void list_finish(struct gen *g, struct tk_type *t, struct tk_node **items, usize count,
                        const struct tk_node *taking, bool place_on_top)
{
    struct a64 *a = &g->a;
    struct builder b = builder(t);
    usize rest = count - 1;
    i64 top = place_on_top ? 16 : 0;
    i64 base = top + (i64)rest * 16;            /* where the list is kept, on the stack */
    if (taking || place_on_top) {
        a64_ldr(a, A64_X0, A64_SP, base);
        if (taking)
            value_place(g, A64_X1, taking);
        else
            a64_ldr(a, A64_X1, A64_SP, 0);
        call_c(g, items[0], b.take);
        a64_str(a, A64_X0, A64_SP, base);
    }
    for (usize i = 1; i < count; i++) {
        a64_ldr(a, A64_X0, A64_SP, base);
        a64_ldr(a, A64_X1, A64_SP, top + (i64)(rest - i) * 16);
        call_c(g, items[i], items[i]->kind == N_SPREAD ? b.concat : b.add);
        a64_str(a, A64_X0, A64_SP, base);
    }
    a64_ldr(a, A64_X0, A64_SP, base);
    if (place_on_top)
        a64_ldr(a, A64_X1, A64_SP, 0);
    move_sp(a, A64_SP, A64_SP, base + 16);
}

/* A record of type t into x0: { name: value, ...other }, in order, so a
 * later field takes the place of one copied before it. */
static void record_of(struct gen *g, struct tk_node *n, struct tk_type *t)
{
    struct a64 *a = &g->a;
    load_shape(g, A64_X0, shape_of(g, t));
    call_c(g, n, "tk_rt_record_new");
    push(g, A64_X0);
    for (usize i = 0; i < n->count; i++) {
        struct tk_node *f = n->items[i];
        if (f->kind == N_FIELD) {
            struct tk_type *want = field_at(t, field_place(t, f->text, f->len))->type;
            value(g, f->a);
            fit(g, A64_X0, kind_of(f->a), want);
            a64_mov(a, A64_X2, A64_X0);
            a64_mov_imm(a, A64_X1, (u64)field_place(t, f->text, f->len));
            a64_ldr(a, A64_X0, A64_SP, 0);
            call_c(g, f, "tk_rt_record_put");
            continue;
        }
        struct tk_type *from = solid(f->a->type);    /* ...other: each of its fields */
        value(g, f->a);
        push(g, A64_X0);
        for (usize j = 0; j < from->field_count; j++) {
            struct tk_field *ff = &from->fields[j];
            a64_ldr(a, A64_X0, A64_SP, 0);
            a64_ldr(a, A64_X2, A64_X0, TK_RECORD_FIELDS + field_place(from, ff->name, ff->len) * 8);
            if (counted(kind(ff->type)))
                retain(g, A64_X2);
            a64_mov_imm(a, A64_X1, (u64)field_place(t, ff->name, ff->len));
            a64_ldr(a, A64_X0, A64_SP, 16);
            call_c(g, f, "tk_rt_record_put");
        }
        pop(g, A64_X0);
        call_c(g, f, "tk_rt_release");
    }
    pop(g, A64_X0);
}

/* The empty value of type t into x0: 0, false, 0.0, "", [], empty bytes or
 * map, or a record of those. */
static void empty(struct gen *g, const struct tk_node *at, struct tk_type *t)
{
    struct a64 *a = &g->a;
    enum tk_type_kind k = kind(t);
    if (may_be_none(t)) {
        a64_mov_imm(a, A64_X0, 0);              /* none */
    } else if (k == T_BYTES) {
        a64_mov_imm(a, A64_X0, 0);
        call_c(g, at, "tk_rt_bytes_new");
    } else if (k == T_MAP) {
        load_shape(g, A64_X0, shape_of(g, t));
        call_c(g, at, "tk_rt_map_new");
    } else if (k == T_LIST) {
        load_shape(g, A64_X0, shape_of(g, t));
        a64_mov_imm(a, A64_X1, 0);
        call_c(g, at, "tk_rt_list_new");
    } else if (k == T_RECORD) {
        load_shape(g, A64_X0, shape_of(g, t));
        call_c(g, at, "tk_rt_record_new");
        for (usize i = 0; i < solid(t)->field_count; i++) {
            push(g, A64_X0);
            empty(g, at, field_at(t, (i64)i)->type);
            a64_mov(a, A64_X2, A64_X0);
            a64_mov_imm(a, A64_X1, i);
            pop(g, A64_X0);
            call_c(g, at, "tk_rt_record_put");
        }
    } else if (counted(k)) {
        address(g, A64_X0, DATA, (i64)add_string(g, "", 0));
    } else {
        a64_mov_imm(a, A64_X0, 0);
    }
}

/* list.with(i, item), list.toSpliced(start, skip, items...), list.filter(f)
 * and list.map(f): x0 = the new list. */
/* s.NAME(...) and list.NAME(...) from methods.h: the value, then each
 * input (0 for one left out), then how many were written. The runtime
 * takes the references. */
static void method_call(struct gen *g, struct tk_node *n, const struct tk_method *m)
{
    struct a64 *a = &g->a;
    struct tk_node *f = n->a;
    usize most = strlen(m->inputs);
    value(g, f->a);
    push(g, A64_X0);
    for (usize i = 0; i < most; i++) {
        if (i < n->count) {
            value(g, n->items[i]);
            if (m->inputs[i] == 'T')
                fit(g, A64_X0, kind_of(n->items[i]), solid(f->a->type)->of);
        } else {
            a64_mov_imm(a, A64_X0, 0);
        }
        push(g, A64_X0);
    }
    for (usize i = 0; i <= most; i++)
        a64_ldr(a, (int)i, A64_SP, (i64)(most - i) * 16);
    a64_mov_imm(a, (int)most + 1, n->count);
    call_c(g, n, m->symbol);
    move_sp(a, A64_SP, A64_SP, (i64)(most + 1) * 16);
}

static void list_call(struct gen *g, struct tk_node *n)
{
    struct a64 *a = &g->a;
    struct tk_node *f = n->a;
    struct tk_type *of = solid(f->a->type)->of;
    const struct tk_method *m = tk_method_find(TK_ON_LIST, f->text, f->len);
    if (m) {
        method_call(g, n, m);
        return;
    }
    value(g, f->a);
    push(g, A64_X0);
    if (named(f, "reduce")) {                   /* the runtime calls the function for each item */
        value(g, n->items[0]);
        push(g, A64_X0);
        value(g, n->items[1]);
        fit(g, A64_X0, kind_of(n->items[1]), n->type);
        a64_mov(a, A64_X2, A64_X0);
        load_shape(g, A64_X3, shape_of(g, n->type));
        pop(g, A64_X1);
        pop(g, A64_X0);
        call_c(g, n, "tk_rt_list_reduce");
        return;
    }
    if (named(f, "filter") || named(f, "map")) {     /* the runtime calls the function for each item */
        value(g, n->items[0]);
        a64_mov(a, A64_X1, A64_X0);
        load_shape(g, A64_X2, shape_of(g, n->type));
        pop(g, A64_X0);
        call_c(g, n, named(f, "map") ? "tk_rt_list_map" : "tk_rt_list_filter");
        return;
    }
    if (named(f, "with")) {
        value(g, n->items[0]);
        push(g, A64_X0);
        value(g, n->items[1]);
        fit(g, A64_X0, kind_of(n->items[1]), of);
        a64_mov(a, A64_X2, A64_X0);
        pop(g, A64_X1);
        pop(g, A64_X0);
        call_c(g, n, "tk_rt_list_with");
        return;
    }
    value(g, n->items[0]);
    push(g, A64_X0);
    value(g, n->items[1]);
    push(g, A64_X0);
    list_of(g, n, f->a->type, n->items + 2, n->count - 2, NULL);
    a64_mov(a, A64_X3, A64_X0);
    pop(g, A64_X2);
    pop(g, A64_X1);
    pop(g, A64_X0);
    call_c(g, n, "tk_rt_list_spliced");
}

/* f(...) for any value f holding a function: f, then the values, are
 * worked out and pushed; the function's code is called with f in x9
 * (runtime.h), which keeps its reference until the call is done. */
static void call_value(struct gen *g, struct tk_node *n)
{
    struct a64 *a = &g->a;
    struct tk_type *t = solid(n->a->type);
    if (n->count > MAX_REGISTERS || t->count > MAX_REGISTERS) {
        later(g, n, "calls with more than %d values or results aren't made yet", MAX_REGISTERS);
        return;
    }
    value(g, n->a);
    push(g, A64_X0);
    for (usize i = 0; i < n->count; i++) {
        value(g, n->items[i]);
        fit(g, A64_X0, kind_of(n->items[i]), t->fields[i].type);
        push(g, A64_X0);
    }
    for (usize i = 0; i < n->count; i++)
        a64_ldr(a, (int)i, A64_SP, (i64)(n->count - 1 - i) * 16);
    a64_ldr(a, TK_FUNCTION_SELF, A64_SP, (i64)n->count * 16);
    a64_ldr(a, A64_X16, TK_FUNCTION_SELF, TK_FUNCTION_CODE);
    a64_blr(a, A64_X16);
    for (usize r = 0; r < t->count; r++)       /* kept while f is given up */
        push(g, (int)r);
    a64_ldr(a, A64_X0, A64_SP, (i64)(t->count + n->count) * 16);
    call_c(g, n, "tk_rt_release");
    for (usize r = t->count; r-- > 0;)
        pop(g, (int)r);
    move_sp(a, A64_SP, A64_SP, (i64)(n->count + 1) * 16);
}

static void call(struct gen *g, struct tk_node *n)
{
    struct a64 *a = &g->a;
    struct tk_node *f = n->a, *fn = f ? f->decl : NULL;
    if (f && f->kind == N_MEMBER && kind_of(f) == T_LIST) {
        if (storable(g, n, n->type))
            list_call(g, n);
        return;
    }
    if (f && f->kind == N_MEMBER && (is_text(kind_of(f)) || kind_of(f) == T_BYTES || kind_of(f) == T_MAP)) {
        enum tk_method_on on = kind_of(f) == T_BYTES ? TK_ON_BYTES : kind_of(f) == T_MAP ? TK_ON_MAP : TK_ON_STRING;
        if (storable(g, n, n->type))
            method_call(g, n, tk_method_find(on, f->text, f->len));
        return;
    }
    if (kind_of(f) == T_FUNCTION && !(fn && fn->kind == N_FUNCTION)) {
        call_value(g, n);
        return;
    }
    if (!fn) {
        /* A conversion: int(...), string(...) and so on. */
        enum tk_type_kind from = kind_of(n->items[0]), to = kind_of(n);
        value(g, n->items[0]);
        if (to == T_STRING) {
            to_text(g, from, n);
        } else if (to == T_FLOAT && from == T_INT) {
            to_decimal(g, A64_X0);
        } else if (to == T_INT && from == T_FLOAT) {
            /* The decimals cut off; too big for an int stops, as overflow
             * does. It fits if -2^63 <= x < 2^63. */
            a64_fmov_from_x(a, 0, A64_X0);
            a64_mov_imm(a, A64_X16, 0x43E0000000000000);     /* 2^63 */
            a64_fmov_from_x(a, 1, A64_X16);
            a64_fcmp(a, 0, 1);
            a64_b_cond(a, A64_GE, stop_label(g, n, TK_STOP_OVERFLOW));
            a64_fneg(a, 1, 1);
            a64_fcmp(a, 0, 1);
            a64_b_cond(a, A64_LT, stop_label(g, n, TK_STOP_OVERFLOW));
            a64_fcvtzs(a, A64_X0, 0);
        } else if (is_text(from) && (kind_at(n, 0) == T_INT || kind_at(n, 0) == T_FLOAT)) {
            /* int("42"): the number and an error; the runtime takes the text's reference */
            call_c(g, n, kind_at(n, 0) == T_INT ? "tk_rt_int_text" : "tk_rt_float_text");
        } else if (to == T_ERROR && is_text(from)) {
            /* error("Not found"): an error is its words */
        } else if (to == T_BYTES && is_text(from)) {
            call_c(g, n, "tk_rt_bytes_text");   /* bytes("text"): its UTF-8 */
        } else if (to != from) {
            later(g, n, "this conversion isn't made yet");
        }
        return;
    }
    if (!fn->external && n->count > MAX_REGISTERS) {
        later(g, n, "calls with more than %d values aren't made yet", MAX_REGISTERS);
        return;
    }
    u32 moved = n == g->move_call ? g->move_inputs : 0;
    if (moved)
        g->move_call = NULL;
    for (usize i = 0; i < n->count; i++) {
        enum tk_type_kind k = kind_of(n->items[i]);
        if (i < 32 && moved >> i & 1) {
            /* v = f(v): v's reference is handed over and v left empty, so
             * f holds v's value only once and can change it in place. */
            value_place(g, A64_X17, n->items[i]->decl);
            a64_ldr(a, A64_X0, A64_X17, 0);
            a64_str(a, A64_XZR, A64_X17, 0);
        } else {
            value(g, n->items[i]);
        }
        if (kind(fn->items[i]->type) == T_PRINTABLE)
            to_text(g, k, n->items[i]);         /* handed over as its text */
        fit(g, A64_X0, k, fn->items[i]->type);
        push(g, A64_X0);
    }
    /* Into registers: Tinker's own functions take everything in x0 up; C
     * takes decimals in d0 up and the rest in x0 up, 8 of each, and any
     * past those on the stack, 8 bytes each in order (AAPCS64), in room
     * made below the values (`spill`, kept a multiple of 16). */
    usize past = 0;
    for (int i = 0, x = 0, d = 0; fn->external && i < (int)n->count; i++)
        past += kind(fn->items[i]->type) == T_FLOAT ? d++ >= MAX_REGISTERS : x++ >= MAX_REGISTERS;
    i64 spill = (i64)((past * 8 + 15) & ~(usize)15);
    if (spill)
        move_sp(a, A64_SP, A64_SP, -spill);
    int xs = 0, ds = 0;
    i64 stacked = 0;
    for (usize i = 0; i < n->count; i++) {
        i64 at = spill + (i64)(n->count - 1 - i) * 16;
        bool decimal = fn->external && kind(fn->items[i]->type) == T_FLOAT;
        if ((decimal ? ds : xs) >= MAX_REGISTERS) {
            a64_ldr(a, A64_X16, A64_SP, at);
            a64_str(a, A64_X16, A64_SP, stacked);
            stacked += 8;
        } else if (decimal) {
            a64_ldr(a, A64_X16, A64_SP, at);
            a64_fmov_from_x(a, ds++, A64_X16);
        } else {
            a64_ldr(a, xs++, A64_SP, at);
        }
    }
    if (fn->external) {
        char *symbol = malloc(fn->len + 8);
        if (!symbol) {
            g->out_of_memory = true;
            return;
        }
        memcpy(symbol, "tinker_", 7);
        memcpy(symbol + 7, fn->text, fn->len);
        symbol[fn->len + 7] = '\0';
        call_c(g, n, symbol);                   /* freed with the fixups */
        if (spill)
            move_sp(a, A64_SP, A64_SP, spill);
        if (kind_of(n) == T_FLOAT) {            /* C's decimal comes back in d0: checked */
            check_decimal(g, n);
            a64_fmov_to_x(a, A64_X0, 0);
        }
    } else {
        a64_bl(a, (int)fn->slot);
    }
    /* C borrows what it's handed: its strings, functions and other counted
     * values are given up after the call (C keeps its own reference to any
     * it holds on to). A Tinker function has taken its own over. */
    bool strings = false;
    for (usize i = 0; fn->external && i < n->count; i++)
        strings |= borrowed(fn->items[i]);
    if (strings) {
        usize results = fn->more_count;         /* kept while the strings are given up */
        for (usize r = 0; r < results; r++)
            push(g, (int)r);
        for (usize i = 0; i < n->count; i++) {
            if (borrowed(fn->items[i])) {
                a64_ldr(a, A64_X0, A64_SP, (i64)(n->count - 1 - i + results) * 16);
                call_c(g, n, "tk_rt_release");
            }
        }
        for (usize r = results; r-- > 0;)
            pop(g, (int)r);
    }
    if (n->count)
        move_sp(a, A64_SP, A64_SP, (i64)n->count * 16);
}

static void empty(struct gen *g, const struct tk_node *at, struct tk_type *t);

/* try f(...): f's last result is an error. With none, the value is f's
 * other results. With one, the function hands it back as its own last
 * result, with its other results empty; in loose code the program stops
 * with it, naming its line (Paul's choice). */
static void try_value(struct gen *g, struct tk_node *n)
{
    struct a64 *a = &g->a;
    struct tk_node *call = n->a;
    struct tk_type *t = solid(call->type);
    usize count = t->kind == T_RESULTS ? t->count : 1;
    value(g, call);
    int ok = a64_label(a);
    a64_cbz(a, (int)count - 1, ok);
    if (!g->fn) {
        a64_mov(a, A64_X0, (int)count - 1);
        call_c(g, n, "tk_rt_stop_error");
    } else {
        for (usize r = 0; r < count; r++)
            push(g, (int)r);
        for (usize r = 0; r + 1 < count; r++) {     /* the other results are given up */
            if (counted(kind_at(call, r))) {
                a64_ldr(a, A64_X0, A64_SP, (i64)(count - 1 - r) * 16);
                call_c(g, n, "tk_rt_release");
            }
        }
        a64_ldr(a, A64_X0, A64_SP, 0);
        move_sp(a, A64_SP, A64_SP, (i64)count * 16);
        if (g->failed < 0)
            g->failed = a64_label(a);
        a64_b(a, g->failed);                    /* the error in x0 */
    }
    a64_place(a, ok);
}

/* Where every try in the function goes with an error (in x0): it's
 * handed back as the function's last result, the others empty. Made
 * once a function, after its body, so a function with many tries and a
 * big result (a record of records) doesn't make the empty result at each
 * one. */
static void failed(struct gen *g)
{
    struct a64 *a = &g->a;
    a64_place(a, g->failed);
    push(g, A64_X0);                            /* the error, under the empty results */
    usize outs = output_count(g->fn);
    for (usize i = 0; i + 1 < outs; i++) {
        empty(g, g->fn, output_type(g->fn, i));
        push(g, A64_X0);
    }
    for (usize i = outs - 1; i-- > 0;)
        pop(g, (int)i);
    pop(g, (int)outs - 1);                      /* the error, last */
    a64_b(a, g->ret);
}

/* A value into x0 (several results into x0 up). */
static void value(struct gen *g, struct tk_node *n)
{
    struct a64 *a = &g->a;
    if (!n)
        return;
    g->here = n;
    switch (n->kind) {
    case N_INT:
        a64_mov_imm(a, A64_X0, n->value);
        break;
    case N_TRUE:
    case N_FALSE:
        a64_mov_imm(a, A64_X0, n->kind == N_TRUE);
        break;
    case N_STRING:
        address(g, A64_X0, DATA, (i64)add_string(g, n->text, n->len));
        break;
    case N_NAME:
        if (n->decl && n->decl->kind == N_FUNCTION)
            function_value(g, A64_X0, (int)n->decl->slot, n->decl->count);
        else if (n->decl && n->decl->kind == N_VAR && storable(g, n, n->type)) {
            load_var(g, A64_X0, n->decl);
            if (kind(n->decl->type) == T_BOXED && kind(n->type) != T_BOXED)
                unwrap(g, n);                   /* checked: it isn't none here */
        }
        break;
    case N_ARROW:
        arrow(g, n);
        break;
    case N_CHOOSE: {
        int other = a64_label(a), end = a64_label(a);
        value(g, n->a);
        a64_cbz(a, A64_X0, other);
        value(g, n->b);
        fit(g, A64_X0, kind_of(n->b), n->type);
        a64_b(a, end);
        a64_place(a, other);
        value(g, n->c);
        fit(g, A64_X0, kind_of(n->c), n->type);
        a64_place(a, end);
        break;
    }
    case N_UNARY:
        if (n->op == TK_MINUS && n->a && n->a->kind == N_INT) {
            a64_mov_imm(a, A64_X0, 0 - n->a->value);    /* -9223372036854775808 too */
        } else if (n->op == TK_MINUS && kind_of(n->a) == T_INT) {
            value(g, n->a);
            a64_subs(a, A64_X0, A64_XZR, A64_X0);
            a64_b_cond(a, A64_VS, stop_label(g, n, TK_STOP_OVERFLOW));
        } else if (n->op == TK_NOT) {
            value(g, n->a);
            a64_cmp_imm(a, A64_X0, 0);
            a64_cset(a, A64_X0, A64_EQ);
        } else if (n->op == TK_TILDE) {
            value(g, n->a);
            a64_mvn(a, A64_X0, A64_X0);
        } else if (n->op == TK_MINUS && kind_of(n->a) == T_FLOAT) {
            value(g, n->a);
            a64_fmov_from_x(a, 0, A64_X0);
            a64_fneg(a, 0, 0);
            a64_fmov_to_x(a, A64_X0, 0);
        } else {
            later(g, n, "this isn't made yet");
        }
        break;
    case N_BINARY:
        binary(g, n);
        break;
    case N_CALL:
        call(g, n);
        break;
    case N_FLOAT:
        a64_mov_imm(a, A64_X0, n->value);       /* its bits, read by the checker */
        break;
    case N_TEMPLATE:
        template(g, n);
        break;
    case N_INDEX:
    case N_MEMBER:
        if (is_text(kind_of(n->a)) || kind_of(n->a) == T_LIST || kind_of(n->a) == T_BYTES || kind_of(n->a) == T_MAP) {
            part(g, n);
            break;
        }
        if (n->kind == N_MEMBER && kind_of(n->a) == T_RECORD && storable(g, n->a, n->a->type) &&
            storable(g, n, n->type)) {
            int none = a64_label(a);
            value(g, n->a);
            if (n->op == TK_MAYBE_DOT)
                a64_cbz(a, A64_X0, none);       /* a?.name: none when a is */
            a64_mov_imm(a, A64_X1, (u64)field_place(n->a->type, n->text, n->len));
            call_c(g, n, "tk_rt_record_get");
            fit(g, A64_X0, kind(field_at(n->a->type, field_place(n->a->type, n->text, n->len))->type), n->type);
            a64_place(a, none);
            break;
        }
        later(g, n, "this isn't made yet");
        break;
    case N_LIST:
        if (storable(g, n, n->type))
            list_of(g, n, n->type, n->items, n->count, NULL);
        break;
    case N_RECORD:
        if (storable(g, n, n->type))
            record_of(g, n, n->type);
        break;
    case N_NONE:
        a64_mov_imm(a, A64_X0, 0);
        break;
    case N_TRY:
        try_value(g, n);
        break;
    default:
        later(g, n, "this isn't made yet");
    }
}

/* Statements */

static void statement(struct gen *g, struct tk_node *n);

static void block(struct gen *g, struct tk_node *n)
{
    bool top = g->top;
    g->top = false;                 /* inside { }, even in loose code, variables are local */
    for (usize i = 0; n && i < n->count; i++)
        statement(g, n->items[i]);
    g->top = top;
}

/* let and const: each name gets its place; then its value, or empty (0). */
static void declaration(struct gen *g, struct tk_node *n)
{
    for (usize i = 0; i < n->count; i++) {
        storable(g, n->items[i], n->items[i]->type);
        place_var(g, n->items[i]);
    }
    if (n->b) {
        value(g, n->b);
        for (usize i = 0; i < n->count; i++)
            fit(g, (int)i, kind_at(n->b, i), n->items[i]->type);
        store_vars(g, n, n->count, n->items, true);
        return;
    }
    for (usize i = 0; i < n->count; i++) {
        empty(g, n, n->items[i]->type);
        store_vars(g, n, 1, &n->items[i], true);
    }
}

/* A variable kept in the frame of the function being made: not a global,
 * nor in a box an arrow shares. So nothing else can read or change it
 * while a value is worked out (setting is a statement, never a value). */
static bool plain_local(const struct gen *g, const struct tk_node *var)
{
    return var && var->kind == N_VAR && !var->global && !var->boxed && var->owner == g->fn;
}

/* How many times n names var, anywhere inside it. */
static usize uses(const struct tk_node *n, const struct tk_node *var)
{
    if (!n)
        return 0;
    usize c = n->kind == N_NAME && n->decl == var;
    c += uses(n->a, var) + uses(n->b, var) + uses(n->c, var) + uses(n->d, var);
    for (usize i = 0; i < n->count; i++)
        c += uses(n->items[i], var);
    for (usize i = 0; i < n->more_count; i++)
        c += uses(n->more[i], var);
    return c;
}

/* v = f(v), v, x = f(v), and either with try: when v is a plain local
 * holding a counted value, f is a Tinker function of the program's own,
 * and v is named only once on the right, as one of f's inputs, v hands
 * its value over rather than sharing it (a copy that f would copy again
 * to change it). v is set again straight after, and nothing can read it
 * before: f can't see it, and on an error try leaves the function. So a
 * function handed its state and giving it back changes it in place.
 * `b` is the value worked out; `vars` the variables set from it, or NULL
 * for return f(v), where every variable is given up straight after, so
 * any plain local may hand its value over. */
static void moves(struct gen *g, struct tk_node *b, struct tk_node *const *vars, usize var_count)
{
    struct tk_node *call = b;
    if (call && call->kind == N_TRY)
        call = call->a;
    if (!call || call->kind != N_CALL || !call->a || call->a->kind != N_NAME)
        return;
    struct tk_node *fn = call->a->decl;
    if (!fn || fn->kind != N_FUNCTION || fn->external || fn->count != call->count)
        return;
    u32 inputs = 0;
    for (usize i = 0; i < call->count && i < 32; i++) {
        struct tk_node *in = call->items[i];
        if (!in || in->kind != N_NAME || !plain_local(g, in->decl))
            continue;
        enum tk_type_kind k = kind(in->decl->type);
        if (!counted(k) || k == T_BOXED || kind_of(in) != k || kind(fn->items[i]->type) != k)
            continue;
        bool target = !vars;
        for (usize v = 0; vars && v < var_count; v++)
            target |= vars[v] == in->decl;
        if (target && uses(b, in->decl) == 1)
            inputs |= 1u << i;
    }
    if (inputs) {
        g->move_call = call;
        g->move_inputs = inputs;
    }
}

/* Are a and b the same place, p.items[i] and p.items[i], with each index
 * an int written out or a plain local, so nothing worked out on the right
 * of the = can move it? */
static bool same_place(const struct gen *g, const struct tk_node *a, const struct tk_node *b)
{
    if (!a || !b || a->kind != b->kind)
        return false;
    switch (a->kind) {
    case N_NAME:
        return a->decl && a->decl == b->decl && plain_local(g, a->decl);
    case N_MEMBER:
        return a->op != TK_MAYBE_DOT && b->op != TK_MAYBE_DOT && a->len == b->len &&
               memcmp(a->text, b->text, a->len) == 0 && same_place(g, a->a, b->a);
    case N_INDEX:
        if (!a->b || !b->b || a->b->kind != b->b->kind)
            return false;
        if (a->b->kind == N_INT ? a->b->value != b->b->value
                                : a->b->kind != N_NAME || !same_place(g, a->b, b->b))
            return false;
        return same_place(g, a->a, b->a);
    default:
        return false;
    }
}

/* Setting inside a value: list[i] = x, p.lives += 1, team[1].lives = 2.
 * From the variable's place, each step asks the runtime where the next
 * item or field is kept, making each value on the way one held only
 * there (copying any that's shared: values, not shared). The last place
 * is then set: its old value given up, or worked on with +=. */
static void set_inside(struct gen *g, struct tk_node *n, struct tk_node *t)
{
    struct a64 *a = &g->a;
    struct tk_node *steps[TK_MAX_DEPTH];
    usize count = 0;
    struct tk_node *root = t;
    while ((root->kind == N_INDEX || root->kind == N_MEMBER) && count < TK_MAX_DEPTH) {
        steps[count++] = root;
        root = root->a;
    }
    if (root->kind != N_NAME || !root->decl || root->decl->kind != N_VAR) {
        later(g, t, "only something inside a variable can be set");
        return;
    }
    /* Bytes and maps only as the last step: b[i] = x, m[k] += 1. */
    for (usize i = 0; i < count; i++) {
        enum tk_type_kind k = kind_of(steps[i]->a);
        bool ok = steps[i]->kind == N_INDEX ? k == T_LIST || ((k == T_BYTES || k == T_MAP) && i == 0) : k == T_RECORD;
        if (!ok || !storable(g, steps[i]->a, steps[i]->a->type)) {
            later(g, steps[i], "setting this isn't made yet");
            return;
        }
    }
    enum tk_type_kind last = kind_of(steps[0]->a);
    /* p.items = [...p.items, x], the place a plain local's with each index
     * written out or a plain local: the place lets go of its list once
     * it's found, as v = [...v, x] does, so the list grows in place. */
    struct tk_node *b = n->b;
    bool grows = n->op == TK_ASSIGN && b && b->kind == N_LIST && b->count && b->type &&
                 (kind(t->type) == T_LIST || kind(t->type) == T_BYTES) && grows_from(b->items[0], b->type) &&
                 same_place(g, b->items[0]->a, t);
    for (usize i = 0; grows && i < count; i++)
        grows = kind_of(steps[i]->a) == T_LIST || kind_of(steps[i]->a) == T_RECORD;
    if (grows) {
        g->here = b;
        if (!storable(g, b, b->type))
            return;
        list_values(g, b->type, b->items, b->count);
    } else {
        value(g, n->b);                         /* the value, then each list index, outermost first */
        fit(g, A64_X0, kind_of(n->b), t->type);
        push(g, A64_X0);
    }
    for (usize i = count; i-- > 0;) {
        if (steps[i]->kind == N_INDEX) {
            value(g, steps[i]->b);
            push(g, A64_X0);
        }
    }
    /* x0 = the variable's place, then each step's. */
    value_place(g, A64_X0, root->decl);
    usize indexes = 0;
    for (usize i = count; i-- > 0;)
        indexes += steps[i]->kind == N_INDEX;
    usize index = 0;
    for (usize i = count; i-- > 0;) {
        struct tk_node *s = steps[i];
        if (s->kind == N_INDEX && i == 0 && last == T_MAP) {
            /* m[k]: the key's place, added if it isn't there, holding
             * the empty value for +=, as k wasn't there (Paul's choice). */
            push(g, A64_X0);
            if (n->op == TK_ASSIGN)
                a64_mov_imm(a, A64_X0, 0);
            else
                empty(g, n, t->type);
            a64_mov(a, A64_X2, A64_X0);
            pop(g, A64_X0);
            a64_ldr(a, A64_X1, A64_SP, (i64)(indexes - 1 - index++) * 16);
            call_c(g, s, "tk_rt_map_slot");     /* takes the key's reference */
        } else if (s->kind == N_INDEX) {
            a64_ldr(a, A64_X1, A64_SP, (i64)(indexes - 1 - index++) * 16);
            call_c(g, s, last == T_BYTES && i == 0 ? "tk_rt_bytes_slot" : "tk_rt_list_slot");
        } else {
            a64_mov_imm(a, A64_X1, (u64)field_place(s->a->type, s->text, s->len));
            call_c(g, s, "tk_rt_record_slot");
        }
    }
    move_sp(a, A64_SP, A64_SP, (i64)indexes * 16);
    if (grows) {
        push(g, A64_X0);                        /* the place, over the list's values */
        list_finish(g, b->type, b->items, b->count, NULL, true);
        a64_ldr(a, A64_X2, A64_X1, 0);          /* empty if it let go; else its old list */
        a64_str(a, A64_X0, A64_X1, 0);
        a64_mov(a, A64_X0, A64_X2);
        call_c(g, n, "tk_rt_release");
        return;
    }
    pop(g, A64_X1);                             /* the value; x0 is where it goes */
    enum tk_type_kind k = kind(t->type);
    if (last == T_BYTES && steps[0]->kind == N_INDEX) {     /* one byte, checked: 0 to 255 */
        int bad = stop_label(g, n, TK_STOP_NOT_A_BYTE);
        if (n->op != TK_ASSIGN) {
            push(g, A64_X0);
            a64_ldrb(a, A64_X0, A64_X0, 0);     /* the old byte, handed to the sum */
            operate(g, n->op, n);
            a64_mov(a, A64_X1, A64_X0);
            pop(g, A64_X0);
        }
        a64_cmp_imm(a, A64_X1, 255);
        a64_b_cond(a, A64_HI, bad);             /* below 0 is a big number, unsigned */
        a64_strb(a, A64_X1, A64_X0, 0);
        return;
    }
    if (n->op == TK_ASSIGN) {
        a64_ldr(a, A64_X2, A64_X0, 0);
        a64_str(a, A64_X1, A64_X0, 0);
        if (counted(k)) {
            a64_mov(a, A64_X0, A64_X2);
            call_c(g, n, "tk_rt_release");
        }
        return;
    }
    push(g, A64_X0);
    a64_ldr(a, A64_X0, A64_X0, 0);              /* the old value, handed to the sum */
    if (k == T_FLOAT)
        decimal_operate(g, n->op, n);
    else if (is_text(k))
        string_operate(g, n->op, n);
    else
        operate(g, n->op, n);
    pop(g, A64_X1);
    a64_str(a, A64_X0, A64_X1, 0);
}

static void assignment(struct gen *g, struct tk_node *n)
{
    for (usize i = 0; i < n->count; i++) {
        struct tk_node *t = n->items[i];
        if (t && (t->kind == N_INDEX || t->kind == N_MEMBER)) {
            if (n->count == 1)
                set_inside(g, n, t);
            else
                later(g, t, "setting several at once, with one inside a value, isn't made yet");
            return;
        }
        if (!t || t->kind != N_NAME || !t->decl) {
            later(g, t, "setting fields, and items inside items, isn't made yet (slice 3)");
            return;
        }
        if (!storable(g, t, t->type))
            return;
    }
    struct tk_node *vars[MAX_REGISTERS];
    if (n->count > MAX_REGISTERS) {
        later(g, n, "setting more than %d at once isn't made yet", MAX_REGISTERS);
        return;
    }
    for (usize i = 0; i < n->count; i++)
        vars[i] = n->items[i]->decl;
    if (n->op == TK_ASSIGN) {
        struct tk_node *b = n->b;
        if (n->count == 1 && b && b->kind == N_LIST && b->count && b->items[0]->kind == N_SPREAD &&
            b->items[0]->a && b->items[0]->a->kind == N_NAME && b->items[0]->a->decl == vars[0] &&
            (kind(vars[0]->type) == T_LIST || kind(vars[0]->type) == T_BYTES)) {
            g->here = b;                        /* v = [...v, x]: grows v's own list */
            if (storable(g, b, b->type))
                list_of(g, b, b->type, b->items, b->count, vars[0]);
        } else {
            moves(g, b, vars, n->count);
            value(g, b);
            g->move_call = NULL;
        }
        for (usize i = 0; i < n->count; i++)
            fit(g, (int)i, kind_at(n->b, i), vars[i]->type);     /* its own type, not one narrowed */
    } else {
        struct tk_type *t = n->items[0]->type;
        load_var(g, A64_X0, vars[0]);
        if (kind(vars[0]->type) == T_BOXED)
            unwrap(g, n);
        push(g, A64_X0);
        value(g, n->b);
        fit(g, A64_X0, kind_of(n->b), t);
        a64_mov(&g->a, A64_X1, A64_X0);
        pop(g, A64_X0);
        enum tk_type_kind k = kind(t);
        if (k == T_FLOAT)
            decimal_operate(g, n->op, n);
        else if (k == T_STRING || k == T_TEXT)
            string_operate(g, n->op, n);
        else
            operate(g, n->op, n);
        fit(g, A64_X0, k, vars[0]->type);       /* back into its box, if it may be none */
    }
    store_vars(g, n, n->count, vars, false);
}

static void return_statement(struct gen *g, struct tk_node *n)
{
    struct tk_node *fn = g->fn;
    if (n->count == 1) {
        moves(g, n->items[0], NULL, 0);         /* return f(v): v hands its value over */
        value(g, n->items[0]);
        g->move_call = NULL;
        for (usize i = 0; i < output_count(fn); i++)
            fit(g, (int)i, kind_at(n->items[0], i), output_type(fn, i));
    } else {
        for (usize i = 0; i < n->count; i++) {
            value(g, n->items[i]);
            if (i < output_count(fn))
                fit(g, A64_X0, kind_of(n->items[i]), output_type(fn, i));
            push(g, A64_X0);
        }
        for (usize i = n->count; i-- > 0;)
            pop(g, (int)i);
    }
    a64_b(&g->a, g->ret);
}

/* switch: the value is kept in a place of its own; each case compares;
 * default, wherever it's written, goes last. No case runs on. */
static void switch_statement(struct gen *g, struct tk_node *n)
{
    struct a64 *a = &g->a;
    enum tk_type_kind k = kind_of(n->a);
    bool text = is_text(k);
    if (k != T_INT && k != T_FLOAT && k != T_BOOL && !text) {
        later(g, n, "switch on these isn't made yet");
        return;
    }
    i64 kept = frame_place(g, text);            /* a string kept here is given up at ret */
    value(g, n->a);
    if (text) {                                 /* the place may hold one from before (a loop) */
        a64_ldr(a, A64_X1, A64_FP, kept);
        a64_str(a, A64_X0, A64_FP, kept);
        a64_mov(a, A64_X0, A64_X1);
        call_c(g, n, "tk_rt_release");
    } else {
        a64_str(a, A64_X0, A64_FP, kept);
    }
    int end = a64_label(a);
    struct tk_node *fallback = NULL;
    for (usize i = 0; i < n->count; i++) {
        struct tk_node *c = n->items[i];
        if (!c->count) {
            fallback = c;
            continue;
        }
        int body = a64_label(a), next = a64_label(a);
        for (usize j = 0; j < c->count; j++) {
            value(g, c->items[j]);
            fit(g, A64_X0, kind_of(c->items[j]), n->a->type);
            a64_ldr(a, A64_X1, A64_FP, kept);
            if (text) {                         /* the case's own and a new reference to the kept */
                retain(g, A64_X1);
                call_c(g, c->items[j], "tk_rt_compare");
                a64_cmp(a, A64_X0, A64_XZR);
            } else if (k == T_FLOAT) {
                a64_fmov_from_x(a, 0, A64_X0);
                a64_fmov_from_x(a, 1, A64_X1);
                a64_fcmp(a, 1, 0);
            } else {
                a64_cmp(a, A64_X1, A64_X0);
            }
            a64_b_cond(a, A64_EQ, body);
        }
        a64_b(a, next);
        a64_place(a, body);
        block(g, c->b);
        a64_b(a, end);
        a64_place(a, next);
    }
    if (fallback)
        block(g, fallback->b);
    a64_place(a, end);
}

static void loop_body(struct gen *g, struct tk_node *body, int breaks, int continues)
{
    if (!grow(g, (void **)&g->loops, &g->loop_room, g->loop_count + 1, sizeof(*g->loops)))
        return;
    g->loops[g->loop_count++] = (struct loop){ breaks, continues };
    block(g, body);
    g->loop_count--;
}

/* for (let item of list): the list is kept in a place of its own (given
 * up at ret, or when the loop runs again), with the place reached. */
static void for_of(struct gen *g, struct tk_node *n)
{
    struct a64 *a = &g->a;
    struct tk_node *item = n->decl;
    bool raw = kind_of(n->a) == T_BYTES;        /* one byte an item */
    if ((kind_of(n->a) != T_LIST && !raw) || !item || !storable(g, n, n->a->type))
        return;
    bool was = g->top;
    g->top = false;                             /* its variable belongs to the loop */
    i64 kept = frame_place(g, true), at = frame_place(g, false);
    value(g, n->a);
    a64_ldr(a, A64_X1, A64_FP, kept);
    a64_str(a, A64_X0, A64_FP, kept);
    a64_mov(a, A64_X0, A64_X1);
    call_c(g, n, "tk_rt_release");
    a64_str(a, A64_XZR, A64_FP, at);
    place_var(g, item);
    int top = a64_label(a), step = a64_label(a), end = a64_label(a);
    a64_place(a, top);
    a64_ldr(a, A64_X0, A64_FP, kept);
    a64_ldr(a, A64_X1, A64_FP, at);
    a64_ldr(a, A64_X2, A64_X0, raw ? TK_BYTES_LEN : TK_LIST_LEN);
    a64_cmp(a, A64_X1, A64_X2);
    a64_b_cond(a, A64_GE, end);
    if (raw) {
        a64_add(a, A64_X0, A64_X0, A64_X1);
        a64_ldrb(a, A64_X0, A64_X0, TK_BYTES_ITEMS);
    } else {
        a64_mov_imm(a, A64_X2, 3);
        a64_lsl(a, A64_X1, A64_X1, A64_X2);     /* 8 bytes an item */
        a64_add(a, A64_X0, A64_X0, A64_X1);
        a64_ldr(a, A64_X0, A64_X0, TK_LIST_ITEMS);
    }
    if (holds_counted(item))
        retain(g, A64_X0);
    store_vars(g, n, 1, &item, true);
    loop_body(g, n->d, end, step);
    a64_place(a, step);
    a64_ldr(a, A64_X1, A64_FP, at);
    a64_add_imm(a, A64_X1, A64_X1, 1);
    a64_str(a, A64_X1, A64_FP, at);
    a64_b(a, top);
    a64_place(a, end);
    g->top = was;
}

static void statement(struct gen *g, struct tk_node *n)
{
    struct a64 *a = &g->a;
    if (!n)
        return;
    g->here = n;
    debug_line(g, n);
    int top, end, other;
    switch (n->kind) {
    case N_LET:
    case N_CONST:
        declaration(g, n);
        break;
    case N_ASSIGN:
        assignment(g, n);
        break;
    case N_EXPR:
        value(g, n->a);
        if (n->a && (n->a->kind == N_CALL || n->a->kind == N_TRY) && counted(kind_of(n->a)))
            call_c(g, n, "tk_rt_release");      /* a string or list made and not used */
        break;
    case N_BLOCK:
        block(g, n);
        break;
    case N_IF:
        end = a64_label(a);
        other = a64_label(a);
        value(g, n->a);
        a64_cbz(a, A64_X0, other);
        block(g, n->b);
        a64_b(a, end);
        a64_place(a, other);
        if (n->c && n->c->kind == N_IF)
            statement(g, n->c);
        else
            block(g, n->c);
        a64_place(a, end);
        break;
    case N_WHILE:
        top = a64_label(a);
        end = a64_label(a);
        a64_place(a, top);
        value(g, n->a);
        a64_cbz(a, A64_X0, end);
        loop_body(g, n->b, end, top);
        a64_b(a, top);
        a64_place(a, end);
        break;
    case N_FOR: {
        bool was = g->top;
        g->top = false;                         /* its variable belongs to the loop */
        statement(g, n->a);
        top = a64_label(a);
        end = a64_label(a);
        other = a64_label(a);                   /* the step, where continue goes */
        a64_place(a, top);
        if (n->b) {
            value(g, n->b);
            a64_cbz(a, A64_X0, end);
        }
        loop_body(g, n->d, end, other);
        a64_place(a, other);
        for (usize i = 0; n->a && (n->a->kind == N_LET || n->a->kind == N_CONST) && i < n->a->count; i++)
            if (n->a->items[i]->boxed)
                rebox(g, n, n->a->items[i]);
        statement(g, n->c);
        a64_b(a, top);
        a64_place(a, end);
        g->top = was;
        break;
    }
    case N_BREAK:
    case N_CONTINUE:
        if (g->loop_count)
            a64_b(a, n->kind == N_BREAK ? g->loops[g->loop_count - 1].breaks
                                        : g->loops[g->loop_count - 1].continues);
        break;
    case N_RETURN:
        return_statement(g, n);
        break;
    case N_SWITCH:
        switch_statement(g, n);
        break;
    case N_FOR_OF:
        for_of(g, n);
        break;
    default:
        break;
    }
}

/* Functions */

/* Room for the frame's two instructions, filled in once its size is known. */
static void frame_room(struct gen *g, int which)
{
    g->frame_at[which] = a64_here(&g->a);
    a64_nop(&g->a);
    a64_nop(&g->a);
}

#define CLEAR_ROOM 8

/* Room to clear the frame, filled in once it's known to hold strings. */
static void clear_room(struct gen *g)
{
    g->frame_at[2] = a64_here(&g->a);
    for (int i = 0; i < CLEAR_ROOM; i++)
        a64_nop(&g->a);
}

static void fill_frame(struct gen *g)
{
    i64 frame = (g->frame + 15) & ~(i64)15;
    if (g->string_count) {
        /* clear: x16 = fp; x17 = fp + frame; while x16 < x17, 16 bytes at a time */
        struct a64 t;
        a64_init(&t);
        int again = a64_label(&t), done = a64_label(&t);
        a64_mov_sp(&t, A64_X16, A64_FP);
        move_sp(&t, A64_X17, A64_FP, frame);
        a64_place(&t, again);
        a64_cmp(&t, A64_X16, A64_X17);
        a64_b_cond(&t, A64_HS, done);
        a64_stp(&t, A64_XZR, A64_XZR, A64_X16, 0);
        a64_add_imm(&t, A64_X16, A64_X16, 16);
        a64_b(&t, again);
        a64_place(&t, done);
        a64_finish(&t);
        if (t.error || t.count > CLEAR_ROOM)
            later(g, NULL, "this function's frame couldn't be cleared");
        for (usize i = 0; i < t.count && i < CLEAR_ROOM; i++)
            g->a.code[g->frame_at[2] + i] = t.code[i];
        a64_free(&t);
    }
    for (int which = 0; which < 2; which++) {
        struct a64 t;
        a64_init(&t);
        /* make: sp -= frame;  drop: sp = fp + frame */
        if (which == 0)
            move_sp(&t, A64_SP, A64_SP, -frame);
        else
            move_sp(&t, A64_SP, A64_FP, frame);
        for (usize i = 0; i < t.count && i < 2; i++)
            g->a.code[g->frame_at[which] + (2 - t.count) + i] = t.code[i];
        if (t.error)
            later(g, NULL, "this function's variables don't fit in its frame");
        a64_free(&t);
    }
}

static void begin(struct gen *g)
{
    a64_stp_pre(&g->a, A64_FP, A64_LR, A64_SP, -16);
    frame_room(g, 0);
    a64_mov_sp(&g->a, A64_FP, A64_SP);
    clear_room(g);
    g->frame = 0;
    g->string_count = 0;
    g->dvar_count = 0;
    g->ret = a64_label(&g->a);
    g->failed = -1;
}

static void end(struct gen *g)
{
    struct a64 *a = &g->a;
    a64_place(a, g->ret);
    if (g->string_count || tk_gen_debug) {      /* give up its strings, keeping the results */
        for (int r = 0; r < MAX_REGISTERS; r += 2)
            a64_stp_pre(a, r, r + 1, A64_SP, -16);
        if (tk_gen_debug)
            call_c(g, g->fn, "tk_rt_debug_leave");
        for (usize i = 0; i < g->string_count; i++) {
            a64_ldr(a, A64_X0, A64_FP, g->strings[i]);
            call_c(g, g->fn, "tk_rt_release");
        }
        for (int r = MAX_REGISTERS - 2; r >= 0; r -= 2)
            a64_ldp_post(a, r, r + 1, A64_SP, 16);
    }
    frame_room(g, 1);
    a64_ldp_post(&g->a, A64_FP, A64_LR, A64_SP, 16);
    a64_ret(&g->a);
    fill_frame(g);
}

static void function(struct gen *g, struct tk_node *fn)
{
    if (fn->count > MAX_REGISTERS || output_count(fn) > MAX_REGISTERS) {
        later(g, fn, "functions with more than %d inputs or results aren't made yet", MAX_REGISTERS);
        return;
    }
    for (usize i = 0; i < output_count(fn); i++)
        storable(g, fn, output_type(fn, i));
    a64_place(&g->a, (int)fn->slot);
    bool top = g->top;
    g->top = false;
    g->fn = fn;
    begin(g);
    if (fn->capture_count) {                    /* before any call: x9 is the arrow itself */
        g->self = frame_place(g, false);
        a64_str(&g->a, TK_FUNCTION_SELF, A64_FP, g->self);
    }
    for (usize i = 0; i < fn->count; i++) {
        storable(g, fn->items[i], fn->items[i]->type);
        place_var(g, fn->items[i]);
        a64_str(&g->a, (int)i, A64_FP, fn->items[i]->slot);
    }
    for (usize i = 0; i < fn->count; i++) {     /* an input an arrow sees goes into a box */
        if (fn->items[i]->boxed) {
            a64_ldr(&g->a, A64_X0, A64_FP, fn->items[i]->slot);
            new_box(g, fn, fn->items[i]);
            a64_str(&g->a, A64_X0, A64_FP, fn->items[i]->slot);
        }
    }
    usize fix = debug_enter(g, fn);
    block(g, fn->b);
    a64_mov_imm(&g->a, A64_X0, 0);              /* reaching the end: no result, or none for an error */
    if (g->failed >= 0) {
        a64_b(&g->a, g->ret);
        failed(g);
    }
    end(g);
    if (tk_gen_debug) {
        bool named = fn->kind == N_FUNCTION && fn->text;
        debug_table(g, named ? fn->text : "=>", named ? fn->len : 2, g->dvars, g->dvar_count, fix, fn);
    }
    g->top = top;
    g->fn = NULL;
}

static void stops(struct gen *g);

/* The arrows met so far, each made as a function; they may meet more. */
static void arrows(struct gen *g)
{
    const char *name = g->file_name;
    usize name_at = g->file_name_at;
    while (g->pending_count) {
        struct pending p = g->pending[--g->pending_count];
        g->file_name = p.file_name;
        g->file_name_at = p.file_name_at;
        function(g, p.arrow);
        stops(g);
    }
    g->file_name = name;
    g->file_name_at = name_at;
}

/* The stops: each loads its file and line and calls tk_rt_stop. */
static void stops(struct gen *g)
{
    for (usize i = 0; i < g->stop_count; i++) {
        a64_place(&g->a, g->stops[i].label);
        address(g, A64_X0, DATA, (i64)g->stops[i].file);
        a64_mov_imm(&g->a, A64_X1, g->stops[i].line);
        a64_mov_imm(&g->a, A64_X2, (u64)g->stops[i].why);
        link_call(g, "tk_rt_stop");             /* it's given the file and line itself */
    }
    g->stop_count = 0;
}

static void use_file(struct gen *g, const struct tk_checked_file *f)
{
    g->file_name = f->name;
    g->file_name_at = add_data(g, f->name, strlen(f->name) + 1, 1);
}

struct tk_gen *tk_gen(const struct tk_check *c, struct linker *lk)
{
    struct tk_gen *out = calloc(1, sizeof(*out));
    struct gen *g = calloc(1, sizeof(*g));
    if (!out || !g) {
        free(out);
        free(g);
        return NULL;
    }
    g->out = out;
    a64_init(&g->a);

    /* Every function gets its label first, so any can call any. */
    for (usize i = 0; i < c->file_count; i++) {
        struct tk_node *tree = c->files[i].tree;
        for (usize j = 0; j < tree->count; j++)
            if (tree->items[j] && tree->items[j]->kind == N_FUNCTION && !tree->items[j]->external)
                tree->items[j]->slot = a64_label(&g->a);
    }

    /* main: each file's top-level code, in order, then 0 for "all went well". */
    int main_label = a64_label(&g->a);
    a64_place(&g->a, main_label);
    begin(g);
    call_c(g, NULL, "tk_rt_start");         /* argc and argv, still in x0 and x1, for args() */
    usize globals_fix = 0, main_fix = 0;
    if (tk_gen_debug) {                     /* the globals' table, where they are, and the data */
        debug_table_address(g, A64_X0);
        globals_fix = g->table_fix;
        address(g, A64_X1, GLOBALS, 0);
        address(g, A64_X2, DATA, 0);
        call_c(g, NULL, "tk_rt_debug_start");
        main_fix = debug_enter(g, NULL);
    }
    for (usize i = 0; i < c->file_count; i++) {
        use_file(g, &c->files[i]);
        struct tk_node *tree = c->files[i].tree;
        for (usize j = 0; j < tree->count; j++) {
            struct tk_node *n = tree->items[j];
            g->top = true;
            if (n && n->kind != N_FUNCTION && n->kind != N_TYPEDEF && n->kind != N_IMPORT)
                statement(g, n);
        }
    }
    g->top = false;
    a64_mov_imm(&g->a, A64_X0, 0);
    end(g);
    if (tk_gen_debug) {
        debug_table(g, "", 0, g->dvars, g->dvar_count, main_fix, NULL);
        debug_table(g, "", 0, g->dglobals, g->dglobal_count, globals_fix, NULL);
    }
    stops(g);
    arrows(g);

    for (usize i = 0; i < c->file_count; i++) {
        use_file(g, &c->files[i]);
        struct tk_node *tree = c->files[i].tree;
        for (usize j = 0; j < tree->count; j++)
            if (tree->items[j] && tree->items[j]->kind == N_FUNCTION && !tree->items[j]->external) {
                function(g, tree->items[j]);
                stops(g);
                arrows(g);
            }
    }

    if (!a64_finish(&g->a) && !out->error_count)
        later(g, NULL, "couldn't make the code: %s (a bug in Tinker)", g->a.error);
    for (usize i = 0; i < g->literal_count; i++)        /* each function value's code, now placed */
        for (usize j = 0; j < g->data_fixup_count; j++)
            if (g->data_fixups[j].at == g->literals[i].at + TK_FUNCTION_CODE)
                g->data_fixups[j].addend = (i64)g->a.labels[g->literals[i].label] * 4;
    if (!out->error_count && !g->out_of_memory) {
        /* Hand it all to the linker as one made object. */
        int obj = lk_made_object(lk, "made by Tinker");
        int code = lk_made_section(lk, obj, LK_CODE, ".text.tinker", g->a.code, g->a.count * 4, 4);
        int data = lk_made_section(lk, obj, LK_RODATA, ".rodata.tinker", g->data, g->data_len ? g->data_len : 1, 8);
        int globals = lk_made_section(lk, obj, LK_ZERO, ".bss.tinker", NULL, g->globals ? g->globals : 8, 8);
        bool ok = obj >= 0 && code >= 0 && data >= 0 && globals >= 0 &&
                  lk_made_symbol(lk, obj, "main", code, (u64)g->a.labels[main_label] * 4, true) &&
                  lk_made_symbol(lk, obj, DATA, data, 0, false) &&
                  lk_made_symbol(lk, obj, CODE, code, 0, false) &&
                  lk_made_symbol(lk, obj, GLOBALS, globals, 0, false);
        for (usize i = 0; ok && i < g->fixup_count; i++)
            ok = lk_made_fixup(lk, obj, code, g->fixups[i].at * 4, g->fixups[i].kind, g->fixups[i].symbol,
                               g->fixups[i].addend);
        for (usize i = 0; ok && i < g->data_fixup_count; i++)
            ok = lk_made_fixup(lk, obj, data, g->data_fixups[i].at, g->data_fixups[i].kind,
                               g->data_fixups[i].symbol, g->data_fixups[i].addend);
        if (!ok)
            later(g, NULL, "couldn't hand the code to the linker: %s", lk_error(lk) ? lk_error(lk) : "out of memory");
    }

    for (usize i = 0; i < g->fixup_count; i++)
        if (strncmp(g->fixups[i].symbol, "tinker_", 7) == 0)
            free((char *)g->fixups[i].symbol);
    free(g->fixups);
    free(g->data_fixups);
    free(g->stops);
    free(g->literals);
    free(g->pending);
    free(g->loops);
    free(g->strings);
    free(g->dvars);
    free(g->dglobals);
    free(g->data);
    a64_free(&g->a);
    bool failed = g->out_of_memory;
    free(g);
    if (failed) {
        tk_gen_free(out);
        return NULL;
    }
    return out;
}

void tk_gen_free(struct tk_gen *g)
{
    if (!g)
        return;
    for (usize i = 0; i < g->error_count; i++)
        free((char *)g->errors[i].text);
    free(g->errors);
    free(g);
}
