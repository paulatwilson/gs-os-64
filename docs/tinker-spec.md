# Tinker: specification

8 Dec 2026 · Draft 1, for Paul's review

Tinker is GS/OS 64's own programming language. It's the friendly way to make apps: windows, buttons, sound and pictures, compiled inside GS/OS straight to native ARM64 code. A Tinker app runs on QEMU now, and on the Pi 400 once Phase 5 is done (both use the Cortex-A72's instructions).

It looks like JavaScript, but it isn't object-oriented. It's procedural: functions, variables, loops and records, the same family as C, Pascal and Go.

## Paul's choices

| Question | Choice |
| --- | --- |
| Why a new language | C is too low level for most people; the OS stays in C (8 Dec 2026) |
| Style | Procedural: functions, not objects. No classes, `this`, `new` or prototypes (8 Dec 2026) |
| What it looks like | The JavaScript family: braces, and a semicolon at the end of every line (8 Dec 2026) |
| Types | Written on function inputs and outputs; `let` works its own out, and a type may still be written there (8 Dec 2026) |
| Shapes | `type` only, no `interface` (8 Dec 2026) |
| Records and lists | Values, not shared: `let b = a;` gives a copy. Copies share memory until one changes, so no garbage collector and no pauses (8 Dec 2026) |
| Numbers | `int` and `float`. Mixing gives a `float`; `int(x)` goes back (8 Dec 2026) |
| Errors | Errors are values (`let text, err = readFile(...)`), plus `try` to hand an error back to the caller. Real bugs stop the program with the file and line, in the system log (8 Dec 2026) |
| Apps and events | Handlers, like a web page: `onClick(button, save);` then `run();`. The event loop lives in the runtime (8 Dec 2026) |
| Name | Tinker (8 Dec 2026) |
| File types | Two, in `System/File Types`: **TNKR**, a program, which may hold anything, including loose code; and **TNKL**, a library, which may hold only `function`, `type`, `const` and `export`. Types live in libraries beside their functions (no separate type file). Inside GS/OS a file needs no ending; `.tnkr` and `.tnkl` are only for files made on other computers, and the kernel types them when they're copied in (8 Dec 2026) |
| Where a program starts | At the top of its TNKR file, run from top to bottom: no `main`. The file type marks the program, so finding it means reading one folder list, not opening files. `args()` and `exit(n)` give command-line words and an exit code (8 Dec 2026) |
| Where it's used | First: a `tinker` command that makes an APP package, and GS/Edit runs it for TNKR files (Build, Build and Run; errors jump to the line). GS/Edit has no special cases: it runs the same command (8 Dec 2026) |
| Later: Tinker Workshop | A VB6-style workshop for drawing windows, buttons and menus, so people don't write every Toolbox call by hand. GS/Edit's core is to be made reusable so the same editor sits inside the Workshop (8 Dec 2026) |
| Drawn windows and code | One standard way: `onClick(win.save, saveNotes);` for every window, drawn or made in code. The Workshop writes these lines and you can see and change them. No VB6-style wiring by name (8 Dec 2026) |
| Inline functions | Later. Named functions only to start (`onClick(button, save);`), so the first compiler is smaller (8 Dec 2026) |
| Arrow functions | Each has its own job: `function` for named functions, arrows (`() => save()`) for inline ones, so they arrive with inline functions. Tinker has no `this`, so an arrow is just a shorter function (8 Dec 2026) |
| Modules | `import { hurt } from "Player";` looks in the importing file's own folder, then `Home/Libraries`, then `/Libraries`. A library is shared by dropping it in, with no installer, like apps. Only things marked `export` can be imported (8 Dec 2026) |
| First milestone | Text only: `print`, `input`, files, strings, lists and records, run from a shell or GS/Term. Windows, drawing and sound come in later milestones (8 Dec 2026) |

## A taste

```
type Player = {
    name: string;
    lives: int;
    alive: bool;
};

function hurt(p: Player): Player {
    let left = p.lives - 1;            // an int, worked out
    return { ...p, lives: left, alive: left > 0 };
}

let notes = "";                        // the app's state lives up here

function save() {
    writeFile("Notes.txt", notes);
}

let win = newWindow("Notes", 400, 300);
let button = newButton(win, "Save");
onClick(button, save);
run();
```

## The language, so far

**Kept from JavaScript**
- `let` and `const`
- `function`, `if`, `for`, `while`
- lists: `[1, 2, 3]`
- records written like objects: `{ name: "Paul", lives: 3 }`, and `...` to copy one with changes
- strings with `+`, and template strings: `` `Hello ${name}` ``
- `import` and `export` for modules

**Left out**
- classes, `this`, `new`, prototypes
- `var`
- `===`: Tinker has only `==`, and it compares properly
- `undefined`: Tinker has only `none`
- optional semicolons

**Types**
- `int` (whole numbers, 64-bit) and `float` (decimals, 64-bit)
- `bool`, `string`, lists, records made with `type`
- `error`, and `none` for "no error"
- Choices: `type Mode = "text" | "desktop";`

**Errors**
```
function loadNotes(): string, error {
    let text = try readFile("Notes.txt");   // on error, hand it back to my caller
    return text, none;
}
```

**Memory**
- Records, lists and strings are values. Assigning or passing one gives its own copy.
- Underneath, copies share memory and keep a count. A change to a shared one copies it first.
- Nothing can point at anything else, so counting never leaks, and there's no garbage collector.

## How it's built

The plan (8 Dec 2026, option C):

1. **The back end first:** a small code generator and linker that write GS/OS programs (static ARM64 ELF, laid out as `userland/user.ld`). It's reusable: any language can use it later.
2. **Tinker on top:** reading the text, checking types, handing it to the back end.
3. **The runtime:** strings, lists, counting, the event loop, and Tinker's calls to the Toolbox, Ink and Music Shop, in C.
4. **Maybe later:** a C front end on the same back end, so GS/OS could build itself.

## GS/Edit's core, for the Workshop

What's there now (8 Dec 2026):

- **The editing itself is already reusable.** It's TextEdit in the Toolbox (`userland/toolbox/textedit.c`, about 1,750 lines): typing, selecting, undo, find, word wrap, line numbers. Any program can put one in a window.
- **GS/Edit is the layer on top** (`userland/apps/gsedit.c`, about 920 lines): documents, opening and safe saving, file types, Find and Replace dialogs, Go to Line, settings, menus.

So the Workshop needs that top layer moved out of the app into a shared piece (a "document" library), not a rewrite of the editing. Code colouring for Tinker would go into TextEdit, so GS/Edit and the Workshop both get it.

## Milestone 1: text only

What it can do:

```
let name = input("What's your name? ");
print(`Hello ${name}!`);
writeFile("Greeting", name);
```

A program is the code at the top of its TNKR file, run from top to bottom (no `main`).

The steps, each tested before the next:

1. **Writing ARM64 code and programs.** The instruction encoder and the ELF writer. Test: a hand-made program that prints and exits, run in QEMU.
   - **Done (8 Dec 2026).** Paul's choice: instructions written directly as bits, no assembly text in between.
   - `tinker/a64.c` / `a64.h`: moves, sums, bits, choosing (`csel`, `cset`), branches to labels (filled in by `a64_finish`), loads and stores (picks the scaled or unscaled form), pairs, `adr`/`adrp`, `svc`, and decimals (D registers). Mistakes (an offset that doesn't fit, a label never placed) are kept in `error`: they're compiler bugs, never the programmer's.
   - `tinker/elf.c` / `elf.h`: a static ARM64 program file laid out as `userland/user.ld`: code (read and run) at `0x100000000` from file offset 4096, data (read and write) on the next page, then zeroed data. Bytes only, so it runs on the Mac, Linux and GS/OS alike.
   - Both compile for GS/OS (freestanding, with libgs's `stdlib.h` and `string.h`) as well as on the Mac.
   - Tested with `make test-tinker`: 3,097 instructions of every kind checked against clang's assembler, byte for byte, with no differences; 13 deliberate mistakes all caught; everything under the address checker. Then `tinker/tests/hello.c` builds a program with nothing but a64.c and elf.c (no clang, no linker, no libgs): a loop, a call and return, the stack, changing its own data, decimals, division and a remainder. In QEMU on a test disk (`mkvol app ... "Apps/Tinker Hello"`, typed as `tkhello`) it printed `Hello 1` to `3`, `5 / 2 + 5 / 2 = 5, and 17 % 5 = 2` and `Goodbye from Tinker.`, and ended cleanly. Picture: `Claude outputs/Tinker step 1 in QEMU.png`.
2. **The linker.** It joins our code with the runtime and libgs. These are built by clang, so it reads ELF object files and their ARM64 relocations (only the kinds clang actually uses for our code).
   - **Done (8 Dec 2026).** Paul's choice: our own small linker (not a ready-made runtime block, not a shared runtime yet; a shared runtime could be built on this later).
   - `tinker/link.c` / `link.h` (about 900 lines): reads clang's object files and `.a` libraries (each checked as it's read; a damaged one is refused), finds where every name is defined, pulling in only the library members that are needed (weak names give way to strong ones), keeps only the sections reachable from `_start`, lays them out as `userland/user.ld` does, fills in the fix-ups and hands the result to `elf.c`. Tinker's own code goes in as a "made" object (`lk_made_section`, `lk_made_symbol`, `lk_made_fixup`), so it can call libgs and the runtime by name.
   - Fix-ups: the 16 standard ARM64 kinds (calls and branches, `adrp` with `add` and every load and store size, 32- and 64-bit addresses and distances). Clang uses 11 of them in GS/OS's code. Debug information is skipped. Anything else, such as `.init_array` or common symbols, is refused with a message, never dropped silently.
   - Messages in words: `undefined: helper (used by start.o)`, `helper is defined twice (and in helper.o)`, `v isn't aligned for its load or store`.
   - `tinker/tests/tklink.c`: the linker from the command line on the Mac (`tklink [-all] [-map] -o PROGRAM FILE...`).
   - Tested (`make test-tinker`): two small assembly files using all 16 kinds, linked by ours and by ld.lld (`--no-relax`, which otherwise swaps some `adrp`+`add` pairs for `nop`+`adr`), give the same program, byte for byte. Seven deliberate mistakes each give the right message; weak and strong names in every order; 10,000 damaged copies of real objects and libraries each refused or linked, none crashing, under the address checker. Then in QEMU on a test disk, programs relinked by ours beside clang's: `catalog -v`, `help` and `type` (and its error) printed exactly the same; GS Edit (three libraries) showed the same screen, took an edit, saved, and `type` read it back. Ours keep only what they reach, so `catalog` is about 70 KB against 186 KB. Last, `tinker/tests/mixed.c`, the way Tinker will work: code made by a64.c, calling libgs's `printf` and a function of its own, reading its own data, joined to crt0 and libgs by our linker, printed `Made by a64, linked by Tinker: 40 + 2 = 42, and the data says 7`. Pictures: `Claude outputs/Tinker step 2 ...png`.
   - Not tested: on Paul's Mac (its shell here has no clang); a program needing a branch over 128 MB (none are near that).
   - **Runs inside GS/OS (8 Dec 2026).** Paul's rule: the compiler must work in GS/OS. The back end is built for GS/OS as `libtinkercore.a` and linked into the `tinker` command (`userland/commands/tinker.c`). Its libraries live in its own package, `System/Commands/tinker/Libraries` (Paul's choice: inside the package, so deleting it leaves nothing behind): `crt0` (OBJ) and `libgs` (LIB), copied without debug information (libgs is 300 KB). It finds them with the new `gs_my_package` (design-notes, "Where a program is").
   - For now `tinker` has one temporary switch, `tinker -test-link PROGRAM`: it makes the same test program as `mixed.c` inside GS/OS and saves it. It goes once `tinker` compiles real programs.
   - Tested in QEMU on a fresh disk: `tinker -test-link Hello` linked in 4 ms (code 14,935 bytes), and `Hello` printed `Made by a64 and linked by Tinker, inside GS/OS: 40 + 2 = 42, and the data says 7`. A copy of the package renamed in `/Apps` still found its own libraries; one with no `Libraries` said `can't read .../Libraries/crt0: Not found`; saving into `System` said `Not allowed (try addo)`. Picture: `Claude outputs/Tinker running inside GS-OS.png`.
3. **Reading Tinker.** Turning the text into a tree, with clear error messages (file, line, column).
4. **Checking types.** Working out each `let`, and checking calls, records and `try`.
5. **Making code from the tree.** Simple and correct first; faster code later.
6. **The runtime** (`libtinker`, C on libgs): strings, lists and records with counting, `print`, `input`, files, errors, and bugs stopping with the file and line in the system log.
7. **The `tinker` command.** It makes an APP package, so names, run lists and the Finder just work.
8. **GS/Edit.** Build and Build and Run for TNKR files, with errors jumping to the line.

The compiler is plain C, so it also builds on the Mac and Linux. Most tests run there, fast and under the address checker; each step is then shown working in QEMU with a screenshot.

## Programs with several files

```
Space Rocks/
    Space Rocks   TNKR   the program: imports, then loose code
    Ship          TNKL   export type Ship, newShip, moveShip
    Rocks         TNKL
    Scores        TNKL
```

- `tinker "Space Rocks"` (the file or the folder) builds the folder's TNKR.
- In GS/Edit, Build works from any file in the folder: with `Ship` in front, it builds Space Rocks.
- A folder may hold two programs sharing libraries (say `Space Rocks` and `Level Editor`). Build asks which, once, and remembers.
- Loose code in a library is refused: `Ship, line 1: only functions, types and consts can go in a library. Loose code goes in a program (TNKR).`
- GS/Edit's File menu gets New Program and New Library.

## Still to ask Paul

- Milestone 2 onwards: which Toolbox, Ink and Music Shop calls come first
- Whether the Toolbox, Ink and sound calls are built in, or libraries in `/Libraries` (`import { newWindow } from "Toolbox";`)
