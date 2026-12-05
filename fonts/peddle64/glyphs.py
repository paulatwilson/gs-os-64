"""Peddle.64 characters.

Our own smooth font in the style of the Commodore PET's text screen, after
Chuck Peddle, who designed the PET: the smooth sibling of Peddle.8. Drawn
by us; the PET's font is only a reference for the style.

The cell is Estridge.64's: 8 dots across, 16 down (12 above the baseline,
4 below), 13 dots to the em, so a dot is one screen dot at 13 points and
two at 26. Capitals and figures are 10 dots tall, small letters 7, tall
small letters 10, tails 3.

The look (Paul's "pill"):
- Strokes 1 dot thick with round ends.
- Curves fully round: each bend is as round as its two sides allow (up to
  half of each side), and oval where the sides differ.
- Corners where strokes meet inside a letter stay sharp (E, P, R, N).
- Round full stops and dots.
- Letters sit in columns 1 to 6 (centre lines at 1.5 and 6.5). Letters
  with a middle stroke are one dot wider on the left (0.5 to 6.5), as in
  Peddle.8.

Each letter is drawn along its centre lines with `pen`, which rounds the
bends and strokes the line 1 dot thick. The centre lines sit on half dots,
so the edges of upright and level strokes land on whole dots and stay
sharp.

The graphics fill the cell so they join the next one. Lines are 1 dot.
Level lines are on rows 0, 2, 4, 6, 8, 10, 12 and 15 from the top of the
cell, upright ones on columns 0 to 7; the box lines are on row 8 and
column 4, so with the eighth-block lines there's a line at every row of
Peddle.8 and every column.

x runs from 0 at the left, y up from the baseline, in dots.
"""

import math

import pathops

from shapes import DOT, KAPPA, rect, rrect, poly, join, cut, keep

# Heights, in dots.
CAP = 10       # capitals and figures
XH = 7         # small letters
ASC = 10       # tall small letters
DESC = 3       # below the line

# The cell: 8 dots wide, 12 above the baseline and 4 below.
CELL_W = 8
LINE_ASC = 12
LINE_DESC = 4
TOP, BOT = LINE_ASC, -LINE_DESC

# Centre lines.
L, RT = 1.5, 6.5         # left and right of most letters
L7 = 0.5                 # left of the wide ones; their middle is 3.5
T, B = CAP - 0.5, 0.5    # top and bottom of capitals
MID = 5.5                # middle bars of capitals
XT = XH - 0.5            # top of small letters
DB = -DESC + 0.5         # bottom of tails

RMAX = 4.5               # the roundest a bend can be (half of a capital's side)

CHARS = {}               # code point -> drawing function


def char(*codes):
    def register(fn):
        for c in codes:
            if c in CHARS:
                raise ValueError(f"U+{c:04X} is drawn twice")
            CHARS[c] = fn
        return fn
    return register


# ---- Drawing words -----------------------------------------------------------------

def pen(*pts, closed=False, round_ends=True, miter=1.5, w=1):
    """A stroke along a centre line, w dots thick.

    Each point is (x, y) or (x, y, bend). A bend left out is fully round:
    as round as the two sides allow, up to half of each side. A bend of 0
    is a sharp corner; a number is the most it may round; a pair is
    exactly how far the curve reaches back along each side.
    The ends are round, or flat with round_ends=False.
    """
    P = [(p[0], p[1], p[2] if len(p) > 2 else None) for p in pts]
    n = len(P)
    path = pathops.Path()
    last = [None]

    def to(x, y):
        if last[0] and abs(last[0][0] - x) < 1e-6 and abs(last[0][1] - y) < 1e-6:
            return                  # no zero-length lines: they square off a bend
        (path.lineTo if last[0] else path.moveTo)(x * DOT, y * DOT)
        last[0] = (x, y)

    for i, (x, y, bend) in enumerate(P):
        end = not closed and (i == 0 or i == n - 1)
        if end or bend == 0:
            to(x, y)
            continue
        (ax, ay, _), (bx, by, _) = P[i - 1], P[(i + 1) % n]
        la, lb = math.hypot(x - ax, y - ay), math.hypot(bx - x, by - y)
        if isinstance(bend, tuple):
            ta, tb = bend
        else:
            most = RMAX if bend is None else bend
            ta, tb = min(most, la / 2), min(most, lb / 2)
        ux, uy, vx, vy = (x - ax) / la, (y - ay) / la, (bx - x) / lb, (by - y) / lb
        p0, p1 = (x - ux * ta, y - uy * ta), (x + vx * tb, y + vy * tb)
        to(*p0)
        path.cubicTo((p0[0] + ux * ta * KAPPA) * DOT, (p0[1] + uy * ta * KAPPA) * DOT,
                     (p1[0] - vx * tb * KAPPA) * DOT, (p1[1] - vy * tb * KAPPA) * DOT,
                     p1[0] * DOT, p1[1] * DOT)
        last[0] = p1
    if closed:
        path.close()
    cap = pathops.LineCap.ROUND_CAP if round_ends else pathops.LineCap.BUTT_CAP
    path.stroke(w * DOT, cap, pathops.LineJoin.MITER_JOIN, miter)
    path.convertConicsToQuads()
    return path


def bez(*pts):
    """A smooth stroke through cubic control points (a start, then groups
    of three), 1 dot thick with round ends."""
    path = pathops.Path()
    path.moveTo(pts[0][0] * DOT, pts[0][1] * DOT)
    for i in range(1, len(pts), 3):
        (ax, ay), (bx, by), (cx, cy) = pts[i:i + 3]
        path.cubicTo(ax * DOT, ay * DOT, bx * DOT, by * DOT, cx * DOT, cy * DOT)
    path.stroke(DOT, pathops.LineCap.ROUND_CAP, pathops.LineJoin.ROUND_JOIN, 4)
    path.convertConicsToQuads()
    return path


def J(*paths):
    return join(*[p for p in paths if p is not None])


def dot(cx, cy, rad=1.0):
    """A round dot."""
    return rrect(cx - rad, cy - rad, cx + rad, cy + rad, rad)


def ring(x0, y0, x1, y1):
    """A closed, fully round loop through the four corners (centre lines)."""
    return pen((x0, y1), (x1, y1), (x1, y0), (x0, y0), closed=True)


def within(path, x0=0, y0=BOT, x1=CELL_W, y1=TOP):
    """Trim a shape to a box: the cell, unless given."""
    return keep(path, rect(x0, y0, x1, y1))


def cell():
    return rect(0, BOT, CELL_W, TOP)


# ---- Space -----------------------------------------------------------------------------

@char(0x20, 0xA0)
def space():
    return None


# ---- Punctuation ------------------------------------------------------------------------

@char(ord("!"))
def exclam():
    return J(pen((3.5, T), (3.5, 3.5)), dot(3.5, 1))


@char(ord('"'))
def quote():
    return J(pen((2.5, T), (2.5, 7.5)), pen((5.5, T), (5.5, 7.5)))


@char(ord("#"))
def hash_():
    return J(pen((2.5, T), (2.5, B)), pen((5.5, T), (5.5, B)), pen((L, 6.5), (RT, 6.5)), pen((L, 3.5), (RT, 3.5)))


@char(ord("$"))
def dollar():
    s = pen((RT, 8.5), (L7, 8.5), (L7, MID), (RT, MID), (RT, 1.5), (L7, 1.5))
    return J(s, pen((3.5, T), (3.5, B)))


@char(ord("%"))
def percent():
    return within(J(pen((L7, B), (RT, T)), dot(1.5, 8.5), dot(5.5, 1.5)))


@char(ord("&"))
def amp():
    return J(pen((RT, B), (L, 6), (L, T), (4.5, T), (4.5, 6.5, 0), (L, 3.5), (L, B), (4.5, B), (RT, 3)))


@char(ord("'"))
def apos():
    return pen((3.5, T), (3.5, 7.5))


@char(ord("("))
def lparen():
    return pen((5.5, T), (2.5, T, (3, 4.5)), (2.5, B, (4.5, 3)), (5.5, B))


@char(ord(")"))
def rparen():
    return pen((2.5, T), (5.5, T, (3, 4.5)), (5.5, B, (4.5, 3)), (2.5, B))


@char(ord("*"))
def star():
    return J(pen((L7, MID), (RT, MID)), pen((1.5, 8.5), (5.5, 2.5)), pen((5.5, 8.5), (1.5, 2.5)))


@char(ord("+"))
def plus():
    return J(pen((L7, MID), (RT, MID)), pen((3.5, 8.5), (3.5, 2.5)))


@char(ord(","))
def comma():
    return J(dot(4, 1), pen((4.5, 1), (3, -2)))


@char(ord("-"))
def minus():
    return pen((L, MID), (RT, MID))


@char(ord("."))
def period():
    return dot(4, 1)


@char(ord("/"))
def slash():
    return pen((L, B), (RT, T))


@char(ord(":"))
def colon():
    return J(dot(4, 1), dot(4, 6))


@char(ord(";"))
def semicolon():
    return J(dot(4, 6), comma())


@char(ord("<"))
def less():
    return pen((5.5, 9.5), (1.5, MID, 0), (5.5, 1.5))


@char(ord("="))
def equals():
    return J(pen((L, 7.5), (RT, 7.5)), pen((L, 3.5), (RT, 3.5)))


@char(ord(">"))
def greater():
    return pen((1.5, 9.5), (5.5, MID, 0), (1.5, 1.5))


@char(ord("?"))
def question():
    return J(pen((L, 7.5), (L, T), (RT, T), (RT, 6.5), (3.5, 5), (3.5, 3.5)), dot(3.5, 1))


@char(ord("@"))
def at():
    return pen((RT, B), (L, B), (L, T), (RT, T), (RT, 3.5, 0), (3.5, 3.5), (3.5, 6.5), (RT, 6.5))


@char(ord("["))
def lbracket():
    return pen((5.5, T), (2.5, T, 0), (2.5, B, 0), (5.5, B))


@char(ord("\\"))
def backslash():
    return pen((L, T), (RT, B))


@char(ord("]"))
def rbracket():
    return pen((2.5, T), (5.5, T, 0), (5.5, B, 0), (2.5, B))


@char(ord("^"))
def caret():
    return pen((L7, 6.5), (3.5, T, 1), (RT, 6.5))


@char(ord("_"))
def underscore():
    return rect(0, BOT, CELL_W, BOT + 1)        # joins the next cell


@char(ord("`"))
def grave():
    return pen((2.5, T), (4, 7.5))


@char(ord("{"))
def lbrace():
    return J(pen((5.5, T), (3.5, T), (3.5, MID), (L, MID)), pen((L, MID), (3.5, MID), (3.5, B), (5.5, B)))


@char(ord("|"))
def bar_():
    return rect(3, BOT, 4, TOP)                 # joins the next cell


@char(ord("}"))
def rbrace():
    return J(pen((L, T), (3.5, T), (3.5, MID), (5.5, MID)), pen((5.5, MID), (3.5, MID), (3.5, B), (L, B)))


@char(ord("~"))
def tilde():
    return bez((L7, 7), (L7, 9.5), (3.5, 9.5), (3.5, 8.25), (3.5, 7), (RT, 7), (RT, 9.5))


# ---- Figures -----------------------------------------------------------------------------

@char(ord("0"))
def zero():
    return J(ring(L, B, RT, T), pen((5, 7.5), (3, 2.5)))


@char(ord("1"))
def one():
    return J(pen((L, 7.5), (3.5, T, 0), (3.5, B)), pen((L, B), (5.5, B)))


@char(ord("2"))
def two():
    return pen((L, 7.5), (L, T), (RT, T), (RT, 6.5), (L, 2, 0), (L, B, 0), (RT, B))


@char(ord("3"))
def three():
    return J(pen((L, 7.5), (L, T), (RT, T), (RT, MID), (3.5, MID)),
             pen((3.5, MID), (RT, MID), (RT, B), (L, B), (L, 2.5)))


@char(ord("4"))
def four():
    return J(within(pen((5.5, B), (5.5, T, 0), (L, 3.5, 0), (RT, 3.5), miter=4), y1=CAP))


@char(ord("5"))
def five():
    return pen((RT, T), (L, T, 0), (L, MID, 0), (RT, MID), (RT, B), (L, B), (L, 2.5))


@char(ord("6"))
def six():
    return pen((RT, 8), (RT, T, (1.5, 2.5)), (L, T), (L, B), (RT, B), (RT, MID), (L, MID))


@char(ord("7"))
def seven():
    return pen((L, T), (RT, T, 0), (RT, 8), (3.5, 3.5), (3.5, B))


@char(ord("8"))
def eight():
    return J(ring(L, MID, RT, T), ring(L, B, RT, MID))


@char(ord("9"))
def nine():
    return pen((L, 2), (L, B, (1.5, 2.5)), (RT, B), (RT, T), (L, T), (L, MID), (RT, MID))


# ---- Capitals ------------------------------------------------------------------------------

@char(ord("A"))
def A():
    return J(pen((L, B), (L, T), (RT, T), (RT, B)), pen((L, 4.5), (RT, 4.5)))


@char(ord("B"))
def B_():
    return pen((L, MID), (5.5, MID), (5.5, T), (L, T, 0), (L, B, 0), (RT, B), (RT, MID), (L, MID))


@char(ord("C"))
def C():
    return pen((RT, 7.5), (RT, T, (2, 2.5)), (L, T), (L, B), (RT, B, (2.5, 2)), (RT, 2.5))


@char(ord("D"))
def D():
    return pen((L, T, 0), (RT, T), (RT, B), (L, B, 0), closed=True)


@char(ord("E"))
def E():
    return J(pen((RT, T), (L, T, 0), (L, B, 0), (RT, B)), pen((L, MID), (5.5, MID)))


@char(ord("F"))
def F():
    return J(pen((RT, T), (L, T, 0), (L, B)), pen((L, MID), (5.5, MID)))


@char(ord("G"))
def G():
    return pen((RT, 7.5), (RT, T, (2, 2.5)), (L, T), (L, B), (RT, B), (RT, 4.5, 0), (4.5, 4.5))


@char(ord("H"))
def H():
    return J(pen((L, B), (L, T)), pen((RT, B), (RT, T)), pen((L, MID), (RT, MID)))


@char(ord("I"))
def I():
    return J(pen((L, T), (5.5, T)), pen((3.5, T), (3.5, B)), pen((L, B), (5.5, B)))


@char(ord("J"))
def J_():
    return J(pen((L, 3), (L, B, (2, 2)), (5.5, B, (2, 2)), (5.5, T)), pen((3.5, T), (RT, T)))


@char(ord("K"))
def K():
    return J(pen((L, B), (L, T)), pen((RT, T), (L, 4)), pen((3.5, 6), (RT, B)))


@char(ord("L"))
def L_():
    return pen((L, T), (L, B, 0), (RT, B))


@char(ord("M"))
def M():
    return within(pen((L7, B), (L7, T, 0), (3.5, 4.5, 0), (RT, T, 0), (RT, B), miter=6), y1=CAP)


@char(ord("N"))
def N():
    return within(pen((L, B), (L, T, 0), (RT, B, 0), (RT, T), miter=6), y0=0, y1=CAP)


@char(ord("O"))
def O():
    return ring(L, B, RT, T)


@char(ord("P"))
def P():
    return pen((L, B), (L, T, 0), (RT, T), (RT, MID), (L, MID))


@char(ord("Q"))
def Q():
    return J(ring(L, B, RT, T), pen((4, 3), (RT, B)))


@char(ord("R"))
def R():
    return J(P(), pen((3.5, MID), (RT, B)))


@char(ord("S"))
def S():
    return pen((RT, 7.5), (RT, T, (2, 2.5)), (L, T), (L, MID), (RT, MID), (RT, B), (L, B, (2.5, 2)), (L, 2.5))


@char(ord("T"))
def T_():
    return J(pen((L7, T), (RT, T)), pen((3.5, T), (3.5, B)))


@char(ord("U"))
def U():
    return pen((L, T), (L, B), (RT, B), (RT, T))


@char(ord("V"))
def V():
    return pen((L7, T), (L7, 6), (3.5, B, 1), (RT, 6), (RT, T))


@char(ord("W"))
def W():
    return within(pen((L7, T), (L7, B, 0), (3.5, 5, 0), (RT, B, 0), (RT, T), miter=6), y0=0)


@char(ord("X"))
def X():
    return within(J(pen((L7, T), (RT, B)), pen((RT, T), (L7, B))))


@char(ord("Y"))
def Y():
    return J(pen((L7, T), (L7, 8), (3.5, 5), (RT, 8), (RT, T)), pen((3.5, 5.5), (3.5, B)))


@char(ord("Z"))
def Z():
    return within(pen((L, T), (RT, T, 0), (L, B, 0), (RT, B), miter=6), y0=0, y1=CAP)


# ---- Small letters ----------------------------------------------------------------------------

@char(ord("a"))
def a():
    return J(pen((L, XT), (RT, XT), (RT, B)), pen((RT, 3.5), (L, 3.5), (L, B), (RT, B)))


@char(ord("b"))
def b():
    return pen((L, T), (L, B, 0), (RT, B), (RT, XT), (L, XT))


@char(ord("c"))
def c():
    return pen((RT, XT), (L, XT), (L, B), (RT, B))


@char(ord("d"))
def d():
    return pen((RT, T), (RT, B, 0), (L, B), (L, XT), (RT, XT))


@char(ord("e"))
def e():
    return pen((L, 3.5), (RT, 3.5, 0), (RT, XT), (L, XT), (L, B), (RT, B))


@char(ord("f"))
def f():
    return J(pen((3.5, B), (3.5, T, (2.5, 2.5)), (RT, T)), pen((L, XT), (5.5, XT)))


@char(ord("g"))
def g():
    return J(pen((RT, XT, 0), (L, XT), (L, 1.5), (RT, 1.5, 0)), pen((RT, XT), (RT, DB, (2.5, 2.5)), (L, DB)))


@char(ord("h"))
def h():
    return J(pen((L, T), (L, B)), pen((L, XT), (RT, XT), (RT, B)))


@char(ord("i"))
def i():
    return J(pen((2.5, XT), (3.5, XT, 0), (3.5, B)), pen((L, B), (5.5, B)), dot(3.5, 9))


@char(ord("j"))
def j():
    return J(pen((2.5, XT), (4.5, XT, 0), (4.5, DB, (2, 1.5)), (L, DB), (L, -1.5)), dot(4.5, 9))


@char(ord("k"))
def k():
    return J(pen((L, T), (L, B)), pen((5.5, XT), (L, 2.5)), pen((3, 4), (5.5, B)))


@char(ord("l"))
def l():
    return J(pen((2.5, T), (3.5, T, 0), (3.5, B)), pen((L, B), (5.5, B)))


@char(ord("m"))
def m():
    return J(pen((L7, B), (L7, XT, 0), (3.5, XT), (3.5, B)), pen((3.5, XT), (RT, XT), (RT, B)))


@char(ord("n"))
def n():
    return pen((L, B), (L, XT, 0), (RT, XT), (RT, B))


@char(ord("o"))
def o():
    return ring(L, B, RT, XT)


@char(ord("p"))
def p():
    return pen((L, DB), (L, XT, 0), (RT, XT), (RT, 1.5), (L, 1.5))


@char(ord("q"))
def q():
    return pen((RT, DB), (RT, XT, 0), (L, XT), (L, 1.5), (RT, 1.5))


@char(ord("r"))
def r():
    return pen((L, B), (L, XT, 0), (RT, XT, (2.5, 1)), (RT, 5.5))


@char(ord("s"))
def s():
    return pen((RT, XT), (L, XT), (L, 3.5), (RT, 3.5), (RT, B), (L, B))


@char(ord("t"))
def t():
    return J(pen((3.5, 8.5), (3.5, B, (2, 2)), (RT, B)), pen((L, XT), (5.5, XT)))


@char(ord("u"))
def u():
    return pen((L, XT), (L, B), (RT, B, 0), (RT, XT))


@char(ord("v"))
def v():
    return pen((L7, XT), (L7, 4), (3.5, B, 1), (RT, 4), (RT, XT))


@char(ord("w"))
def w():
    return J(pen((L7, XT), (L7, B), (3.5, B), (3.5, 4)), pen((3.5, 4), (3.5, B), (RT, B), (RT, XT)))


@char(ord("x"))
def x():
    return J(pen((L, XT), (RT, B)), pen((RT, XT), (L, B)))


@char(ord("y"))
def y():
    return J(pen((L, XT), (L, 1.5), (RT, 1.5, 0)), pen((RT, XT), (RT, DB, (2.5, 2.5)), (L, DB)))


@char(ord("z"))
def z():
    return within(pen((L, XT), (RT, XT, 0), (L, B, 0), (RT, B), miter=6), y0=0, y1=XH)


# ---- The PET's own characters ------------------------------------------------------------------
# PETSCII has a pound sign, an up arrow and a left arrow where ASCII has
# \ ^ and _. We keep ASCII's and add these at their own code points.

@char(0xA3)
def pound():
    return J(pen((RT, 8), (RT, T, (1.5, 2)), (3, T, (2, 2)), (3, B)), pen((L, B), (RT, B)), pen((L, MID), (4.5, MID)))


@char(0x2191)
def up():
    return J(pen((3.5, T), (3.5, B)), pen((L7, 6.5), (3.5, T, 1), (RT, 6.5)))


@char(0x2190)
def left():
    return within(J(pen((L7, MID), (RT, MID)), pen((3.5, 8.5), (L7, MID, 1), (3.5, 2.5))))


@char(0x3C0)
def pi():
    return J(pen((L, XT), (RT, XT)), pen((2.5, XT), (2.5, B)), pen((5.5, XT), (5.5, B, (1, 1)), (RT, B)))


# ---- The terminal cursor -------------------------------------------------------------------------
# GS/OS 64's cursor (U+F814, as in our other fonts): a checker of 5 by 5
# square blocks, each 1.5 dots (3 pixels at 26 points, sharp there; a
# little soft at 13). It is 7.5 dots square from the left edge and 1.5
# dots above the baseline: centred on ] (0 to 10) to the nearest half dot.

@char(0xF814)
def cursor():
    s = 1.5
    return join(*(rect(x * s, 1.5 + (4 - y) * s, (x + 1) * s, 1.5 + (5 - y) * s)
                  for y in range(5) for x in range(5) if (x + y) % 2 == 0))


# ---- PETSCII graphics ------------------------------------------------------------------------------
# At their Unicode code points, mostly Symbols for Legacy Computing.
# Rows count from 0 at the top of the cell, columns from 0 at the left.

ROWS = [0, 2, 4, 6, 8, 10, 12, 15]       # the eight level lines, top to bottom
BOX_ROW, BOX_COL = 8, 4                  # the box lines: ─ is ROWS[4], │ column 4
HY = TOP - BOX_ROW - 0.5                 # their centre lines
HX = BOX_COL + 0.5


def hline(row):
    return rect(0, TOP - row - 1, CELL_W, TOP - row)


def vline(col):
    return rect(col, BOT, col + 1, TOP)


def graphic(codes, fn):
    char(*codes)(fn)


# Lines at each row and column: the eighth-block lines, with the box lines.
graphic([0x2594], lambda: hline(ROWS[0]))                               # ▔ upper one eighth
for _n in range(2, 8):                                                  # 🭶 to 🭻
    graphic([0x1FB76 + _n - 2] + ([0x2500] if _n == 5 else []), lambda n=_n: hline(ROWS[n - 1]))
graphic([0x2581], lambda: hline(ROWS[7]))                               # ▁ lower one eighth
graphic([0x258F], lambda: vline(0))                                     # ▏ left one eighth
for _n in range(2, 8):                                                  # 🭰 to 🭵
    graphic([0x1FB70 + _n - 2] + ([0x2502] if _n == 5 else []), lambda n=_n: vline(n - 1))
graphic([0x2595], lambda: vline(7))                                     # ▕ right one eighth


def box(left, right, up, down):
    """Box lines from the middle to the sides asked for."""
    parts = []
    if left or right:
        parts.append(rect(0 if left else BOX_COL, TOP - BOX_ROW - 1, CELL_W if right else BOX_COL + 1, TOP - BOX_ROW))
    if up or down:
        parts.append(rect(BOX_COL, BOT if down else TOP - BOX_ROW - 1, BOX_COL + 1, TOP if up else TOP - BOX_ROW))
    return join(*parts)


for _code, _sides in {0x253C: (1, 1, 1, 1), 0x251C: (0, 1, 1, 1), 0x2524: (1, 0, 1, 1),   # ┼ ├ ┤
                      0x252C: (1, 1, 0, 1), 0x2534: (1, 1, 1, 0),                        # ┬ ┴
                      0x250C: (0, 1, 0, 1), 0x2510: (1, 0, 0, 1),                        # ┌ ┐
                      0x2514: (0, 1, 1, 0), 0x2518: (1, 0, 1, 0)}.items():               # └ ┘
    graphic([_code], lambda s=_sides: box(*s))


def round_corner(sx, sy):
    """A round box corner: the level line comes in from the left (sx -1) or
    right (sx 1), the upright one from below (sy -1) or above (sy 1). Flat
    where they meet the cell's edges, so they join the next cell."""
    rad = 3
    line_ = pen((HX + sx * 10, HY), (HX, HY, (rad, rad)), (HX, HY + sy * 20), round_ends=False)
    return within(line_)


graphic([0x256D], lambda: round_corner(1, -1))                          # ╭
graphic([0x256E], lambda: round_corner(-1, -1))                         # ╮
graphic([0x2570], lambda: round_corner(1, 1))                           # ╰
graphic([0x256F], lambda: round_corner(-1, 1))                          # ╯


def diagonal(up):
    """A line from corner to corner of the cell, flat where it leaves."""
    if up:                               # run past the corners, then trim
        return within(pen((-1, BOT - 2), (CELL_W + 1, TOP + 2), round_ends=False))
    return within(pen((-1, TOP + 2), (CELL_W + 1, BOT - 2), round_ends=False))


graphic([0x2571], lambda: diagonal(True))                               # ╱
graphic([0x2572], lambda: diagonal(False))                              # ╲
graphic([0x2573], lambda: join(diagonal(True), diagonal(False)))        # ╳

# Two edges of the cell.
graphic([0x1FB7C], lambda: join(vline(0), hline(15)))                   # 🭼 left and lower
graphic([0x1FB7D], lambda: join(vline(0), hline(0)))                    # 🭽 left and upper
graphic([0x1FB7E], lambda: join(vline(7), hline(0)))                    # 🭾 right and upper
graphic([0x1FB7F], lambda: join(vline(7), hline(15)))                   # 🭿 right and lower

# Blocks by eighths, from each side, and the whole cell. Square, so they tile.
EIGHTH_Y = (TOP - BOT) / 8
LOWER = {2: 0x2582, 3: 0x2583, 4: 0x2584, 5: 0x2585, 6: 0x2586, 7: 0x2587, 8: 0x2588}
UPPER = {2: 0x1FB82, 3: 0x1FB83, 4: 0x2580, 5: 0x1FB84, 6: 0x1FB85, 7: 0x1FB86}
LEFT = {2: 0x258E, 3: 0x258D, 4: 0x258C, 5: 0x258B, 6: 0x258A, 7: 0x2589}
RIGHT = {2: 0x1FB87, 3: 0x1FB88, 4: 0x2590, 5: 0x1FB89, 6: 0x1FB8A, 7: 0x1FB8B}
for _n, _code in LOWER.items():                                          # ▂ ▃ ▄ ▅ ▆ ▇ █
    graphic([_code], lambda n=_n: rect(0, BOT, CELL_W, BOT + n * EIGHTH_Y))
for _n, _code in UPPER.items():                                          # 🮂 🮃 ▀ 🮄 🮅 🮆
    graphic([_code], lambda n=_n: rect(0, TOP - n * EIGHTH_Y, CELL_W, TOP))
for _n, _code in LEFT.items():                                           # ▎ ▍ ▌ ▋ ▊ ▉
    graphic([_code], lambda n=_n: rect(0, BOT, n, TOP))
for _n, _code in RIGHT.items():                                          # 🮇 🮈 ▐ 🮉 🮊 🮋
    graphic([_code], lambda n=_n: rect(CELL_W - n, BOT, CELL_W, TOP))

# Quadrants, U+2596 to U+259F: which of upper left, upper right, lower
# left, lower right are filled.
MX, MY = CELL_W / 2, (TOP + BOT) / 2
QUADS = {0x2596: "..#.", 0x2597: "...#", 0x2598: "#...", 0x2599: "#.##",
         0x259A: "#..#", 0x259B: "###.", 0x259C: "##.#", 0x259D: ".#..",
         0x259E: ".##.", 0x259F: ".###"}
_QUAD_BOX = [(0, MY, MX, TOP), (MX, MY, CELL_W, TOP), (0, BOT, MX, MY), (MX, BOT, CELL_W, MY)]
for _code, _q in QUADS.items():
    graphic([_code], lambda q=_q: join(*[rect(*_QUAD_BOX[i]) for i in range(4) if q[i] == "#"]))

# Triangles, corner to corner.
graphic([0x25E4], lambda: poly((0, BOT), (0, TOP), (CELL_W, TOP)))            # ◤
graphic([0x25E5], lambda: poly((0, TOP), (CELL_W, TOP), (CELL_W, BOT)))       # ◥
graphic([0x25E3], lambda: poly((0, TOP), (0, BOT), (CELL_W, BOT)))            # ◣
graphic([0x25E2], lambda: poly((CELL_W, TOP), (CELL_W, BOT), (0, BOT)))       # ◢


# Shades: a checker of round dots, one in every other 2 by 2 square, top
# left filled, so the next cell carries the pattern on.
def shade(test, odd=False):
    dots = []
    for row in range(8):
        for col in range(4):
            cx, cy = col * 2 + 1, TOP - row * 2 - 1
            if ((row + col) % 2 == 1) == odd and test(cx, cy):
                dots.append(dot(cx, cy, 0.7))
    return join(*dots)


graphic([0x2592, 0x1FB95], lambda: shade(lambda x, y: True))                 # ▒ 🮕
graphic([0x1FB96], lambda: shade(lambda x, y: True, odd=True))               # 🮖 the other squares
graphic([0x1FB8C], lambda: shade(lambda x, y: x < MX))                       # 🮌 left half
graphic([0x1FB8D], lambda: shade(lambda x, y: x > MX))                       # 🮍 right half
graphic([0x1FB8E], lambda: shade(lambda x, y: y > MY))                       # 🮎 upper half
graphic([0x1FB8F], lambda: shade(lambda x, y: y < MY))                       # 🮏 lower half


# Diagonal stripes (the lower case set's): 45 degrees, 4 dots apart, so
# they carry on into the next cell.
def stripes(down):
    lines = []
    for k in range(-6, 8):
        if down:                         # upper left to lower right: x + y = 4k
            lines.append(pen((4 * k - BOT + 2, BOT - 2), (4 * k - TOP - 2, TOP + 2), round_ends=False))
        else:                            # upper right to lower left: x - y = 4k
            lines.append(pen((4 * k + BOT - 2, BOT - 2), (4 * k + TOP + 2, TOP + 2), round_ends=False))
    return within(join(*lines))


graphic([0x1FB98], lambda: stripes(True))                                    # 🮘
graphic([0x1FB99], lambda: stripes(False))                                   # 🮙


# Suits and balls: smooth and round, 8 dots wide, sitting on the baseline.
@char(0x2665)
def heart():
    return join(dot(2.25, 6, 2.25), dot(5.75, 6, 2.25), poly((0.15, 5.2), (7.85, 5.2), (4, 0.6)))


@char(0x2660)
def spade():
    return join(dot(2.25, 3.6, 2.25), dot(5.75, 3.6, 2.25), poly((0.15, 4.4), (7.85, 4.4), (4, 9)),
                poly((4, 3), (5.8, 0), (2.2, 0)))


@char(0x2663)
def club():
    return join(dot(4, 6.6, 2.1), dot(1.9, 3.4, 1.9), dot(6.1, 3.4, 1.9), rect(3, 3, 5, 6),
                poly((4, 3), (5.8, 0), (2.2, 0)))


@char(0x2666)
def diamond():
    edge = pen((4, 8.6), (7.4, 4.5, 0), (4, 0.4, 0), (0.6, 4.5, 0), closed=True, w=0.9, miter=1.2)
    return join(edge, poly((4, 8.6), (7.4, 4.5), (4, 0.4), (0.6, 4.5)))


@char(0x25CF)
def ball():
    return dot(4, 4.5, 3.5)


@char(0x25CB)
def hollow_ball():
    return cut(dot(4, 4.5, 3.5), dot(4, 4.5, 2.5))


@char(0x2713)
def tick():
    return pen((0.8, 4), (3, 1.2, 0), (7.2, 8))
