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
| How it's read | A hand-written reader (recursive descent), with Pratt parsing for values: each operator has a strength (8 Dec 2026) |
| Mistakes | Several at once, not just the first. After a mistake it skips to the next `;` or the end of the `{ }` it's in, and says nothing more until it's back on track, so one slip gives one message (8 Dec 2026) |
| A list's type | `string[]`, as in TypeScript; a list of lists is `int[][]` (8 Dec 2026) |
| Loops | Both kinds of `for`: `for (let name of names) { ... }` for walking a list, and `for (let i = 0; i < 10; i += 1) { ... }` for counting. `+=`, `-=`, `*=`, `/=` and `%=` are in; `++` and `--` are left out (8 Dec 2026) |
| Braces | Always: `if`, `else`, `for` and `while` need `{ }`, even for one line (8 Dec 2026) |
| `switch` | A safer one: a `case` never runs on into the next, so there's no `break`. Several values per case: `case "text", "desktop": { ... }` (8 Dec 2026) |
| Records and types | A record fits a type by its shape, exactly: the same fields, of fitting types. A missing or extra field is a mistake (8 Dec 2026) |
| `none` | Only where the type lists it (`Player \| none`), and `error`. A plain `string` or `Player` is never `none`. `if (x != none) { ... }` makes `x` safe inside (8 Dec 2026) |
| Dropping errors | Never silently: take every result (`let text, err = readFile(...)`) or use `try` (8 Dec 2026) |
| Order | Functions and types can be used from anywhere; a variable only after its `let`, so a function can't read one set below it (8 Dec 2026) |
| Built-in functions | Declared in a Tinkle file in `tinker`'s package (`Libraries/Tinker`), seen by every file without importing. A function written with `;` in place of `{ }` is made in C, in the runtime; any Tinkle file may have them, so the Toolbox can come the same way (8 Dec 2026) |
| Tinkle files | Paul's name for Tinker library files (TNKL) (8 Dec 2026) |
| Imports in step 4 | Followed and checked across files from the start (8 Dec 2026) |
| Conditions | Only `bool`. Never "truthy": `if (count)` is a mistake, `if (count > 0)` is right (8 Dec 2026) |
| Text and numbers | `"Lives: " + 3` is a mistake: use a template, `` `Lives: ${lives}` ``, or `string(lives)` (8 Dec 2026) |
| Division | `5 / 2` is `2.5`: `/` always gives a `float`. `int(5 / 2)` for a whole number (8 Dec 2026) |
| `try` in loose code | The program stops, printing the error with the file and line, and exits with a failure code (8 Dec 2026) |
| Making code | Straight from the tree, stack-based: each value worked out into a register, values in between pushed on the stack, every variable in its own place. A middle form for faster code can go in later (8 Dec 2026) |
| Building order | Code making (step 5) and the runtime (step 6) together, in slices, each running a real program in QEMU (8 Dec 2026) |
| Where a built program goes | An APP package in `Home/Apps`, named after the file, so typing its name runs it. Building again replaces it (8 Dec 2026) |
| Whole-number overflow | The program stops with the file and line, as for dividing by zero (8 Dec 2026) |
| Making packages | The kernel only gives the pieces: a folder's type is set when it's made (`gs_create_folder_type`, DIR or APP; `gs_create_folder` still makes DIR). libgs puts a package together (`gs_make_package`, `package.h`), so the kernel stays small and does no orchestration (8 Dec 2026) |
| Printing decimals | The shortest text that reads back exactly: `print(0.1 + 0.2)` shows `0.30000000000000004`, and `print(1.0)` shows `1.0`. Templates use the same rule (8 Dec 2026) |
| Exact decimals | Turning text into decimals and back comes from David Gay's `dtoa.c`, borrowed into libgs, so C programs get an exact `strtod` and `%g` too (8 Dec 2026) |
| A string's length | `.length` counts characters (UTF-8 code points); `s[i]` gives a one-character string; `.bytes` gives the byte count. The runtime may remember its last place, to keep loops fast (8 Dec 2026) |
| Outside a string | `"Paul"[7]` or `s[-1]` stops the program with the file and line, as a bug, like dividing by zero (8 Dec 2026) |
| Old JavaScript or new | Always the modern JavaScript way; old ways that do the same job are left out (8 Dec 2026) |
| Changing lists | The modern way, giving new lists: `[...names, "Sam"]` to add, `names.toSpliced(2, 1)` to take out, `names.with(2, "Jo")` to change one, and `names.filter(...)` once arrows are in. `list[i] = x` too. No `push` or `pop` (8 Dec 2026) |
| Arrow functions | Now, in slice 3, with `filter` and `map`: `(n) => n + bonus` (8 Dec 2026) |
| What an arrow sees | The live variables around it, as JavaScript does: a change after the arrow is made is seen (8 Dec 2026) |
| `function` | Stays for named functions, beside arrows, as in modern JavaScript and TypeScript (8 Dec 2026) |
| Decimals that aren't numbers | A result that's infinity or NaN (`5 / 0`, `1e308 * 10`, `sqrt(-1)`) stops the program with the file and line, like whole-number overflow (8 Dec 2026) |
| Comparing strings | `<` `<=` `>` `>=` go character by character by Unicode number, so capitals come first. A proper alphabetical compare can come later, as a function (8 Dec 2026) |
| Maths | A Tinkle file in `/Libraries`, `import { sqrt } from "Maths";`, not built in, so programs stay tight (8 Dec 2026) |
| floor, ceil and round | Give an `int`: `floor(2.7)` is `2`, ready to use as one. One too big for an int stops, as overflow does (8 Dec 2026) |
| Stops in C name your line | Made code notes its file and line in the runtime (`tk_rt_where`) before every call into C, so anything made in C can stop with the caller's line (8 Dec 2026) |
| Exact maths | libgs's maths functions are musl's, borrowed unchanged: within a unit in the last place, exact where the answer is (`pow(2, 10)` is `1024.0`). libgs's own short series had been good to about 1 part in 10^10, fine for drawing but not for Tinker's exact printing (8 Dec 2026) |
| What print takes | Any one printable value: a string, int, float or bool, shown as `string()` shows it, so `print(0.1 + 0.2)` works. `"Lives: " + 3` is still a mistake. It's a type, `printable`, for the inputs of functions made in C, so other built-ins can use it too (8 Dec 2026) |
| When a decimal shows an exponent | Python's rule: plain from 0.0001 up to just under 10^16 (`0.0001`, `123.5`, `1.0`), otherwise one digit and an exponent Tinker reads back (`1e16`, `1.5e-7`) (8 Dec 2026) |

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

function save(): error {
    return writeFile("Notes.txt", notes);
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
- lists: `[1, 2, 3]`, `[...names, "Sam"]`, `names.with(1, "Jo")`, `names.toSpliced(2, 1)`
- records written like objects: `{ name: "Paul", lives: 3 }`, and `...` to copy one with changes
- strings with `+`, and template strings: `` `Hello ${name}` ``
- `import` and `export` for modules

**Left out**
- classes, `this`, `new`, prototypes
- `var`
- `===`: Tinker has only `==`, and it compares properly
- `undefined`: Tinker has only `none`
- optional semicolons
- `++` and `--` (use `+= 1`)
- `if`, `for` and `while` without braces
- `switch` falling through from one case to the next

**Smaller rules the reader follows (8 Dec 2026, Claude's reading of "JavaScript family", for Paul to check)**
- Comments `//` and `/* */`; `else if`, `break`, `continue`, `return`.
- Operators, weakest first: `||`, `&&`, `==` `!=`, `<` `<=` `>` `>=`, `+` `-`, `*` `/` `%`, then `!`, `-` and `try` in front of a value. No `? :`, `**`, `??` or bit operators yet.
- Strings in double quotes only. Escapes `\n`, `\t`, `\r`, `\0`, `\\`, `\"`, `\'`, `` \` ``, `\$`, `\{`. Numbers: `42`, `0xFF`, `1.5`, `1.5e3`.
- Setting a value is a statement, never a value inside something else, so `if (a = 1)` is a mistake, not a bug. Several at once: `text, err = readFile(...);`.
- `let count: int;` may leave out a starting value if it has a type; a `const` always needs one. `for (const name of names)` works too.
- A field may be named with one of Tinker's words: `p.type`, `{ default: 1 }`.
- `function`, `type`, `import` and `export` go only at the top of a file. A library may `import` other libraries. `export` in a program is a mistake.
- Things may sit 64 deep inside each other (see step 3).

**Smaller rules the checker follows (8 Dec 2026, Claude's, for Paul to check)**
- An `int` fits where a `float` is wanted (`average([1.5, 2])`); a `float` never fits an `int`.
- A `let` takes `string` from a string, not the exact text, so `let mode = "text";` can change later. Written as `let mode: Mode = "text";` it's the choice.
- `let count: int;` starts empty: `0`, `0.0`, `false`, `""`, `[]`, `none`, or a record of those. A type with no empty value (a choice like `Mode`) needs a starting value.
- `[]` or `none` on their own need a written type: `let names: string[] = [];`.
- A value worked out and not used is a mistake (`x + 1;`). A call's result may be left unused, unless it's an error.
- Tinker's built-in names (`print`, `input`...) can't be used for your own things.
- `x != none` also makes `x` safe in an `else` after `x == none`, after `&&`, after `||`, and in a `while`. Inside, `x` can't be set back to `none`.
- A type's name turns a value into it: `int(2.5)` (cuts off the decimals), `float(2)`, `string(42)`, `error("Not found")`, `string(err)` for an error's words.
- Lists and strings have `.length`.
- `import { x } from "Player"` names the file exactly. A file copied in as `Player.tnkl` keeps that name, so it needs renaming to `Player`.
- Functions as values (for `onClick(button, save)`) come with handlers, later.
- A `switch` needn't cover every choice yet.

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
try writeFile("Greeting", name);
```

(`try`, since an error can't be dropped; in loose code it stops the program with the error.)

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
   - For a while `tinker` had a temporary switch, `tinker -test-link PROGRAM`, making the same test program as `mixed.c` inside GS/OS. It went with step 5, once `tinker` built real programs.
   - Tested in QEMU on a fresh disk: `tinker -test-link Hello` linked in 4 ms (code 14,935 bytes), and `Hello` printed `Made by a64 and linked by Tinker, inside GS/OS: 40 + 2 = 42, and the data says 7`. A copy of the package renamed in `/Apps` still found its own libraries; one with no `Libraries` said `can't read .../Libraries/crt0: Not found`; saving into `System` said `Not allowed (try addo)`. Picture: `Claude outputs/Tinker running inside GS-OS.png`.
3. **Reading Tinker.** Turning the text into a tree, with clear error messages (file, line, column).
   - **Done (8 Dec 2026).** Paul's choices: recursive descent with Pratt parsing; several mistakes at once; the grammar choices above.
   - `tinker/lex.c` / `lex.h` reads the text into tokens, each with its line and column (columns count characters, not bytes). Template strings are split so their `${...}` parts are ordinary tokens.
   - `tinker/parse.c` / `parse.h` builds the tree; `tinker/tree.c` / `tree.h` hold it (one arena, freed at once) and print it. Every kind of node is listed in `tree.h`. `tk_parse(text, len, library)` gives the tree and a list of mistakes, each with its line, column and words, so GS/Edit can jump to them later.
   - After a mistake the reader goes quiet, skips to just after the next `;` (or past a whole `{ }`, or up to the `}` that ends the list it's in) and speaks again. The messages come out in order down the file.
   - Messages in words: `expected ';' at the end of this line`, `expected '{' but found 'print' (if, else, for and while always need { })`, `strings use double quotes, as in "Hello"`, `only functions, types and consts can go in a library. Loose code goes in a program (TNKR).`
   - **How deep:** reading is recursive, and a GS/OS program has a 64 KB stack. The worst level, a call inside a call, takes about 450 bytes in the GS/OS build (clang's `-fstack-usage`), so 64 levels need about 29 KB. Reading, checking and making code run one after another, so each can use that much. Deeper gives `this is nested too deeply: Tinker allows 64 levels`, never a crash. `TK_MAX_DEPTH` in `parse.h`.
   - `tinker FILE` in GS/OS reads a TNKR or TNKL file and lists its mistakes; `tinker -tree FILE` also prints the tree. Any other file type is refused by name. **TNKL** is now in `disk/file-types.txt` (TNKR was already there).
   - Tested (`make test-tinker`, under the address checker): `tinker/tests/parse/` holds a file using every part of the language so far, one with 20 kinds of mistake, a library with loose code, and one with `{ }` and a comment never closed. Each must give exactly the tree or messages kept beside it (`.tree`, `.out`). 63 levels read; 100,000 are refused with one message. Then `parse_fuzz`: 20,000 damaged copies of those files (220,000 tried while building), each read as a program and a library: none crashed or hung, every message points inside its file, and a file read with no mistakes always has a whole tree. Putting back one bug found while building (recovery not moving on, so a hang) is caught in seconds.
   - Found and fixed while testing: recovery could swallow the next line, or think a broken record's `}` closed the file. It now counts `{ }` as it reads.
   - In QEMU on a fresh disk, in `/Tinker Tests`: `tinker Hello` (the Milestone 1 example), `tinker -tree Hello`, and `-tree` on the big test file gave the same trees as the Mac; the mistakes file gave the same 20 messages; `Deep` (63 calls inside each other) read in 2 ms, so the stack is fine; `Too Deep` (1,000) gave the one message; `Notes`, a TXT file, was refused. Pictures: `Claude outputs/Tinker step 3 reading in GS-OS.png`, `Tinker step 3 mistakes in GS-OS.png`.
   - Not done: a line can be hidden behind a string left open on the line before (the string swallows its `;`). Floats are kept as written, to be turned into numbers in step 5 (libgs has an exact `strtod` since slice 2).
4. **Checking types.** Working out each `let`, and checking calls, records and `try`.
   - **Done (8 Dec 2026).** Paul's choices: the ten rows from "Records and types" to "`try` in loose code" in the table above.
   - `tinker/check.c` / `check.h` (about 1,650 lines). Three passes over every file: collect each file's names and load its imports (each Tinkle file read once, even if imported twice); work out every type and every function's inputs and outputs; then each file top to bottom, Tinkle files before the files that import them. Each value's type is left in the tree (`tk_node.type`), and each name points at what it names (`tk_node.decl`), ready for step 5.
   - It never reads files itself: the caller hands it the program, the built-in Tinkle file and a finder. In GS/OS the finder (in `userland/commands/tinker.c`) looks in the importing file's folder, then `Home/Libraries`, then `/Libraries`, and goes by file type, never name. Each file is known by its real path, so two spellings are one file.
   - `tinker/lib/Tinker.tnkl`, on the disk as `System/Commands/tinker/Libraries/Tinker` (locked): `print`, `input`, `readFile`, `writeFile`, `args`, `exit`.
   - The parser now takes `function name(...): type;` (made in C) in Tinkle files, and refuses it in programs.
   - Types are only checked once every file reads cleanly. After a mistake the value counts as fitting anything, so one slip gives one message. Messages come out file by file, down each file.
   - Messages in words, e.g. `p: field alive is missing (Player needs it)`, `maybe may be none: check first, as in if (maybe != none) { ... }`, `readFile gives back 2 things (string, error): take them all, as in let a, b = ...; or use try`, `later is set on line 11, below this function: a function can only use variables set above it`, `can't find the Tinkle file Nowhere (looked in /Main Drive/Tinker Tests, Home/Libraries and /Libraries)`.
   - **Stack:** checking recurses like reading. Message-making is kept out of line (`OUT_OF_LINE`), so a level costs about 180 to 290 bytes in the GS/OS build and 64 levels about 19 KB. Before that change a level cost up to 830 bytes (53 KB at 64), too near the 64 KB stack.
   - Tested (`make test-tinker`, under the address checker): `tinker/tests/check/good.tnkr` uses every rule correctly, with `Player.tnkl` beside it and `libs/Numbers.tnkl` as a library (called `Maths` until slice 2, when the real Maths library came), and must give exactly the types in `good.types`; `mistakes.tnkr` (32 kinds) and `mistakes2.tnkr` (19) must give exactly the messages in their `.out` files. The built-in Tinkle file checks itself. Then `parse_fuzz -check`: 20,000 damaged programs read and type-checked (260,000 while building): none crashed or hung, every message points inside its file, and any that checked cleanly had a type on every value and a meaning for every name.
   - Found and fixed while testing: `&&` didn't know its left side had checked for none; a message after an unknown name complained about the unknown's type too; the built-in file checked against itself was read twice (files are now known by their real path); a field set with `=` had no type in the tree (found by the fuzzer).
   - In QEMU on a fresh disk: `tinker Game` (the good file) found `Player` beside it and `Maths` in `Home/Libraries`, and checked cleanly in 42 ms; `tinker Greet` found `Words` in `/Libraries` and caught `greet(42)`; `Deep` (40 calls inside 20 ifs) checked in 8 ms, so the stack is fine; both mistakes files gave the same messages as the Mac; `Notes` (TXT) was refused. Pictures: `Claude outputs/Tinker step 4 checking in GS-OS.png`, `Tinker step 4 mistakes in GS-OS.png`.
   - Not done yet: functions as values, list changes beyond `list[i] = x` (adding and removing items, for the runtime step), `int("42")` from text, narrowing after an early `return`.
5. **Making code from the tree.** Simple and correct first; faster code later.
6. **The runtime** (`libtinker`, C on libgs): strings, lists and records with counting, `print`, `input`, files, errors, and bugs stopping with the file and line in the system log.

   Steps 5 and 6 are built together, in slices (Paul's choice):
   1. Whole numbers, bools, `if`, loops, `switch`, functions, and printing. **Done (8 Dec 2026).**
   2. Strings, templates and decimals (`float`, moved here from slice 1: turning text into decimals and back exactly needs its own code, which libgs didn't have). Pieces: exact decimals in libgs (done), decimals in Tinker (done), the Maths library (done), strings kept and compared (done), templates (done), `.length`, `s[i]` and `.bytes` (done), `switch` on strings (done, with piece 4).
   3. Lists and records, with counting, and arrow functions (Paul's choices, 8 Dec 2026). Pieces: lists (done), records (done), arrows with `filter` and `map`.
   4. `none`, errors, `try`, files and `input`.

   **Slice 1 (8 Dec 2026):**
   - `tinker/gen.c` / `gen.h` (about 900 lines) makes the code. Each value goes into x0 (several results into x0 to x7), values in between are pushed, and every variable has a place: in its function's frame, or for the top of a file in the program's globals. The program's loose code becomes `main`, after the top-level code of each Tinkle file it uses, in the order the checker gives. Everything goes to the linker as one made object: code, read-only data (strings and file names) and globals.
   - Arithmetic stops on overflow (Paul's choice): `+` and `-` check the overflow flag; `*` checks the top half of the full 128-bit answer (`smulh`, added to `a64.c` and checked against clang); `%` by zero stops too. `-9223372036854775808` can be written.
   - What isn't made yet is said plainly, with its line, never made wrongly: `Hello, line 2, column 7: template strings aren't made yet (slice 2)`, then `Not built: 3 things Tinker can't make yet.`
   - `tinker/runtime/runtime.c` / `runtime.h`, built as `libtinker` (a LIB) in `tinker`'s package beside `libgs`. A function a Tinkle file declares with `;` is the C function `tinker_NAME` (`print` is `tinker_print`); helpers made code calls are `tk_rt_NAME`. A string is counted (`struct tk_string`: count, length, bytes); a literal is part of the program file and never freed. Strings handed to the runtime are released after the call. `tk_rt_stop` prints `Counting, line 67: stopped: this whole number is too big for an int` with `gs_log_printf`, which also puts it in the system log, and ends the program with 1.
   - In slice 1, variables hold `int` and `bool`; a string can be printed but not yet kept.

   **Slice 2 (8 Dec 2026), being built a piece at a time:**
   - **Piece 1, exact decimals in libgs. Done.** David Gay's `dtoa.c` is borrowed unchanged into `userland/third_party/dtoa` (licence checked: free use with the notice kept, which its README carries). It gives libgs an exact `strtod`, and `dtoa` for digits. The shared formatter (`common/format.c`) has `%e`, `%f` and `%g` (and `%E` `%F` `%G`, `%lf`) behind `FORMAT_DECIMALS`: libgs is built with it, the kernel never is, so the kernel still uses whole numbers only (Paul's choice A). A precision now works too: `%.3f`, and `%.*s` for strings. `make test-decimals`: 2,000,000 checks of every kind of decimal against the C library, all the same, under the address checker; then `decimals`, a small C program, printed in GS/OS exactly what the same file prints on the Mac. Picture: `Claude outputs/Tinker slice 2 decimals in libgs.png`.
   - **Piece 2, decimals in Tinker. Done.** Each decimal travels as its 64 bits in an x register, like any value, and goes into d0 and d1 only to be worked on; a call to C passes decimals in d0 up, as C expects. A literal is read exactly by the checker (`strtod`), which says `this decimal is too big for a float` for one like `1e400`. `+ - * / %` and `-x`; with an `int` on one side, it's turned into a decimal first; `%` is C's `fmod` (the left side's sign, as on ints). Every result is checked: infinity stops with `this decimal is too big for a float`, NaN with `this decimal isn't a real number`, and dividing by zero (`5 / 0`, `x % 0.0`) with `divided by zero`, as for ints. Comparing works across int and float, and so does `switch`. An `int` going where a `float` is wanted (a variable, an input, a result, a case) is turned into a decimal there. `int(x)` cuts the decimals off, and stops as overflow for one outside an int; `float(x)`; `string(x)` is the shortest text that reads back exactly, by Python's rule (`tk_rt_string_float`, on `dtoa`).
   - Tested: `make test-tinker` now builds `tinker/tests/run/decimals.tnkr` too, and the damaged-file test makes code with decimals in it (793 of 20,000 made whole, none crashing); `mistakes2` has the too-big literal. In QEMU on a fresh disk, `tinker Decimals` built inside GS/OS and its output matched `decimals.expected` line for line (worked out separately with Python's `repr`), ending in the stop on line 81; `Div Zero` stopped with `divided by zero`, `Big Int` (`int(1e19)`) as too big for an int. All three stops were in `System/Logs/System Log` (read with `addo type`), which settles what slice 1 left unchecked. Pictures: `Claude outputs/Tinker slice 2 decimals ...png`.
   - **Piece 3, the Maths library. Done.** `tinker/lib/Maths.tnkl`, on the disk as `/Libraries/Maths` (TNKL, locked): `pi`, `sqrt`, `abs`, `floor`, `ceil`, `round`, `pow`, `sin`, `cos`, `tan`, `atan2`, `log`, `exp`, each made in C (`tinker/runtime/maths.c`, in libtinker; a program carries only what it imports). `floor`, `ceil` and `round` give an `int` (Paul's choice); `round` sends halves away from zero, worked out from the cut-off part so `0.49999999999999994` rounds to 0. A decimal result is checked by the made code, so `sqrt(-1)` stops with the caller's line.
   - **Where a stop in C happened** (Paul's choice A): before every call into C, made code writes the file and line into `tk_rt_where` (about 7 instructions; programs about 3% bigger), and C stops with `tk_rt_stop_here`. So `floor(1e300)` stops with `Floor Big, line 3: stopped: this whole number is too big for an int`, and running out of memory names a real line, not `Tinker, line 0`.
   - **Exact maths** (Paul's choice A): the Maths test first printed `pow(2, 10)` as `1024.0000000000002`. libgs's own maths was a short series, good to about 1 part in 10^10 (worst errors measured against glibc, in units in the last place: `pow` 21, `exp` 9, `atan2` 54, `sin` and `cos` about 100,000 near zero). Now `sin`, `cos`, `tan`, `atan`, `atan2`, `acos`, `log`, `exp`, `pow` and `scalbn` are musl's (`userland/third_party/musl-math`, unchanged, MIT licence, see its README): worst 1 unit in the last place for each, and `pow(3, 10)` is `59049` exactly. libgs's `math.h` gained the C standard pieces they use (`double_t`, `INFINITY`, `isnan` and so on); `endian.h` and `features.h` for them are ours, in `userland/mathport`. libgs keeps its own exact `fmod`.
   - The test library that was called `Maths` (only `clamp`) is now `Numbers`, so `Maths` means one thing.
   - Tested: `make test-tinker` checks `Maths.tnkl` and builds `tinker/tests/run/maths.tnkr`; in QEMU on a fresh disk, `tinker "Maths Test"` built inside GS/OS and matched `maths.expected` line for line (worked out with Python; sin, cos, tan, atan2, log and exp to six places, as C libraries may differ in the last one), ending in `sqrt(-1)` stopping on line 31; `Decimals` still matched; `Floor Big` stopped with its own line. With a screen, the login window and Solitaire still draw properly on the new maths. Pictures: `Claude outputs/Tinker slice 2 maths ...png`.
   - **Piece 4, strings kept and compared. Done.** Strings live in variables, are joined with `+` and `+=`, and compared with `==` `!=` `<` `<=` `>` `>=`, byte by byte, which for UTF-8 is by Unicode number (Paul's choice: capitals first). Choices of texts (`type Mode = "text" | "desktop"`) are strings underneath. `switch` works on strings. Strings go into and come out of Tinker functions, several results included. `let s: string;` starts as `""`.
   - **Counting:** every string value made code holds is its own reference: a literal (count -1, never freed) or one counted reference. Loading a variable adds one (a few instructions in line); storing gives up the place's old value; C's strings are given up after its call (`tk_rt_join` and `tk_rt_compare` take theirs), while a Tinker function takes its inputs over and gives up every string variable it has at its one way out, so a `return` from anywhere can't leak. A function that holds strings clears its frame first (room for this is kept at its start, like the frame's size, and left as `nop`s when it holds none).
   - **`print` takes `printable`** (Paul's choice B): `Tinker.tnkl` says `print(text: printable);`. `printable` is a type only for the inputs of functions made in C (anywhere else: `printable is only for the inputs of a function made in C (written with ;)`); a string, int, float or bool fits it, and is handed over as its text, as `string()` makes it.
   - Found and fixed: after a call to C that was handed strings, only the first result was kept while they were given up; a second (`readFile`'s error) would have been lost. Every result is kept now.
   - Tested: `make test-tinker` builds `tinker/tests/run/strings.tnkr` and makes code for 811 damaged programs, none crashing; `mistakes` now hands `print` a list (`expected printable, not int[]`) and `mistakes2` has `printable` in the wrong place. In QEMU on a fresh disk, `tinker Strings` built inside GS/OS and its output matched `strings.expected` exactly, including a loop of 300,000 rounds making about 8 KB of strings each, which finished. With one release taken out on purpose, the same program stopped with `strings, line 101: stopped: out of memory`, so the test does catch a lost string (and out of memory names its line). `Maths Test` and `Decimals` still matched. Picture: `Claude outputs/Tinker slice 2 strings in GS-OS.png`.
   - Found: every program now carried `dtoa.c` (about 42 KB), since printf can reach it and libgs was linked whole. Paul's choice B: libgs is now a real library (`libgs.a`), and every program is linked so it keeps only what it reaches (`-ffunction-sections -fdata-sections`, `--gc-sections`, `USER_LDFLAGS` in the Makefile). The 73 programs' code and data went from 19.0 MB to 7.6 MB in all (`catalog` 193 KB to 50 KB, `scout` 669 KB to 503 KB); with the web browser, the 74 now come to 8.5 MB. Tinker's test programs went from 61 KB to 36 KB, through Tinker's own linker. Printf still reaches dtoa, so a program that prints carries it. Tested: `make test-tinker` and `make test-decimals` pass; in QEMU on a fresh disk, start-up, login, `cat -v`, `help`, `tasks`, `tinker Counting` and `Edges` (built and run inside GS/OS), `decimals`, and with a screen, GS/Term, GS Edit and Scout in windows. Pictures: `Claude outputs/Tinker slice 2 smaller programs ...png`.
   - **Piece 5, templates. Done.** `` `Lives: ${lives}` ``: each part is turned into its text, as `string()` and `print` do it (so a decimal is the shortest exact text, `1.5e-7`), and the parts are joined in order with `tk_rt_join`, which takes over and gives up each piece. `${...}` takes any printable value: a string, int, float or bool. Templates can sit inside templates; `\``, `\$` and `\{` keep those characters as text. No new runtime code: the template is made from the pieces that were there (`to_text`, `tk_rt_join`).
   - Tested: `make test-tinker` builds `tinker/tests/run/templates.tnkr`. In QEMU on a fresh disk, `tinker Templates` built inside GS/OS (91 ms) and its output matched `templates.expected` exactly, including a loop of 300,000 rounds making a template of five parts each time, which finished (no piece lost). `Strings` still matched. Picture: `Claude outputs/Tinker slice 2 templates in GS-OS.png`.
   - **Piece 6, `.length`, `s[i]` and `.bytes`. Done.** `.length` counts characters (UTF-8 code points: every byte that doesn't carry on a character), `.bytes` the bytes, and `s[i]` gives character `i` as a new one-character string, all in the runtime (`tk_rt_length`, `tk_rt_bytes`, `tk_rt_char_at`), each taking the string's reference. Outside the string stops (Paul's choice A): `Text, line 44: stopped: this place is outside the string`. `s[i]` remembers its last place (string, character, byte), so walking a string from the front costs one step a character, not a walk from the start each time; a freed string is forgotten there, so its memory used again can't be mistaken for it. A string's characters can't be set (`name[0] = "S";`: `a string's characters can't be set one at a time: make a new string`), nor its `.length` or `.bytes`.
   - Found and fixed: a choice of texts (`type Mode = "text" | "desktop"`) is a string underneath, but the checker's test for a string didn't know it, so `mode.length` and `mode < "e"` were refused. It now counts a choice made only of texts as a string, everywhere.
   - Tested: `make test-tinker` builds `tinker/tests/run/text.tnkr`; `mistakes2` has the two new mistakes and the wider wording (`an index is an int`, `only a list or a string has items`). In QEMU on a fresh disk, `tinker Text` built inside GS/OS (80 ms) and matched `text.expected` exactly: `café` (4 characters, 5 bytes), an emoji and `ß`, a string walked backwards, 200,000 `s[i]` calls along a 4,000-character string, and the stop on line 44. `Templates` and `Strings` still matched. The screenshot's font has no emoji, so the fox shows as a box there; the bytes over serial were right. Picture: `Claude outputs/Tinker slice 2 text in GS-OS.png`.
   **Slice 3 (8 Dec 2026), being built a piece at a time:**
   - **Piece 1, lists. Done.** `[1, 2, 3]`, `[...a, x, ...b]`, `list[i]`, `list.length`, `for (const x of list)`, `list[i] = x` and `list[i] += x`, `list.with(i, x)`, `list.toSpliced(start, skip, items...)`, and `==` / `!=` item by item. Lists hold ints, floats, bools, strings and lists. Outside the list stops (as for strings): `Lists, line 88: stopped: this place is outside the list`. `toSpliced` keeps its start and count inside the list, and a start below 0 counts from the end, as JavaScript's does.
   - **Counted values:** every string and list starts with its count and its *shape* (`runtime.h`), a small description gen.c writes into the program's read-only data (the linker fills in the addresses inside it). The shape says what a list holds, so one `tk_rt_release` frees any value and everything in it, and `==` compares any two. A string's layout gained the shape too (a literal's is never read).
   - **Values, not shared:** `let b = a;` shares the list and adds one to its count. Changing it (`b[0] = 99`, `with`, `[...b, x]`) changes it where it is if nobody else holds it, and copies it first if they do, so `a` never sees the change, and a loop setting items doesn't copy each time. `tinker/runtime/lists.c`.
   - **`int[]` isn't a `float[]`:** inside a list a value is kept as it is, and an int's bits aren't a decimal's, so the checker no longer lets an `int[]` go where a `float[]` is wanted. A list written out, `let scores: float[] = [1, 2.5];`, turns each int into a decimal as it's made. `[]` takes the type it's going into.
   - Found and fixed: a call like `names.with(...)` left its name without a type, which the damaged-file test caught.
   - Tested: `make test-tinker` builds `tinker/tests/run/lists.tnkr` (made code for 937 damaged programs, none crashing). In QEMU on a fresh disk, `tinker Lists` built inside GS/OS (120 ms) and matched `lists.expected` exactly: copies not seen by the original, lists of lists, decimals, lists into and out of functions, and 300,000 rounds each making a list holding a 10 KB string. With the freeing of a list's items taken out on purpose, the same program stopped with `Lists, line 81: stopped: out of memory`, so the test catches a lost item. (A first version of the test didn't: its big string was replaced by `words[1] = ...`, which frees it anyway, so it was moved.) `Text`, `Templates`, `Strings` and `Decimals` still matched. Picture: `Claude outputs/Tinker slice 3 lists in GS-OS.png`.
   - **Piece 2, records. Done.** `{ name: "Paul", lives: 3 }`, `{ ...p, lives: left }` (a field after `...` takes the copied one's place), `p.name`, `p.lives = 2` and `p.lives += 1`, `==` and `!=` field by field, and the empty record (`let p: Player;`: every field empty). Records hold anything a list can, and lists hold records. `tinker/runtime/records.c`.
   - **Laid out by name:** a record's fields are kept in the order of their names, so `{ alive: true, lives: 3, name: "Sam" }` and `{ name: "Sam", lives: 3, alive: true }` are laid out alike and fit the same type, whatever order they're written in. Its shape lists each field's shape in that order.
   - `{ x: 1 }` where `x` is a `float` takes the wanted type and is made as a decimal, as lists do.
   - **Setting inside values** (Paul's choice A, before arrows): `team.players[1].lives = 9`, `grid[1][0] = 30`, `p.name += "!"`, any depth. One way for all of them, simple ones too: from the variable's place, each step asks the runtime where the next item or field is kept (`tk_rt_list_slot`, `tk_rt_record_slot`), making each value on the way one held only there, so a shared one is copied first and nobody else sees the change; then the last place is set (its old value given up) or worked on with `+=`. A `const` can't be changed this way either. Setting several at once with one inside a value (`a, p.x = f();`) isn't made yet, with a message.
   - Tested: `records.tnkr` also sets inside a team's players and a grid, checks the copies made before are unchanged, and sets inside a list in each of its 300,000 rounds. With the giving up of the old value taken out on purpose, it ran out of memory, so that's caught too. `Records`, `Lists` and `Strings` matched in QEMU, built inside GS/OS.
   - Tested: `make test-tinker` builds `tinker/tests/run/records.tnkr` (code made for 951 damaged programs, none crashing). In QEMU on a fresh disk, `tinker Records` built inside GS/OS (125 ms) and matched `records.expected` exactly, including 300,000 rounds each making a record holding a list holding a fresh 10 KB string. With the freeing of a record's fields taken out on purpose, it stopped with `Records, line 74: stopped: out of memory`. (A first version shared one 10 KB string between rounds, so it didn't catch that; it now makes a new one each round.) `Lists`, `Text` and `Strings` still matched. Picture: `Claude outputs/Tinker slice 3 records in GS-OS.png`.

7. **The `tinker` command.** It makes an APP package, so names, run lists and the Finder just work.
   - **Done for slice 1 (8 Dec 2026).** `tinker FILE` checks, makes the code, links it with `crt0`, `libtinker` and `libgs` from its own package, and puts the program in `Home/Apps/NAME` with `gs_make_package`. `Built Counting in 62 ms: Home/Apps/Counting (code 20542 bytes). Type Counting to run it.` Building again replaces the program and keeps the package's id and any lines added to its `package.info`. A Tinkle file is only checked.
   - Found while testing: GS/OS had no way for a program to make an APP package (only `mkvol` on the Mac could). The kernel's create call already took a type for folders, but libgs never passed one, and nothing checked it. Now `gs_create_folder_type(path, "APP")` makes one, and create follows the same type rule as set-type: a folder's type is DIR or APP, a file's never is. So `create -t txt Notes` (lower case) and `create -t DIR Notes` are now refused, as `filetype` already refused them.
8. **GS/Edit.** Build and Build and Run for TNKR files, with errors jumping to the line.

**Slice 1 tested (8 Dec 2026):** `make test-tinker` (everything before, plus): the damaged-file test now also makes the code of every program that checks cleanly (about 600 in 20,000, 3,600 across six runs), under the address checker, none crashing; `tinker/tests/run/*.tnkr` are built into GS/OS programs by `tkbuild` (`tinker/tests/tkbuild.c`, all of Tinker on the Mac). In QEMU on a fresh disk: `tinker Counting` (`tinker/tests/run/slice1.tnkr`: sums, factorial, primes, two results, `switch`, `&&`, the smallest int) built in 62 to 130 ms, typing `Counting` ran it with the right answers, and it stopped at the overflow on line 67. `Zero` stopped with `divided by zero`. `tinker Hello` listed its three not-yet-made parts. Rebuilding kept the package's id. `tinker/tests/run/edges.tnkr` (remainders' signs, `SMALLEST % -1`, the biggest multiply that fits, a doubling loop that must stop) printed exactly `edges.expected`. Pictures: `Claude outputs/Tinker step 5 slice 1 in GS-OS.png`. The stop's line reaching the system log file was checked in slice 2: it does.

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
