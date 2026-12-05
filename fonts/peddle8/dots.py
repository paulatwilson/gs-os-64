"""Peddle.8: every character, dot by dot.

Our own font in the style of the Commodore PET's text screen, after Chuck
Peddle, who designed the PET. Drawn by us; the PET's font is only a
reference for the style.

The grid: a cell is 8 dots across and 8 down, the em is one cell, so it
is sharp at 8, 16, 24 and 32 pixels. Lines touch, so block graphics join
up. Capitals and figures are 7 dots tall and mostly 6 wide; letters that
need a middle stroke (T, Y, V, W, X, M) are 7 wide. Small letters are 5
tall, and tails use the one row below the baseline (g, p, q, y lift their
bowls by a row). Strokes are 1 dot thick.

Write each character as rows of dots, top first, separated by spaces or
new lines: '#' a dot, '.' empty. All rows of one character are the same
width: 5 wide sits in columns 1 to 5, 6 wide in 1 to 6, 7 wide in 0 to 6,
and 8 wide fills the cell. Rows not given at the bottom are empty.

Graphics are made by `fill` from a test on each dot (row r and column c,
counted from the top left, 0 to 7). Box lines run along row 4 and column
4, which with Unicode's eighth-block lines gives a line at every row and
column, as on the PET.

The Inverse face is made from the same pictures by the build.
"""

WIDTH = 8          # dots across a cell
HEIGHT = 8         # dots down a cell
BASELINE = 7       # rows above the baseline
CAP = 7            # height of capitals, in dots
XH = 5             # height of small letters

CHARS = []         # (code points, rows)
_PAD = {5: (1, 2), 6: (1, 1), 7: (0, 1), 8: (0, 0)}


def _rows(pic):
    rows = pic.split()
    widths = {len(r) for r in rows}
    if len(widths) > 1 or (widths and widths.pop() not in _PAD):
        raise ValueError(f"bad picture: {pic!r}")
    if rows:
        left, right = _PAD[len(rows[0])]
        rows = ["." * left + r + "." * right for r in rows]
    rows += ["." * WIDTH] * (HEIGHT - len(rows))
    if len(rows) != HEIGHT or any(set(r) - set("#.") for r in rows):
        raise ValueError(f"bad picture: {pic!r}")
    return tuple(rows)


def char(codes, pic):
    """Add one character at one or more Unicode code points."""
    if isinstance(codes, int):
        codes = [codes]
    CHARS.append((codes, _rows(pic)))


def fill(codes, test):
    """Add a graphic: a dot wherever test(row, column) is true."""
    char(codes, " ".join("".join("#" if test(r, c) else "." for c in range(WIDTH))
                         for r in range(HEIGHT)))


# ---- Punctuation and figures ---------------------------------------------------------

char([0x20, 0xA0], "")                                          # space, no-break space
char(0x21, "..#.. ..#.. ..#.. ..#.. ..#.. ..... ..#..")         # !
char(0x22, ".#..#. .#..#. .#..#.")                              # "
char(0x23, ".#..#. .#..#. ###### .#..#. ###### .#..#. .#..#.")  # #
char(0x24, "...#... .#####. #..#... .#####. ...#..# .#####. ...#...")  # $
char(0x25, "##....# ##...#. ....#.. ...#... ..#.... .#...## #....##")  # %
char(0x26, ".##... #..#.. #..#.. .##... #..#.# #...#. .###.#")  # &
char(0x27, "...#.. ...#.. ..#...")                              # '
char(0x28, "...#. ..#.. .#... .#... .#... ..#.. ...#.")         # (
char(0x29, ".#... ..#.. ...#. ...#. ...#. ..#.. .#...")         # )
char(0x2A, "....... .#...#. ..#.#.. ####### ..#.#.. .#...#. .......")  # *
char(0x2B, "....... ...#... ...#... ####### ...#... ...#... .......")  # +
char(0x2C, "...... ...... ...... ...... ...... ..##.. ..##.. .##...")  # ,
char(0x2D, "...... ...... ...... ###### ...... ...... ......")  # -
char(0x2E, "...... ...... ...... ...... ...... ..##.. ..##..")  # .
char(0x2F, "...... .....# ....#. ...#.. ..#... .#.... #.....")  # /
char(0x30, ".####. #....# #...## #..#.# ##...# #....# .####.")  # 0
char(0x31, "..#.. .##.. #.#.. ..#.. ..#.. ..#.. #####")         # 1
char(0x32, ".####. #....# .....# ...##. .##... #..... ######")  # 2
char(0x33, ".####. #....# .....# ..###. .....# #....# .####.")  # 3
char(0x34, "....#. ...##. ..#.#. .#..#. ###### ....#. ....#.")  # 4
char(0x35, "###### #..... #####. .....# .....# #....# .####.")  # 5
char(0x36, "..###. .#.... #..... #####. #....# #....# .####.")  # 6
char(0x37, "###### .....# ....#. ...#.. ..#... ..#... ..#...")  # 7
char(0x38, ".####. #....# #....# .####. #....# #....# .####.")  # 8
char(0x39, ".####. #....# #....# .##### .....# ....#. .###..")  # 9
char(0x3A, "...... ..##.. ..##.. ...... ..##.. ..##.. ......")  # :
char(0x3B, "...... ..##.. ..##.. ...... ..##.. ..##.. .##...")  # ;
char(0x3C, "...#. ..#.. .#... #.... .#... ..#.. ...#.")         # <
char(0x3D, "...... ...... ###### ...... ###### ...... ......")  # =
char(0x3E, ".#... ..#.. ...#. ....# ...#. ..#.. .#...")         # >
char(0x3F, ".####. #....# .....# ...##. ...#.. ...... ...#..")  # ?
char(0x40, ".####. #....# #.##.# #.#.## #.###. #..... .####.")  # @

# ---- Capitals ------------------------------------------------------------------------

char(0x41, "..##.. .#..#. #....# #....# ###### #....# #....#")  # A
char(0x42, "#####. #....# #....# #####. #....# #....# #####.")  # B
char(0x43, ".####. #....# #..... #..... #..... #....# .####.")  # C
char(0x44, "####.. #...#. #....# #....# #....# #...#. ####..")  # D
char(0x45, "###### #..... #..... ####.. #..... #..... ######")  # E
char(0x46, "###### #..... #..... ####.. #..... #..... #.....")  # F
char(0x47, ".####. #....# #..... #..### #....# #....# .####.")  # G
char(0x48, "#....# #....# #....# ###### #....# #....# #....#")  # H
char(0x49, ".###. ..#.. ..#.. ..#.. ..#.. ..#.. .###.")         # I
char(0x4A, "...### ....#. ....#. ....#. ....#. #...#. .###..")  # J
char(0x4B, "#....# #...#. #..#.. ###... #..#.. #...#. #....#")  # K
char(0x4C, "#..... #..... #..... #..... #..... #..... ######")  # L
char(0x4D, "#.....# ##...## #.#.#.# #..#..# #.....# #.....# #.....#")  # M
char(0x4E, "#....# ##...# #.#..# #..#.# #...## #....# #....#")  # N
char(0x4F, ".####. #....# #....# #....# #....# #....# .####.")  # O
char(0x50, "#####. #....# #....# #####. #..... #..... #.....")  # P
char(0x51, ".####. #....# #....# #....# #..#.# #...#. .###.#")  # Q
char(0x52, "#####. #....# #....# #####. #..#.. #...#. #....#")  # R
char(0x53, ".####. #....# #..... .####. .....# #....# .####.")  # S
char(0x54, "####### ...#... ...#... ...#... ...#... ...#... ...#...")  # T
char(0x55, "#....# #....# #....# #....# #....# #....# .####.")  # U
char(0x56, "#.....# #.....# .#...#. .#...#. ..#.#.. ..#.#.. ...#...")  # V
char(0x57, "#.....# #.....# #.....# #..#..# #.#.#.# ##...## #.....#")  # W
char(0x58, "#.....# .#...#. ..#.#.. ...#... ..#.#.. .#...#. #.....#")  # X
char(0x59, "#.....# .#...#. ..#.#.. ...#... ...#... ...#... ...#...")  # Y
char(0x5A, "###### .....# ....#. ...#.. ..#... .#.... ######")  # Z
char(0x5B, ".###. .#... .#... .#... .#... .#... .###.")         # [
char(0x5C, "...... #..... .#.... ..#... ...#.. ....#. .....#")  # backslash
char(0x5D, ".###. ...#. ...#. ...#. ...#. ...#. .###.")         # ]
char(0x5E, "...#... ..#.#.. .#...#. #.....#")                   # ^
char(0x5F, " ".join(["........"] * 7 + ["########"]))           # _ (joins up)
char(0x60, ".#... ..#..")                                       # `

# ---- Small letters ---------------------------------------------------------------------

char(0x61, "...... ...... .####. .....# .##### #....# .#####")  # a
char(0x62, "#..... #..... #####. #....# #....# #....# #####.")  # b
char(0x63, "...... ...... .####. #..... #..... #..... .####.")  # c
char(0x64, ".....# .....# .##### #....# #....# #....# .#####")  # d
char(0x65, "...... ...... .####. #....# ###### #..... .####.")  # e
char(0x66, "...##. ..#..# ..#... #####. ..#... ..#... ..#...")  # f
char(0x67, "...... ...... .##### #....# #....# .##### .....# .####.")  # g
char(0x68, "#..... #..... #.###. ##...# #....# #....# #....#")  # h
char(0x69, "..#.. ..... .##.. ..#.. ..#.. ..#.. .###.")         # i
char(0x6A, "....#. ...... ...##. ....#. ....#. ....#. #...#. .###..")  # j
char(0x6B, "#..... #..... #...#. #..#.. ###... #..#.. #...#.")  # k
char(0x6C, ".##.. ..#.. ..#.. ..#.. ..#.. ..#.. .###.")         # l
char(0x6D, "....... ....... ###.##. #..#..# #..#..# #..#..# #..#..#")  # m
char(0x6E, "...... ...... #.###. ##...# #....# #....# #....#")  # n
char(0x6F, "...... ...... .####. #....# #....# #....# .####.")  # o
char(0x70, "...... ...... #####. #....# #....# #####. #..... #.....")  # p
char(0x71, "...... ...... .##### #....# #....# .##### .....# .....#")  # q
char(0x72, "...... ...... #.###. ##...# #..... #..... #.....")  # r
char(0x73, "...... ...... .##### #..... .####. .....# #####.")  # s
char(0x74, "..#... ..#... #####. ..#... ..#... ..#..# ...##.")  # t
char(0x75, "...... ...... #....# #....# #....# #...## .###.#")  # u
char(0x76, "....... ....... #.....# #.....# .#...#. ..#.#.. ...#...")  # v
char(0x77, "....... ....... #.....# #.....# #..#..# #..#..# .##.##.")  # w
char(0x78, "...... ...... #....# .#..#. ..##.. .#..#. #....#")  # x
char(0x79, "...... ...... #....# #....# #....# .##### .....# .####.")  # y
char(0x7A, "...... ...... ###### ....#. ...#.. ..#... ######")  # z
char(0x7B, "...##. ..#... ..#... .#.... ..#... ..#... ...##.")  # {
char(0x7C, " ".join(["...#...."] * 8))                          # | (joins up)
char(0x7D, ".##... ...#.. ...#.. ....#. ...#.. ...#.. .##...")  # }
char(0x7E, ".##...# #..#..# #...##.")                           # ~

# ---- The PET's own characters ----------------------------------------------------------
# PETSCII has a pound sign, an up arrow and a left arrow where ASCII has
# \ ^ and _. We keep ASCII's and add these at their own code points.

char(0xA3, "..###. .#...# .#.... ####.. .#.... .#.... ######")  # £
char(0x2191, "...#... ..###.. .#.#.#. #..#..# ...#... ...#... ...#...")  # ↑
char(0x2190, "....... ..#.... .#..... ####### .#..... ..#.... .......")  # ←
char(0x3C0, "...... ...... ###### .#..#. .#..#. .#..#. .#...#")  # π

# ---- The terminal cursor -----------------------------------------------------------------
# GS/OS 64's cursor (U+F814, as in our other fonts): a checker of 5 by 5
# square blocks, top left filled. Each block is 1.5 dots (3 pixels at 16
# and 32, sharp there; a little soft at 8), so it's 7.5 dots square:
# from the left edge, and from half a dot below the baseline to the top
# of the cell. That centres it on ] to the nearest half dot (] is 7 dots
# tall; the cursor sits a quarter dot low, so it stays inside the cell).
# Given as rectangles in dots, x from the left, y up from the baseline.

SHAPES = {}        # code point -> [(x0, y0, x1, y1), ...], for shapes off the dot grid

SHAPES[0xF814] = [(x * 1.5, -0.5 + (4 - y) * 1.5, (x + 1) * 1.5, -0.5 + (5 - y) * 1.5)
                  for y in range(5) for x in range(5) if (x + y) % 2 == 0]

# ---- PETSCII graphics ------------------------------------------------------------------
# At their Unicode code points, mostly Symbols for Legacy Computing.
# Reverse graphics come from the Inverse face. Rows and columns count
# from 0 at the top left.

# Lines at each row and column: the eighth blocks, and the box lines at 4.
fill(0x2594, lambda r, c: r == 0)                              # ▔ upper one eighth
for n in range(2, 8):                                          # 🭶 to 🭻: rows 1 to 6
    fill([0x1FB76 + n - 2] + ([0x2500] if n == 5 else []), lambda r, c, n=n: r == n - 1)
fill(0x2581, lambda r, c: r == 7)                              # ▁ lower one eighth
fill(0x258F, lambda r, c: c == 0)                              # ▏ left one eighth
for n in range(2, 8):                                          # 🭰 to 🭵: columns 1 to 6
    fill([0x1FB70 + n - 2] + ([0x2502] if n == 5 else []), lambda r, c, n=n: c == n - 1)
fill(0x2595, lambda r, c: c == 7)                              # ▕ right one eighth

# Box lines and corners, through row 4 and column 4.
H, V = (lambda r, c: r == 4), (lambda r, c: c == 4)
fill(0x253C, lambda r, c: H(r, c) or V(r, c))                  # ┼
fill(0x251C, lambda r, c: V(r, c) or (H(r, c) and c > 4))      # ├
fill(0x2524, lambda r, c: V(r, c) or (H(r, c) and c < 4))      # ┤
fill(0x252C, lambda r, c: H(r, c) or (V(r, c) and r > 4))      # ┬
fill(0x2534, lambda r, c: H(r, c) or (V(r, c) and r < 4))      # ┴
fill(0x250C, lambda r, c: (H(r, c) and c >= 4) or (V(r, c) and r >= 4))  # ┌
fill(0x2510, lambda r, c: (H(r, c) and c <= 4) or (V(r, c) and r >= 4))  # ┐
fill(0x2514, lambda r, c: (H(r, c) and c >= 4) or (V(r, c) and r <= 4))  # └
fill(0x2518, lambda r, c: (H(r, c) and c <= 4) or (V(r, c) and r <= 4))  # ┘
# Round corners: the line turns through one diagonal dot.
fill(0x256D, lambda r, c: (r == 4 and c >= 6) or (r, c) == (5, 5) or (c == 4 and r >= 6))  # ╭
fill(0x256E, lambda r, c: (r == 4 and c <= 2) or (r, c) == (5, 3) or (c == 4 and r >= 6))  # ╮
fill(0x2570, lambda r, c: (c == 4 and r <= 2) or (r, c) == (3, 5) or (r == 4 and c >= 6))  # ╰
fill(0x256F, lambda r, c: (c == 4 and r <= 2) or (r, c) == (3, 3) or (r == 4 and c <= 2))  # ╯
fill(0x2571, lambda r, c: c == 7 - r)                          # ╱
fill(0x2572, lambda r, c: c == r)                              # ╲
fill(0x2573, lambda r, c: c == r or c == 7 - r)                # ╳

# Two edges of the cell.
fill(0x1FB7C, lambda r, c: c == 0 or r == 7)                   # 🭼 left and lower
fill(0x1FB7D, lambda r, c: c == 0 or r == 0)                   # 🭽 left and upper
fill(0x1FB7E, lambda r, c: c == 7 or r == 0)                   # 🭾 right and upper
fill(0x1FB7F, lambda r, c: c == 7 or r == 7)                   # 🭿 right and lower

# Blocks by eighths, from each side, and the whole cell.
LOWER = {1: 0x2581, 2: 0x2582, 3: 0x2583, 4: 0x2584, 5: 0x2585, 6: 0x2586, 7: 0x2587, 8: 0x2588}
UPPER = {2: 0x1FB82, 3: 0x1FB83, 4: 0x2580, 5: 0x1FB84, 6: 0x1FB85, 7: 0x1FB86}
LEFT = {2: 0x258E, 3: 0x258D, 4: 0x258C, 5: 0x258B, 6: 0x258A, 7: 0x2589}
RIGHT = {2: 0x1FB87, 3: 0x1FB88, 4: 0x2590, 5: 0x1FB89, 6: 0x1FB8A, 7: 0x1FB8B}
for n, code in LOWER.items():
    if n > 1:                                                  # ▁ is drawn above
        fill(code, lambda r, c, n=n: r >= 8 - n)               # ▂ ▃ ▄ ▅ ▆ ▇ █
for n, code in UPPER.items():
    fill(code, lambda r, c, n=n: r < n)                        # 🮂 🮃 ▀ 🮄 🮅 🮆
for n, code in LEFT.items():
    fill(code, lambda r, c, n=n: c < n)                        # ▎ ▍ ▌ ▋ ▊ ▉
for n, code in RIGHT.items():
    fill(code, lambda r, c, n=n: c >= 8 - n)                   # 🮇 🮈 ▐ 🮉 🮊 🮋

# Quadrants, U+2596 to U+259F: which of upper left, upper right, lower
# left, lower right are filled.
QUADS = {0x2596: "..#.", 0x2597: "...#", 0x2598: "#...", 0x2599: "#.##",
         0x259A: "#..#", 0x259B: "###.", 0x259C: "##.#", 0x259D: ".#..",
         0x259E: ".##.", 0x259F: ".###"}
for code, q in QUADS.items():
    fill(code, lambda r, c, q=q: q[(r >= 4) * 2 + (c >= 4)] == "#")

# Triangles, the diagonal included.
fill(0x25E4, lambda r, c: c <= 7 - r)                          # ◤
fill(0x25E5, lambda r, c: c >= r)                              # ◥
fill(0x25E3, lambda r, c: c <= r)                              # ◣
fill(0x25E2, lambda r, c: c >= 7 - r)                          # ◢

# Shades: a checker of single dots, top left filled.
CHECK = lambda r, c: (r + c) % 2 == 0
fill([0x2592, 0x1FB95], CHECK)                                 # ▒ 🮕
fill(0x1FB96, lambda r, c: not CHECK(r, c))                    # 🮖 inverse checker
fill(0x1FB8C, lambda r, c: CHECK(r, c) and c < 4)              # 🮌 left half
fill(0x1FB8D, lambda r, c: CHECK(r, c) and c >= 4)             # 🮍 right half
fill(0x1FB8E, lambda r, c: CHECK(r, c) and r < 4)              # 🮎 upper half
fill(0x1FB8F, lambda r, c: CHECK(r, c) and r >= 4)             # 🮏 lower half
# Diagonal stripes (the lower case set's).
fill(0x1FB98, lambda r, c: (c - r) % 4 == 0)                   # 🮘 upper left to lower right
fill(0x1FB99, lambda r, c: (c + r) % 4 == 3)                   # 🮙 upper right to lower left

# Suits and balls.
char(0x2660, "...##... ..####.. .######. ######## ######## .##..##. ...##... ..####..")  # ♠
char(0x2665, ".##..##. ######## ######## ######## .######. ..####.. ...##... ........")  # ♥
char(0x2666, "...##... ..####.. .######. ######## .######. ..####.. ...##... ........")  # ♦
char(0x2663, "..####.. ..####.. ##.##.## ######## ######## ##.##.## ...##... ..####..")  # ♣
char(0x25CF, "..####.. .######. ######## ######## ######## ######## .######. ..####..")  # ●
char(0x25CB, "..####.. .#....#. #......# #......# #......# #......# .#....#. ..####..")  # ○
char(0x2713, "........ .......# ......#. .....#.. #...#... .#.#.... ..#..... ........")  # ✓
