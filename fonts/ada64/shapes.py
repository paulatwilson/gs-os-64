"""Ada.64 drawing vocabulary.

Every letter is built from a few simple shapes, measured in dots:
one dot is one screen dot at 13 points (and two at 26 points).
Shapes are joined, cut and overlapped with boolean operations,
then the build script turns the result into TrueType outlines.

Keep upright strokes and the tops and bottoms of letters on whole
dots, so they land on whole screen dots and stay sharp.
"""

import math
import pathops

DOT = 80          # font units per dot
KAPPA = 0.5523    # how round a corner is (0.5523 = a quarter circle)
W = 1             # stroke width in dots


def _u(v):
    return v * DOT


def rect(x0, y0, x1, y1):
    """A filled rectangle."""
    p = pathops.Path()
    p.moveTo(_u(x0), _u(y0))
    p.lineTo(_u(x1), _u(y0))
    p.lineTo(_u(x1), _u(y1))
    p.lineTo(_u(x0), _u(y1))
    p.close()
    return p


def rrect(x0, y0, x1, y1, r):
    """A filled rectangle with rounded corners.

    r is one radius, or four: (bottom left, bottom right, top right, top left).
    """
    if not isinstance(r, (tuple, list)):
        r = (r, r, r, r)
    bl, br, tr, tl = (max(0.0, min(v, (x1 - x0) / 2, (y1 - y0) / 2)) for v in r)
    k = KAPPA
    p = pathops.Path()
    p.moveTo(_u(x0 + bl), _u(y0))
    p.lineTo(_u(x1 - br), _u(y0))
    if br:
        p.cubicTo(_u(x1 - br + br * k), _u(y0), _u(x1), _u(y0 + br - br * k), _u(x1), _u(y0 + br))
    p.lineTo(_u(x1), _u(y1 - tr))
    if tr:
        p.cubicTo(_u(x1), _u(y1 - tr + tr * k), _u(x1 - tr + tr * k), _u(y1), _u(x1 - tr), _u(y1))
    p.lineTo(_u(x0 + tl), _u(y1))
    if tl:
        p.cubicTo(_u(x0 + tl - tl * k), _u(y1), _u(x0), _u(y1 - tl + tl * k), _u(x0), _u(y1 - tl))
    p.lineTo(_u(x0), _u(y0 + bl))
    if bl:
        p.cubicTo(_u(x0), _u(y0 + bl - bl * k), _u(x0 + bl - bl * k), _u(y0), _u(x0 + bl), _u(y0))
    p.close()
    return p


def ring(x0, y0, x1, y1, r, w=None):
    """A rounded rectangle outline, w dots thick, drawn inside the box."""
    w = W if w is None else w
    if not isinstance(r, (tuple, list)):
        r = (r, r, r, r)
    inner = rrect(x0 + w, y0 + w, x1 - w, y1 - w, tuple(max(0.0, v - w) for v in r))
    return cut(rrect(x0, y0, x1, y1, r), inner)


def poly(*pts):
    """A filled shape through the given points."""
    p = pathops.Path()
    p.moveTo(_u(pts[0][0]), _u(pts[0][1]))
    for x, y in pts[1:]:
        p.lineTo(_u(x), _u(y))
    p.close()
    return p


def slant(xb, yb, xt, yt, w=None):
    """A sloping stroke with flat (horizontal) ends.

    (xb, yb) is the bottom of the stroke's left edge, (xt, yt) the top
    of its left edge. The stroke is w dots thick, measured across it.
    """
    w = W if w is None else w
    dx, dy = xt - xb, yt - yb
    hw = w * math.hypot(dx, dy) / dy     # width measured along a row of dots
    return poly((xb, yb), (xb + hw, yb), (xt + hw, yt), (xt, yt))


def join(*paths):
    out = pathops.Path()
    for p in paths:
        out = pathops.op(out, p, pathops.PathOp.UNION)
    return out


def cut(a, *bs):
    for b in bs:
        a = pathops.op(a, b, pathops.PathOp.DIFFERENCE)
    return a


def keep(a, b):
    return pathops.op(a, b, pathops.PathOp.INTERSECTION)


def line(x0, y0, x1, y1, w=None):
    """A straight stroke along the centre line (x0, y0) to (x1, y1),
    w dots thick, with flat ends level with the baseline."""
    w = W if w is None else w
    dx, dy = x1 - x0, y1 - y0
    if abs(dy) < 1e-9:
        return rect(min(x0, x1), y0 - w / 2, max(x0, x1), y0 + w / 2)
    hw = w * math.hypot(dx, dy) / abs(dy) / 2
    return poly((x0 - hw, y0), (x0 + hw, y0), (x1 + hw, y1), (x1 - hw, y1))


def curve(*pts, w=None):
    """A smooth stroke through control points, w dots thick, flat ends.

    pts: start point, then groups of three (two handles and an end),
    as in a drawing program's pen tool.
    """
    w = W if w is None else w
    p = pathops.Path()
    p.moveTo(_u(pts[0][0]), _u(pts[0][1]))
    for i in range(1, len(pts), 3):
        (ax, ay), (bx, by), (cx, cy) = pts[i:i + 3]
        p.cubicTo(_u(ax), _u(ay), _u(bx), _u(by), _u(cx), _u(cy))
    p.stroke(_u(w), pathops.LineCap.BUTT_CAP, pathops.LineJoin.ROUND_JOIN, 4)
    p.convertConicsToQuads()
    return p


def stem(x, y0, y1, w=None):
    """An upright stroke with its left edge at x."""
    return rect(x, y0, x + (W if w is None else w), y1)


def bar(x0, x1, y, w=None):
    """A level stroke with its bottom edge at y."""
    return rect(x0, y, x1, y + (W if w is None else w))


def flip(path, b):
    """Mirror left to right within a box b dots wide."""
    return pathops.simplify(path.transform(-1, 0, 0, 1, _u(b), 0), clockwise=True)


def turn(path, b, h):
    """Turn upside down (half a turn) within a box b by h dots."""
    return pathops.simplify(path.transform(-1, 0, 0, -1, _u(b), _u(h)), clockwise=True)


def lift(path, dy):
    """Move up by dy dots."""
    return path.transform(1, 0, 0, 1, 0, _u(dy))


def move(path, dx, dy=0):
    """Move by dx dots right and dy dots up."""
    return path.transform(1, 0, 0, 1, _u(dx), _u(dy))


def polyline(*pts, w=None):
    """Straight strokes joined end to end, with rounded joins and flat ends."""
    w = W if w is None else w
    p = pathops.Path()
    p.moveTo(_u(pts[0][0]), _u(pts[0][1]))
    for x, y in pts[1:]:
        p.lineTo(_u(x), _u(y))
    p.stroke(_u(w), pathops.LineCap.BUTT_CAP, pathops.LineJoin.ROUND_JOIN, 4)
    p.convertConicsToQuads()
    return p


def blob(*pts):
    """A filled smooth shape: a start point, then groups of three
    (two handles and an end), closing back to the start."""
    p = pathops.Path()
    p.moveTo(_u(pts[0][0]), _u(pts[0][1]))
    for i in range(1, len(pts), 3):
        (ax, ay), (bx, by), (cx, cy) = pts[i:i + 3]
        p.cubicTo(_u(ax), _u(ay), _u(bx), _u(by), _u(cx), _u(cy))
    p.close()
    return p


def outline(path, w=None):
    """The inside edge of a filled shape, w dots thick."""
    w = W if w is None else w
    edge = pathops.Path()
    path.draw(edge.getPen())
    edge.stroke(_u(2 * w), pathops.LineCap.BUTT_CAP, pathops.LineJoin.MITER_JOIN, 4)
    edge.convertConicsToQuads()
    return keep(path, edge)
