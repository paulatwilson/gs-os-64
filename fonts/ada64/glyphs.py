"""Ada.64 letters.

Each letter is a function that draws it in a box b dots wide, sitting on
the baseline (y = 0). The same drawing makes both faces:

- Ada.64 uses the letter's own width ("prop"), with one dot of space
  each side unless the letter says otherwise.
- Ada.64 Mono draws it at its "mono" width and places it in an 8-dot
  cell. Letters that need a different shape in a fixed cell (such as i
  and l, which get feet) have their own mono drawing.

Sizes are in dots at 13 points (one dot is one screen dot). Upright
strokes, and the tops and bottoms of letters, sit on whole dots.
"""

from shapes import (rect, rrect, ring, poly, line, curve, stem, bar, join, cut, keep,
                    flip, turn, lift, move, polyline, blob, outline, W)

# Heights, in dots, at 13 points.
CAP = 9        # capitals and figures
XH = 7         # small letters (x-height)
ASC = 10       # tall small letters (b d h k l)
DESC = 3       # below the line (g j p q y)

# Line spacing: 12 dots above the baseline, 4 below (16 a line).
LINE_ASC = 12
LINE_DESC = 4

# Fixed-width cell for Ada.64 Mono: 8 dots (16 at 26 points).
MONO_ADVANCE = 8

RL = 2         # corner radius of small letters

GLYPHS = {}


def rc(b):
    """Corner radius of capitals and figures, by width."""
    return 3 if b >= 7 else 2.5


def glyph(name, code, prop, mono=None, lsb=1, rsb=1):
    def register(fn):
        GLYPHS[name] = dict(code=code, draw=fn, prop=prop,
                            mono=prop if mono is None else mono,
                            mono_draw=fn, lsb=lsb, rsb=rsb)
        return fn
    return register


def mono(name, width):
    """A different drawing for Ada.64 Mono."""
    def register(fn):
        GLYPHS[name]["mono_draw"] = fn
        GLYPHS[name]["mono"] = width
        return fn
    return register


def big():
    """A box far bigger than any letter, for cutting with."""
    return rect(-20, -20, 40, 40)


def above(y):
    return rect(-20, y, 40, 40)


def below(y):
    return rect(-20, -20, 40, y)


def left_of(x):
    return rect(-20, -20, x, 40)


def right_of(x):
    return rect(x, -20, 40, 40)


# ---- Shared parts ----------------------------------------------------------

def arch(x0, x1, top, r):
    """The shoulder of n, h and m: a stroke that rises from the baseline,
    turns along the top and comes down on the right (no left side)."""
    return cut(keep(ring(x0, -10, x1, top, (0, 0, r, 0)), above(0)), left_of(x0 + W))


def cup(x0, x1, top, r):
    """The bottom of u: the arch turned over."""
    return cut(keep(ring(x0, 0, x1, top + 10, (r, 0, 0, 0)), below(top)), right_of(x1 - W))


def bowl_right(x0, y0, x1, y1, r):
    """A bowl that opens to the left onto a stem, as in b, p, B, D, P, R."""
    return ring(x0, y0, x1, y1, (0, r, r, 0))


def dot(x, y):
    return rect(x, y, x + W, y + W)


# ---- Space -----------------------------------------------------------------

@glyph("space", 0x20, prop=2, mono=6)
def space(b):
    return None


# ---- Capitals --------------------------------------------------------------

@glyph("A", ord("A"), prop=7)
def A(b):
    apex = b / 2
    return keep(join(
        line(0.6, 0, apex - 0.1, CAP),
        line(b - 0.6, 0, apex + 0.1, CAP),
        bar(1, b - 1, 3),
    ), rect(0, 0, b, CAP))


@glyph("B", ord("B"), prop=6)
def B(b):
    return join(stem(0, 0, CAP),
                bowl_right(0, 4, b - 1, CAP, 2),
                bowl_right(0, 0, b, 5, 2))


@glyph("C", ord("C"), prop=6)
def C(b):
    return cut(ring(0, 0, b, CAP, rc(b)), rect(b / 2, 2, b + 1, CAP - 2))


@glyph("D", ord("D"), prop=7)
def D(b):
    return join(stem(0, 0, CAP), bowl_right(0, 0, b, CAP, rc(b)))


@glyph("E", ord("E"), prop=5)
def E(b):
    return join(stem(0, 0, CAP), bar(0, b, CAP - 1), bar(0, b - 1, 4), bar(0, b, 0))


@glyph("F", ord("F"), prop=5)
def F(b):
    return join(stem(0, 0, CAP), bar(0, b, CAP - 1), bar(0, b - 1, 4))


@glyph("G", ord("G"), prop=7)
def G(b):
    mid = 4
    x = b // 2 + 1
    return join(cut(ring(0, 0, b, CAP, rc(b)), rect(x, mid, b + 1, CAP - 2)),
                bar(x, b, mid))


@glyph("H", ord("H"), prop=6)
def H(b):
    return join(stem(0, 0, CAP), stem(b - 1, 0, CAP), bar(0, b, 4))


@glyph("I", ord("I"), prop=3, mono=5)
def I(b):
    return join(stem(b // 2, 0, CAP), bar(0, b, 0), bar(0, b, CAP - 1))


@glyph("J", ord("J"), prop=5)
def J(b):
    return keep(cut(ring(0, 0, b, CAP + 4, rc(b)), rect(-1, 3, b - 1, CAP + 5)), below(CAP))


@glyph("K", ord("K"), prop=6)
def K(b):
    return join(stem(0, 0, CAP),
                keep(join(line(1.2, 3.6, b - 0.6, CAP), line(2.4, 5, b - 0.6, 0)),
                     rect(1, 0, b, CAP)))


@glyph("L", ord("L"), prop=5)
def L(b):
    return join(stem(0, 0, CAP), bar(0, b, 0))


@glyph("M", ord("M"), prop=7)
def M(b):
    mid = b / 2
    return join(stem(0, 0, CAP), stem(b - 1, 0, CAP),
                keep(join(line(0.5, CAP, mid, 2.5), line(b - 0.5, CAP, mid, 2.5)),
                     rect(0, 2, b, CAP)))


@glyph("N", ord("N"), prop=6)
def N(b):
    return join(stem(0, 0, CAP), stem(b - 1, 0, CAP),
                keep(line(0.5, CAP, b - 0.5, 0), rect(0, 0, b, CAP)))


@glyph("O", ord("O"), prop=7, mono=6)
def O(b):
    return ring(0, 0, b, CAP, rc(b))


@glyph("P", ord("P"), prop=6)
def P(b):
    return join(stem(0, 0, CAP), bowl_right(0, 3, b, CAP, 2.5))


@glyph("Q", ord("Q"), prop=7, mono=6)
def Q(b):
    return join(ring(0, 0, b, CAP, rc(b)),
                keep(line(b / 2 + 0.5, 3, b - 0.3, -1), rect(0, -2, b, 3)))


@glyph("R", ord("R"), prop=6)
def R(b):
    return join(stem(0, 0, CAP), bowl_right(0, 3, b, CAP, 2.5),
                keep(line(b / 2, 3.5, b - 0.6, 0), rect(1, 0, b, 3.5)))


@glyph("S", ord("S"), prop=6)
def S(b):
    mid = 4                      # the middle stroke sits on dots 4 to 5
    r = 2.5
    top = cut(ring(0, mid, b, CAP, r), rect(b / 2, mid - 1, b + 1, CAP - 2))
    bottom = cut(ring(0, 0, b, mid + W, r), rect(-1, 2, b / 2, mid + 2))
    return join(top, bottom)


@glyph("T", ord("T"), prop=7)
def T(b):
    return join(bar(0, b, CAP - 1), stem(b // 2, 0, CAP))


@glyph("U", ord("U"), prop=6)
def U(b):
    return cut(ring(0, 0, b, CAP + 4, (rc(b), rc(b), 0, 0)), above(CAP))


@glyph("V", ord("V"), prop=7)
def V(b):
    mid = b / 2
    return keep(join(line(0.6, CAP, mid - 0.1, 0), line(b - 0.6, CAP, mid + 0.1, 0)),
                rect(0, 0, b, CAP))


@glyph("W", ord("W"), prop=9, mono=7)
def W_(b):
    q = b / 4
    peak = 6.5
    return keep(join(line(0.5, CAP, q, 0), line(q, 0, 2 * q, peak),
                     line(2 * q, peak, 3 * q, 0), line(3 * q, 0, b - 0.5, CAP)),
                rect(0, 0, b, CAP))


@glyph("X", ord("X"), prop=7)
def X(b):
    return keep(join(line(0.6, 0, b - 0.6, CAP), line(0.6, CAP, b - 0.6, 0)),
                rect(0, 0, b, CAP))


@glyph("Y", ord("Y"), prop=7)
def Y(b):
    c = b // 2
    return join(stem(c, 0, 4.5),
                keep(join(line(0.6, CAP, c + 0.5, 4), line(b - 0.6, CAP, c + 0.5, 4)),
                     rect(0, 4, b, CAP)))


@glyph("Z", ord("Z"), prop=6)
def Z(b):
    return join(bar(0, b, CAP - 1), bar(0, b, 0),
                keep(line(0.7, 1, b - 0.7, CAP - 1), rect(0, 0, b, CAP)))


# ---- Small letters ---------------------------------------------------------

@glyph("a", ord("a"), prop=5)
def a(b):
    hook = cut(keep(ring(0, 0, b, XH, RL), above(XH - RL)), left_of(1))
    bowl = ring(0, 0, b, 4, (1.5, 0, 0, 1.5))
    return join(stem(b - 1, 0, XH - RL), hook, bowl)


@glyph("b", ord("b"), prop=5)
def b_(b):
    return join(stem(0, 0, ASC), bowl_right(0, 0, b, XH, RL))


@glyph("c", ord("c"), prop=5)
def c(b):
    return cut(ring(0, 0, b, XH, RL), rect(b / 2, 2, b + 1, XH - 2))


@glyph("d", ord("d"), prop=5)
def d(b):
    return flip(b_(b), b)


@glyph("e", ord("e"), prop=5)
def e(b):
    return join(cut(ring(0, 0, b, XH, RL), rect(b / 2, 1.6, b + 1, 3)), bar(0, b, 3))


@glyph("f", ord("f"), prop=4, rsb=0)
def f(b):
    hook = keep(ring(1, 0, b + 1, ASC, (0, 0, RL, RL)), above(ASC - RL))
    return join(stem(1, 0, ASC - RL), cut(hook, right_of(b)), bar(0, b - 1, XH - 1))


@glyph("g", ord("g"), prop=5)
def g(b):
    tail = cut(keep(ring(0, -DESC, b, 2, (RL, RL, 0, 0)), below(0)), rect(-1, -DESC + 1.5, 1, 1))
    return join(ring(0, 0, b, XH, (RL, 0, 0, RL)), stem(b - 1, -1, XH), tail)


@glyph("h", ord("h"), prop=5)
def h(b):
    return join(stem(0, 0, ASC), arch(0, b, XH, RL))


@glyph("i", ord("i"), prop=1)
def i(b):
    return join(stem(0, 0, XH), dot(0, XH + 1))


@mono("i", 5)
def i_mono(b):
    return join(stem(2, 0, XH), bar(0, 3, XH - 1), bar(0, b, 0), dot(2, XH + 1))


@glyph("j", ord("j"), prop=3, lsb=-1)
def j(b):
    return join(_j_body(b), dot(b - 1, XH + 1))


def _j_body(b):
    tail = cut(keep(ring(0, -DESC, b, 2, (RL, RL, 0, 0)), below(0)), rect(-1, -DESC + 1.5, 0.4, 1))
    return join(stem(b - 1, -1, XH), tail)


@mono("j", 4)
def j_mono(b):
    return join(_j_body(b), bar(0.5, b, XH - 1), dot(b - 1, XH + 1))


@glyph("k", ord("k"), prop=5)
def k(b):
    return join(stem(0, 0, ASC),
                keep(join(line(1.2, 2.6, b - 0.6, XH), line(2.2, 4, b - 0.6, 0)),
                     rect(1, 0, b, XH)))


@glyph("l", ord("l"), prop=1)
def l(b):
    return stem(0, 0, ASC)


@mono("l", 5)
def l_mono(b):
    return join(stem(2, 0, ASC), bar(0, 3, ASC - 1), bar(0, b, 0))


@glyph("m", ord("m"), prop=9, mono=7)
def m(b):
    mid = b // 2
    r = RL if b >= 9 else 1.5
    return join(stem(0, 0, XH), arch(0, mid + 1, XH, r), arch(mid, b, XH, r))


@glyph("n", ord("n"), prop=5)
def n(b):
    return join(stem(0, 0, XH), arch(0, b, XH, RL))


@glyph("o", ord("o"), prop=5)
def o(b):
    return ring(0, 0, b, XH, RL)


@glyph("p", ord("p"), prop=5)
def p(b):
    return join(stem(0, -DESC, XH), bowl_right(0, 0, b, XH, RL))


@glyph("q", ord("q"), prop=5)
def q(b):
    return flip(p(b), b)


@glyph("r", ord("r"), prop=4)
def r(b):
    return join(stem(0, 0, XH), keep(arch(0, b + 1, XH, RL), rect(0, XH - RL, b, XH)))


@mono("r", 5)
def r_mono(b):
    return join(stem(1, 0, XH), keep(arch(1, b + 1, XH, RL), rect(1, XH - RL, b, XH)),
                bar(0, 2, XH - 1), bar(0, 4, 0))


@glyph("s", ord("s"), prop=5)
def s(b):
    mid = 3
    top = cut(ring(0, mid, b, XH, 1.5), rect(b / 2, mid - 1, b + 1, XH - 1.5))
    bottom = cut(ring(0, 0, b, mid + W, 1.5), rect(-1, 1.5, b / 2, mid + 2))
    return join(top, bottom)


@glyph("t", ord("t"), prop=4, rsb=0)
def t(b):
    foot = cut(keep(ring(1, 0, b + 2, 6, (RL, 0, 0, 0)), below(RL)), right_of(b))
    return join(stem(1, RL, CAP), foot, bar(0, b, XH - 1))


@glyph("u", ord("u"), prop=5)
def u(b):
    return join(stem(b - 1, 0, XH), cup(0, b, XH, RL))


@glyph("v", ord("v"), prop=5)
def v(b):
    mid = b / 2
    return keep(join(line(0.6, XH, mid - 0.1, 0), line(b - 0.6, XH, mid + 0.1, 0)),
                rect(0, 0, b, XH))


@glyph("w", ord("w"), prop=7)
def w(b):
    q = b / 4
    peak = 5
    return keep(join(line(0.5, XH, q, 0), line(q, 0, 2 * q, peak),
                     line(2 * q, peak, 3 * q, 0), line(3 * q, 0, b - 0.5, XH)),
                rect(0, 0, b, XH))


@glyph("x", ord("x"), prop=5)
def x(b):
    return keep(join(line(0.6, 0, b - 0.6, XH), line(0.6, XH, b - 0.6, 0)),
                rect(0, 0, b, XH))


@glyph("y", ord("y"), prop=5)
def y(b):
    mid = b / 2
    return keep(join(line(0.6, XH, mid, 0.3), line(b - 0.6, XH, 0.8, -DESC)),
                rect(0, -DESC, b, XH))


@glyph("z", ord("z"), prop=5)
def z(b):
    return join(bar(0, b, XH - 1), bar(0, b, 0),
                keep(line(0.7, 1, b - 0.7, XH - 1), rect(0, 0, b, XH)))


# ---- Figures (all one width, so columns of numbers line up) ----------------

@glyph("zero", ord("0"), prop=6)
def zero(b):
    return ring(0, 0, b, CAP, rc(b))


@mono("zero", 6)
def zero_mono(b):
    return join(ring(0, 0, b, CAP, rc(b)), keep(line(1.5, 2.5, b - 1.5, CAP - 2.5), rect(1, 1, b - 1, CAP - 1)))


@glyph("one", ord("1"), prop=6)
def one(b):
    s = b // 2
    return join(stem(s, 0, CAP), keep(line(1.2, 6.2, s + 0.4, CAP - 0.2), rect(0.5, 5, s + 1, CAP)),
                bar(1, b, 0))


@glyph("two", ord("2"), prop=6)
def two(b):
    top = cut(ring(0, 3, b, CAP, 2.5), below(5.5), rect(-1, 3, 1, 6.5))
    return join(top, bar(0, b, 0),
                curve((b - 0.5, 5.6), (b - 0.5, 4), (0.5, 3), (0.5, 0.5)))


@glyph("three", ord("3"), prop=6)
def three(b):
    top = cut(ring(0, 4, b, CAP, 2.5), rect(-1, 3, 2, 7))
    bottom = cut(ring(0, 0, b, 5, 2.5), rect(-1, 2, 2, 6))
    return join(top, bottom)


@glyph("four", ord("4"), prop=6)
def four(b):
    s = b - 2               # the upright sits one dot in from the right
    return join(stem(s, 0, CAP), bar(0, b, 2),
                keep(line(0.6, 2, s + 0.4, CAP), rect(0, 2, s + 1, CAP)))


@glyph("five", ord("5"), prop=6)
def five(b):
    bowl = cut(ring(0, 0, b, 6, (2.5, 2.5, 2.5, 0)), rect(-1, 2, 1, 5))
    return join(bar(0, b, CAP - 1), stem(0, 5, CAP), bowl)


@glyph("six", ord("6"), prop=6)
def six(b):
    r = 2.5
    hook = cut(ring(0, 0, b, CAP, r), rect(b / 2, -1, b + 1, CAP - 2))
    return join(ring(0, 0, b, 6, r), hook)


@glyph("seven", ord("7"), prop=6)
def seven(b):
    return join(bar(0, b, CAP - 1),
                keep(curve((b - 0.5, CAP - 0.5), (b - 0.5, 6), (2, 3.5), (2, 0)), rect(0, 0, b, CAP - 0.5)))


@glyph("eight", ord("8"), prop=6)
def eight(b):
    return join(ring(0, 4, b, CAP, 2.5), ring(0, 0, b, 5, 2.5))


@glyph("nine", ord("9"), prop=6)
def nine(b):
    return turn(six(b), b, CAP)


# ---- Punctuation and symbols -----------------------------------------------

@glyph("exclam", ord("!"), prop=1)
def exclam(b):
    return join(stem(0, 2, CAP), dot(0, 0))


@glyph("quotedbl", ord('"'), prop=3)
def quotedbl(b):
    return join(stem(0, CAP - 3, CAP), stem(b - 1, CAP - 3, CAP))


@glyph("numbersign", ord("#"), prop=7, mono=6)
def numbersign(b):
    return join(stem(1, 1, CAP - 1), stem(b - 2, 1, CAP - 1), bar(0, b, 2), bar(0, b, 6))


@glyph("dollar", ord("$"), prop=7)
def dollar(b):
    c = b // 2
    return join(S(b), stem(c, -1, 0.5), stem(c, CAP - 0.5, CAP + 1))


@glyph("percent", ord("%"), prop=7)
def percent(b):
    return join(ring(0, 5, 3, CAP, 1), ring(b - 3, 0, b, 4, 1),
                keep(line(0.6, 0, b - 0.6, CAP), rect(0, 0, b, CAP)))


@glyph("ampersand", ord("&"), prop=7)
def ampersand(b):
    loop = cut(ring(0, 5, 4, CAP, 1.5), rect(2, 4, 5, 6.6))
    bowl = cut(ring(0, 0, 5, 6, 2), rect(2.5, 3, 6, 7))
    leg = keep(line(1.2, 5.6, b - 0.6, 0), rect(0, 0, b, CAP))
    return join(loop, bowl, leg)


@glyph("quotesingle", ord("'"), prop=1)
def quotesingle(b):
    return stem(0, CAP - 3, CAP)


@glyph("parenleft", ord("("), prop=3, mono=3)
def parenleft(b):
    return keep(ring(0, -2, 2 * b, CAP + 1, b), left_of(b))


@glyph("parenright", ord(")"), prop=3, mono=3)
def parenright(b):
    return flip(parenleft(b), b)


@glyph("asterisk", ord("*"), prop=5)
def asterisk(b):
    c = b // 2
    return join(stem(c, 4, CAP),
                keep(join(line(0.5, 5, b - 0.5, 7.6), line(0.5, 7.6, b - 0.5, 5)), rect(0, 4, b, CAP)))


@glyph("plus", ord("+"), prop=5)
def plus(b):
    c = b // 2
    return join(stem(c, 1, 6), bar(0, b, 3))


@glyph("comma", ord(","), prop=1)
def comma(b):
    return join(dot(0, 0), keep(line(0.5, 0.2, -0.3, -2), rect(-1, -2, 1, 0.2)))


@glyph("hyphen", ord("-"), prop=4)
def hyphen(b):
    return bar(0, b, 3)


@glyph("period", ord("."), prop=1)
def period(b):
    return dot(0, 0)


@glyph("slash", ord("/"), prop=5, lsb=0, rsb=0, mono=5)
def slash(b):
    return keep(line(0.7, -1, b - 0.7, CAP + 1), rect(0, -1, b, CAP + 1))


@glyph("colon", ord(":"), prop=1)
def colon(b):
    return join(dot(0, 0), dot(0, XH - 1))


@glyph("semicolon", ord(";"), prop=1)
def semicolon(b):
    return join(comma(b), dot(0, XH - 1))


@glyph("less", ord("<"), prop=5)
def less(b):
    return keep(join(line(b - 0.4, 6.5, 0.6, 3.5), line(0.6, 3.5, b - 0.4, 0.5)), rect(0, 0.5, b, 6.5))


@glyph("equal", ord("="), prop=5)
def equal(b):
    return join(bar(0, b, 2), bar(0, b, 4))


@glyph("greater", ord(">"), prop=5)
def greater(b):
    return flip(less(b), b)


@glyph("question", ord("?"), prop=5)
def question(b):
    top = cut(ring(0, 3, b, CAP, 2), below(5), rect(-1, 3, 1, 6.5))
    return join(top, curve((b - 0.5, 5.2), (b - 0.5, 4.5), (2.5, 4.5), (2.5, 2)), dot(2, 0))


@glyph("at", ord("@"), prop=9, mono=7)
def at(b):
    outer = cut(ring(0, -2, b, CAP, 3), rect(b / 2 + 1, -3, b + 1, 1))
    inner = ring(2, 1, b - 2, 6, 1.5)
    tail = keep(ring(b - 3, 1, b, 6.5, (1.5, 1.5, 0, 0)), below(2))
    return join(outer, inner, stem(b - 3, 1, 6), cut(tail, left_of(b - 2)))


@glyph("bracketleft", ord("["), prop=3)
def bracketleft(b):
    return join(stem(0, -2, CAP + 1), bar(0, b, -2), bar(0, b, CAP))


@glyph("backslash", ord("\\"), prop=5, lsb=0, rsb=0, mono=5)
def backslash(b):
    return flip(slash(b), b)


@glyph("bracketright", ord("]"), prop=3)
def bracketright(b):
    return flip(bracketleft(b), b)


@glyph("asciicircum", ord("^"), prop=5)
def asciicircum(b):
    mid = b / 2
    return keep(join(line(0.6, 5, mid - 0.1, CAP), line(b - 0.6, 5, mid + 0.1, CAP)), rect(0, 5, b, CAP))


@glyph("underscore", ord("_"), prop=6, lsb=0, rsb=0, mono=8)
def underscore(b):
    return bar(0, b, -2)


@glyph("grave", ord("`"), prop=2)
def grave(b):
    return keep(line(0.4, CAP, b - 0.4, CAP - 2), rect(0, CAP - 2, b, CAP))


@glyph("braceleft", ord("{"), prop=4)
def braceleft(b):
    x = 1.5                          # centre of the upright: dots 1 to 2
    return curve((b, CAP + 0.5), (x + 1, CAP + 0.5), (x, CAP + 0.5), (x, CAP - 1),
                 (x, 7), (x, 6), (x, 5.5), (x, 4.8), (x - 0.5, 4.5), (0, 4.5),
                 (x - 0.5, 4.5), (x, 4.2), (x, 3.5), (x, 2.5), (x, 1), (x, 0),
                 (x, -1.5), (x + 1, -1.5), (b, -1.5))


@glyph("bar", ord("|"), prop=1)
def bar_(b):
    return stem(0, -2, CAP + 1)


@glyph("braceright", ord("}"), prop=4)
def braceright(b):
    return flip(braceleft(b), b)


@glyph("asciitilde", ord("~"), prop=6)
def asciitilde(b):
    return curve((0.5, 2.5), (0.5, 5.5), (b / 2, 5), (b / 2, 4),
                 (b / 2, 3), (b - 0.5, 2.5), (b - 0.5, 5.5))


# ---- Extra letters and symbols GS/OS already shows -------------------------

@glyph("eacute", 0xE9, prop=5)
def eacute(b):
    return join(e(b), keep(line(2.2, XH + 1, 3.8, ASC), rect(0, XH + 1, b, ASC)))


@glyph("periodcentered", 0xB7, prop=1)
def periodcentered(b):
    return dot(0, 3)


@glyph("brokenbar", 0xA6, prop=1)
def brokenbar(b):
    return join(stem(0, -2, 3), stem(0, 5, CAP + 1))


@glyph("ellipsis", 0x2026, prop=7)
def ellipsis(b):
    return join(dot(0, 0), dot(b // 2, 0), dot(b - 1, 0))


@glyph("bullet", 0x2022, prop=4, mono=4)
def bullet(b):
    return rrect(0, 1.5, 4, 5.5, 2)


@glyph("uni25AA", 0x25AA, prop=4, mono=4)       # ▪ small square
def small_square(b):
    return rect(0, 2, 4, 6)


@glyph("uni25B8", 0x25B8, prop=4, mono=4)       # ▸ small right triangle
def small_triangle(b):
    return poly((0, 1), (4, 4), (0, 7))


@glyph("uni25BE", 0x25BE, prop=6, mono=6)       # ▾ small down triangle (pop-ups)
def small_triangle_down(b):
    return poly((0, 6), (b, 6), (b / 2, 2))


@glyph("uni25B4", 0x25B4, prop=6, mono=6)       # ▴ small up triangle (menus that scroll)
def small_triangle_up(b):
    return poly((0, 2), (b / 2, 6), (b, 2))


# Curly quotes, 2 dots wide: the closing one is a "9" (a head 2 dots tall
# at the top right, a tail down to the left), the opening one a "6" (the
# same turned over). At 13 points the head is what tells them apart.

def closing_quote():
    head = rect(1, CAP - 2, 2, CAP)
    tail = keep(line(1.5, CAP - 1.5, 0.4, CAP - 4), rect(0, CAP - 4, 2, CAP - 1.5))
    return join(head, tail)


def opening_quote():
    return turn(closing_quote(), 2, 2 * CAP - 4)


@glyph("quoteleft", 0x2018, prop=2)             # ‘
def quoteleft(b):
    return opening_quote()


@glyph("quoteright", 0x2019, prop=2)            # ’
def quoteright(b):
    return closing_quote()


@glyph("quotedblleft", 0x201C, prop=5)          # “
def quotedblleft(b):
    return join(opening_quote(), move(opening_quote(), b - 2))


@glyph("quotedblright", 0x201D, prop=5)         # ”
def quotedblright(b):
    return join(closing_quote(), move(closing_quote(), b - 2))


@glyph("sterling", 0xA3, prop=6)                # £
def sterling(b):
    hook = keep(ring(1, 0, b, CAP, (0, 0, rc(b), rc(b))), above(CAP - rc(b)))
    return join(stem(1, 0, CAP - rc(b)), cut(hook, rect(b - 1, 0, b + 1, CAP - 2)),
                bar(0, b - 2, 4), bar(0, b, 0))


@glyph("Euro", 0x20AC, prop=7)                  # €
def euro(b):
    c = cut(ring(1, 0, b, CAP, rc(b)), rect(1 + (b - 1) / 2, 2, b + 1, CAP - 2))
    return join(c, bar(0, b - 2, 3), bar(0, b - 2, 5))


@glyph("arrowleft", 0x2190, prop=7)
def arrowleft(b):
    return join(bar(0.5, b, 3),
                keep(join(line(0.4, 3.5, 3.4, 6.5), line(0.4, 3.5, 3.4, 0.5)), rect(0, 0.5, b, 6.5)))


@glyph("arrowright", 0x2192, prop=7)
def arrowright(b):
    return flip(arrowleft(b), b)


@glyph("uni2713", 0x2713, prop=6)               # ✓ check mark
def check(b):
    return keep(join(line(0.6, 4, 2.3, 0.5), line(2.3, 0.5, b - 0.6, CAP - 1)), rect(0, 0, b, CAP - 1))


@glyph("uni2717", 0x2717, prop=6)               # ✗ ballot x (a problem)
def ballot_x(b):
    return keep(join(line(0.6, 0.5, b - 0.6, CAP - 1.5), line(0.6, CAP - 1.5, b - 0.6, 0.5)),
                rect(0, 0.5, b, CAP - 1.5))


@glyph("uni25B6", 0x25B6, prop=6, mono=6)       # ▶ right triangle (Run)
def play(b):
    return poly((0, 0), (b, 4), (0, 8))


@glyph("uni25A0", 0x25A0, prop=7, mono=7)       # ■ square (Stop)
def square(b):
    return rect(0, 0, 7, 7)


@glyph("guilsinglright", 0x203A, prop=3)        # › single right angle quote
def guilsinglright(b):
    return keep(join(line(0.4, 6.5, b - 0.4, 3.5), line(b - 0.4, 3.5, 0.4, 0.5)), rect(0, 0.5, b, 6.5))


@glyph("uni2610", 0x2610, prop=7)               # ☐ ballot box (a check box)
def ballot_box(b):
    return ring(0, 0, b, b, 1.5)


@glyph("uni2611", 0x2611, prop=7)               # ☑ ballot box with check
def ballot_box_check(b):
    tick = keep(join(line(1.9, 3.6, 3, 1.7), line(3, 1.7, b - 1.9, b - 1.8)), rect(1, 1.7, b - 1, b - 1.8))
    return join(ring(0, 0, b, b, 1.5), tick)


@glyph("uni25CB", 0x25CB, prop=7)               # ○ white circle (a radio button)
def circle(b):
    return ring(0, 0, b, b, b / 2)


@glyph("uni25C9", 0x25C9, prop=7)               # ◉ fisheye (a chosen radio button)
def fisheye(b):
    return join(ring(0, 0, b, b, b / 2), rrect(2, 2, b - 2, b - 2, (b - 4) / 2))


# ---- Tinker Workshop's toolbar, palette and Inspector ----------------------

@glyph("uni25CF", 0x25CF, prop=7, mono=7)       # ● black circle (stop points, Live)
def black_circle(b):
    return rrect(0, 1, b, b + 1, b / 2)


@glyph("multiply", 0xD7, prop=5)                # × (60 × 56)
def multiply(b):
    return keep(join(line(0.5, 1.5, b - 0.5, 6.5), line(0.5, 6.5, b - 0.5, 1.5)), rect(0, 1.5, b, 6.5))


@glyph("minus", 0x2212, prop=6)                 # − minus sign
def minus(b):
    return rect(0, 4, b, 5)


@glyph("uni275A", 0x275A, prop=2, mono=2)       # ❚ heavy bar (❚❚ Pause)
def heavy_bar(b):
    return rect(0, 0, b, 8)


@glyph("uni2B22", 0x2B22, prop=8, mono=8)       # ⬢ black hexagon (Debug)
def hexagon(b):
    return poly((b / 2, 9), (b, 6.75), (b, 2.25), (b / 2, 0), (0, 2.25), (0, 6.75))


@glyph("uni21B7", 0x21B7, prop=9)               # ↷ clockwise arc (Step over)
def step_over(b):
    arch = keep(ring(0, 0, b - 1, b - 1, (b - 1) / 2), rect(0, 4, b, b))
    return join(arch, poly((b - 4, 4.5), (b, 4.5), (b - 2, 1.5)))


@glyph("uni270E", 0x270E, prop=8)               # ✎ pencil (Ink canvas)
def pencil(b):
    return join(line(2.5, 2.5, b - 0.5, 8.5, w=2), poly((0, 0), (3.2, 1), (1, 3.2)))


@glyph("uni23F1", 0x23F1, prop=9)               # ⏱ stopwatch (Timer)
def stopwatch(b):
    return join(ring(0, 0, b, b, b / 2), rect(4, 4, 5, 7), rect(3, 9, 6, 10))


@glyph("uni2630", 0x2630, prop=8, mono=8)       # ☰ trigram (Menu)
def trigram(b):
    return join(rect(0, 1, b, 2), rect(0, 4, b, 5), rect(0, 7, b, 8))


# ---- Cell shapes: box lines and blocks -------------------------------------
# These fill the whole 8 by 16 cell (12 above the baseline, 4 below), so
# they join up with their neighbours in text programs. Lines run through
# dots 3 to 4 across and 4 to 5 up: half a dot off centre, so they stay sharp.

CELL = 8
TOP, BOTTOM = LINE_ASC, -LINE_DESC
HX, HY = 3, 4            # the left edge of upright lines, the bottom of level lines


def cell(name, code):
    return glyph(name, code, prop=CELL, mono=CELL, lsb=0, rsb=0)


def box(left=False, right=False, up=False, down=False):
    parts = [rect(HX, HY, HX + W, HY + W)]
    if left:
        parts.append(rect(0, HY, HX + W, HY + W))
    if right:
        parts.append(rect(HX, HY, CELL, HY + W))
    if up:
        parts.append(rect(HX, HY, HX + W, TOP))
    if down:
        parts.append(rect(HX, BOTTOM, HX + W, HY + W))
    return join(*parts)


for _name, _code, _sides in [
    ("uni2500", 0x2500, "lr"), ("uni2502", 0x2502, "ud"),
    ("uni250C", 0x250C, "rd"), ("uni2510", 0x2510, "ld"),
    ("uni2514", 0x2514, "ru"), ("uni2518", 0x2518, "lu"),
    ("uni251C", 0x251C, "rud"), ("uni2524", 0x2524, "lud"),
    ("uni252C", 0x252C, "lrd"), ("uni2534", 0x2534, "lru"),
    ("uni253C", 0x253C, "lrud"),
]:
    cell(_name, _code)(lambda b, s=_sides: box("l" in s, "r" in s, "u" in s, "d" in s))


@cell("uni2588", 0x2588)                         # █ full block
def full_block(b):
    return rect(0, BOTTOM, CELL, TOP)


@cell("uni2580", 0x2580)                         # ▀ upper half block
def upper_half(b):
    return rect(0, (TOP + BOTTOM) / 2, CELL, TOP)


@cell("uni2584", 0x2584)                         # ▄ lower half block
def lower_half(b):
    return rect(0, BOTTOM, CELL, (TOP + BOTTOM) / 2)


@cell("uni2591", 0x2591)                         # ░ light shade: a quarter of the dots
def light_shade(b):
    return join(*(dot(x, y) for y in range(BOTTOM, TOP, 2)
                  for x in range((y // 2) % 2 * 1, CELL, 2)))


# ---- Pictures of hidden characters (U+2400 to U+2421) ----------------------
# GS/Edit shows control characters as these. Each is its short name in
# tiny capitals, 3 dots wide and 5 tall: too small for curves, so they
# are drawn dot by dot. Two letters step from top left to bottom right;
# three letters put two on top and the third below on the right.

TINY = {
    "A": ".#.|#.#|###|#.#|#.#", "B": "##.|#.#|##.|#.#|##.", "C": ".##|#..|#..|#..|.##",
    "D": "##.|#.#|#.#|#.#|##.", "E": "###|#..|##.|#..|###", "F": "###|#..|##.|#..|#..",
    "G": ".##|#..|#.#|#.#|.##", "H": "#.#|#.#|###|#.#|#.#", "I": "###|.#.|.#.|.#.|###",
    "K": "#.#|#.#|##.|#.#|#.#", "L": "#..|#..|#..|#..|###", "M": "#.#|###|###|#.#|#.#",
    "N": "##.|#.#|#.#|#.#|#.#", "O": ".#.|#.#|#.#|#.#|.#.", "P": "##.|#.#|##.|#..|#..",
    "Q": ".#.|#.#|#.#|##.|.##", "R": "##.|#.#|##.|#.#|#.#", "S": ".##|#..|.#.|..#|##.",
    "T": "###|.#.|.#.|.#.|.#.", "U": "#.#|#.#|#.#|#.#|###", "V": "#.#|#.#|#.#|#.#|.#.",
    "X": "#.#|#.#|.#.|#.#|#.#", "Y": "#.#|#.#|.#.|.#.|.#.",
    "1": ".#.|##.|.#.|.#.|###", "2": "##.|..#|.#.|#..|###", "3": "##.|..#|.#.|..#|##.",
    "4": "#.#|#.#|###|..#|..#",
}

CONTROL_NAMES = ("NUL SOH STX ETX EOT ENQ ACK BEL BS HT LF VT FF CR SO SI "
                 "DLE DC1 DC2 DC3 DC4 NAK SYN ETB CAN EM SUB ESC FS GS RS US SP").split()


def tiny(ch, x0, y0):
    rows = TINY[ch].split("|")
    return [dot(x0 + x, y0 + 4 - y) for y, row in enumerate(rows)
            for x, c in enumerate(row) if c == "#"]


def tiny_word(word):
    spots = [(0, 6), (4, 0)] if len(word) == 2 else [(0, 6), (4, 6), (4, 0)]
    return join(*(d for ch, (x, y) in zip(word, spots) for d in tiny(ch, x, y)))


for _i, _word in enumerate(CONTROL_NAMES + ["DEL"]):
    _code = 0x2400 + _i if _word != "DEL" else 0x2421
    glyph(f"uni{_code:04X}", _code, prop=7, mono=7, lsb=0, rsb=1)(lambda b, w=_word: tiny_word(w))


# ---- MouseText -------------------------------------------------------------
# The Apple II's 32 interface symbols ($40 to $5F), drawn as our own.
# Both versions are here: the IIgs set, and the IIe's running man ($46,
# $47), which Unicode gives its own code points. Characters already drawn
# above (check mark, left and right arrows, ellipsis) are shared.
#
# Block shapes follow Unicode's meaning: an eighth of the cell is 1 dot
# across or 2 dots up and down. Rows count 1 to 8 from the top.

def row(n, count=1):
    """Horizontal eighth-block row(s) of the cell, counting from the top."""
    return rect(0, TOP - 2 * (n + count - 1), CELL, TOP - 2 * (n - 1))


def col(n):
    """Vertical eighth-block column n (1 to 8) of the cell, from the left."""
    return rect(n - 1, BOTTOM, n, TOP)


def full():
    return rect(0, BOTTOM, CELL, TOP)


def up_arrow(b=7, top=CAP):
    c = b // 2
    return join(stem(c, 0, top - 0.5),
                keep(join(line(c + 0.5, top, 0.5, top - 3), line(c + 0.5, top, b - 0.5, top - 3)),
                     rect(0, top - 3, b, top)))


def return_arrow():
    """↵: down from the top right, then left to an arrowhead."""
    return join(stem(5, 3, CAP), bar(1, 6, 3),
                keep(join(line(0.4, 3.5, 3, 6.1), line(0.4, 3.5, 3, 0.9)), rect(0, 0.9, 7, 6.1)))


def apple():
    """Our drawing of the apple: one smooth outline with a bite and a leaf."""
    body = blob((3.5, 6.6),
                (3.0, 7.2), (2.6, 7.5), (1.9, 7.5),      # left lobe
                (0.7, 7.5), (0, 6.1), (0, 4.2),          # round left side
                (0, 2.1), (0.9, 0), (2.0, 0),
                (2.6, 0), (3.0, 0.4), (3.5, 0.4),        # dip at the bottom
                (4.0, 0.4), (4.4, 0), (5.0, 0),
                (6.1, 0), (7, 2.1), (7, 4.2),
                (7, 6.1), (6.3, 7.5), (5.1, 7.5),        # right lobe
                (4.4, 7.5), (4.0, 7.2), (3.5, 6.6))
    body = cut(body, rrect(5.8, 2.7, 9.2, 6.1, 1.7))    # the bite
    leaf = curve((3.6, 8.1), (3.8, 9.6), (4.9, 10.3), (6, 10.4), w=1.2)
    return body, leaf


@glyph("uniF8FF", 0xF8FF, prop=CELL, mono=CELL, lsb=0, rsb=0)   # solid apple ($40)
def apple_solid(b):
    body, leaf = apple()
    return join(body, leaf)


glyph("uniF813", 0xF813, prop=CELL, mono=CELL, lsb=0, rsb=0)(apple_solid)


@glyph("uniF812", 0xF812, prop=CELL, mono=CELL, lsb=0, rsb=0)   # open apple ($41)
def apple_open(b):
    body, leaf = apple()
    return join(outline(body), leaf)


@cell("u1FBB0", 0x1FBB0)                         # $42 arrowhead pointer
def pointer(b):
    return poly((1, 11), (1, 1.5), (3.4, 4), (6.6, 4.2))


@cell("uni231B", 0x231B)                         # $43 hourglass
def hourglass(b):
    return join(bar(0, 7, CAP), bar(0, 7, -1),
                poly((1, CAP), (6, CAP), (3.5, 4)), poly((1, 0), (6, 0), (3.5, 4)))


@cell("u1FBB1", 0x1FBB1)                         # $45 inverse check mark
def inverse_check(b):
    return cut(full(), move(check(6), 1, 0.5))


@cell("u1FBB4", 0x1FBB4)                         # $46 (IIgs) inverse return arrow
def inverse_return(b):
    return cut(full(), move(return_arrow(), 0.5, 0))


@cell("u1FB81", 0x1FB81)                         # $47 (IIgs) rows 1, 3, 5 and 8
def rows_1358(b):
    return join(row(1), row(3), row(5), row(8))


@cell("arrowdown", 0x2193)                       # $4A
def arrowdown(b):
    return move(turn(up_arrow(), 7, CAP), 0, 0)


@cell("arrowup", 0x2191)                         # $4B
def arrowup(b):
    return up_arrow()


@cell("u1FB76", 0x1FB76)                         # $4C row 2
def row_2(b):
    return row(2)


@cell("uni21B5", 0x21B5)                         # $4D return arrow
def return_(b):
    return return_arrow()


@cell("uni2589", 0x2589)                         # $4E left seven eighths block
def left_seven_eighths(b):
    return rect(0, BOTTOM, 7, TOP)


@cell("u1FBB5", 0x1FBB5)                         # $4F left arrow between rows 1 and 8
def left_arrow_rows(b):
    return join(row(1), row(8), move(arrowleft(7), 0.5, 0.5))


@cell("u1FBB6", 0x1FBB6)                         # $50 right arrow between rows 1 and 8
def right_arrow_rows(b):
    return join(row(1), row(8), move(arrowright(7), 0.5, 0.5))


@cell("u1FBB7", 0x1FBB7)                         # $51 down arrow and right column
def down_arrow_col(b):
    return join(col(8), move(turn(up_arrow(5), 5, CAP), 1, 0))


@cell("u1FBB8", 0x1FBB8)                         # $52 up arrow and right column
def up_arrow_col(b):
    return join(col(8), move(up_arrow(5), 1, 0))


@cell("u1FB78", 0x1FB78)                         # $53 row 4
def row_4(b):
    return row(4)


@cell("u1FB7C", 0x1FB7C)                         # $54 left column and bottom row
def left_and_bottom(b):
    return join(col(1), row(8))


def checker(parity):
    return join(*(dot(x, y) for y in range(BOTTOM, TOP) for x in range(CELL)
                  if (x + y) % 2 == parity))


@cell("u1FB95", 0x1FB95)                         # $57 checker board
def checkerboard(b):
    return checker(0)


@cell("u1FB96", 0x1FB96)                         # $56 inverse checker board
def checkerboard_inverse(b):
    return checker(1)


@cell("uniF814", 0xF814)                         # the terminal's cursor
def cursor(b):
    """The Apple IIe's delete character, used as the cursor: a checker of
    5 by 5 squares, as in Woz.40's U+F814, with bigger squares to suit
    Ada's taller letters. Each square is 1.5 dots (3 at 26 points, so
    sharp there and at 4K; a little soft at 13). The checker is 7.5 dots
    square, from half a dot above the baseline: centred on ] (which runs
    from 2 below to 10 above) to the nearest half dot, so it stays sharp."""
    s = 1.5
    return join(*(rect(0.5 + x * s, 0.5 + (4 - y) * s, 0.5 + (x + 1) * s, 0.5 + (5 - y) * s)
                  for y in range(5) for x in range(5) if (x + y) % 2 == 0))


def folder():
    """A folder two cells wide (16 dots), cut in half by the next two."""
    body = ring(1, 0, 15, 8, 1)
    tab = cut(ring(1, 7, 7, 10, (0, 0, 1, 1)), rect(2, 6, 6, 8))
    return join(body, tab)


@cell("u1FBB9", 0x1FBB9)                         # $58 left half folder
def folder_left(b):
    return keep(folder(), rect(0, -20, CELL, 40))


@cell("u1FBBA", 0x1FBBA)                         # $59 right half folder
def folder_right(b):
    return move(keep(folder(), rect(CELL, -20, 2 * CELL, 40)), -CELL)


@cell("uni2595", 0x2595)                         # $5A right one eighth block
def right_eighth(b):
    return col(8)


@cell("uni25C6", 0x25C6)                         # $5B black diamond
def diamond(b):
    return poly((3.5, 0.5), (7, 4.5), (3.5, 8.5), (0, 4.5))


@cell("u1FB80", 0x1FB80)                         # $5C rows 1 and 8
def rows_1_8(b):
    return join(row(1), row(8))


@cell("u1FBBB", 0x1FBBB)                         # $5D voided Greek cross
def voided_cross(b):
    outer = join(rect(2, 0, 5, CAP), rect(0, 3, 7, 6))
    inner = join(rect(3, 1, 4, CAP - 1), rect(1, 4, 6, 5))
    return cut(outer, inner)


@cell("u1FBBC", 0x1FBBC)                         # $5E right-open square with a dot
def open_square_dot(b):
    return join(bar(1, CELL, CAP - 1), bar(1, CELL, 0), stem(1, 0, CAP), dot(4, 4))


@cell("uni258F", 0x258F)                         # $5F left one eighth block
def left_eighth(b):
    return col(1)


def running_man():
    """Our running figure, two cells wide (16 dots), mid-stride, 2 dots thick."""
    head = rrect(8.6, 8.6, 12, 12, 1.7)
    torso = line(9.0, 7.8, 7.4, 3.8, w=2)
    arms = polyline((3.4, 5.6), (5.2, 7.6), (8.8, 7.4), (11.0, 5.6), (12.8, 7.2), w=2)
    legs = join(polyline((7.8, 4.4), (10.4, 2.2), (11.4, -1.8), w=2),
                polyline((7.4, 4.4), (5.0, 2.4), (2.4, 2.4), (1.4, 0.6), w=2))
    return join(head, torso, arms, legs)


@cell("u1FBB2", 0x1FBB2)                         # IIe $46 left half running man
def running_man_left(b):
    return keep(running_man(), rect(0, -20, CELL, 40))


@cell("u1FBB3", 0x1FBB3)                         # IIe $47 right half running man
def running_man_right(b):
    return move(keep(running_man(), rect(CELL, -20, 2 * CELL, 40)), -CELL)
