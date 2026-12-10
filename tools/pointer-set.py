#!/usr/bin/env python3
"""Mock sheet for the full GS/OS 64 pointer set, in Soft and Keys.
Each pointer is a list of parts in a 24 by 24 box. Both styles are drawn
from the same shapes, so the two sets stay one family."""
import sys

DESK = "#2C2C38"
ACC = "#35B8F0"
SOFT = dict(pale="#F2F2F6", face="#22222C")
KEYS = dict(face="#E6E8EC", edge="#7C7C90", strap="#5A5A6E",
            red="#FF6B6E", blue="#35B8F0", green="#7FD466")

ARROW = "M1 1V18.5L5.5 14.5L8.5 21.5L11.5 20.2L8.6 13.5H14.5Z"
HAND = ("M9.5 4a1.5 1.5 0 0 1 3 0V9.5a1.25 1.25 0 0 1 2.5 0v1a1.25 1.25 0 0 1 2.5 0v1"
        "a1.25 1.25 0 0 1 2.5 0V17q0 4.5-4.5 4.5H12q-2 0-3.2-1.8L5.3 14.6q-.8-1.3.4-2"
        "q1.1-.6 2 .4L9.5 15Z")
OPEN = ("M9.5 5.5a1.25 1.25 0 0 1 2.5 0V4.25a1.25 1.25 0 0 1 2.5 0V5.25"
        "a1.25 1.25 0 0 1 2.5 0V7.5a1.25 1.25 0 0 1 2.5 0V17q0 4.5-4.5 4.5H12"
        "q-2 0-3.2-1.8L4.6 13.6q-.8-1.3.4-2q1.1-.6 2 .4L9.5 15Z")
OPEN_LINES = "M12 6.5V11.5M14.5 6V11.5M17 8V11.5"
FIST = ("M9.5 10.25a1.25 1.25 0 0 1 2.5 0V9.75a1.25 1.25 0 0 1 2.5 0V10"
        "a1.25 1.25 0 0 1 2.5 0V10.75a1.25 1.25 0 0 1 2.5 0V17q0 4.5-4.5 4.5H12"
        "q-2 0-3.2-1.8L7 16.4q-.8-1.3.4-2q1.1-.6 2 .4L9.5 15Z")
FIST_LINES = "M12 11V13M14.5 11V13M17 11.5V13"

# Resize: an arrow each way it can go, against a bar it can't pass.
BAR = "M11 5.5a1 1 0 0 1 2 0V18.5a1 1 0 0 1-2 0Z"
GO_L = "M2.5 12L7.5 7V10.5H9.5V13.5H7.5V17Z"
GO_R = "M21.5 12L16.5 7V10.5H14.5V13.5H16.5V17Z"
GL = "M10.25 10.5V13.5"
GR = "M13.75 10.5V13.5"
BOTH = "M2.5 12L7.5 7V10.5H16.5V7L21.5 12L16.5 17V13.5H7.5V17Z"

CLOUD = ("M13.5 20.5a2.6 2.6 0 0 1 .6-5.1a3.2 3.2 0 0 1 5.9-.9a2.7 2.7 0 0 1 2.6 3.6"
         "a2.3 2.3 0 0 1-1.6 2.4Z")
CAM = ("M5 8.5H8L9.2 6.5H14.8L16 8.5H19a2 2 0 0 1 2 2V17a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2"
       "V10.5a2 2 0 0 1 2-2Z")


def shape(d, rot=0):
    return ("shape", d, rot)

def line(d, w=1.75):
    return ("line", d, w)

def gap(d, r=0):
    return ("gap", d, r)

def badge(kind):
    return ("badge", kind)

P = [  # name, label, parts
    ("arrow", "Arrow", [shape(ARROW)]),
    ("text", "Text", [("ibeam",)]),
    ("hand", "Link", [shape(HAND)]),
    ("wait", "Wait", [("watch",)]),
    ("copy", "Copy", [shape(ARROW), badge("copy")]),
    ("alias", "Alias", [shape(ARROW), badge("alias")]),
    ("no", "Not here", [shape(ARROW), badge("no")]),
    ("poof", "Vanish", [shape(ARROW), ("cloud",)]),
    ("hand-open", "Grab", [shape(OPEN), ("inner", OPEN_LINES)]),
    ("hand-closed", "Holding", [shape(FIST), ("inner", FIST_LINES)]),
    ("cross", "Crosshair", [line("M12 2.5V21.5M2.5 12H21.5")]),
    ("shot", "Shot: area", [line("M12 2.5V7.5M12 16.5V21.5M2.5 12H7.5M16.5 12H21.5"), ("ring",)]),
    ("shot-window", "Shot: window", [shape(CAM), ("lens",)]),
    ("left", "Left", [shape(GO_L), shape(BAR), gap(GL)]),
    ("right", "Right", [shape(BAR), shape(GO_R), gap(GR)]),
    ("left-right", "Left, right", [shape(GO_L), shape(BAR), shape(GO_R), gap(GL), gap(GR)]),
    ("up", "Up", [shape(GO_L, 90), shape(BAR, 90), gap(GL, 90)]),
    ("down", "Down", [shape(BAR, 90), shape(GO_R, 90), gap(GR, 90)]),
    ("up-down", "Up, down", [shape(GO_L, 90), shape(BAR, 90), shape(GO_R, 90), gap(GL, 90), gap(GR, 90)]),
    ("corner-a", "Corner", [shape(BOTH, 45)]),
    ("corner-b", "Corner", [shape(BOTH, -45)]),
]

BX, BY = 17.5, 17.5  # badge centre
GLYPH = {
    "copy": "M-2.5 0H2.5M0 -2.5V2.5",
    "alias": "M-2.4 2.6Q-2.4 -0.9 1.6 -0.9M-0.2 -2.9L1.9 -0.9L-0.2 1.1",
    "no": "M-2.3 -2.3L2.3 2.3",
}


def rot(r):
    return f' transform="rotate({r} 12 12)"' if r else ""


def soft(parts):
    o = []
    p, f = SOFT["pale"], SOFT["face"]
    for part in parts:
        k = part[0]
        if k == "shape":
            o.append(f'<path d="{part[1]}"{rot(part[2])} fill="{p}" stroke="{ACC}" stroke-width="1.5" stroke-linejoin="round"/>')
        elif k == "inner":
            o.append(f'<path d="{part[1]}" fill="none" stroke="{ACC}" stroke-width="1" stroke-linecap="round"/>')
        elif k == "line":
            o.append(f'<path d="{part[1]}" fill="none" stroke="{ACC}" stroke-width="3.75" stroke-linecap="round"/>')
            o.append(f'<path d="{part[1]}" fill="none" stroke="{p}" stroke-width="1.25" stroke-linecap="round"/>')
        elif k == "ring":
            o.append(f'<circle cx="12" cy="12" r="4" fill="none" stroke="{ACC}" stroke-width="3.75"/>')
            o.append(f'<circle cx="12" cy="12" r="4" fill="none" stroke="{p}" stroke-width="1.25"/>')
            # the arms again, so their pale middles join the ring cleanly
            o.append(f'<path d="M12 2.5V8M12 16V21.5M2.5 12H8M16 12H21.5" fill="none" stroke="{p}" stroke-width="1.25" stroke-linecap="round"/>')
        elif k == "ibeam":
            d = "M8 3.5H10.5Q12 3.5 12 5Q12 3.5 13.5 3.5H16M12 5V19M8 20.5H10.5Q12 20.5 12 19Q12 20.5 13.5 20.5H16"
            o.append(f'<g fill="none" stroke-linecap="round" stroke-linejoin="round"><path d="{d}" stroke="{ACC}" stroke-width="4.5"/><path d="{d}" stroke="{p}" stroke-width="1.75"/></g>')
        elif k == "watch":
            o.append(f'<rect x="9" y="1" width="6" height="22" rx="1.5" fill="{ACC}"/><rect x="19.5" y="10.5" width="2" height="3" rx="1" fill="{ACC}"/>'
                     f'<rect x="5" y="5" width="14" height="14" rx="4" fill="{f}"/><rect x="5" y="5" width="14" height="14" rx="4" fill="{ACC}" fill-opacity="0.3" stroke="{ACC}" stroke-width="1.5"/>'
                     f'<path d="M12 8V12H15" fill="none" stroke="{p}" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"/>')
        elif k == "badge":
            kind = part[1]
            rx = 5.25 if kind == "no" else 3
            box = f'x="{BX-5.25}" y="{BY-5.25}" width="10.5" height="10.5" rx="{rx}"'
            o.append(f'<rect {box} fill="{f}"/><rect {box} fill="{ACC}" fill-opacity="0.3" stroke="{ACC}" stroke-width="1.5"/>')
            o.append(f'<path d="{GLYPH[kind]}" transform="translate({BX} {BY})" fill="none" stroke="{p}" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round"/>')
        elif k == "cloud":
            o.append(f'<path d="{CLOUD}" fill="{p}" stroke="{ACC}" stroke-width="1.5" stroke-linejoin="round"/>')
            o.append(f'<circle cx="20.6" cy="9.4" r="1.3" fill="{p}" stroke="{ACC}" stroke-width="1"/><circle cx="23" cy="6.4" r=".9" fill="{ACC}"/>')
        elif k == "lens":
            o.append(f'<circle cx="12" cy="13.6" r="3.4" fill="{f}"/><circle cx="12" cy="13.6" r="3.4" fill="{ACC}" fill-opacity="0.3" stroke="{ACC}" stroke-width="1.5"/>')
            o.append(f'<circle cx="17.8" cy="11.2" r=".8" fill="{ACC}"/>')
    return "".join(o)


def keys(parts):
    o = []
    fc, ed, st = KEYS["face"], KEYS["edge"], KEYS["strap"]
    col = {"copy": KEYS["green"], "alias": KEYS["blue"], "no": KEYS["red"]}

    edges, faces = [], []

    def two(body):
        """The same shapes twice: the edge two points lower, then the face."""
        return (f'<g transform="translate(0 2)">{body.replace("FACE", ed)}</g>'
                + body.replace("FACE", fc))

    def base(body):
        edges.append(f'<g transform="translate(0 2)">{body.replace("FACE", ed)}</g>')
        faces.append(body.replace("FACE", fc))

    for part in parts:
        k = part[0]
        if k == "shape":
            base(f'<path d="{part[1]}"{rot(part[2])} fill="FACE" stroke="FACE" stroke-width="1.5" stroke-linejoin="round"/>')
        elif k == "inner":
            o.append(f'<path d="{part[1]}" fill="none" stroke="{ed}" stroke-width="1" stroke-linecap="round"/>')
        elif k == "line":
            base(f'<path d="{part[1]}" fill="none" stroke="FACE" stroke-width="2.5" stroke-linecap="round"/>')
        elif k == "ring":
            o.append(two(f'<circle cx="12" cy="12" r="4" fill="none" stroke="FACE" stroke-width="2.5"/>'))
            o.append(f'<path d="M12 2.5V7.5M12 16.5V21.5M2.5 12H7.5M16.5 12H21.5" fill="none" stroke="{fc}" stroke-width="2.5" stroke-linecap="round"/>')
        elif k == "ibeam":
            o.append(two('<path d="M8 3.5H16M12 3.5V19.5M8 19.5H16" fill="none" stroke="FACE" stroke-width="2.5" stroke-linecap="round" stroke-linejoin="round"/>'))
        elif k == "watch":
            o.append(f'<rect x="9" y="1" width="6" height="22" rx="1.5" fill="{st}"/><rect x="5" y="7" width="14" height="14" rx="4" fill="{ed}"/>'
                     f'<rect x="5" y="4.5" width="14" height="14" rx="4" fill="{fc}"/>'
                     f'<path d="M12 7.5V11.5H15" fill="none" stroke="{KEYS["blue"]}" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/>')
        elif k == "badge":
            kind = part[1]
            rx = 5.25 if kind == "no" else 3
            box = f'x="{BX-5.25}" y="{BY-6.25}" width="10.5" height="10.5" rx="{rx}"'
            o.append(f'<rect {box} transform="translate(0 2)" fill="{ed}" stroke="{ed}" stroke-width="1"/>')
            o.append(f'<rect {box} fill="{fc}" stroke="{ed}" stroke-width="1"/>')
            o.append(f'<path d="{GLYPH[kind]}" transform="translate({BX} {BY-1})" fill="none" stroke="{col[kind]}" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/>')
        elif k == "cloud":
            o.append(two(f'<path d="{CLOUD}" transform="translate(0 -1)" fill="FACE" stroke="FACE" stroke-width="1.5" stroke-linejoin="round"/>'))
            o.append(f'<circle cx="20.6" cy="9.4" r="1.5" fill="{fc}"/><circle cx="23" cy="6.4" r=".9" fill="{ed}"/>')
        elif k == "lens":
            o.append(f'<circle cx="12" cy="13.6" r="3.6" fill="{st}"/><circle cx="12" cy="13.6" r="1.6" fill="{KEYS["blue"]}"/>')
            o.append(f'<circle cx="17.8" cy="11.2" r=".8" fill="{ed}"/>')
        elif k == "gap":
            o.append(f'<path d="{part[1]}"{rot(part[2])} fill="none" stroke="{ed}" stroke-width="1" stroke-linecap="round"/>')
    return "".join(edges + faces + o)


def sheet(style, title, new_only=False):
    draw = soft if style == "soft" else keys
    cols, S, cw, ch = 7, 4, 150, 150
    rows = (len(P) + cols - 1) // cols
    W, H = cols * cw + 40, rows * ch + 120
    o = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}">',
         f'<rect width="{W}" height="{H}" fill="{DESK}"/>',
         f'<text x="28" y="46" font-family="DejaVu Sans" font-weight="bold" font-size="26" fill="#F2F2F6">{title}</text>',
         f'<text x="{W-28}" y="46" text-anchor="end" font-family="DejaVu Sans" font-size="15" fill="#9A9AAE">dot = new</text>']
    for i, (name, label, parts) in enumerate(P):
        x, y = 20 + (i % cols) * cw, 70 + (i // cols) * ch
        o.append(f'<rect x="{x+6}" y="{y+6}" width="{cw-12}" height="{ch-12}" rx="10" fill="#24242E"/>')
        o.append(f'<g transform="translate({x + (cw-24*S)/2} {y+14}) scale({S})">{draw(parts)}</g>')
        # true size, bottom right of the cell
        o.append(f'<g transform="translate({x+cw-36} {y+ch-62})">{draw(parts)}</g>')
        o.append(f'<text x="{x+cw/2}" y="{y+ch-18}" text-anchor="middle" font-family="DejaVu Sans" font-size="14" fill="#C8C8D6">{label}</text>')
        if i >= 4:
            o.append(f'<circle cx="{x+18}" cy="{y+18}" r="3" fill="#9A9AAE"/>')
    o.append("</svg>")
    return "\n".join(o)


if __name__ == "__main__":
    out = sys.argv[1]
    open(f"{out}/soft-pointers-all.svg", "w").write(sheet("soft", "Soft pointers"))
    open(f"{out}/keys-pointers-all.svg", "w").write(sheet("keys", "Keys pointers"))


# ---- The theme files: the same shapes, with the themes' own colour names ----
HOT = {"copy": (1, 1), "alias": (1, 1), "no": (1, 1), "poof": (1, 1),
       "hand-open": (12.5, 12), "hand-closed": (12.5, 13), "cross": (12, 12),
       "shot": (12, 12), "shot-window": (12, 13.5)}
NAMES = {"hand-open": "grab", "hand-closed": "grabbing", "left": "resize-left",
         "right": "resize-right", "left-right": "resize-left-right", "up": "resize-up",
         "down": "resize-down", "up-down": "resize-up-down",
         "corner-a": "resize-nwse", "corner-b": "resize-nesw"}
NOTE = {"copy": "Dragging: this will make a copy.", "alias": "Dragging: this will make an alias.",
        "no": "Dragging: it can't be dropped here.", "poof": "Dragging: let go and it's gone.",
        "hand-open": "Over something that can be dragged about.", "hand-closed": "While it's being dragged.",
        "cross": "Picking an area.", "shot": "Screenshot: drag out an area.",
        "shot-window": "Screenshot: a whole window or menu.",
        "left": "Resize: an arrow each way it can go, against a bar it can't pass.",
        "corner-a": "A window's corners."}


def pieces(style):
    global ACC, SOFT, KEYS
    keep = ACC, SOFT, KEYS
    ACC = "var(--accent)"
    SOFT = dict(pale="var(--pale)", face="var(--face)")
    KEYS = dict(face="var(--face)", edge="var(--edge)", strap="var(--strap)",
                red="var(--red)", blue="var(--blue)", green="var(--green)")
    draw = soft if style == "soft" else keys
    o = []
    for i, (name, label, parts) in enumerate(P[4:]):
        x, y = 4 + (i % 5) * 25, 36 + (i // 5) * 28
        hx, hy = HOT.get(name, (12, 12))
        if name in NOTE:
            o.append(f"\n  <!-- {NOTE[name]} -->")
        body = draw(parts).replace("/><", "/>\n    <").replace("><", ">\n    <")
        o.append(f'  <svg data-piece="{NAMES.get(name, name)}" x="{x}" y="{y}" width="24" height="24" overflow="visible">\n'
                 f'    {body}\n    <circle data-hot="" cx="{hx}" cy="{hy}" r="0.5"/>\n  </svg>')
    ACC, SOFT, KEYS = keep
    return "\n".join(o) + "\n"


def theme(style, src, dst):
    s = open(src).read()
    assert s.count('height="34"') == 2 and s.rstrip().endswith("</svg>") and "resize-left" not in s
    s = s.replace('height="34" viewBox="0 0 130 34"', 'height="150" viewBox="0 0 130 150"')
    s = s.replace('<rect width="130" height="34"', '<rect width="130" height="150"')
    if style == "keys":
        s = s.replace("      --strap: #5A5A6E;\n", "      --strap: #5A5A6E;\n      --red: #FF6B6E;\n      --blue: #35B8F0;\n      --green: #7FD466;\n")
        assert "--green" in s
    head = "\n  <!-- The rest of the set (Paul, 10 Dec 2026): the same family, drawn from the\n       arrow, the hand and the title bar boxes. -->"
    s = s.rstrip()[:-len("</svg>")].rstrip() + "\n" + head + pieces(style) + "</svg>\n"
    open(dst, "w").write(s)


if __name__ == "__main__" and len(sys.argv) > 2:
    up = sys.argv[2]
    for st in ("soft", "keys"):
        theme(st, f"{up}/{st}-pointers.svg", f"{sys.argv[3]}/{st}-pointers.svg")
