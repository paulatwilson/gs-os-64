"""Estridge.64 characters.

Our own modern take on the IBM PC's VGA text font, drawn with Ada.64's
smooth shapes (shapes.py) on its dot grid. One fixed cell, the same as
Ada.64 Mono's: 8 dots across, 16 down (12 above the baseline, 4 below),
13 dots to the em, so one dot is one screen dot at 13 points.

The PC look: upright strokes are 2 dots thick and level ones 1, letters
are 7 dots wide with a clear column on the right, capitals and figures
are 10 dots tall. The modern part: smooth round corners, no slab feet,
and box lines with round corners.

Each character is a function that draws it in the cell, x from 0 at the
left, y up from the baseline, in dots. Keep upright and level edges on
whole dots so they stay sharp.
"""

import math

from shapes import rect, rrect, poly, line, polyline, curve, join, cut, keep, flip, turn, move

# Heights, in dots.
CAP = 10       # capitals and figures
XH = 7         # small letters
ASC = 10       # tall small letters (b d h k l)
DESC = 3       # below the line (g j p q y)

# The cell: 8 dots wide, 12 above the baseline and 4 below.
CELL_W = 8
LINE_ASC = 12
LINE_DESC = 4

SW = 2         # upright strokes
R = 3          # corner of capitals and figures
r = 2.5        # corner of small letters

CHARS = {}     # code point -> drawing function


def char(*codes):
    def register(fn):
        for c in codes:
            if c in CHARS:
                raise ValueError(f"U+{c:04X} is drawn twice")
            CHARS[c] = fn
        return fn
    return register


# ---- Drawing words ---------------------------------------------------------------

def ring(x0, y0, x1, y1, rad):
    """A rounded box outline: sides 2 dots thick, top and bottom 1."""
    if not isinstance(rad, (tuple, list)):
        rad = (rad,) * 4
    inner = rrect(x0 + SW, y0 + 1, x1 - SW, y1 - 1, tuple(max(0.0, v - 1.4) for v in rad))
    return cut(rrect(x0, y0, x1, y1, rad), inner)


def thin(x0, y0, x1, y1, rad):
    """A rounded box outline 1 dot thick all round."""
    return cut(rrect(x0, y0, x1, y1, rad), rrect(x0 + 1, y0 + 1, x1 - 1, y1 - 1, max(0.0, rad - 1.1)))


def stem(x, y0, y1):
    """An upright stroke, 2 dots thick, its left edge at x."""
    return rect(x, y0, x + SW, y1)


def bar(x0, x1, y):
    """A level stroke, 1 dot thick, its bottom edge at y."""
    return rect(x0, y, x1, y + 1)


def J(*paths):
    return join(*[p for p in paths if p is not None])


def above(y): return rect(-20, y, 40, 40)
def below(y): return rect(-20, -20, 40, y)
def left_of(x): return rect(-20, -20, x, 40)
def right_of(x): return rect(x, -20, 40, 40)
def box(x0, y0, x1, y1): return rect(x0, y0, x1, y1)


def cell():
    return rect(0, -LINE_DESC, CELL_W, LINE_ASC)


def foot(x):
    """The curl at the bottom of l and t: the stem turns right along the baseline."""
    return cut(keep(ring(x, 0, 12, 6, (r, 0, 0, 0)), below(2.5)), box(x + SW, 1, 20, 3), right_of(7))


def tail(x0, x1):
    """The hook under g, j and y: from the right stroke round to the left."""
    return cut(keep(ring(x0, -3, x1, 1, (2, 2, 0, 0)), below(-1)), rect(-20, -2, x0 + 2.5, 0))


# ---- Space ----------------------------------------------------------------------

@char(0x20, 0xA0)
def space():
    return None


# ---- Capitals -------------------------------------------------------------------

@char(ord("A"))
def A(h=CAP):
    """h is the height: 10, or 8 for a capital with a mark above."""
    return J(keep(ring(0, -5, 7, h, (0, 0, 3.5, 3.5)), above(0)), bar(0, 7, int(h * 0.4)))


@char(ord("B"))
def B():
    return J(stem(0, 0, CAP), ring(0, 5, 6, CAP, (0, 2, 2.5, 0)), ring(0, 0, 7, 6, (0, 2.5, 2, 0)))


@char(ord("C"))
def C():
    return cut(ring(0, 0, 7, CAP, R), box(4, 3, 8, 7))


@char(ord("D"))
def D():
    return ring(0, 0, 7, CAP, (0, 3.5, 3.5, 0))


@char(ord("E"))
def E(h=CAP):
    return J(stem(0, 0, h), bar(0, 7, h - 1), bar(0, 6, h // 2), bar(0, 7, 0))


@char(ord("F"))
def F():
    return J(stem(0, 0, CAP), bar(0, 7, 9), bar(0, 6, 5))


@char(ord("G"))
def G():
    return J(cut(ring(0, 0, 7, CAP, R), box(4, 4, 8, 7)), bar(4, 7, 4))


@char(ord("H"))
def H():
    return J(stem(0, 0, CAP), stem(5, 0, CAP), bar(0, 7, 5))


@char(ord("I"))
def I():
    return J(stem(3, 0, CAP), bar(1, 7, 0), bar(1, 7, 9))


@char(ord("J"))
def J_():
    return J(stem(5, 3, CAP), keep(ring(0, 0, 7, 7, (r, r, 0, 0)), below(3.5)), stem(0, 2, 3.5), bar(3, 7, 9))


def _k(top, mid):
    """The arms of K and k."""
    arm = line(2.2, mid - 0.5, 6, top, w=1.7)
    leg = line(3.2, mid + 0.7, 6, 0, w=1.8)
    return keep(join(arm, leg), box(0, 0, 7, top))


@char(ord("K"))
def K():
    return J(stem(0, 0, CAP), _k(CAP, 4.5))


@char(ord("L"))
def L():
    return J(stem(0, 0, CAP), bar(0, 7, 0))


@char(ord("M"))
def M():
    return J(stem(0, 0, CAP), stem(5, 0, CAP),
             keep(join(line(1.2, CAP, 3.5, 4, w=1.4), line(5.8, CAP, 3.5, 4, w=1.4)), box(0, 0, 7, CAP)))


@char(ord("N"))
def N(h=CAP):
    return J(stem(0, 0, h), stem(5, 0, h), keep(line(1.2, h, 5.8, 0, w=1.5), box(0, 0, 7, h)))


@char(ord("O"))
def O(h=CAP):
    return ring(0, 0, 7, h, R)


@char(ord("P"))
def P():
    return J(stem(0, 0, CAP), ring(0, 4, 7, CAP, (0, 2.5, R, 0)))


@char(ord("Q"))
def Q():
    return J(ring(0, 0, 7, CAP, R), keep(line(4.2, 3, 6.3, -2, w=1.7), box(0, -2, 7, 3)))


@char(ord("R"))
def R_():
    return J(stem(0, 0, CAP), ring(0, 4, 7, CAP, (0, 2.5, R, 0)), stem(5, 0, 5))


def _s(y0, mid, y1, rad):
    """S and $: a bowl above mid on the left, one below on the right."""
    top = cut(ring(0, mid - 1, 7, y1, rad), box(4, mid, 8, y1 - 2.2))
    bot = cut(ring(0, y0, 7, mid, rad), box(-1, y0 + 2.2, 3, mid - 1))
    return J(top, bot)


@char(ord("S"))
def S():
    return _s(0, 6, CAP, 2.5)


@char(ord("T"))
def T():
    return J(stem(3, 0, CAP), bar(0, 7, 9))


@char(ord("U"))
def U(h=CAP):
    return keep(ring(0, 0, 7, 20, (R, R, 0, 0)), below(h))


@char(ord("V"))
def V():
    return poly((0, CAP), (2, CAP), (3.5, 2.4), (5, CAP), (7, CAP), (4.5, 0), (2.5, 0))


@char(ord("W"))
def W():
    return J(stem(0, 0, CAP), stem(5, 0, CAP),
             keep(join(line(1.2, 0, 3.5, 6, w=1.4), line(5.8, 0, 3.5, 6, w=1.4)), box(0, 0, 7, CAP)))


@char(ord("X"))
def X():
    return keep(join(line(1, CAP, 6, 0, w=1.8), line(6, CAP, 1, 0, w=1.8)), box(0, 0, 7, CAP))


@char(ord("Y"))
def Y():
    return J(stem(3, 0, 4.5), keep(join(line(1, CAP, 4, 4, w=1.8), line(6.5, CAP, 4, 4, w=1.8)),
                                    box(0, 4, 7.5, CAP)))


@char(ord("Z"))
def Z():
    return J(bar(0, 7, 9), bar(0, 7, 0), keep(line(5.9, 9, 1.1, 1, w=1.9), box(0, 0, 7, CAP)))


# ---- Small letters --------------------------------------------------------------

def bowl():
    return ring(0, 0, 7, XH, r)


@char(ord("a"))
def a():
    hook = cut(keep(ring(0.5, 0, 7, XH, r), above(4)), box(-1, 3, 2.5, 5.2))
    return J(hook, stem(5, 0, 5), ring(0, 0, 7, 4, (2, 0, 0, 2)))


@char(ord("b"))
def b():
    return J(stem(0, 0, ASC), bowl())


@char(ord("c"))
def c():
    return cut(bowl(), box(4, 2, 8, 5))


@char(ord("d"))
def d():
    return J(stem(5, 0, ASC), bowl())


@char(ord("e"))
def e():
    return J(cut(bowl(), box(4.5, 1, 8, 3)), bar(0, 7, 3))


@char(ord("f"))
def f():
    top = cut(keep(ring(2, 0, 7, ASC, (0, 0, r, r)), above(6)), box(4.5, 0, 8, 8.2))
    return J(stem(2, 0, 8), top, bar(0, 6, 6))


@char(ord("g"))
def g():
    return J(bowl(), stem(5, -2, XH), tail(0, 7))


@char(ord("h"))
def h():
    return J(stem(0, 0, ASC), keep(ring(0, -5, 7, XH, (0, 0, r, r)), above(0)))


@char(ord("i"))
def i():
    return J(stem(3, 0, XH), bar(1, 5, 6), bar(1, 7, 0), box(3, 8, 5, 10))


@char(ord("j"))
def j():
    return J(stem(4, -1.5, XH), bar(2, 6, 6), tail(-1, 6), box(4, 8, 6, 10))


@char(ord("k"))
def k():
    return J(stem(0, 0, ASC), _k(XH, 3))


@char(ord("l"))
def l():
    return J(stem(3, 2.5, ASC), foot(3), bar(1, 5, 9))


@char(ord("m"))
def m():
    left = cut(rrect(0, 0, 4, XH, (0, 0, 1.6, 0)), rrect(2, -1, 3, XH - 1, (0, 0, 0.5, 0)))
    right = cut(rrect(3, 0, 7, XH, (0, 0, 2, 0)), rect(4, -1, 5, XH - 1))
    return J(left, right)


@char(ord("n"))
def n():
    return J(stem(0, 0, XH), keep(ring(0, -5, 7, XH, (0, 0, r, r)), above(0)))


@char(ord("o"))
def o():
    return bowl()


@char(ord("p"))
def p():
    return J(stem(0, -DESC, XH), bowl())


@char(ord("q"))
def q():
    return J(stem(5, -DESC, XH), bowl())


@char(ord("r"))
def r_():
    return J(stem(1, 0, XH), cut(keep(ring(1, -3, 7, XH, (0, 0, r, r)), above(5)), left_of(3)))


@char(ord("s"))
def s():
    return _s(0, 4, XH, 2)


@char(ord("t"))
def t():
    return J(stem(2, 2.5, 9), foot(2), bar(0, 7, 6))


@char(ord("u"))
def u():
    return J(keep(ring(0, 0, 7, 20, (r, r, 0, 0)), below(XH)), stem(5, 0, XH))


@char(ord("v"))
def v():
    return poly((0, XH), (2, XH), (3.5, 1.9), (5, XH), (7, XH), (4.5, 0), (2.5, 0))


@char(ord("w"))
def w():
    return J(stem(0, 0, XH), stem(5, 0, XH),
             keep(join(line(1.2, 0, 3.5, 4.5, w=1.4), line(5.8, 0, 3.5, 4.5, w=1.4)), box(0, 0, 7, XH)))


@char(ord("x"))
def x():
    return keep(join(line(1, XH, 6, 0, w=1.8), line(6, XH, 1, 0, w=1.8)), box(0, 0, 7, XH))


@char(ord("y"))
def y():
    return J(keep(ring(0, 0, 7, 20, (r, r, 0, 0)), below(XH)), stem(5, -2, XH), tail(0, 7))


@char(ord("z"))
def z():
    return J(bar(0, 7, 6), bar(0, 7, 0), keep(line(5.9, 6, 1.1, 1, w=1.9), box(0, 0, 7, XH)))


# ---- Figures --------------------------------------------------------------------

@char(ord("0"))
def zero():
    return J(ring(0, 0, 7, CAP, R), line(2.6, 2.5, 4.4, 7.5, w=1.2))


@char(ord("1"))
def one():
    return J(stem(3, 0, CAP), line(1.2, 7.4, 3.6, 9.6, w=1.4), bar(1, 7, 0))


def _top_hook():
    """The top of 2 and ?: an arch whose left side stops short."""
    return cut(keep(ring(0, 4, 7, CAP, R), above(5.5)), box(-1, 4, 2, 7.2))


@char(ord("2"))
def two():
    return J(cut(_top_hook(), below(6.5)), keep(line(1.2, 1, 5.8, 6, w=2), box(0, 0, 7, CAP)), bar(0, 7, 0))


@char(ord("3"))
def three():
    return J(cut(ring(0, 0, 7, 6, 2.5), box(-1, 1, 3, 5)),
             cut(ring(1, 5, 7, CAP, 2.5), box(-1, 6, 3, 9)))


@char(ord("4"))
def four():
    return J(stem(4, 0, CAP), keep(line(4.8, 9.6, 0.9, 3.5, w=1.7), box(0, 3, 7, CAP)), bar(0, 7, 3))


@char(ord("5"))
def five():
    return J(bar(0, 7, 9), stem(0, 5, CAP), cut(ring(0, 0, 7, 6, (2.5, 2.5, 2.5, 0)), box(-1, 1.5, 2, 5)))


def _six():
    return J(ring(0, 0, 7, 6, 2.5), cut(keep(ring(0, 0, 7, CAP, R), above(3)), box(4, 3, 8, 7.8)))


@char(ord("6"))
def six():
    return _six()


@char(ord("7"))
def seven():
    return J(bar(0, 7, 9), keep(line(6, 9, 2.8, 0, w=1.9), box(0, 0, 7, CAP)))


@char(ord("8"))
def eight():
    return J(ring(0.5, 5, 6.5, CAP, 2.5), ring(0, 0, 7, 6, 2.5))


@char(ord("9"))
def nine():
    return turn(_six(), 7, CAP)


# ---- Punctuation and symbols ------------------------------------------------------

def _dot(x=3, y=0):
    return rrect(x, y, x + 2, y + 2, 0.5)


@char(ord("!"))
def exclam():
    return J(stem(3, 3, CAP), _dot())


@char(ord('"'))
def quotedbl():
    return J(stem(1.5, 7, CAP), stem(4.5, 7, CAP))


@char(ord("#"))
def numbersign():
    return J(stem(1, 0, 9), stem(4.5, 0, 9), bar(0, 7.5, 2), bar(0, 7.5, 6))


@char(ord("$"))
def dollar():
    return J(_s(1, 5, 9, 2), rect(3, 9, 5, 10.5), rect(3, -0.5, 5, 1))


@char(ord("%"))
def percent():
    return J(thin(0, 6, 3, 9, 1.4), thin(4, 0, 7, 3, 1.4), keep(line(6.5, 9, 0.5, 0, w=1.5), box(0, 0, 7, 9)))


@char(ord("&"))
def ampersand():
    top = ring(1, 6, 6, CAP, 2)
    bot = cut(ring(0, 0, 6, 7, 2.5), box(2, 1, 8, 8), box(4.5, -1, 8, 1))
    leg = keep(line(2.6, 6.5, 6.4, 0, w=1.9), box(0, 0, 7, CAP))
    return J(top, bot, leg, stem(5, 3, 5))


@char(ord("'"))
def quotesingle():
    return stem(3, 7, CAP)


def _paren():
    return curve((6, 11.5), (3.8, 10), (3, 8), (3, 4.5), (3, 1), (3.8, -1), (6, -2.5), w=1.9)


@char(ord("("))
def parenleft():
    return keep(_paren(), box(0, -2, 8, 11))


@char(ord(")"))
def parenright():
    return flip(keep(_paren(), box(0, -2, 8, 11)), 8)


@char(ord("*"))
def asterisk():
    return J(bar(0, 8, 4), line(1.6, 1.5, 6.4, 7.5, w=1.4), line(6.4, 1.5, 1.6, 7.5, w=1.4))


@char(ord("+"))
def plus():
    return J(stem(3, 1, 8), bar(1, 7, 4))


def _comma(y=0):
    return poly((3, y + 2), (5, y + 2), (5, y + 0.2), (3.5, y - 2), (2.2, y - 2), (3, y))


@char(ord(","))
def comma():
    return _comma()


@char(ord("-"))
def hyphen():
    return bar(1, 7, 4)


@char(ord("."))
def period():
    return _dot()


@char(ord("/"))
def slash():
    return keep(line(1.2, -1, 6.8, CAP, w=1.6), box(0, -1, 8, CAP))


@char(ord(":"))
def colon():
    return J(_dot(), _dot(3, 5))


@char(ord(";"))
def semicolon():
    return J(_comma(), _dot(3, 5))


@char(ord("<"))
def less():
    return polyline((6.5, 8.5), (2, 4.5), (6.5, 0.5), w=1.5)


@char(ord("="))
def equal():
    return J(bar(1, 7, 2), bar(1, 7, 6))


@char(ord(">"))
def greater():
    return polyline((1.5, 8.5), (6, 4.5), (1.5, 0.5), w=1.5)


@char(ord("?"))
def question():
    hook = cut(ring(0, 4, 7, CAP, R), box(-1, 4, 2, 7.2), box(-1, 3, 3, 5))
    return J(hook, stem(3, 3, 5), _dot())


@char(ord("@"))
def at():
    outer = cut(ring(0, 0, 7, CAP, R), box(5, 1, 8, 3))
    inner = J(thin(3, 3, 7, 7, 1.2), rect(5, 3, 7, 7))
    return J(outer, inner)


@char(ord("["))
def bracketleft():
    return J(stem(2, -1, 11), bar(2, 6, 10), bar(2, 6, -1))


@char(ord("\\"))
def backslash():
    return keep(line(1.2, CAP, 6.8, -1, w=1.6), box(0, -1, 8, CAP))


@char(ord("]"))
def bracketright():
    return flip(bracketleft(), 8)


@char(ord("^"))
def asciicircum():
    return polyline((1, 7.5), (4, 10.5), (7, 7.5), w=1.5)


@char(ord("_"))
def underscore():
    return bar(0, CELL_W, -3)            # the whole cell, so a run joins up


@char(ord("`"))
def grave():
    return poly((2, 11), (4, 11), (5.6, 9), (3.8, 9))


def _brace():
    top = keep(ring(3, 0, 12, 11, (0, 0, 0, 2.5)), box(0, 5, 7, 11))
    bot = keep(ring(3, -1, 12, 10, (2.5, 0, 0, 0)), box(0, -1, 7, 4))
    return J(top, bot, bar(1, 5, 4))


@char(ord("{"))
def braceleft():
    return _brace()


@char(ord("|"))
def bar_():
    return stem(3, -2, 11)


@char(ord("}"))
def braceright():
    return flip(_brace(), 8)


@char(ord("~"))
def asciitilde():
    return curve((1, 4), (1.2, 6), (2.8, 6.3), (4, 5), (5.2, 3.7), (6.8, 4), (7, 6), w=1.5)


@char(0x2302)                                        # house ($7F)
def house():
    outer = poly((0, 0), (7, 0), (7, 4.5), (3.5, 8), (0, 4.5))
    inner = poly((2, 1), (5, 1), (5, 3.7), (3.5, 5.2), (2, 3.7))
    return cut(outer, inner)


# ---- Accented letters ($80 to $A5) ------------------------------------------------------
# Small letters get a mark 2 dots tall, one dot above the x-height.
# Capitals with a mark are 8 dots tall to make room, as on the PC.

def mark(name, y, cx=3.5):
    """A mark above a letter: its bottom at y, centred on cx."""
    if name == "acute":
        return poly((cx - 1.3, y), (cx + 0.4, y), (cx + 2.1, y + 2), (cx + 0.2, y + 2))
    if name == "grave":
        return poly((cx + 1.3, y), (cx - 0.4, y), (cx - 2.1, y + 2), (cx - 0.2, y + 2))
    if name == "circ":
        return keep(polyline((cx - 2.3, y - 0.2), (cx, y + 1.9), (cx + 2.3, y - 0.2), w=1.4), above(y))
    if name == "dots":
        return J(rrect(cx - 2.5, y, cx - 0.5, y + 2, 0.5), rrect(cx + 0.5, y, cx + 2.5, y + 2, 0.5))
    if name == "ring":
        return thin(cx - 1.5, y, cx + 1.5, y + 3, 1.3)
    if name == "tilde":
        return curve((cx - 2.6, y + 0.2), (cx - 2.4, y + 1.6), (cx - 1.2, y + 2), (cx, y + 1),
                     (cx + 1.2, y), (cx + 2.4, y + 0.4), (cx + 2.6, y + 1.8), w=1.1)
    raise ValueError(name)


def dotless_i():
    return J(stem(3, 0, XH), bar(1, 5, 6), bar(1, 7, 0))


SMALL = {     # code point: letter, mark
    0xFC: ("u", "dots"), 0xE9: ("e", "acute"), 0xE2: ("a", "circ"), 0xE4: ("a", "dots"),
    0xE0: ("a", "grave"), 0xE5: ("a", "ring"), 0xEA: ("e", "circ"), 0xEB: ("e", "dots"),
    0xE8: ("e", "grave"), 0xEF: ("i", "dots"), 0xEE: ("i", "circ"), 0xEC: ("i", "grave"),
    0xF4: ("o", "circ"), 0xF6: ("o", "dots"), 0xF2: ("o", "grave"), 0xFB: ("u", "circ"),
    0xF9: ("u", "grave"), 0xFF: ("y", "dots"), 0xE1: ("a", "acute"), 0xED: ("i", "acute"),
    0xF3: ("o", "acute"), 0xFA: ("u", "acute"), 0xF1: ("n", "tilde"),
}


def _small(letter, mark_name):
    def draw():
        if letter == "i":
            return J(dotless_i(), mark(mark_name, XH + 1, 4))
        return J(CHARS[ord(letter)](), mark(mark_name, XH + 1))
    return draw


for _code, (_letter, _mark) in SMALL.items():
    char(_code)(_small(_letter, _mark))

CAPITAL = {   # code point: letter drawing, mark
    0xC4: (A, "dots"), 0xC9: (E, "acute"), 0xD1: (N, "tilde"), 0xD6: (O, "dots"),
    0xDC: (U, "dots"), 0xC5: (A, "ring"),
}


def _capital(letter, mark_name):
    return lambda: J(letter(8), mark(mark_name, 9))


for _code, (_letter, _mark) in CAPITAL.items():
    char(_code)(_capital(_letter, _mark))


def cedilla():
    return curve((4, 0.5), (4, -1), (5.6, -1.2), (5.4, -2.3), (5.2, -3.4), (3.4, -3.5), (2.4, -3), w=1.2)


@char(0xC7)                                          # Ç
def C_cedilla():
    return J(C(), cedilla())


@char(0xE7)                                          # ç
def c_cedilla():
    return J(c(), cedilla())


@char(0xE6)                                          # æ
def ae():
    left = J(thin(0, 0, 4, 4, 1.5), rect(3, 0, 4, 6.5), keep(thin(0, 0, 4, XH, 1.5), above(4)))
    right = J(cut(thin(3, 0, 7, XH, 1.8), box(5.5, 1, 8, 3)), bar(3, 7, 3))
    return J(cut(left, box(-1, 3.5, 1, 5.2)), right)


@char(0xC6)                                          # Æ
def AE():
    return J(keep(ring(0, -5, 5, CAP, (0, 0, 2.5, 0)), above(0)), bar(4, 7, 9), bar(0, 6, 5), bar(3, 7, 0))


# ---- Money and the rest of $9B to $AF ----------------------------------------------------

@char(0xA2)                                          # ¢
def cent():
    return J(cut(ring(0, 1, 7, 8, r), box(4, 3, 8, 6)), rect(3, 8, 5, 9.5), rect(3, -0.5, 5, 1))


@char(0xA3)                                          # £
def sterling():
    top = cut(keep(ring(1, 0, 7, CAP, (0, 0, R, R)), above(6)), box(4.5, 0, 8, 7.8))
    return J(stem(1, 0, 7), top, bar(0, 5, 5), bar(0, 7, 0))


@char(0xA5)                                          # ¥
def yen():
    return J(stem(3, 0, 4.5), keep(join(line(1, CAP, 4, 4, w=1.8), line(6.5, CAP, 4, 4, w=1.8)),
                                    box(0, 4, 7.5, CAP)), bar(1, 7, 1), bar(1, 7, 3))


@char(0x20A7)                                        # ₧
def peseta():
    return J(stem(0, 0, CAP), ring(0, 5, 5, CAP, (0, 2, 2, 0)), rect(5.5, 0, 6.5, 7), bar(4.5, 8, 5))


@char(0x192)                                         # ƒ
def florin():
    top = cut(keep(ring(3, 0, 7, CAP, (0, 0, 2, 2)), above(6)), box(5, 0, 8, 8.4))
    bot = cut(keep(ring(0, -3, 5, 6, (2, 2, 0, 0)), below(0)), box(-1, -2, 2, 1))
    return J(stem(3, -2, 8), top, bot, bar(1, 7, 5))


def _tiny_a():
    return J(ring(0, 6, 6, CAP, 2), stem(4, 6, CAP))


@char(0xAA)                                          # ª
def ordfeminine():
    return J(ring(0, 6, 6, CAP, (2, 0, 0, 2)), stem(4, 6, CAP), bar(0, 6, 4))


@char(0xBA)                                          # º
def ordmasculine():
    return J(ring(0, 6, 6, CAP, 2), bar(0, 6, 4))


@char(0xBF)                                          # ¿
def questiondown():
    return turn(CHARS[ord("?")](), 8, CAP)


@char(0xA1)                                          # ¡
def exclamdown():
    return turn(CHARS[ord("!")](), 8, CAP)


@char(0x2310)                                        # ⌐
def revlogicalnot():
    return J(bar(0, 7, 5), stem(0, 2, 6))


@char(0xAC)                                          # ¬
def logicalnot():
    return J(bar(0, 7, 5), stem(5, 2, 6))


def _tiny1(x, y):
    return J(rect(x + 1, y, x + 2, y + 5), poly((x, y + 3.2), (x + 1, y + 4.2), (x + 1, y + 5), (x, y + 4)))


def _tiny2(x, y):
    hook = cut(thin(x, y + 2, x + 4, y + 5, 1.4), box(x - 1, y + 1, x + 1.2, y + 3.6), below(y + 3))
    return J(hook, keep(line(x + 3.4, y + 3.2, x + 0.6, y + 0.5, w=1.1), box(x, y, x + 4, y + 5)), bar(x, x + 4, y))


def _tiny4(x, y):
    return J(rect(x + 2.5, y, x + 3.5, y + 5), keep(line(x + 3, y + 5, x + 0.4, y + 1.5, w=1.1), above(y + 1)),
             bar(x, x + 4, y + 1))


def _fraction():
    return keep(line(0.5, 3.5, 6.5, 6.5, w=1.1), box(0, 0, 8, CAP))


@char(0xBD)                                          # ½
def onehalf():
    return J(_tiny1(0, 5), _fraction(), _tiny2(3.5, 0))


@char(0xBC)                                          # ¼
def onequarter():
    return J(_tiny1(0, 5), _fraction(), _tiny4(3.5, 0))


def _guillemet():
    return polyline((3.5, 6), (1, 3.5), (3.5, 1), w=1.4)


@char(0xAB)                                          # «
def guillemotleft():
    return J(_guillemet(), move(_guillemet(), 3))


@char(0xBB)                                          # »
def guillemotright():
    return flip(guillemotleft(), 8)


# ---- Pictures ($01 to $1F) ---------------------------------------------------------------

def _face_parts(filled):
    mouth = keep(rrect(1.8, 2.2, 6.2, 5.8, 2.1), below(4))
    if not filled:
        mouth = cut(mouth, keep(rrect(2.8, 3.2, 5.2, 4.8, 1.1), below(4)))
    eye = lambda x: rrect(x, 6, x + 1.4, 7.8, 0.7)
    return join(eye(2.1), eye(4.5), mouth)


@char(0x263A)                                        # ☺
def smile():
    return J(thin(0, 0, 8, CAP, 3.5), _face_parts(False))


@char(0x263B)                                        # ☻
def smile_black():
    return cut(rrect(0, 0, 8, CAP, 3.5), _face_parts(True))


def _heart():
    return join(rrect(0, 3.6, 4.4, 8, 2.2), rrect(3.6, 3.6, 8, 8, 2.2), poly((0.15, 5.2), (7.85, 5.2), (4, 1)))


@char(0x2665)                                        # ♥
def heart():
    return _heart()


@char(0x2666)                                        # ♦
def diamond():
    return poly((4, 0), (7.5, 3.5), (4, 7), (0.5, 3.5))


def _suit_foot():
    return J(rect(3.2, 2, 4.8, 4), poly((2, 1), (6, 1), (4, 3.5)))


@char(0x2663)                                        # ♣
def club():
    return J(rrect(2.1, 5.4, 5.9, 9.2, 1.9), rrect(0, 2.6, 3.8, 6.4, 1.9), rrect(4.2, 2.6, 8, 6.4, 1.9),
             rect(3.2, 3, 4.8, 6), _suit_foot())


@char(0x2660)                                        # ♠
def spade():
    return J(rrect(0, 2.6, 4.4, 7, 2.2), rrect(3.6, 2.6, 8, 7, 2.2), poly((0.15, 5.4), (7.85, 5.4), (4, 10)),
             _suit_foot())


@char(0x2022)                                        # •
def bullet():
    return rrect(2, 2, 6, 6, 2)


@char(0x25D8)                                        # ◘
def invbullet():
    return cut(cell(), bullet())


@char(0x25CB)                                        # ○
def circle():
    return ring(1, 1, 7, 7, 3)


@char(0x25D9)                                        # ◙
def invcircle():
    return cut(cell(), circle())


@char(0x2642)                                        # ♂
def male():
    return J(ring(0, 0, 6, 6, 3), keep(line(4.2, 4.8, 7.2, 9.4, w=1.5), box(0, 0, 8, 9.6)),
             rect(4.5, 9, 8, 10), rect(7, 6.5, 8, 10))


@char(0x2640)                                        # ♀
def female():
    return J(ring(1, 4, 7, CAP, 3), stem(3, -1, 4.5), bar(1, 7, 1))


def _note_head(x, y):
    return rrect(x, y, x + 4, y + 2.8, 1.3)


@char(0x266A)                                        # ♪
def note():
    return J(_note_head(0, 0), stem(2, 1.5, CAP), curve((4, 9.6), (5.5, 9), (6, 8), (5.8, 6.5), w=1.2))


@char(0x266B)                                        # ♫
def notes():
    return J(_note_head(0, 0), _note_head(4, 1), rect(2, 1.5, 4, 9), rect(6, 2.5, 8, 10), rect(2, 8, 8, 10))


@char(0x263C)                                        # ☼
def sun():
    rays = []
    for k in range(8):
        a = k * math.pi / 4
        x0, y0 = 4 + 2.9 * math.cos(a), 5 + 2.9 * math.sin(a)
        x1, y1 = 4 + 4 * math.cos(a), 5 + 4 * math.sin(a)
        if abs(math.sin(a)) > 0.1:
            rays.append(line(x0, y0, x1, y1, w=1.1))
        else:
            rays.append(rect(min(x0, x1), 4.5, max(x0, x1), 5.5))
    return J(thin(1.5, 2.5, 6.5, 7.5, 2.5), *rays)


@char(0x25BA)                                        # ►
def right_pointer():
    return poly((0, 0), (8, 4.5), (0, 9))


@char(0x25C4)                                        # ◄
def left_pointer():
    return flip(right_pointer(), 8)


@char(0x25B2)                                        # ▲
def up_triangle():
    return poly((0, 1), (8, 1), (4, 8))


@char(0x25BC)                                        # ▼
def down_triangle():
    return poly((0, 8), (8, 8), (4, 1))


def _up_head(y):
    return poly((0.5, y), (7.5, y), (4, y + 3.5))


def _flip_y(path, h):
    """Upside down within a height h (mirrored top to bottom, not turned)."""
    return flip(turn(path, CELL_W, h), CELL_W)


@char(0x2191)                                        # ↑
def arrowup():
    return J(stem(3, 0, 7), _up_head(6.5))


@char(0x2193)                                        # ↓
def arrowdown():
    return _flip_y(arrowup(), CAP)


@char(0x2195)                                        # ↕
def arrowupdn():
    return J(stem(3, 3, 8), _up_head(6.5), _flip_y(_up_head(6.5), 11))


@char(0x21A8)                                        # ↨
def arrowupdnbse():
    return J(stem(3, 3, 8), _up_head(6.5), _flip_y(_up_head(6.5), 11), bar(0, 8, -1))


def _right_head(x):
    return poly((x, 0.5), (x + 3.5, 3.5), (x, 6.5))


@char(0x2192)                                        # →
def arrowright():
    return J(bar(0, 5, 3), _right_head(4))


@char(0x2190)                                        # ←
def arrowleft():
    return flip(arrowright(), 8)


@char(0x2194)                                        # ↔
def arrowboth():
    head = poly((5, 0.5), (8, 3.5), (5, 6.5))
    return J(bar(2, 6, 3), head, flip(head, 8))


@char(0x221F)                                        # ∟
def orthogonal():
    return J(stem(0, 2, 6), bar(0, 8, 2))


@char(0x203C)                                        # ‼
def exclamdbl():
    return J(stem(1, 3, CAP), _dot(1), stem(5, 3, CAP), _dot(5))


@char(0xB6)                                          # ¶
def paragraph():
    return J(rrect(0, 5, 5, CAP, (2.5, 0, 0, 2.5)), stem(3, 0, CAP), stem(6, 0, CAP), bar(3, 8, 9))


@char(0xA7)                                          # §
def section():
    top = cut(ring(0, 5, 7, 11, 2.5), box(4, 4, 8, 8.5), box(-1, 4, 8, 6))
    return J(top, ring(0, 2, 7, 8, 2.5), turn(top, 7, 10))


@char(0x25AC)                                        # ▬
def filledrect():
    return rrect(0, 0, 7, 3, 0.8)


# ---- Shades ($B0 to $B2): round dots ------------------------------------------------------

def _light(x, y):
    return (y % 4 == 0 and x % 4 == 0) or (y % 4 == 2 and x % 4 == 2)


def _dots(pattern):
    return join(*(rrect(x, 11 - y, x + 1, 12 - y, 0.5)
                  for y in range(16) for x in range(CELL_W) if pattern(x, y)))


@char(0x2591)                                        # ░
def shade_light():
    return _dots(_light)


@char(0x2592)                                        # ▒
def shade_medium():
    return _dots(lambda x, y: (x + y) % 2 == 0)


@char(0x2593)                                        # ▓
def shade_dark():
    return cut(cell(), _dots(_light))


# ---- Box lines -----------------------------------------------------------------------------------
# On the same places as Estridge.86, so the two fonts' boxes line up.
# Single lines: upright 2 dots (x 3 to 5), level 1 dot (y 3 to 4).
# Double lines: upright x 1 to 3 and 5 to 7, level y 2 to 3 and 4 to 5,
# so a single line runs down the middle of a double one. Corners where
# lines of one kind meet are round; the rest are square.

SV = (3, 5)                     # single upright: x from, to
SH = 3                          # single level: bottom edge
DV = ((1, 3), (5, 7))           # double uprights
DH = (2, 4)                     # double levels: bottom edges
TOP, BOT = LINE_ASC, -LINE_DESC


def _v(xs, y0, y1):
    return rect(xs[0], y0, xs[1], y1)


def _h(y, x0, x1):
    return rect(x0, y, x1, y + 1)


def _box(up=0, down=0, left=0, right=0):
    """A box line joining the sides given: 1 single, 2 double (square corners)."""
    p = []
    v, h = up or down, left or right
    if v == 2 and h == 2:                          # double both ways: rails meet in corners
        if left:
            p += [_h(DH[1], 0, 3 if up else 7), _h(DH[0], 0, 3 if down else 7)]
        if right:
            p += [_h(DH[1], 5 if up else 1, CELL_W), _h(DH[0], 5 if down else 1, CELL_W)]
        if up:
            p += [_v(DV[0], DH[1] if left else DH[0], TOP), _v(DV[1], DH[1] if right else DH[0], TOP)]
        if down:
            p += [_v(DV[0], BOT, DH[0] + 1 if left else DH[1] + 1),
                  _v(DV[1], BOT, DH[0] + 1 if right else DH[1] + 1)]
    elif v == 2:                                   # double upright, single level (or none)
        for xs in DV:
            p.append(_v(xs, BOT if down else SH, TOP if up else SH + 1))
        if left and right:
            p.append(_h(SH, 0, CELL_W))
        elif left:
            p.append(_h(SH, 0, 3 if up and down else 7))
        elif right:
            p.append(_h(SH, 5 if up and down else 1, CELL_W))
    elif h == 2:                                   # double level, single upright (or none)
        across = left and right
        for y in DH:
            p.append(_h(y, 0 if left else (SV[0] if v else 0), CELL_W if right else (SV[1] if v else CELL_W)))
        if up:
            p.append(_v(SV, BOT if down else (DH[1] if across else DH[0]), TOP))
        elif down:
            p.append(_v(SV, BOT, (DH[0] + 1) if across else (DH[1] + 1)))
    else:                                          # single lines
        if up:
            p.append(_v(SV, SH, TOP))
        if down:
            p.append(_v(SV, BOT, SH + 1))
        if left:
            p.append(_h(SH, 0, SV[1]))
        if right:
            p.append(_h(SH, SV[0], CELL_W))
    return join(*p)


def _mx(path):
    """Mirrored left to right in the cell."""
    return flip(path, CELL_W)


def _my(path):
    """Mirrored top to bottom about the middle of the box lines (y = 3.5)."""
    return _flip_y(path, 2 * SH + 1)


def _clip(path):
    return keep(path, cell())


def _corner_single():
    """┌ with a round corner (the rest of the ring lies outside the cell)."""
    return ring(SV[0], -14, 22, SH + 1, (0, 0, 0, 2.5))


def _corner_outer():
    return ring(DV[0][0], -14, 22, DH[1] + 1, (0, 0, 0, 3.5))


def _corner_inner():
    return ring(DV[1][0], -14, 22, DH[0] + 1, (0, 0, 0, 1.5))


def _corner_double():
    return join(_corner_outer(), _corner_inner())


def _double_tee():
    """╦: the top rail straight across, the inner corners round."""
    return join(_h(DH[1], 0, CELL_W), _corner_inner(), _mx(_corner_inner()))


def _double_side():
    """╠: the left rail straight down, the inner corners round."""
    return join(_v(DV[0], BOT, TOP), _corner_inner(), _my(_corner_inner()))


ROUND_BOXES = {
    0x250C: lambda: _clip(_corner_single()),                        # ┌
    0x2510: lambda: _clip(_mx(_corner_single())),                   # ┐
    0x2514: lambda: _clip(_my(_corner_single())),                   # └
    0x2518: lambda: _clip(_mx(_my(_corner_single()))),              # ┘
    0x2554: lambda: _clip(_corner_double()),                        # ╔
    0x2557: lambda: _clip(_mx(_corner_double())),                   # ╗
    0x255A: lambda: _clip(_my(_corner_double())),                   # ╚
    0x255D: lambda: _clip(_mx(_my(_corner_double()))),              # ╝
    0x2566: lambda: _clip(_double_tee()),                           # ╦
    0x2569: lambda: _clip(_my(_double_tee())),                      # ╩
    0x2560: lambda: _clip(_double_side()),                          # ╠
    0x2563: lambda: _clip(_mx(_double_side())),                     # ╣
    0x256C: lambda: _clip(join(_corner_inner(), _mx(_corner_inner()),
                               _my(_corner_inner()), _mx(_my(_corner_inner())))),   # ╬
}

BOXES = {      # code point: up, down, left, right
    0x2502: (1, 1, 0, 0), 0x2524: (1, 1, 1, 0), 0x2561: (1, 1, 2, 0), 0x2562: (2, 2, 1, 0),
    0x2556: (0, 2, 1, 0), 0x2555: (0, 1, 2, 0), 0x2551: (2, 2, 0, 0), 0x255C: (2, 0, 1, 0),
    0x255B: (1, 0, 2, 0), 0x2534: (1, 0, 1, 1), 0x252C: (0, 1, 1, 1), 0x251C: (1, 1, 0, 1),
    0x2500: (0, 0, 1, 1), 0x253C: (1, 1, 1, 1), 0x255E: (1, 1, 0, 2), 0x255F: (2, 2, 0, 1),
    0x2550: (0, 0, 2, 2), 0x2567: (1, 0, 2, 2), 0x2568: (2, 0, 1, 1), 0x2564: (0, 1, 2, 2),
    0x2565: (0, 2, 1, 1), 0x2559: (2, 0, 0, 1), 0x2558: (1, 0, 0, 2), 0x2552: (0, 1, 0, 2),
    0x2553: (0, 2, 0, 1), 0x256B: (2, 2, 1, 1), 0x256A: (1, 1, 2, 2),
}

for _code, _draw in ROUND_BOXES.items():
    char(_code)(_draw)
for _code, _arms in BOXES.items():
    char(_code)(lambda arms=_arms: _box(*arms))


# ---- Blocks --------------------------------------------------------------------------------------

char(0x2588)(cell)                                                  # █
char(0x2584)(lambda: rect(0, BOT, CELL_W, 4))                       # ▄
char(0x2580)(lambda: rect(0, 4, CELL_W, TOP))                       # ▀
char(0x258C)(lambda: rect(0, BOT, 4, TOP))                          # ▌
char(0x2590)(lambda: rect(4, BOT, CELL_W, TOP))                     # ▐


# ---- Greek and maths ($E0 to $FE) ------------------------------------------------------------------

@char(0x3B1)                                         # α
def alpha():
    return J(ring(0, 0, 6, XH, (r, 1.5, 1.5, r)), rect(5, 5.5, 7, XH), rect(5, 0, 7, 1.5))


@char(0xDF)                                          # ß
def germandbls():
    return J(stem(0, 0, 8), keep(ring(0, 0, 6, CAP, (0, 0, 2.5, 2.5)), above(5)), ring(0, 0, 7, 6, (0, 2.5, 2, 0)))


@char(0x393)                                         # Γ
def Gamma():
    return J(stem(0, 0, CAP), bar(0, 7, 9))


@char(0x3C0)                                         # π
def pi():
    return J(bar(0, 7, 6), stem(1, 0, 6), stem(4, 0, 6))


@char(0x3A3)                                         # Σ
def Sigma():
    return J(bar(0, 7, 9), bar(0, 7, 0), keep(polyline((0.8, 9.6), (4, 5), (0.8, 0.4), w=1.8), box(0, 0, 7, CAP)))


@char(0x3C3)                                         # σ
def sigma():
    return J(ring(0, 0, 6, XH, (r, r, 1.5, r)), bar(3, 7, 6))


@char(0xB5)                                          # µ
def mu():
    return J(stem(0, -DESC, XH), keep(ring(0, 0, 7, 20, (r, r, 0, 0)), below(XH)), stem(5, 0, XH))


@char(0x3C4)                                         # τ
def tau():
    return J(bar(0, 7, 6), stem(2, 2.5, 6.5), foot(2))


@char(0x3A6)                                         # Φ
def Phi():
    return J(ring(0, 2, 7, 8, 2.5), rect(3, 0, 4, CAP), bar(1, 6, 9), bar(1, 6, 0))


@char(0x398)                                         # Θ
def Theta():
    return J(ring(0, 0, 7, CAP, R), bar(2, 5, 5))


@char(0x3A9)                                         # Ω
def Omega():
    arch = cut(ring(0, 1.5, 7, CAP, R), below(3))
    return J(arch, stem(0, 1, 3.5), stem(5, 1, 3.5), bar(0, 3, 0), bar(4, 7, 0))


@char(0x3B4)                                         # δ
def delta():
    return J(bowl(), keep(line(2.4, 9.6, 4.6, 6.4, w=1.8), box(0, 6, 7, CAP)), bar(2, 7, 9))


@char(0x221E)                                        # ∞
def infinity():
    return J(thin(0, 2, 4, 6, 1.8), thin(3, 2, 7, 6, 1.8))


@char(0x3C6)                                         # φ
def phi():
    return J(ring(0, 0, 7, XH, r), rect(3, -DESC, 4, 9))


@char(0x3B5)                                         # ε
def epsilon():
    return J(cut(bowl(), box(4, 1, 8, 6)), bar(0, 5, 3))


@char(0x2229)                                        # ∩
def intersection():
    return keep(ring(0, -5, 7, 9, (0, 0, R, R)), above(0))


@char(0x2261)                                        # ≡
def equivalence():
    return J(bar(0, 7, 1), bar(0, 7, 4), bar(0, 7, 7))


@char(0xB1)                                          # ±
def plusminus():
    return J(stem(3, 3, 8), bar(1, 7, 5), bar(1, 7, 0))


@char(0x2265)                                        # ≥
def greaterequal():
    return J(polyline((1.5, 9), (6, 6), (1.5, 3), w=1.5), bar(1, 7, 0))


@char(0x2264)                                        # ≤
def lessequal():
    return J(polyline((6.5, 9), (2, 6), (6.5, 3), w=1.5), bar(1, 7, 0))


def _integral_top():
    return J(stem(3, BOT, 9.5), cut(keep(ring(3, 0, 8, TOP, (0, 0, 2.5, 2.5)), above(9)), box(5, 0, 9, 10)))


@char(0x2320)                                        # ⌠
def integraltp():
    return _integral_top()


@char(0x2321)                                        # ⌡
def integralbt():
    return turn(_integral_top(), CELL_W, TOP + BOT)


@char(0xF7)                                          # ÷
def divide():
    return J(_dot(3, 5), bar(1, 7, 3), _dot(3, 0))


@char(0x2248)                                        # ≈
def approxequal():
    wave = lambda y: curve((1, y), (1.2, y + 1.6), (2.8, y + 1.8), (4, y + 0.9),
                           (5.2, y), (6.8, y + 0.2), (7, y + 1.8), w=1.2)
    return J(wave(1), wave(4))


@char(0xB0)                                          # °
def degree():
    return ring(1, 7, 7, 11, 2)


@char(0x2219)                                        # ∙
def bulletoperator():
    return rrect(3, 3, 5, 5, 0.7)


@char(0xB7)                                          # ·
def periodcentered():
    return rrect(3, 3.5, 5, 4.5, 0.5)


@char(0x221A)                                        # √
def radical():
    return J(stem(4, 0, 11), bar(4, 8, 10), keep(line(0.8, 4, 4.6, 0.4, w=1.8), box(0, 0, 6, 5)))


@char(0x207F)                                        # ⁿ
def nsuperior():
    return J(rect(0, 6, 1.5, 10), keep(ring(0, 0, 5, 10, (0, 0, 2, 2)), above(6)))


@char(0xB2)                                          # ²
def twosuperior():
    hook = cut(thin(0, 8, 5, 11, 1.4), box(-1, 7, 1.2, 9.6), below(9))
    return J(hook, keep(line(4.3, 9.2, 0.6, 6.5, w=1.2), box(0, 6, 5, 11)), bar(0, 5, 6))


@char(0x25A0)                                        # ■
def filledbox():
    return rrect(1, 1, 7, 7, 0.8)


# ---- The terminal cursor -------------------------------------------------------------------------
# GS/OS 64's cursor (U+F814, as in our other fonts): a checker of 5 by 5
# square blocks, each 1.5 dots (3 pixels at 26 points, sharp there; a
# little soft at 13). It is 7.5 dots square from the left edge and 1.5
# dots above the baseline: centred on ] (-1 to 11) to the nearest half dot.

@char(0xF814)
def cursor():
    s = 1.5
    return join(*(rect(x * s, 1.5 + (4 - y) * s, (x + 1) * s, 1.5 + (5 - y) * s)
                  for y in range(5) for x in range(5) if (x + y) % 2 == 0))
