"""Kare.64 characters.

Our own smooth, modern take on the classic Mac's bold system font: the
smooth sibling of Kare.12, drawn with Ada.64's shapes (shapes.py) on its
dot grid. Kare.12 and the old Mac fonts are only a reference for the style.

The grid (Ada.64's): 13 dots to the em, so a dot is one screen dot at 13
points and two at 26. A line is 16 dots, 12 above the baseline and 4 below.

The look (Paul's choice): upright strokes 2 dots thick and level ones 1,
round corners, and feet on i, l and 1. Capitals, figures and tall small
letters are 10 dots, small letters 7, tails 3.

Proportional: each character is a function that draws it from x = 0, y up
from the baseline, in dots, with its own width. The build adds GAP clear
columns after each. Keep upright and level edges on whole dots so they
stay sharp.
"""

import pathops

from shapes import DOT, rect, rrect, poly, line, polyline, curve, join, cut, keep, flip, turn, move

# Heights, in dots.
CAP = 10       # capitals and figures
XH = 7         # small letters
ASC = 10       # tall small letters (b d h k l)
DESC = 3       # below the line (g j p q y)

LINE_ASC = 12  # the line: 12 dots above the baseline, 4 below
LINE_DESC = 4
CELL_W = 7     # the box shown for a missing character
PROPORTIONAL = True
GAP = 1        # clear columns after each character

SW = 2         # upright strokes
R = 3          # corner of capitals and figures
r = 2.5        # corner of small letters

CHARS = {}     # code point -> drawing function
WIDTHS = {}    # code point -> width in dots, without the clear column


def char(code, width):
    def register(fn):
        if code in CHARS:
            raise ValueError(f"U+{code:04X} is drawn twice")
        CHARS[code] = fn
        WIDTHS[code] = width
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


def dot(x=0, y=0):
    """A full stop: 2 dots square, its corners softened."""
    return rrect(x, y, x + 2, y + 2, 0.5)


def bowl(x0=0, w=6, rad=r):
    """The round part of small letters, w dots wide."""
    return ring(x0, 0, x0 + w, XH, rad)


def arch(x0, x1, top=XH):
    """The top of n, h and m: a stem turning over to the right."""
    return keep(ring(x0, -5, x1, top, (0, 0, r, r)), above(0))


def cup(x0, x1, top=XH):
    """The bottom of u: the turn under the left stroke."""
    return keep(ring(x0, 0, x1, 20, (r, r, 0, 0)), below(top))


def tail(x0, x1):
    """The hook under g and y: down from the right stroke, round and up a little."""
    return keep(ring(x0, -DESC, x1, 3, 2), below(-1))


def curl(x, top):
    """The foot of t: the stem turns right along the baseline."""
    return keep(ring(x, 0, x + 9, 5, (r, 0, 0, 0)), box(x, 0, x + 4, top))


def _s(y0, mid, y1, w, rad):
    """S and $: a bowl above mid on the left, one below on the right."""
    top = cut(ring(0, mid - 1, w, y1, rad), box(w - 3, mid, w + 1, y1 - 2.2))
    bot = cut(ring(0, y0, w, mid, rad), box(-1, y0 + 2.2, 3, mid - 1))
    return J(top, bot)


# ---- Space ----------------------------------------------------------------------

@char(0x20, 3)
def space():
    return None


# ---- Capitals -------------------------------------------------------------------

@char(ord("A"), 7)
def A():
    return J(keep(ring(0, -5, 7, CAP, (0, 0, 3.5, 3.5)), above(0)), bar(0, 7, 4))


@char(ord("B"), 7)
def B():
    return J(stem(0, 0, CAP), ring(0, 5, 6, CAP, (0, 2, 2.5, 0)), ring(0, 0, 7, 6, (0, 2.5, 2, 0)))


@char(ord("C"), 7)
def C():
    return cut(ring(0, 0, 7, CAP, R), box(4, 3, 8, 7))


@char(ord("D"), 7)
def D():
    return ring(0, 0, 7, CAP, (0, R, R, 0))


@char(ord("E"), 6)
def E():
    return J(stem(0, 0, CAP), bar(0, 6, 9), bar(0, 5, 5), bar(0, 6, 0))


@char(ord("F"), 6)
def F():
    return J(stem(0, 0, CAP), bar(0, 6, 9), bar(0, 5, 5))


@char(ord("G"), 7)
def G():
    return J(cut(ring(0, 0, 7, CAP, R), box(4, 4, 8, 7)), bar(3, 7, 4))


@char(ord("H"), 7)
def H():
    return J(stem(0, 0, CAP), stem(5, 0, CAP), bar(0, 7, 5))


@char(ord("I"), 2)
def I():
    return stem(0, 0, CAP)


@char(ord("J"), 6)
def J_():
    return J(stem(4, 3, CAP), keep(ring(0, 0, 6, 8, (r, r, 0, 0)), below(3.5)))


def _k(top, mid, w):
    """The arms of K and k."""
    arm = line(2.4, mid - 0.4, w - 1, top, w=1.9)
    leg = line(3.4, mid + 0.6, w - 1, 0, w=2)
    return keep(join(arm, leg), box(0, 0, w, top))


@char(ord("K"), 7)
def K():
    return J(stem(0, 0, CAP), _k(CAP, 4.5, 7))


@char(ord("L"), 6)
def L():
    return J(stem(0, 0, CAP), bar(0, 6, 0))


@char(ord("M"), 9)
def M():
    return J(stem(0, 0, CAP), stem(7, 0, CAP),
             keep(join(line(1.4, CAP, 4.5, 4, w=1.6), line(7.6, CAP, 4.5, 4, w=1.6)), box(0, 0, 9, CAP)))


@char(ord("N"), 8)
def N():
    return J(stem(0, 0, CAP), stem(6, 0, CAP), keep(line(1.3, CAP, 6.7, 0, w=1.7), box(0, 0, 8, CAP)))


@char(ord("O"), 7)
def O():
    return ring(0, 0, 7, CAP, R)


@char(ord("P"), 7)
def P():
    return J(stem(0, 0, CAP), ring(0, 4, 7, CAP, (0, 2.5, R, 0)))


@char(ord("Q"), 7)
def Q():
    return J(ring(0, 0, 7, CAP, R), keep(line(4.2, 3, 6.3, -2, w=1.8), box(0, -2, 7, 3)))


@char(ord("R"), 7)
def R_():
    return J(stem(0, 0, CAP), ring(0, 4, 7, CAP, (0, 2.5, R, 0)),
             keep(line(4.4, 5, 6, 0, w=2), box(0, 0, 7, 5)))


@char(ord("S"), 7)
def S():
    return _s(0, 6, CAP, 7, 2.5)


@char(ord("T"), 6)
def T():
    return J(stem(2, 0, CAP), bar(0, 6, 9))


@char(ord("U"), 7)
def U():
    return cup(0, 7, CAP)


@char(ord("V"), 7)
def V():
    return poly((0, CAP), (2, CAP), (3.5, 2.4), (5, CAP), (7, CAP), (4.5, 0), (2.5, 0))


@char(ord("W"), 9)
def W():
    return J(cup(0, 9, CAP), stem(3.5, 1, 6))


@char(ord("X"), 7)
def X():
    return keep(join(line(1, CAP, 6, 0, w=1.9), line(6, CAP, 1, 0, w=1.9)), box(0, 0, 7, CAP))


@char(ord("Y"), 7)
def Y():
    return J(stem(2.5, 0, 4.5), keep(join(line(1, CAP, 3.5, 4, w=1.9), line(6, CAP, 3.5, 4, w=1.9)),
                                      box(0, 4, 7, CAP)))


@char(ord("Z"), 7)
def Z():
    return J(bar(0, 7, 9), bar(0, 7, 0), keep(line(5.9, 9, 1.1, 1, w=2), box(0, 0, 7, CAP)))


# ---- Small letters --------------------------------------------------------------

@char(ord("a"), 6)
def a():
    hook = cut(keep(ring(0, 0, 6, XH, r), above(4)), box(-1, 3, 2, 5.2))
    return J(hook, stem(4, 0, 5), ring(0, 0, 6, 4, (2, 0, 0, 2)))


@char(ord("b"), 6)
def b():
    return J(stem(0, 0, ASC), ring(0, 0, 6, XH, (0, r, r, 0)))


@char(ord("c"), 6)
def c():
    return cut(bowl(), box(3.5, 2, 7, 5))


@char(ord("d"), 6)
def d():
    return J(ring(0, 0, 6, XH, (r, 0, 0, r)), stem(4, 0, ASC))


@char(ord("e"), 6)
def e():
    return J(cut(bowl(), box(2, 1, 7, 3)), bar(0, 6, 3))


@char(0xE9, 6)
def eacute():
    return J(e(), keep(line(2.6, 8, 4.0, 10.5, w=1.6), box(0, 8, 6, 10)))


@char(ord("f"), 4)
def f():
    return J(keep(ring(0, -5, 9, ASC, (0, 0, 0, r)), box(0, 0, 4, ASC)), bar(0, 4, 6))


@char(ord("g"), 6)
def g():
    return J(ring(0, 0, 6, XH, (r, 0, 0, r)), stem(4, -1.5, XH), tail(0, 6))


@char(ord("h"), 6)
def h():
    return J(stem(0, 0, ASC), arch(0, 6))


@char(ord("i"), 4)
def i():
    return J(stem(1, 0, XH), bar(0, 3, 6), bar(0, 4, 0), dot(1, 8))


@char(ord("j"), 4)
def j():
    return J(stem(2, -1.5, XH), keep(ring(-2, -DESC, 4, 3, 2), box(0, -DESC, 4, -1)), dot(2, 8))


@char(ord("k"), 6)
def k():
    return J(stem(0, 0, ASC), _k(XH, 3, 6))


@char(ord("l"), 4)
def l():
    return J(stem(1, 0, ASC), bar(0, 3, 9), bar(0, 4, 0))


@char(ord("m"), 10)
def m():
    return J(stem(0, 0, XH), arch(0, 6), arch(4, 10))


@char(ord("n"), 6)
def n():
    return J(stem(0, 0, XH), arch(0, 6))


@char(ord("o"), 6)
def o():
    return bowl()


@char(ord("p"), 6)
def p():
    return J(stem(0, -DESC, XH), ring(0, 0, 6, XH, (0, r, r, 0)))


@char(ord("q"), 6)
def q():
    return J(ring(0, 0, 6, XH, (r, 0, 0, r)), stem(4, -DESC, XH))


@char(ord("r"), 5)
def r_():
    return J(stem(0, 0, XH), keep(ring(0, -3, 8, XH, (0, 0, r, r)), box(0, 4, 5, XH)))


@char(ord("s"), 6)
def s():
    return _s(0, 4, XH, 6, 2)


@char(ord("t"), 4)
def t():
    return J(curl(0, 5), stem(0, 4, 9), bar(0, 4, 6))


@char(ord("u"), 6)
def u():
    return J(cup(0, 6), stem(4, 0, XH))


@char(ord("v"), 6)
def v():
    return poly((0, XH), (2, XH), (3, 2), (4, XH), (6, XH), (4, 0), (2, 0))


@char(ord("w"), 10)
def w():
    return J(cup(0, 6), cup(4, 10))


@char(ord("x"), 6)
def x():
    return keep(join(line(1, XH, 5, 0, w=1.9), line(5, XH, 1, 0, w=1.9)), box(0, 0, 6, XH))


@char(ord("y"), 6)
def y():
    return J(cup(0, 6), stem(4, -1.5, XH), tail(0, 6))


@char(ord("z"), 6)
def z():
    return J(bar(0, 6, 6), bar(0, 6, 0), keep(line(4.9, 6, 1.1, 1, w=2), box(0, 0, 6, XH)))


# ---- Figures: all 6 wide, so columns of numbers line up --------------------------

@char(ord("0"), 6)
def zero():
    return ring(0, 0, 6, CAP, R)


@char(ord("1"), 6)
def one():
    return J(stem(2, 0, CAP), keep(line(0.4, 7.2, 2.6, CAP, w=1.6), box(0, 0, 4, CAP)), bar(0, 6, 0))


def _top_hook():
    """The top of 2 and ?: an arch whose left side stops short."""
    return cut(keep(ring(0, 3, 6, CAP, R), above(5.5)), box(-1, 3, 2, 7.2))


@char(ord("2"), 6)
def two():
    return J(cut(_top_hook(), below(6)), keep(line(1, 1, 4.8, 6.4, w=2), box(0, 0, 6, CAP)), bar(0, 6, 0))


@char(ord("3"), 6)
def three():
    return J(cut(ring(0, 0, 6, 6, 2.5), box(-1, 1, 2.5, 5)),
             cut(ring(0.5, 5, 6, CAP, 2.5), box(-1, 6, 2.5, 9)))


@char(ord("4"), 6)
def four():
    return J(stem(3, 0, CAP), keep(line(3.9, 9.6, 0.8, 3.5, w=1.8), box(0, 3, 6, CAP)), bar(0, 6, 3))


@char(ord("5"), 6)
def five():
    return J(bar(0, 6, 9), stem(0, 5, CAP), cut(ring(0, 0, 6, 6, (2.5, 2.5, 2.5, 0)), box(-1, 1.5, 2, 5)))


def _six():
    return J(ring(0, 0, 6, 6, 2.5), cut(keep(ring(0, 0, 6, CAP, R), above(3)), box(3.5, 3, 7, 7.8)))


@char(ord("6"), 6)
def six():
    return _six()


@char(ord("7"), 6)
def seven():
    return J(bar(0, 6, 9), keep(line(5.1, 9, 2.2, 0, w=2), box(0, 0, 6, CAP)))


@char(ord("8"), 6)
def eight():
    return J(ring(0.5, 5, 5.5, CAP, 2.2), ring(0, 0, 6, 6, 2.5))


@char(ord("9"), 6)
def nine():
    return turn(_six(), 6, CAP)


# ---- Punctuation and symbols ------------------------------------------------------

@char(ord("!"), 2)
def exclam():
    return J(stem(0, 3, CAP), dot())


@char(ord('"'), 5)
def quotedbl():
    return J(stem(0, 7, CAP), stem(3, 7, CAP))


@char(ord("#"), 8)
def numbersign():
    return J(stem(1, 0, 9), stem(5, 0, 9), bar(0, 8, 2), bar(0, 8, 6))


@char(ord("$"), 6)
def dollar():
    return J(_s(1, 5, 9, 6, 2), rect(2, 9, 4, 10.5), rect(2, -0.5, 4, 1))


@char(ord("%"), 8)
def percent():
    return J(thin(0, 6, 3, 9, 1.4), thin(5, 0, 8, 3, 1.4), keep(line(7, 9, 1, 0, w=1.6), box(0, 0, 8, 9)))


@char(ord("&"), 8)
def ampersand():
    top = ring(1, 6, 6, CAP, 2)
    bot = cut(ring(0, 0, 6, 7, 2.5), box(2, 1, 8, 8), box(4.5, -1, 8, 1))
    leg = keep(line(2.6, 6.5, 7.2, 0, w=2), box(0, 0, 8, CAP))
    return J(top, bot, leg, stem(5, 3, 5))


@char(ord("'"), 2)
def quotesingle():
    return stem(0, 7, CAP)


def _paren():
    return keep(curve((4, 11.5), (1.8, 10), (1, 8), (1, 4.5), (1, 1), (1.8, -1), (4, -2.5), w=2), box(0, -2, 4, 11))


@char(ord("("), 4)
def parenleft():
    return _paren()


@char(ord(")"), 4)
def parenright():
    return flip(_paren(), 4)


@char(ord("*"), 6)
def asterisk():
    return J(bar(0, 6, 6), line(1.1, 3.5, 4.9, 9.5, w=1.6), line(4.9, 3.5, 1.1, 9.5, w=1.6))


@char(ord("+"), 6)
def plus():
    return J(stem(2, 1, 8), bar(0, 6, 4))


def _comma():
    return poly((0, 2), (2, 2), (2, 0.2), (0.6, -2), (-0.6, -2), (0.2, 0))


@char(ord(","), 2)
def comma():
    return _comma()


@char(ord("-"), 5)
def hyphen():
    return bar(0, 5, 4)


@char(ord("."), 2)
def period():
    return dot()


@char(ord("/"), 6)
def slash():
    return keep(line(1, -1, 5, CAP, w=1.8), box(0, -1, 6, CAP))


@char(ord(":"), 2)
def colon():
    return J(dot(), dot(0, 5))


@char(ord(";"), 2)
def semicolon():
    return J(_comma(), dot(0, 5))


def _less():
    return keep(polyline((5, 8.2), (0.9, 4.5), (5, 0.8), w=1.8), box(0, 0, 5, 9))


@char(ord("<"), 5)
def less():
    return _less()


@char(ord("="), 6)
def equal():
    return J(bar(0, 6, 3), bar(0, 6, 6))


@char(ord(">"), 5)
def greater():
    return flip(_less(), 5)


@char(ord("?"), 6)
def question():
    return J(cut(_top_hook(), below(6)), keep(ring(2, 0, 9, 6, (0, 0, 0, 2)), box(2, 3, 5, 6.5)), dot(2, 0))


@char(ord("@"), 9)
def at():
    outer = cut(ring(0, -1, 9, CAP, R), box(5, -2, 10, 2.5))
    inner = J(thin(3, 2.5, 7, 7, 1.2), stem(5.5, 1.5, 7))
    return J(outer, keep(inner, box(0, 1.5, 9, 7)), keep(ring(4, 1.5, 9, 6, (0, 2, 0, 0)), box(5.5, 1.5, 9, 4)))


@char(ord("["), 3)
def bracketleft():
    return J(stem(0, -1, 11), bar(0, 3, 10), bar(0, 3, -1))


@char(ord("\\"), 6)
def backslash():
    return flip(slash(), 6)


@char(ord("]"), 3)
def bracketright():
    return flip(bracketleft(), 3)


@char(ord("^"), 6)
def asciicircum():
    return keep(polyline((0.4, 6), (3, 9.3), (5.6, 6), w=1.8), box(0, 6, 6, CAP))


@char(ord("_"), 6)
def underscore():
    return bar(0, 6, -2)


@char(ord("`"), 3)
def grave():
    return keep(line(2.2, 8, 0.6, 10.5, w=1.6), box(0, 8, 3, 10))


def _brace():
    top = keep(ring(1, 5, 8, 11, (0, 0, 0, 2)), box(1, 6, 5, 11))
    bot = keep(ring(1, -1, 8, 5, (2, 0, 0, 0)), box(1, -1, 5, 4))
    return J(top, bot, rect(0, 4, 3, 6))


@char(ord("{"), 5)
def braceleft():
    return _brace()


@char(ord("|"), 2)
def bar_():
    return stem(0, -1, 11)


@char(ord("}"), 5)
def braceright():
    return flip(_brace(), 5)


@char(ord("~"), 7)
def asciitilde():
    return curve((0.6, 4.2), (1.2, 6.6), (2.8, 6.6), (3.5, 5.4), (4.2, 4.2), (5.8, 4.2), (6.4, 6.6), w=1.8)


# ---- Extras: what menus and titles show ----------------------------------------

@char(0xB7, 2)
def periodcentered():
    return dot(0, 3.5)


@char(0x2026, 8)
def ellipsis():
    return J(dot(0), dot(3), dot(6))


@char(0x2022, 4)
def bullet():
    return rrect(0, 2.5, 4, 6.5, 2)


@char(0x2713, 9)
def checkmark():
    return keep(polyline((0.6, 4.6), (3.2, 1.6), (8.4, 8.2), w=2), box(0, 0.5, 9, 8))


def _arrow_left():
    return J(rect(1.5, 3, 9, 5), keep(polyline((4.3, 7.6), (1, 4), (4.3, 0.4), w=2), box(0, 0.5, 9, 7.5)))


@char(0x2190, 9)
def arrowleft():
    return _arrow_left()


@char(0x2192, 9)
def arrowright():
    return flip(_arrow_left(), 9)


def _arrow_up():
    """The left arrow, turned to point up: 8 dots wide, its stem on whole dots."""
    return pathops.simplify(_arrow_left().transform(0, -1, 1, 0, 0, 10 * DOT), clockwise=True)


@char(0x2191, 8)
def arrowup():
    return _arrow_up()


@char(0x2193, 8)
def arrowdown():
    return turn(_arrow_up(), 8, 10)


@char(0x21B5, 9)
def carriagereturn():
    return J(stem(7, 3, 9), _arrow_left())


@char(0x25B8, 5)
def triangleright():
    return poly((0, 0.5), (0, 7.5), (4.5, 4))


@char(0x2318, 9)
def command():
    loops = J(thin(0, 0, 4, 4, 1.6), thin(5, 0, 9, 4, 1.6), thin(0, 5, 4, 9, 1.6), thin(5, 5, 9, 9, 1.6))
    square = J(rect(3, 3, 4, 6), rect(5, 3, 6, 6), rect(3, 3, 6, 4), rect(3, 5, 6, 6))
    return J(loops, square)


# ---- The terminal cursor ----------------------------------------------------------
# GS/OS 64's cursor (U+F814, the same in each of our fonts): a checker of 5
# by 5 square blocks, top left filled, each 1.5 dots (sharp at 26 points, a
# little soft at 13). It is 7.5 dots square from the left edge and 1.5 dots
# above the baseline: centred on ] (-1 to 11) to the nearest half dot.

@char(0xF814, 7.5)
def cursor():
    s = 1.5
    return join(*(rect(x * s, 1.5 + (4 - y) * s, (x + 1) * s, 1.5 + (5 - y) * s)
                  for y in range(5) for x in range(5) if (x + y) % 2 == 0))
