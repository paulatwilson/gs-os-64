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
| `mode;<name>;<mixed>` | Change mode: `text`, `gr`, `dgr`, `hgr1`, `hgr2`, `dhgr`, `dhgrbw`, `shr320` or `shr640`. Mixed is 1 or 0. |
| `clear;<colour>` | Fill the picture with one colour |
| `plot;<x>;<y>;<colour>` | One dot |
| `line;<x1>;<y1>;<x2>;<y2>;<colour>` | A straight line |
| `shr;<offset>;<hex>` | Super Hi-Res: bytes into GS/Term's copy of bank $E1's $2000 to $9FFF, from offset (0 is $2000). Dots, each line's control byte and the 16 palettes are all there, so GS/Term shows them as a IIgs does. Up to 160 bytes a code (6 Dec 2026; this takes the place of a `palette` code) |
| `show;<page>` | Show Hi-Res page 1 or 2 |
| `draw;<page>` | Which picture `clear`, `plot` and `line` draw on: 0 Lo-Res, 1 or 2 a Hi-Res page, 3 Double Lo-Res, 4 Double Hi-Res in colour (140 wide), 5 Double Hi-Res one dot at a time (560 wide; colour 0 is off, any other on), 6 Super Hi-Res in 320 dots, 7 Super Hi-Res in 640 dots (colours 0 to 3). Lets a program draw on a page that isn't showing (6 Dec 2026) |
| `text;<columns>;<rows>` | Change the text size: 40 × 24, 80 × 24, or 0 × 0 for Full |

GS/Term already reads OSC codes and skips them (`gsterm.c`, the `OSC` state), so this goes there.

## Files

- **Programs are text files** (`.bas`, type TXT), so GS/Edit can open them. ProDOS kept BASIC programs as tokens (type BAS), but text is easier to read and share.
- **Running a program:** `gsbasic hello.bas`, or `gsbasic` alone for the `]` prompt.
- **Inside BASIC:** `LOAD`, `SAVE`, `RUN`, `LIST`, `NEW` and `CATALOG`, as in ProDOS BASIC.
- **Data files, pictures and the rest** (stage 4, Paul's choice of the three options, 6 Dec 2026): ProDOS BASIC's file commands, with `BSAVE` and `BLOAD` for pictures. See "Stage 4 done".

## Building it, in stages

1. **Text BASIC:** the `]` prompt, line numbers, `PRINT`, `INPUT`, `GET`, `LET`, `IF`, `GOTO`, `GOSUB`, `FOR`, `DIM`, `DATA`, strings and maths. Test it with jsbasic's text samples.
2. **Lo-Res:** the escape codes in GS/Term, then `GR`, `COLOR=`, `PLOT`, `HLIN`, `VLIN` and `SCRN`.
3. **Hi-Res:** `HGR`, `HGR2`, `HCOLOR=`, `HPLOT` and `HSCRN`.
4. **Files:** `LOAD`, `SAVE`, `CATALOG`, and the file commands for programs.
5. **Double Lo-Res and Double Hi-Res.**
6. **Super Hi-Res.**
7. **Later, maybe:** shape tables (`DRAW`, `XDRAW`; *done 6 Dec 2026*), sound, and new commands that use Ink (smooth circles, text in any of our fonts).

## Stage 1 done (5 Dec 2026)

`userland/apps/gsbasic.c` (about 3,000 lines), packaged as `/Apps/GS BASIC`, run as `gsbasic` or `basic`. Committed in b5f86c5.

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

Lo-Res works, in GS/Term and from BASIC. Committed in ed9455a.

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

Hi-Res works, in GS/Term and from BASIC. Committed in 4a08675.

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
- **Unit test gaps from stage 1** (*fixed in stage 4*): `ON -0.1 GOTO` should give `?ILLEGAL QUANTITY` (it falls through), and `READ` of a word into a number variable should give `?TYPE MISMATCH` (it gives `?SYNTAX ERROR`, which is what a real Apple II does). `PEEK(49182)` and `PEEK(49183)` (MouseText and 80 columns) aren't there.
- **The kernel's copy buffer (16 KB)** is unchanged. GS/Term keeps up in every test now, and GS/BASIC's resent settings cover a replay, so a bigger `MIRROR` is a safety margin only.

## Stage 4 done (6 Dec 2026)

Files work, as in ProDOS BASIC, all in `gsbasic.c`. Committed in 6324e09.

**Paul's choice (6 Dec 2026):** option 3 of 3: the program commands, data files, and `BSAVE` and `BLOAD` for pictures.

The commands are typed at `]` or printed after `CHR$(4)`. Names are found from the prefix (the current folder), as in the shell.

| Command | What it does |
| --- | --- |
| `LOAD`, `SAVE`, `RUN name` | As in stage 1 |
| `CHAIN name` | Runs another program and keeps the variables |
| `-name` | Runs a program |
| `OPEN name[,Ln]` | Opens a data file, and makes it if it's new. `,L` gives it records of that length |
| `READ name[,Rn][,Bn]` | `INPUT` and `GET` now read the file. `,R` picks a record |
| `WRITE name[,Rn][,Bn]` | `PRINT` (and `LIST`) now write to the file |
| `APPEND name` | Opens a file at its end |
| `POSITION name,Rn` | Skips n lines |
| `FLUSH [name]`, `CLOSE [name]` | Writes the file to the disk; `CLOSE` also closes it. No name: all files |
| `BSAVE name,Aaddr,Llength` | Saves memory: `BSAVE PIC,A$2000,L$2000` saves Hi-Res page 1 (type BIN) |
| `BLOAD name[,Aaddr]` | Loads it back. With no `A`: a file of 1 KB or less goes to Lo-Res, a bigger one to Hi-Res page 1 |
| `CATALOG [folder]` | Now with sizes and dates (and times in 80 columns); `*` marks a locked file |
| `PREFIX [folder]` | Shows or changes the current folder |
| `CREATE name[,Ttype]` | Makes a folder, or with `,T` an empty file of that type |
| `DELETE`, `RENAME old,new`, `LOCK`, `UNLOCK` | As ProDOS |
| `MON C,I,O`, `NOMON` | Shows commands, lines read from files, and lines written |
| `PR#4`, `IN#4` | The clock, as jsbasic's ThunderClock: `INPUT "#";MO,DW,DT,HR,MN,S` |

How it works:

- **Data files are text files** (type TXT), one line for each `PRINT`, so GS/Edit can open them. Lines can end with Return, a new line or both.
- **An open file is kept whole in memory,** as jsbasic does, because GS/OS writes a file only when it's closed. It's written to the disk by `CLOSE`, `FLUSH`, `RUN`, `BYE`, or when the program ends. Up to 8 files can be open, as in ProDOS.
- **Errors are ProDOS's,** with its numbers for `PEEK(222)`: `PATH NOT FOUND` (6), `END OF DATA` (5), `FILE LOCKED` (10), `DUPLICATE FILE NAME` (19) and so on. They print without `?` and `ERROR`, as in ProDOS, and `ONERR` catches them. An error also ends `READ`, `WRITE`, `PR#4` and `IN#4`, so the message shows on the screen.
- **`OPEN`, `READ`, `WRITE`, `APPEND` and `POSITION` are for programs,** as in ProDOS: typed at `]` they give `NOT DIRECT COMMAND`. Typed at `]`, `READ` is BASIC's own.
- **Pictures are kept as Apple II memory:** Lo-Res at $400 to $7FF, Hi-Res pages at $2000 and $4000. So `PEEK` and `POKE` there read and change dots, and a Hi-Res picture saved on a real Apple II (`BSAVE`d from $2000, 8 KB) loads.
- **Hi-Res colours follow the Apple II when saved.** We keep a colour for each dot, but an Apple II byte holds 7 dots and one colour bit. So a green dot is saved only on an odd column, and a violet one only on an even column. Loading back, two lit dots side by side are white, a lone dot takes its column's colour, and a dark dot between two dots of one colour takes that colour, so filled shapes stay solid. A thin white line on black comes back in green and violet dots, as on an Apple II.
- **Ctrl-D commands now run when the `PRINT` ends.** Before, `PRINT CHR$(4);"CATALOG"` waited for the next Return.

Also:

- **The three gaps from stage 1 are fixed:** `ON -0.1 GOTO` gives `?ILLEGAL QUANTITY`, `READ` of a word into a number gives `?TYPE MISMATCH` (as jsbasic; a real Apple II says `?SYNTAX`), and `PEEK(49182)` and `PEEK(49183)` read MouseText and 80 columns.
- **The Apple IIe's 80-column codes,** as jsbasic: in 80 columns and Full, `CHR$(14)` normal, `CHR$(15)` inverse, `CHR$(25)` cursor to the top left, `CHR$(26)` clears the line, and `CHR$(27)` and `CHR$(24)` turn MouseText on and off. We've no MouseText pictures, so letters still show as letters.

Tested:

- On the Mac (sanitisers on, a stand-in libgs with real files): all 262 of jsbasic's unit tests pass, the DOS tests included. All 90 samples give the same results as in stage 3, with no sanitiser errors. The samples that read files work: `readsector` (the star map), `basic` (options 13 and 19), and `thunderclock`.
- My own tests: `CREATE`, `PREFIX`, `POSITION`, `GET` from a file, `LIST` into a file, `RENAME`, `LOCK` (and `DELETE` of a locked file gives 10), a missing folder (6), Lo-Res and Hi-Res `BSAVE` and `BLOAD` with `PEEK`, `POKE`, `SCRN` and `HSCRN`, `CHAIN` keeping a variable, `MON`, `SAVE` and `LOAD`, and errors typed at `]`.
- In QEMU on a test disk, from screenshots: a program draws colour bands and a circle, `BSAVE`s it, clears the screen, `BLOAD`s it back, writes and reads a scores file; then `CATALOG` in 80 columns and `DELETE` of a missing file.

Known:

- **`BLOAD` with no `A` guesses the address** from the size: ProDOS keeps the address with the file, and GS/OS has nowhere to keep it.
- **`BSAVE` saves zeros outside picture memory:** only pictures are kept as Apple II memory.
- **The text page isn't in memory:** `PEEK` and `POKE` at $400 to $7FF read and change Lo-Res dots, not letters.
- **`RENAME` onto a file that exists gives `DUPLICATE FILE NAME`,** as in ProDOS (jsbasic overwrites it). jsbasic's unit tests leave a `DATA2` file, so they pass only once in a folder.

## Stage 5 done (6 Dec 2026)

Double Lo-Res and Double Hi-Res work, in GS/Term and from BASIC. The code is in 29512f4.

**Paul's choices (6 Dec 2026):** the double pictures are kept as Apple IIe memory, aux included, so `PEEK`, `POKE`, `BSAVE` and `BLOAD` work on them. Black and white is picked with the IIgs's switch, `POKE 49185,128` (`POKE 49185,0` for colour), and with two easy words, `DHGR` and `DHGRBW`.

| Command | What it does |
| --- | --- |
| `DGR` | Double Lo-Res, 80 × 48, cleared, with 4 text lines. `COLOR=`, `PLOT`, `HLIN`, `VLIN` and `SCRN` then use 80 columns |
| `DHGR` | Double Hi-Res in colour, 140 × 192, cleared, with 4 text lines. `HCOLOR=` is 0 to 15 (the Lo-Res colours); `HPLOT` and `HSCRN` use 140 columns |
| `DHGRBW` | The same picture in black and white: 560 × 192. `HCOLOR=0` is black, any other white. `HSCRN` gives 0 or 15 |
| `POKE 49185,128` / `0` | Black and white or colour, as the IIgs's switch. `PEEK(49185)` reads it |
| `POKE -16290,0` / `-16289,0` | Double on or off, as the IIe's AN3 switch, for the picture showing |
| `POKE 49153,0` / `49152,0` | 80STORE on or off. With it on, `POKE -16299,0` makes `PEEK` and `POKE` reach aux memory and `-16300` main, as on a IIe. `DGR` and `DHGR` turn it on; `GR`, `HGR` and `HGR2` turn it off. `PEEK(49176)` reads it |
| `BSAVE name` | Ours: with no `A` and `L`, saves the picture showing. Double ones are aux, then main: 2 KB for Double Lo-Res, 16 KB for Double Hi-Res (the usual IIe file) |
| `BLOAD name` | With no `A`, a 2 KB file loads as Double Lo-Res and a 16 KB file as Double Hi-Res |

How it works:

- **Memory is shared as on a IIe.** Double Lo-Res's odd columns are the Lo-Res picture (main $400) and its even columns are aux $400. Double Hi-Res's main half is Hi-Res page 1 ($2000), and its other half is aux $2000. So `GR` after `DGR` shows the odd columns, as on a IIe.
- **Double Hi-Res colours:** 4 dots make one colour. Colour N lights dot d of the 4 when bit (d + 1) mod 4 of N is set, so magenta (1) is the 4th dot (aux byte $08) and dark blue (2) the 1st, as in the Apple IIe's tables. This keeps the Lo-Res colour numbers.
- **Aux Lo-Res** keeps each colour turned one bit right, as a IIe shows it.
- **Hi-Res bytes now always come back as they went in.** A dark dot filled in between two coloured dots now keeps its own byte's top bit. Before, a rare byte could change its top bit when read back. This makes Double Hi-Res's main half exact.
- **GS/Term** keeps Double Lo-Res (80 × 48) and Double Hi-Res (140 × 192 colours, shown as colours or as 560 black and white dots), made when first used. A picture that shares memory with another (Lo-Res and Double Lo-Res, Hi-Res page 1 and Double Hi-Res) is sent again only when it shows after the other has changed.

Tested:

- On the Mac (sanitisers on): all 262 unit tests pass and all 90 samples give the same results as in stage 4, with no sanitiser errors.
- My own tests: `SCRN`, `HSCRN`, aux and main `PEEK`, `POKE 49185`, 80STORE, `BSAVE` and `BLOAD` of both double pictures, `CALL -3082` in Double Hi-Res, `HCOLOR=12` in Hi-Res (gives `?ILLEGAL QUANTITY`). 3,000 random `POKE`s each into Hi-Res and into Double Hi-Res (main and aux) all `PEEK` back the same, except the unused 8 bytes in every 128, as before.
- In QEMU on a test disk, from screenshots: Double Hi-Res colour bars (all 16), a circle and lines; Double Lo-Res stripes; 70 lines in black and white at 560 dots; and a Double Hi-Res picture `BSAVE`d, cleared and `BLOAD`ed back.

Known:

- **The aux Lo-Res colour turn** (right, not left) is from memory of IIe tables; no source we found confirms it. If a real IIe Double Lo-Res file loads with wrong colours, swap `ror4` and `rol4` in `gsbasic.c`.
- **Not tested yet:** switching consoles while a double picture shows.
- **Double Hi-Res has one page.** A IIe's page 2 ($4000 aux and main) isn't there. Black and white applies only to Double Hi-Res (a IIgs shows every mode in black and white).
- **Colours don't fringe** at the edges, as with Hi-Res.

## Stage 6 done (6 Dec 2026)

Super Hi-Res works, in GS/Term and from BASIC.

**Paul's choice (6 Dec 2026):** `PEEK` and `POKE` take IIgs addresses past 64 KB, so Super Hi-Res is reached at bank $E1, as on a IIgs. `BSAVE` and `BLOAD` work there too, and with no address they save and load the 32 KB picture file.

| Command | What it does |
| --- | --- |
| `SHGR` | Super Hi-Res, 320 × 200, cleared, with 4 text lines. Every line uses palette 0, set to the IIgs's usual 16 colours |
| `SHGR 640` | The same, 640 × 200. Palette 0 is the IIgs's usual 640 colours: each dot is 0 to 3, and which 4 colours those are changes along the line (black, blue, yellow, white, then black, red, green, white), so colours mix as on a IIgs |
| `SHCOLOR=` | 0 to 15 (0 to 3 after `SHGR 640`) |
| `SHPLOT x,y`, `SHPLOT x,y TO x,y`, `SHPLOT TO x,y` | Dots and lines, as `HPLOT` |
| `PALETTE n,r,g,b` | Colour n of palette 0; red, green and blue are 0 to 15. The picture changes colour at once, as on a IIgs |
| `PEEK(14753792)`, `POKE 14753792,v` | Bank $E1, $2000: the first dots. Control bytes from 14785792 ($E19D00), palettes from 14786048 ($E19E00). Banks $00 and $E0 are main memory, $01 and $E1 aux (only their pictures are kept) |
| `POKE 49193,193` / `1` | Super Hi-Res on or off, as the IIgs's NEWVIDEO switch. `PEEK(49193)` reads it. `TEXT`, `GR`, `HGR` and the others turn it off |
| `BSAVE name` | With Super Hi-Res showing: the 32 KB picture file, type PIC |
| `BLOAD name` | A 32 KB file loads into Super Hi-Res. `BLOAD name,A$E12000` works too, and `BSAVE name,A$E12000,L$8000` |

How it works:

- **BASIC keeps the 32 KB as bytes**, and so does GS/Term (one copy per console, made when first used). Every change goes to GS/Term as it's made, as `shr` codes of up to 160 bytes. A whole picture is about 70 KB of codes.
- **Each line is shown as its control byte says:** 320 or 640 dots, and which palette. So a real IIgs picture shows right, even one that mixes 320 and 640 lines. GS/Term shows it 640 dots wide.
- **The palette** changes the whole picture at once, so a program can cycle colours.

Tested:

- On the Mac (sanitisers on): all 262 unit tests pass and all 90 samples give the same results as in stage 5, with no sanitiser errors.
- My own tests: `SHPLOT` dots read back with `PEEK`, `PALETTE` bytes, control bytes, `SHCOLOR=4` after `SHGR 640` (`?ILLEGAL QUANTITY`), `SHGR 300` (the same), `BSAVE` and `BLOAD` with and without addresses, aux memory through bank $01 and $E1, and `POKE 49193`.
- In QEMU on a test disk, from screenshots: 320 colour bars and a circle; `PALETTE` changing two colours at once; 640 lines and colours; a picture `BSAVE`d, then `BLOAD`ed from text and shown with `POKE 49193,193`; 100 lines switched to 640 by their control bytes. Switching consoles (Ctrl-E, then Ctrl-N) keeps Super Hi-Res and Double Hi-Res pictures.

**Fixed after stage 6 (6 Dec 2026):** after a console switch, a text line under a picture could be lost. The kernel plays back a console's last 16 KB, and a lot of drawing pushed the text out of it. Now BASIC keeps a copy of the text on screen, and every 8 KB of picture codes it clears the text and sends it again. Clearing starts the kernel's record afresh, so the record always holds the whole text. GS/Term keeps each console's pictures itself. Tested in QEMU: the Super Hi-Res test that lost a line keeps it now.

Known:

- **Aux Double Hi-Res and Super Hi-Res are kept apart.** On a real IIgs they share bank $E1's $2000 to $3FFF.
- **Fill mode** (bit 5 of a line's control byte) isn't drawn.
- **No packed pictures:** only the plain 32 KB file loads (not PNT, type $C0).

## Stage 7, part 1 done: shape tables (6 Dec 2026)

**Paul's choice (6 Dec 2026):** shape tables first, then sound and Ink commands later, if at all.

| Command | What it does |
| --- | --- |
| `DRAW n [AT x,y]` | Draws shape n of the table, in the `HCOLOR`, on the Hi-Res page `HPLOT` uses. With no `AT`, it starts where the last dot was |
| `XDRAW n [AT x,y]` | The same, but flips each dot, so a second `XDRAW` takes it away again |
| `ROT=` | 0 to 255; turns the shape in 64ths of a circle |
| `SCALE=` | 0 to 255; each move is made that many times (0 is 256). It starts at 1 |
| `SHLOAD name` | Ours reads a file (Applesoft read a tape). The table goes just under $9600, and $E8 and $E9 point at it |
| `PEEK(234)` | How many dots the last `DRAW` or `XDRAW` found already lit |

How it works:

- **Main memory that isn't a picture is now kept as plain bytes** (64 KB). So a table can be `POKE`d, `BLOAD`ed (as `BLOAD SHAPES,A$6000`) or `SHLOAD`ed, and `PEEK` and `BSAVE` read it back. Before, those bytes were lost.
- **The table is found as in Applesoft:** its address at $E8 and $E9, `SCALE=` at $E7, `ROT=` at $F9. The table is laid out as Applesoft's, so real shape files work.
- **Dots change the page's bytes as Applesoft does:** `DRAW` sets the dot's bit and the byte's top bit to the `HCOLOR`; `XDRAW` flips them. So a one-dot-wide line shows the colour of its column, as on an Apple II.
- **`ROT=` in quarter turns (0, 16, 32, 48) is exact.** In between, each step goes along and sometimes to the side, by the angle's cosine and sine. At small scales they look like the nearest quarter turn, as on an Apple II, but the dots may not match a real one exactly.
- **Moves past the edge wrap** to the other side.

Tested:

- On the Mac (sanitisers on): all 262 unit tests pass and all 90 samples give the same results as in stage 6, with no sanitiser errors.
- My own tests: the Apple II manual's square shape; `DRAW` twice (120 hits); `XDRAW` twice leaves the page empty; `ROT=16`; `SCALE=0`; `DRAW 2` with one shape (`?ILLEGAL QUANTITY`); `BSAVE` of the table and `SHLOAD` of it.
- In QEMU on a test disk, from screenshots: 16 shapes in 16 turns and colours, big ones at `SCALE=12`, an `XDRAW` pair that cancels. Switching consoles (Ctrl-E, then Ctrl-N) keeps the picture.

Known:

- **Shapes draw only on Hi-Res**, not Double or Super Hi-Res, as in Applesoft.
- **`STORE`, `RECALL` and `&` still answer `?NOT SUPPORTED ERROR`** (tape and machine code).

## Stage 7, part 2 done: the Apple II speaker (6 Dec 2026)

**Paul's choice (6 Dec 2026):** sound in three parts: the Apple II way (the speaker), the IIgs way (the Ensoniq chip, through its addresses), then new commands on top. Only system programs may play sound, so GS/Term plays it for BASIC. The kernel got one small change for this: `gs_sound_add` (the `GS_SOUND_MORE` flag) adds samples to the end of the sound playing, so a stream has no gaps (1688bb5).

| What | What it does |
| --- | --- |
| `PEEK(-16336)`, `POKE -16336,0` (or 49200) | Clicks the speaker |
| `CHR$(7)`, `CALL -198`, errors | The bell: 1,000 Hz for 0.1 s, as an Apple II's |

How it works:

- **Clicks are timed by a pretend Apple II clock,** because we run far faster than an Apple II. Each statement takes 1 ms of it, as in Applesoft, and a second click in one statement 0.2 ms more. So a click loop gives about the note it gave on an Apple II (`X = PEEK(-16336): NEXT` is about 227 Hz).
- **Clicks close together make a burst,** sent to GS/Term as `click;<id>;<more>;<gap>x<count>,...`. A burst ends after 0.1 s of the clock with no click, or when the program waits for a key or ends. While clicking, the program can't run more than 0.3 s ahead of the sound.
- **GS/Term makes the samples** (48,000 a second): the speaker moves one way, then the other, at each click, and drifts back to the middle in between. It adds a quarter of a second at a time to what's playing.
- **The id** goes up with every code (the time in ms, times 1000). The kernel plays a console's output again when it comes back to the front; GS/Term skips ids it has had, and ids over a second old.

Tested:

- On the Mac (sanitisers on): all 262 unit tests pass and all 90 samples give the same results as before, with no sanitiser errors.
- In QEMU, with the sound written to a WAV file and measured: a `PEEK` loop at about 227 Hz for 0.9 s, the bell at 1,000 Hz for 0.1 s, and three notes made with delay loops.

Known:

- **Machine-code tone routines** (`POKE`d in, then `CALL 768`, say) don't sound: we have no 6502.
- **Only the console in front is heard.**

## Stage 7, part 3 done: the IIgs's Ensoniq chip (6 Dec 2026)

**Paul's choice (6 Dec 2026):** BASIC keeps a copy of the chip and sends GS/Term only the changes; GS/Term makes the sound.

A program reaches the chip as on a IIgs, through the Sound GLU:

| Address | What it does |
| --- | --- |
| 49212 ($C03C) | Control: bit 6 the chip's 64 KB memory (else its registers), bit 5 the address goes up by one after each byte, bits 0-3 the volume |
| 49213 ($C03D) | Data. A read gives the byte fetched by the read before, as on a IIgs (so the first read after setting the address is spare) |
| 49214, 49215 | The address, low and high |

The chip's rules (32 voices, wave tables of 256 bytes to 32 KB, free-run, one-shot and swap, a 0 byte stopping a voice) are in `userland/include/ensoniq.h`, which BASIC and GS/Term both use, so they agree. They follow MAME's es5503, written again.

How it works:

- **BASIC's copy runs by the clock,** brought up to time when it's read or written. So a program can see a one-shot voice stop (bit 0 of its control register).
- **GS/Term gets `doc` codes:** registers written (sent at the end of each statement), memory bytes (sent before the next register, as they make no sound alone), and the volume. Each console has its own chip in GS/Term, made when first used; only the front console's plays.
- **Changing consoles:** GS/Term only sees the console in front. While ours isn't, BASIC sends nothing; when it comes back (checked when keys are read), it sends the registers and the changed memory again.
- **GS/Term mixes the chip and the clicks** in pieces of 20 ms, about 0.12 s ahead.

Tested:

- On the Mac (sanitisers on): all 262 unit tests pass and all 90 samples give the same results as before, with no sanitiser errors. My own test: a wave written and read back, a voice started and stopped, a one-shot voice stopping by itself.
- In QEMU, with the sound written to a WAV file and measured: a triangle wave at 440 Hz, then 440 and 554 Hz together (a chord). Quiet while another console was in front, playing again when it came back. A one-shot voice ended by itself.

Known:

- **Sync mode plays as free-run, the output channels are mixed into one,** and interrupts can only be read (`$E0`), as BASIC has no way to take them.
- **Up to about 0.12 s late,** as GS/Term keeps that much waiting to play.

## Stage 7, part 4: new sound commands (to do)

**Paul's choice (6 Dec 2026):** both kinds, simple commands first (as `WAVE`, `NOTE`, `VOLUME`), then a tune command on top (as `PLAY "C D E"`). `POKE` and `PEEK` at 49212 to 49215 stay, and the new commands go through the same chip, so programs can mix the two.

**Paul's choices for the simple commands (6 Dec 2026):**

- **Voices:** `WAVE v,"SINE"` picks a voice's sound, `NOTE v,pitch,length` plays it, `VOLUME v,n` sets its loudness. Voices 1 to 32 are the chip's 32 voices (0 to 31), so `NOTE` and `POKE` share them.
- **Pitch:** a string is a note name (`"A4"`, `"C#5"`, `"Bb3"`), a number is Hz.
- **Length:** in hundredths of a second.
- **Plays on:** `NOTE` starts the note and the program goes on, so notes on several voices make a chord. `PAUSE n` waits n hundredths (`WAIT` is taken by Applesoft).
- **Waves:** `SINE`, `SQUARE`, `SAW`, `TRIANGLE`, `NOISE`, or a number: the address in the chip's memory of a wave you `POKE`d yourself. The 5 waves are one table each (256 bytes) at the top of the chip's memory, shared by all voices.

**The simple commands are done (6 Dec 2026, not committed yet):** `WAVE`, `NOTE`, `VOLUME` and `PAUSE`, in "Sound: our own commands" in `gsbasic.c`. The waves sit at `$EC00` up (`NOISE`, 4 KB, at `$F000`), written when first used, and again if a `POKE` writes over them. A voice with no `WAVE` plays `SINE`, at volume 12. `NOTE` picks the chip's resolution so the pitch is as exact as it can be. Notes are stopped on time by the statements (every 8th checks), by `PAUSE`, and while keys are waited for.

Tested: on the Mac, all 90 samples and the 262 unit tests the same as before, no sanitiser errors. In QEMU: C4, E4, G4, C5 in turn, a chord of three waves, noise, and 440 Hz, all at the right pitch.

Found: **notes sound about 0.1 to 0.3 s longer than asked,** so short gaps between notes vanish. The cause is the kernel's clock: in QEMU, `gs_uptime` runs about 20% slow (a 20 s `PAUSE` took 24.2 s by the Mac's clock; notes of 0.5 to 4 s came out 1.27 times as long). `timer_ms` counts ticks, and each tick is set from when the last was handled, so lateness adds up. The sound itself plays in real time, so it outlasts the notes. Passed to the kernel session (6 Dec 2026). With its `timer.c` change (not committed when tested), a 4 s tune took 4.1 s.

**`PLAY` is done (6 Dec 2026). Paul's choices:** music letters, as in GW-BASIC and QBasic, and the tune plays while the program goes on.

- `PLAY v,"T120 O4 L8 C D E C"`: notes `A` to `G` with `#`, `+` or `-`, a length after each (1 to 64, `4` a quarter) and dots; `N n` (1 to 84, C0 up; 0 a rest); `R n` or `P n` a rest; `L n` the length from now on; `O n` (0 to 8), `>` and `<`; `T n` (32 to 255 quarters a minute); `MN`, `ML`, `MS` (7/8, all or 3/4 of each note sounds). `MF` and `MB` do nothing. Octaves match `NOTE`: `O4 C` is `"C4"`, middle C.
- A `PLAY` on a voice still playing waits its turn. Octave, length, tempo and style carry on from one `PLAY` to the next on that voice.
- The whole tune is checked first, so a mistake is an `ILLEGAL QUANTITY ERROR` at the `PLAY`, not halfway through.
- Notes are timed from where the last one should have started, not from when it was seen, so a tune doesn't drift.
- `NOTE v,0` stops voice v's tune too. Ctrl-C stops all tunes and timed notes.

Tested: on the Mac, all 90 samples and the 262 unit tests the same as before, with no sanitiser errors, and the codes timed to the ms (staccato, rests, legato, `N`). In QEMU, a two-voice tune (melody and bass) with every note right, at the right speed.

## Fixes after stage 7

- **Woz.40 in 40 and 80 columns (6 Dec 2026).** 40 columns was Ada.64 Mono drawn twice as wide, which looked stretched. **Paul's choice:** GS/Term now draws GS/BASIC's 40 and 80 columns in our Woz.40, as an Apple IIe: 80 columns has the same letters half as wide. Full (`PR#100`) stays Ada.64 Mono. Each letter is drawn once at one pixel a dot, then each dot is drawn as a block of whole pixels (6 × 5 in 40 columns at 1080p, 3 × 5 in 80), so it stays sharp. The box is now 1,680 × 960 at 1080p (was 1,792 × 1,080), and pictures fill the same box, so a Hi-Res dot is exactly 6 × 5 pixels. Woz.40 is on the disk at `System/Fonts/Woz.40`; without it, GS/Term goes back to the old way. In `gsterm.c` (`woz_layout`) and the `Makefile`. Tested in QEMU from screenshots: 40 columns with inverse and small letters, Lo-Res with 4 text lines, 80 columns, and Full again after `BYE`.
- **A flood of text stopped scrolling (6 Dec 2026).** Paul's `10 PRINT "HELLO WORLD": GOTO 10` showed one line near the bottom of an empty screen, at 2560 × 1440. Three causes:
  - **BASIC used only 22 rows.** It capped 40 and 80 columns at the Full screen's rows, which is 22 at 2560 × 1440, but GS/Term draws them 24 rows high. Now 40 and 80 columns are always 24 rows (`set_text_mode`).
  - **GS/Term fell behind.** It redrew every text row each frame, one dot at a time, about 3 million dots at that size. The kernel's 16 KB copy buffer overflowed, and the kernel redrew the screen over and over. Now `draw_cell` works out each letter row once, then copies it across and down. In the test, redraws fell from 25 to none.
  - **After a redraw, nothing scrolled.** The kernel replays a console's last 16 KB, which had lost BASIC's scroll area, so each line landed on the same row. Paul's choice: BASIC now sends its whole text again every 8 KB of output, as it already did for pictures (`screen_new_line`, `send_text`).
  - Tested: on the Mac, all samples and unit tests the same as before. In QEMU at 2560 × 1440, the loop scrolls in all 24 rows, a console switch (Ctrl-E, Ctrl-N) brings it back right, and Ctrl-C shows `BREAK IN 10` and `]`. 40 columns, 80 columns and Full still look right.
- **Pasting from the Mac (6 Dec 2026).** **Paul's choice:** a Mac command types the clipboard into QEMU as key presses, so no GS/OS change. Copy on the Mac, then run `make paste` in a second Terminal tab: it types into whatever is in front (BASIC, the shell, anything). `make run` now opens QEMU's control socket (`-qmp`, at `build/qmp.sock`; `QMP_SOCK=` to move it). `tools/paste.py` reads the same layout file as GS/OS (`LAYOUT=british-mac` by default), so it presses Shift or Option where needed; curly quotes become plain, and characters the layout can't type are left out and listed. `python3 tools/paste.py file.bas` types a file instead. About 140 characters a second. Tested in QEMU: every symbol on the keyboard, small letters, and jsbasic's Tetris (315 lines, 10 KB, 70 s) with no line lost. **Replaced 12 Dec 2026** by GS/Bridge: the Mac and GS/OS share one clipboard both ways (docs/bridge-spec.md); `make paste` and `tools/paste.py` are gone.
- **A test program for everyone, in a new `/Common` folder (6 Dec 2026).** **Paul's choice:** `/Common` holds files for everyone; everyone can read them, only admins can change them. No kernel change: the folder and its files are `CRUD- -R--- -R---`, and admins pass every access check (as for `Users`). The Makefile puts each file in `disk/common` there (`COMMON_FILES`). The first is `features.bas`, a menu of short tests: 40, 80 and Full columns; Lo-Res; Hi-Res with both pages; Double Lo-Res; Double Hi-Res in colour and black and white; Super Hi-Res 320 with `PALETTE`, and 640; shapes; speaker clicks and the bell; the Ensoniq chip by `POKE`; `WAVE`, `NOTE`, `VOLUME` and `PAUSE`; `PLAY`; and files (`OPEN`, `WRITE`, `READ`, `BSAVE`, `BLOAD`, `CATALOG`, `DELETE`, in the current folder). Run it with `RUN "/Main Drive/Common/features.bas"`. Tested on the Mac (every part, no sanitiser errors) and in QEMU from screenshots and the sound file: paul (an admin) ran every part and could save and delete in `/Common`; bob (not an admin) could run it, but `SAVE` there gave `FILE LOCKED` and `delete` gave `Not allowed`.

## Open questions

None yet.

## Sound now goes to Music Shop (6 Dec 2026)

GS/BASIC's speaker clicks and Ensoniq chip no longer go to GS/Term as `click;` and `doc;` escape codes. They go to `System/musicshop` with libgs calls (`musicshop.h`: `gs_sound_clicks`, `gs_sound_chip`, `gs_sound_chip_memory`, `gs_sound_chip_volume`), and they're heard whether GS/BASIC's shell is in front or not (Paul's choice). GS/Term has no sound code now. See design-notes, "Sound".
