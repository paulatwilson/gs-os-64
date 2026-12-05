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
def A():
    return J(keep(ring(0, -5, 7, CAP, (0, 0, 3.5, 3.5)), above(0)), bar(0, 7, 4))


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
def E():
    return J(stem(0, 0, CAP), bar(0, 7, 9), bar(0, 6, 5), bar(0, 7, 0))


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
def N():
    return J(stem(0, 0, CAP), stem(5, 0, CAP), keep(line(1.2, CAP, 5.8, 0, w=1.5), box(0, 0, 7, CAP)))


@char(ord("O"))
def O():
    return ring(0, 0, 7, CAP, R)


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
def U():
    return keep(ring(0, 0, 7, 20, (R, R, 0, 0)), below(CAP))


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
