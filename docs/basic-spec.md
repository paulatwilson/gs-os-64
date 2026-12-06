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
| Shape of the screen | Like an Apple II: text and pictures fill the same wide box. 40-column letters are twice as wide as 80-column ones, and Lo-Res dots are wider than tall (5 Dec 2026) |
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

Each mode is a grid of dots. The picture fills the same box as the text, like an Apple II screen, so dots aren't always square: Lo-Res dots are wider than tall, as on an Apple II (Paul's choice, 5 Dec 2026).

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
| `draw;<page>` | Which picture `clear`, `plot` and `line` draw on: 0 Lo-Res, 1 or 2 a Hi-Res page. Lets a program draw on a page that isn't showing (6 Dec 2026) |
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

- **40 columns doesn't show big letters yet.** GS/Term skips the new `text` code until it learns it (stage 2). *Done in stage 2.*
- **Programs run much faster than on an Apple II,** so delay loops such as `FOR I = 1 TO 500: NEXT` are almost instant.
- **Names are read as jsbasic reads them.** A name that starts with a keyword breaks, as in Applesoft (`TOTAL` is `TO TAL`). A keyword inside a name is fine (`SCORE` works), which is kinder than Applesoft.
- **`CHR$(4)` starts a ProDOS command anywhere in a line,** not only at the start.
- **The test disk was used for all tests.** `hard-disk.img` hasn't been updated, because QEMU had it open.

## Stage 2 done (5 Dec 2026)

Lo-Res works, in GS/Term and from BASIC. Not committed yet.

**GS/Term** (`gsterm.c`) now reads `ESC ] 6464` codes:

- **`text;<cols>;<rows>`:** 80 × 24 letters as big as fit; 40 × 24 the same letters twice as wide, so both fill the same box (1,792 × 1,080 at 1080p). `0;0` goes back to Full. The text that still fits is kept, so a program's output stays on screen after it ends.
- **`mode;text|gr;<mixed>`, `clear`, `plot` and `line`:** the picture fills the text's box. Mixed mode shows the bottom 4 text rows. Other modes are skipped for now.
- **Each console keeps its own copy** of its picture and text size. GS/Term spots the kernel's redraw (which it sends when another console comes to the front) and switches to that console's copy. The task menu and other pop-ups use the second screen, which is always Full, with no picture.
- **It keeps up with a flood of dots:** it redraws only the dots that changed, sends only those parts to the screen, draws at most once a frame, and reads 16 KB at a time. Before this, it fell behind, and the kernel's redraws kept cutting in.

**GS/BASIC** (`gsbasic.c`):

- **`GR`, `COLOR=`, `PLOT`, `HLIN`, `VLIN` and `SCRN`,** as in jsbasic. The 40 × 48 dots are kept in BASIC, so `SCRN` reads them back. `GR` clears to black and leaves the bottom 4 lines for text. `TEXT` goes back to text.
- **The display switches:** `POKE` or `PEEK` of -16304 (picture), -16303 (text), -16302 (full) and -16301 (mixed).
- **Leaving BASIC** turns the picture off and goes back to Full.

Tested:

- On the Mac (sanitisers on): jsbasic's Lo-Res samples, with their codes played back into a picture. The turtle and heart pictures come out right. `SCRN`, `COLOR=` above 15 and the range errors match jsbasic.
- In QEMU on a test disk, from screenshots: a test picture (16 colour bars and a circle), full screen and back to mixed, the turtle sample, `PR#3` with a picture, a new shell (Ctrl-E) and back (Ctrl-N) while a program draws (the picture comes back), the task menu over a picture, Ctrl-C during a flood of random dots (`BREAK IN 20` shows), `ONERR` catching Ctrl-C, BYE, and `gsbasic hello.bas` from the shell (its output stays).
- Rod's Color Pattern (millions of dots): GS/Term keeps up; no kernel redraws while it runs.

Known:

- **The kernel's copy buffer for GS/Term (16 KB) is the same size as each console's record (16 KB).** If GS/Term ever falls behind, the redraw that follows can overflow it again. GS/Term keeps up now, but making `MIRROR` bigger in `console.c` (64 KB) would be a safer margin. Not changed: it's the kernel.
- **After a kernel redraw, a console's record may start part-way through a code,** and old codes such as the scroll area may be gone. Rare now that GS/Term keeps up. *Fixed in stage 3: GS/BASIC sends the scroll area and cursor again every 8 KB.*
- **Over serial, the dots aren't shown,** only the text (as planned).

## Stage 3 done (6 Dec 2026)

Hi-Res works, in GS/Term and from BASIC. Not committed yet.

**Paul's choice (6 Dec 2026):** GS/Term keeps both Hi-Res pages, so a program can draw on one while the other shows, and flipping is instant. A new code, `draw;<page>`, says which page the dots go on.

**GS/Term** (`gsterm.c`):

- **`mode;hgr1` and `mode;hgr2`:** 280 × 192 dots in the same box as the text, in jsbasic's 8 colours. Mixed mode shows the bottom 4 text rows, as for Lo-Res.
- **Three pictures per console,** each made when first used: Lo-Res and the two Hi-Res pages. `draw;<n>` picks the one that `clear`, `plot` and `line` change. Dots drawn on a hidden page aren't drawn on the screen until it shows.
- **`show;<page>` and page flips:** flipping between Hi-Res pages draws the dots again without clearing the screen.
- **Lines follow jsbasic's steps exactly,** so `HSCRN` in BASIC gives the dots you see (checked on 200,000 random lines).
- **Faster screen updates:** each run of changed dot rows goes to the screen in one call, not one call per row. Each call waits on the graphics card, and Hi-Res has 192 rows: before this, GS/Term fell behind 3 times in 15 seconds of string art; now it doesn't fall behind.

**GS/BASIC** (`gsbasic.c`):

- **`HGR`, `HGR2`, `HCOLOR=`, `HPLOT` (with `TO`, and `HPLOT TO`) and `HSCRN`,** as in jsbasic. Both pages' dots are kept in BASIC. `HPLOT x1,y1 TO x2,y2` sends one `line` code. `HGR` clears page 1 and shows it with 4 text lines; `HGR2` clears page 2 and shows it full screen.
- **The switches:** -16300 and -16299 (page 1 or 2), -16298 and -16297 (Lo-Res or Hi-Res), `PEEK` and `POKE 230` (the page HPLOT draws on: 32 or 64), and reading the display state at -16358 to -16355 (49178 to 49181).
- **The CALLs jsbasic has:** -3100 (show Hi-Res page 1, full), -3086 (clear to black), -3082 (clear to the HCOLOR).
- **After a console switch, text lands in the right place.** The kernel plays back a console's last 16 KB when it comes to the front again. A flood of dots left no cursor or scroll area in it, so `BREAK IN` went to the top row, under the picture. GS/BASIC now sends the scroll area and cursor again every 8 KB of dot codes.

Tested:

- On the Mac (sanitisers on): all 90 of jsbasic's samples run to the end or are cut short (endless loops), with no sanitiser errors. The Hi-Res samples' codes, played back as GS/Term does, give the right pictures (Boy's Surface, Mandelbrot, string art, Sierpinski). Page flipping with `POKE 230` and the page switches. The unit tests' Hi-Res and display-state checks pass.
- In QEMU on a test disk, from screenshots: a test picture (colour bars, a circle from `HPLOT TO`, a triangle) with `HSCRN` and `PEEK(230)` below it; 60 page flips while drawing on the hidden page; Boy's Surface (full screen); endless string art for 15 seconds (no kernel redraws), a new shell (Ctrl-E) and back (Ctrl-N) while it draws (the picture comes back), then Ctrl-C (`BREAK IN 100` shows under it); Rod's Lo-Res pattern still keeps up.

Known:

- **Samples that still stop, as in jsbasic:** `randommaze` (machine code at `CALL 1002`), `wizardscastle` (`DEFINT` isn't Applesoft), `pacman` and `protonelectron` (see stage 1).
- **Unit test gaps from stage 1, not fixed yet:** `ON -0.1 GOTO` should give `?ILLEGAL QUANTITY` (it falls through), and `READ` of a word into a number variable should give `?TYPE MISMATCH` (it gives `?SYNTAX ERROR`, which is what a real Apple II does). `PEEK(49182)` and `PEEK(49183)` (MouseText and 80 columns) aren't there.
- **The kernel's copy buffer (16 KB)** is unchanged. GS/Term keeps up in every test now, and GS/BASIC's resent settings cover a replay, so a bigger `MIRROR` is a safety margin only.

## Open questions

None yet.
