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
