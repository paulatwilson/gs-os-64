# GS/BASIC: specification

5 Dec 2026 · Draft 1, for Paul's review

GS/BASIC is an Applesoft BASIC for GS/OS 64. It's an APP that runs in GS/Term, and it can draw pictures: Lo-Res, Double Lo-Res, Hi-Res, Double Hi-Res and Super Hi-Res. The pictures are drawn by Ink, in GS/Term's own window, like on a real Apple II.

It needs no new kernel calls (see "Keep the kernel small"). Everything is in userland: the BASIC app, and a few new escape codes that GS/Term understands.

## Paul's decisions

| Question | Decision |
| --- | --- |
| What it is | An Applesoft-compatible BASIC, with graphics |
| App or built in | An APP, run from GS/Term |
| Where pictures go | In the GS/Term window, not a window of their own |
| Starting point | A C port of jsbasic (see below), with its samples as our tests |
| Name | GS/BASIC, run as `gsbasic`, with `basic` as an alias |
| Text width | Three modes: 40 columns, 80 columns and Full (GS/Term's whole window), changed as in Applesoft; `PR#100` for Full |
| Ctrl-C | Stops the program with `BREAK IN <line>`, like Applesoft; `CONT` carries on |
| Super Hi-Res commands | `SHGR` (320 × 200) or `SHGR 640`, `SHCOLOR=` 0 to 15, `SHPLOT x,y` and `SHPLOT x1,y1 TO x2,y2`, `PALETTE n, red, green, blue` (each 0 to 15, as on the IIgs) |

## The starting point: jsbasic

jsbasic is Joshua Bell's Applesoft BASIC in JavaScript: https://github.com/inexorabletash/jsbasic. It has been worked on since 2009. It was archived on 2 Oct 2026, so it won't get any more fixes.

- **Licence:** Apache 2.0. We may port it. We must keep its copyright notice, include the licence, and say in each ported file that we changed it. The sample programs belong to the people who wrote them: check each one before we put it on the disk.
- **What it has:** the core statements, plus GR, COLOR=, PLOT, HLIN, VLIN, SCRN, HGR, HGR2, HCOLOR=, HPLOT, and a few DOS and ProDOS file commands.
- **What it doesn't have:** Double Lo-Res, Double Hi-Res, Super Hi-Res, shape tables, machine code (`&`, `USR`) and most PEEK, POKE and CALL addresses.
- **How it works:** it turns a BASIC program into JavaScript, then runs that. Our C version can't do that. It will turn each line into tokens once, then run the tokens.

The port is a rewrite in C that follows jsbasic's rules closely. Its main file, `basic.js`, is about 2,400 lines.

## How it fits together

```
  GS/BASIC (APP)                         GS/Term
  ──────────────                         ───────
  runs the program                       reads every byte on the console
  keeps the picture's dots   ──bytes──▶  text: draws letters, as now
  sends text and escape codes            graphics codes: draws with Ink
```

- **GS/BASIC owns the picture.** It keeps every dot in its own memory, so `SCRN` and `HSCRN` can read dots back without asking GS/Term.
- **GS/Term only shows the picture.** It keeps its own copy, so it can redraw after a console switch.
- **The serial terminal ignores the graphics codes.** Terminals skip OSC codes they don't know. A program run over serial still works; you just see the text.
- **Bytes, not pixels.** One `HPLOT 0,0 TO 279,191` sends one short code, not 280 dots.

## The screen modes

Each mode is a grid of dots. GS/Term draws each dot as a square block, as large as fits in the window, with the background colour around it.

| Mode | Start with | Dots | Colours |
| --- | --- | --- | --- |
| Text | `TEXT` | 40 × 24, 80 × 24 or Full (see below) | |
| Lo-Res | `GR` | 40 × 48 | 16 |
| Double Lo-Res | `DGR` (new) | 80 × 48 | 16 |
| Hi-Res | `HGR`, `HGR2` | 280 × 192 | 8 (`HCOLOR=` 0 to 7) |
| Double Hi-Res | `DHGR` (new) | 140 × 192 in colour, 560 × 192 in black and white | 16 |
| Super Hi-Res | `SHGR` (new) | 320 × 200, or 640 × 200 | 16 per line, from 4,096 |

- **Mixed mode:** `GR`, `HGR`, `DGR` and `DHGR` show 4 lines of text under the picture, like the Apple II. `POKE -16302,0` turns that off (full screen) and `POKE -16301,0` turns it on again, as on the Apple II.
- **Two pages:** `HGR` draws on page 1 and `HGR2` on page 2, as on the Apple II.
- **The new commands** (`DGR`, `DHGR`, `SHGR`) aren't in Applesoft. Applesoft only ever had `GR` and `HGR`. On a real Apple IIe, Double Lo-Res and Double Hi-Res needed POKEs and machine code, or add-ons such as Beagle Graphics, and Super Hi-Res needed the IIgs toolbox. So these are ours, and a program that uses them won't run on a real Apple II.
- **Drawing in the double modes** uses the usual commands: `COLOR=`, `PLOT`, `HLIN` and `VLIN` in Double Lo-Res, and `HCOLOR=` (0 to 15) and `HPLOT` in Double Hi-Res.
- **Hi-Res colours:** on a real Apple II, colours depend on where a dot is, and they fringe at the edges. We draw each dot in its own colour, as jsbasic does. That is simpler and clearer.

## Text widths

There are three text modes. Letters are drawn as large as fits, so 40 columns has the biggest letters.

| Mode | Size | Turn it on |
| --- | --- | --- |
| 40 columns | 40 × 24 | At start, `PR#0`, or Ctrl-Q in 80 columns (as on the Apple IIe) |
| 80 columns | 80 × 24 | `PR#3`, as on the Apple IIe |
| Full | GS/Term's size (120 × 33 at 1080p) | `PR#100` (ours; a real Apple II has slots 0 to 7 only) |

- `PRINT CHR$(4)"PR#3"` works too, as in ProDOS BASIC.
- Mixed mode keeps the text width: 4 lines of 40, 80 or Full columns.
- GS/Term gets a new code for the text size, so it can draw the bigger letters.

## The new escape codes

GS/BASIC sends graphics as OSC codes: `ESC ] 6464 ; command ST`. (`ST` is `ESC \`.) GS/Term draws them; other terminals skip them.

| Code | Meaning |
| --- | --- |
| `mode;<name>;<mixed>` | Change mode: `text`, `gr`, `dgr`, `hgr1`, `hgr2`, `dhgr`, `shr320` or `shr640`. Mixed is 1 or 0. |
| `clear;<colour>` | Fill the picture with one colour |
| `plot;<x>;<y>;<colour>` | One dot |
| `line;<x1>;<y1>;<x2>;<y2>;<colour>` | A straight line |
| `palette;<line>;<16 colours>` | Super Hi-Res: the colours for one line |
| `show;<page>` | Show Hi-Res page 1 or 2 |
| `text;<columns>;<rows>` | Change the text size: 40 × 24, 80 × 24, or 0 × 0 for Full |

GS/Term already reads OSC codes and skips them (`gsterm.c`, the `OSC` state), so this goes there.

## Files

- **Programs are text files** (`.bas`, type TXT), so GS/Edit can open them. ProDOS kept BASIC programs as tokens (type BAS), but text is easier to read and share.
- **Running a program:** `gsbasic hello.bas`, or `gsbasic` alone for the `]` prompt.
- **Inside BASIC:** `LOAD`, `SAVE`, `RUN`, `LIST`, `NEW` and `CATALOG`, as in ProDOS BASIC.

## Building it, in stages

1. **Text BASIC:** the `]` prompt, line numbers, `PRINT`, `INPUT`, `GET`, `LET`, `IF`, `GOTO`, `GOSUB`, `FOR`, `DIM`, `DATA`, strings and maths. Test it with jsbasic's text samples.
2. **Lo-Res:** the escape codes in GS/Term, then `GR`, `COLOR=`, `PLOT`, `HLIN`, `VLIN` and `SCRN`.
3. **Hi-Res:** `HGR`, `HGR2`, `HCOLOR=`, `HPLOT` and `HSCRN`.
4. **Files:** `LOAD`, `SAVE`, `CATALOG`, and the file commands for programs.
5. **Double Lo-Res and Double Hi-Res.**
6. **Super Hi-Res.**
7. **Later, maybe:** shape tables (`DRAW`, `XDRAW`), sound, and new commands that use Ink (smooth circles, text in any of our fonts).

## Stage 1 done (5 Dec 2026)

`userland/apps/gsbasic.c` (about 3,000 lines), packaged as `/Apps/GS BASIC`, run as `gsbasic` or `basic`. Not committed yet.

- **Lines are kept as tokens.** Keywords become one byte, numbers and strings are stored ready to use, and names become a slot (first two letters and the type, as in Applesoft). The typed text is kept too, for LIST and SAVE.
- **Everything in the text part of the language works:** the statements and functions in jsbasic's table, plus the `]` prompt, LIST, NEW, DEL, CONT, TRACE, ONERR and RESUME (with `PEEK(222)` and `PEEK(218)`), Ctrl-C (`BREAK IN n`, with ONERR able to catch it), `PR#0`, `PR#3`, `PR#100` and Ctrl-Q, and the common PEEK, POKE and CALL addresses (the text window 32 to 37, the keyboard -16384 and -16368, HOME -936 and so on).
- **ProDOS commands**, typed at `]` or printed after `CHR$(4)`: `LOAD`, `SAVE` (`.bas` added if the name has no dot), `RUN name`, `CATALOG`, `BYE`.
- **Graphics statements are understood but answer `?NOT SUPPORTED ERROR`** until stages 2 to 6.
- **Numbers follow Applesoft:** nine digits, E form below .01 or from 1E+09, OVERFLOW above about 1.7E+38, and 0 below about 2.9E-39.
- **Strings made while working out an expression** live in a 64 KB pool that empties before each statement, so the evaluator never frees anything. The stack is only 64 KB, so formulas are limited to 30 levels of brackets (`?FORMULA TOO COMPLEX`).

Tested:

- On the Mac, with a stand-in libgs: all of jsbasic's text-only samples. They run, except three that are right to stop:
  - `pacman` uses `CHR$(286)`.
  - `protonelectron` needs numbers smaller than Applesoft has.
  - `piglatin` waits on a key the test can't press.
- The `quine` sample prints its own listing exactly.
- In QEMU, on a test disk, over serial: typing and listing lines, RUN, Ctrl-C and CONT, INPUT with `?REENTER` and `??`, ONERR, errors, SAVE and CATALOG, `type` reading the saved file, and `RUN` with a file.
- On GS/Term's screen, from screenshots: a demo with INVERSE, VTAB, HTAB and INPUT, then 40 columns, `PR#3` and `PR#100`.

Known:

- **40 columns doesn't show big letters yet.** GS/Term skips the new `text` code until it learns it (stage 2).
- **Programs run much faster than on an Apple II,** so delay loops such as `FOR I = 1 TO 500: NEXT` are almost instant.
- **Names are read as jsbasic reads them.** A name that starts with a keyword breaks, as in Applesoft (`TOTAL` is `TO TAL`). A keyword inside a name is fine (`SCORE` works), which is kinder than Applesoft.
- **`CHR$(4)` starts a ProDOS command anywhere in a line,** not only at the start.
- **The test disk was used for all tests.** `hard-disk.img` hasn't been updated, because QEMU had it open.

## Open questions

None yet.
