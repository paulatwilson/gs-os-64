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
| Loops | Both kinds of `for`: `for (let name of names) { ... }` for walking a list, and `for (let i = 0; i < 10; i += 1) { ... }` for counting. `+=`, `-=`, `*=`, `/=` and `%=` are in (8 Dec 2026). `++` and `--` were left out, then brought back: see below (9 Dec 2026) |
| Braces | Always: `if`, `else`, `for` and `while` need `{ }`, even for one line (8 Dec 2026) |
| `switch` | A safer one: a `case` never runs on into the next, so there's no `break`. Several values per case: `case "text", "desktop": { ... }` (8 Dec 2026) |
| Records and types | A record fits a type by its shape, exactly: the same fields, of fitting types. A missing or extra field is a mistake (8 Dec 2026) |
| `none` | Only where the type lists it (`Player \| none`), and `error`. A plain `string` or `Player` is never `none`. `if (x != none) { ... }` makes `x` safe inside (8 Dec 2026) |
| Dropping errors | Never silently: take every result (`let text, err = readFile(...)`) or use `try` (8 Dec 2026) |
| Tinker and the C it wraps | Tinker is meant to be simpler than C: a call may differ from C's when that makes it easier to use, as long as nothing C can do is lost (10 Dec 2026) |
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
| A function's type | TypeScript's way: `(n: int) => int`, with the inputs' names (9 Dec 2026) |
| An arrow's body | Always in `{ }`: `(n) => { return n * 2; }`, as `if` and `for` always need them (9 Dec 2026) |
| An arrow's input types | Worked out from where it goes, as TypeScript does: `names.filter((n) => { ... })` knows `n` is a string. Written when nothing says: `(n: int) => { ... }` (9 Dec 2026) |
| An arrow's output type | Worked out from its `return`, as `let` works its type out; may be written: `(n: int): int => { ... }` (9 Dec 2026) |
| Giving back nothing | `void`, as TypeScript writes it: `() => void`. Also allowed as a named function's output (9 Dec 2026) |
| Building arrows | Three steps, each tested in QEMU: functions as values and arrows that use only their own inputs; arrows that see the live variables around them; then `filter` and `map` (9 Dec 2026) |
| An arrow that could hold itself | Refused with a message, so nothing leaks: an arrow can't see a variable around it that can hold a function (Paul's choice A, 9 Dec 2026). A named function calling itself is fine |
| Working unattended | Paul's rule for choices made while he's away: the most modern JavaScript way, done the TypeScript way, braces and semicolons always, only one way to do each thing (9 Dec 2026). Choices made under it are marked "Claude's, for Paul to check" |
| Choices made while away, checked | Paul went through each on 9 Dec 2026 and kept them (rows below), except `filter` and `map`'s inputs, which he changed |
| Arrows made in a loop | Each round of a loop is its own variable, so each arrow keeps its own round's value, as modern JavaScript does (Paul's choice A, 9 Dec 2026) |
| An arrow that could hold itself, how it's checked | By type: an arrow can't see a variable whose type can hold a function. Simple and always safe, if a little strict (Paul's choice A, 9 Dec 2026) |
| What `filter`, `map` and the rest hand their function | Each item, its index and the list itself, exactly as JavaScript does; the function may take fewer (Paul's choice B, 9 Dec 2026) |
| Text into numbers | `let n, err = int("42");` gives an error for text that isn't a number; spaces around it are allowed (Paul's choice A, 9 Dec 2026) |
| `? :`, `??` and `?.` | All three, as JavaScript has them; `??` and `?.` only on a value that may be none (Paul's choice A, 9 Dec 2026) |
| `??` next to `\|\|` or `&&` | Needs brackets, as JavaScript says: `(a ?? b) \|\| c` (Paul's choice A, 9 Dec 2026) |
| String and list functions | The ones that give a new value; the ones that change a list, or repeat another way (`push`, `forEach`, `concat`, `substring`, `replace`...), are left out (Paul's choice A, 9 Dec 2026) |
| `++` and `--` | Back in, as a statement of their own only: `i++;`, `count--;`, and in a `for` loop's step, `for (let i = 0; i < 10; i++)`. No `++i`, and never inside a value (`x = i++` is a mistake), so there's one way and no puzzles. On a whole number or a decimal, the same as `+= 1` and `-= 1`, overflow check included (Paul's choice A, 9 Dec 2026) |
| Best practice | TypeScript's, for the code and the folder design: `docs/tinker-best-practice.md`, the one place it's kept (Paul's choice, 11 Dec 2026) |
| SynSu | Paul's name for a Tinker framework (from "syntactic sugar"): a Tinkle file someone chooses to import to bring back old JavaScript ways Tinker leaves out, so the core stays one way. Functions only (`forEach`, `concat`, a `push` that gives a new list), plus a way for a Tinkle file to add methods, so `names.forEach(...)` can work. No syntax changes or macros (Paul's choice A, 9 Dec 2026). A nice-to-have, not built yet |
| Milestone 2's first calls | The smallest app that works: `newWindow`, `newButton`, `onClick` and `run()`, with `newLabel` and `setText` so a click can show something (Paul's choice A, 9 Dec 2026) |
| Where the window calls live | A Tinkle file, `/Libraries/Toolbox`: `import { newWindow } from "Toolbox";`, as Maths is. It wraps the GS/OS Toolbox (Paul's choice A, 9 Dec 2026) |
| Grid or points | The Toolbox places things in rows and columns, so one program runs in text and on the desktop. A window made with a new flag will be GUI-only and placed in points; no flag keeps the common Toolbox, so nothing changes for programs today (Paul's choice, 9 Dec 2026). Tinker's windows come first, on the grid; the points change to the Toolbox follows as its own piece (Paul's choice A). **Built in the Toolbox (9 Dec 2026), with no flag after all:** `tb_new_window_at` and an `_at` call for each control, buttons and labels first (toolbox-spec, "Windows placed in points"). Tinker's side is next |
| What a click handler gives back | An `error`: `onClick(button, handler)` takes `() => error`, and `run()` shows any error in a Stop alert, so none is silently dropped (Paul's choice B, 9 Dec 2026) |
| A function that gives back only an error | May reach its end, which means no error: `function save(): error { ... }` needs no `return none;` at the bottom. A real error is still given back on purpose (Paul's choice B, 9 Dec 2026) |
| Decimals that aren't numbers | A result that's infinity or NaN (`5 / 0`, `1e308 * 10`, `sqrt(-1)`) stops the program with the file and line, like whole-number overflow (8 Dec 2026) |
| Comparing strings | `<` `<=` `>` `>=` go character by character by Unicode number, so capitals come first. A proper alphabetical compare can come later, as a function (8 Dec 2026) |
| Maths | A Tinkle file in `/Libraries`, `import { sqrt } from "Maths";`, not built in, so programs stay tight (8 Dec 2026) |
| floor, ceil and round | Give an `int`: `floor(2.7)` is `2`, ready to use as one. One too big for an int stops, as overflow does (8 Dec 2026) |
| Stops in C name your line | Made code notes its file and line in the runtime (`tk_rt_where`) before every call into C, so anything made in C can stop with the caller's line (8 Dec 2026) |
| Exact maths | libgs's maths functions are musl's, borrowed unchanged: within a unit in the last place, exact where the answer is (`pow(2, 10)` is `1024.0`). libgs's own short series had been good to about 1 part in 10^10, fine for drawing but not for Tinker's exact printing (8 Dec 2026) |
| What print takes | Any one printable value: a string, int, float or bool, shown as `string()` shows it, so `print(0.1 + 0.2)` works. `"Lives: " + 3` is still a mistake. It's a type, `printable`, for the inputs of functions made in C, so other built-ins can use it too (8 Dec 2026) |
| When a decimal shows an exponent | Python's rule: plain from 0.0001 up to just under 10^16 (`0.0001`, `123.5`, `1.0`), otherwise one digit and an exponent Tinker reads back (`1e16`, `1.5e-7`) (8 Dec 2026) |
| Before Tinker is written in Tinker | Four pieces first, one at a time, each tested before the next: bit operators, fast list growth, bytes, and maps (12 Dec 2026). See "Before Tinker is written in Tinker" |
| Bit operators | `&`, `\|`, `^`, `~`, `<<`, `>>` (keeps the sign) and `>>>` (fills with 0, as in JavaScript), on `int` only, in JavaScript's order (12 Dec 2026) |
| Fast list growth | No new syntax: `names = [...names, x];` adds one item without copying the list, when nothing else holds it. No `push` still (Paul's choice A, 12 Dec 2026) |
| A shift too far | A shift by less than 0 or more than 63 places stops the program with the file and line, as a bug, rather than wrapping round as JavaScript does: best for writing a compiler, where a wrong shift would quietly make wrong code. One written as a number (`1 << 64`) is a mistake when checking, so `x << 5` costs nothing at run time (Paul's choice, 12 Dec 2026) |
| Bytes | A type `bytes` that works like a list of `int`, each item a byte: `let b: bytes = [0x7F, 0x45];`, `b[i]`, `b[i] = x`, `b[i] \|= x`, `b.length`, `b.slice(a, z)`, `b = [...b, x]`, `for (const x of b)`, `==`, `b.with`, `b.indexOf`, `b.includes`. `let b: bytes;` starts empty (Paul's choice A, 12 Dec 2026) |
| How bytes are kept | One real byte each, so a 1 MB file takes 1 MB, not 8 (Paul's choice, 12 Dec 2026) |
| A byte outside 0 to 255 | Stops the program, as a bug; one written as a number (`[256]`, `b[0] = 300`) is a mistake when checking (Paul's choice, 12 Dec 2026) |
| Bytes and text | `bytes("text")` gives its UTF-8; `string(b)` gives the text, each bad byte shown as U+FFFD, as JavaScript's TextDecoder does (Paul's choice, 12 Dec 2026) |
| 16, 32 and 64-bit numbers in bytes | Nothing built in: written with bit operators (Paul's choice, 12 Dec 2026) |
| Binary files | `readBytes(name): bytes, error` and `writeBytes(name, b): error`. `writeBytes` keeps an existing file's type; a new one is BIN if it starts 7F 45 4C 46 (an ELF program), else DAT (Paul's choice, 12 Dec 2026) |
| Maps | `Map<string, int>`, as TypeScript writes it: a value like lists and records, copied on change, counted, found by a hash (Paul's choice, 12 Dec 2026) |
| Using a map | The way lists are used: `m[k] = v`, `m[k] += 1`, `m[k]` gives `V \| none`, `m.has(k)`, `m.size`, `m.keys()` and `m.values()` as lists, `m.without(k)` gives a new map. No `set` or `delete` (Paul's choice, 12 Dec 2026) |
| A map's keys | `string` or `int`; any other is a mistake with a message (Paul's choice, 12 Dec 2026). A choice of texts (`"text" \| "desktop"`) is strings, so it may be a key too (for Paul to check) |
| A map's order | `keys()` and `values()` in the order the keys were first added, as JavaScript's Map; setting a key again keeps its place (Paul's choice, 12 Dec 2026) |
| An empty map | `let ages: Map<string, int>;` (Paul's choice, 12 Dec 2026) |
| `m[k] += 1` when k isn't there | Starts from the empty value (0, 0.0, ""), so counting words is just `counts[w] += 1;`, as Go does (Paul's choice A, 12 Dec 2026) |
| The compiler written in Tinker | Its command is `tk` (Paul, 12 Dec 2026); its source is `userland/commands/tk`. See "Tinker in Tinker" |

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
- `a ? b : c`, `a ?? b` and `a?.name`
- bit operators on whole numbers: `&`, `|`, `^`, `~`, `<<`, `>>`, `>>>`, and `&=` to `>>>=`
- `bytes`, a list of bytes kept one byte each, with `readBytes` and `writeBytes` for binary files
- maps, as TypeScript writes them: `Map<string, int>`, `m[k] = v`, `m.has(k)`, `m.keys()`
- the string and list functions that give a new value: `s.trim()`, `s.split(",")`, `list.find(...)`, `list.toSorted(...)` and the rest (see "Strings and lists")
- `import` and `export` for modules

**Left out**
- classes, `this`, `new`, prototypes
- `var`
- `===`: Tinker has only `==`, and it compares properly
- `undefined`: Tinker has only `none`
- optional semicolons
- `++i`, and `++` or `--` inside a value (`x = i++`): `i++;` is a statement of its own
- `if`, `for` and `while` without braces
- `switch` falling through from one case to the next

**Smaller rules the reader follows (8 Dec 2026, Claude's reading of "JavaScript family", for Paul to check)**
- Comments `//` and `/* */`; `else if`, `break`, `continue`, `return`.
- `i++;` and `i--;` (9 Dec 2026, Paul's choice A) are read as `i += 1;` and `i -= 1;` (`step_by_one` in `parse.c`), so the checker and code maker have nothing new; the node keeps `++` or `--` as written, for messages: `++ works on a whole number or a decimal, and this is string`. Anywhere else, the message says `(++ and -- go after a name, on a line of their own, as in count++;)`. A side effect, as in JavaScript: `a--b` no longer reads as `a - -b`.
- Operators, weakest first, as in JavaScript: `? :`, `??`, `||`, `&&`, `|`, `^`, `&`, `==` `!=`, `<` `<=` `>` `>=`, `<<` `>>` `>>>`, `+` `-`, `*` `/` `%`, then `!`, `-`, `~` and `try` in front of a value, and `.`, `?.`, calls and `[ ]` after one. `a ? b : c ? d : e` chooses from the right, as in JavaScript. No `**` (`pow` is in Maths). Bit operators came on 12 Dec 2026: since `&` `|` and `^` are weaker than `==` and `<`, `flags & 4 == 0` means `flags & (4 == 0)`, which is never right, so the reader says `== is worked out before &, so a & b == c means a & (b == c): write (a & b) == c`. `??` next to `||` or `&&` needs brackets, as in JavaScript (Paul's choice, 9 Dec 2026): `a ?? b || c` says `?? can't sit next to || without brackets, as it isn't clear which goes first: write (a ?? b) || c or a ?? (b || c)`. The reader checks it, where brackets are still visible.
- Strings in double quotes only. Escapes `\n`, `\t`, `\r`, `\0`, `\\`, `\"`, `\'`, `` \` ``, `\$`, `\{`, and `\u{F814}` (a character by its Unicode number, as in JavaScript; 11 Dec 2026). Numbers: `42`, `0xFF`, `1.5`, `1.5e3`.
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
- Functions are values (slice 3): `let pick = twice;`, `apply(twice, 5)`, `steps[1](7)`, `button.onClick(2)`, `adder()(10, 20)`. A value fits a function type exactly: the same number of inputs and outputs, each of the same type (an `int` output doesn't fit a `float` one, as in lists).
- Functions can't be compared with `==`, nor lists and records holding them.
- A written-out list whose first item is `none` needs a written type, as `[]` does: `let marks: (int | none)[] = [none, 1];`.
- A function made in C (`print`) can't be a value yet: wrap it in an arrow that calls it.
- Inside an arrow, `break` and `continue` only reach loops inside it, and `return` leaves the arrow.
- After `case`, a value in `( )` followed by `:` is the case's value, so an arrow there can't have a written output type.
- (Paul's choice, 9 Dec 2026.) An arrow sees the variables around it live, as JavaScript does. Each round of a `for` loop, and of a `for ... of`, is its own variable, as in JavaScript, so arrows made in a loop each keep their own round's value. A `let` inside a loop is a new variable each time round, too.
- (Paul's choice, 9 Dec 2026.) Paul's choice A is checked by type: an arrow can't see a variable around it whose type can hold a function (a function, or a list or record holding one), since only such a box could end up holding the arrow that holds it. Hand it in as an input instead.
- (Paul's choice B, 9 Dec 2026.) `list.filter(f)` and `list.map(f)` hand `f` each item, its index and the list itself, as JavaScript does, and `f` may take fewer (`(item) => { ... }`), as TypeScript allows. So do `find`, `findIndex`, `some` and `every`; `reduce` hands the sum first, then the same three. `filter`'s function gives back a `bool`; `map`'s output type is worked out, so `numbers.map((n) => { return `${n}`; })` is a `string[]`.
- A `switch` needn't cover every choice yet.

**Types**
- `int` (whole numbers, 64-bit) and `float` (decimals, 64-bit)
- `bool`, `string`, lists, records made with `type`
- `bytes` (0 to 255 each), and maps: `Map<string, V>`, `Map<int, V>`
- `error`, and `none` for "no error"
- functions: `(n: int) => int`, `() => void`
- any of them or none: `Player | none`, `int | none`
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
   - `tinker/lib/Tinker.tnkl`, on the disk as `System/Commands/tinker/Libraries/Tinker` (locked): `print`, `input`, `readFile`, `writeFile`, `args`, `exit`; since 12 Dec 2026, `readBytes` and `writeBytes` too.
   - The parser now takes `function name(...): type;` (made in C) in Tinkle files, and refuses it in programs.
   - Types are only checked once every file reads cleanly. After a mistake the value counts as fitting anything, so one slip gives one message. Messages come out file by file, down each file.
   - Messages in words, e.g. `p: field alive is missing (Player needs it)`, `maybe may be none: check first, as in if (maybe != none) { ... }`, `readFile gives back 2 things (string, error): take them all, as in let a, b = ...; or use try`, `later is set on line 11, below this function: a function can only use variables set above it`, `can't find the Tinkle file Nowhere (looked in /Main Drive/Tinker Tests, Home/Libraries and /Libraries)`.
   - **Stack:** checking recurses like reading. Message-making is kept out of line (`OUT_OF_LINE`), so a level costs about 180 to 290 bytes in the GS/OS build and 64 levels about 19 KB. Before that change a level cost up to 830 bytes (53 KB at 64), too near the 64 KB stack.
   - Tested (`make test-tinker`, under the address checker): `tinker/tests/check/good.tnkr` uses every rule correctly, with `Player.tnkl` beside it and `libs/Numbers.tnkl` as a library (called `Maths` until slice 2, when the real Maths library came), and must give exactly the types in `good.types`; `mistakes.tnkr` (32 kinds) and `mistakes2.tnkr` (19) must give exactly the messages in their `.out` files. The built-in Tinkle file checks itself. Then `parse_fuzz -check`: 20,000 damaged programs read and type-checked (260,000 while building): none crashed or hung, every message points inside its file, and any that checked cleanly had a type on every value and a meaning for every name.
   - Found and fixed while testing: `&&` didn't know its left side had checked for none; a message after an unknown name complained about the unknown's type too; the built-in file checked against itself was read twice (files are now known by their real path); a field set with `=` had no type in the tree (found by the fuzzer).
   - In QEMU on a fresh disk: `tinker Game` (the good file) found `Player` beside it and `Maths` in `Home/Libraries`, and checked cleanly in 42 ms; `tinker Greet` found `Words` in `/Libraries` and caught `greet(42)`; `Deep` (40 calls inside 20 ifs) checked in 8 ms, so the stack is fine; both mistakes files gave the same messages as the Mac; `Notes` (TXT) was refused. Pictures: `Claude outputs/Tinker step 4 checking in GS-OS.png`, `Tinker step 4 mistakes in GS-OS.png`.
   - Not done yet: nothing from this list (adding and removing items came with lists, `int("42")` and narrowing after an early `return` on 9 Dec 2026).
5. **Making code from the tree.** Simple and correct first; faster code later.
6. **The runtime** (`libtinker`, C on libgs): strings, lists and records with counting, `print`, `input`, files, errors, and bugs stopping with the file and line in the system log.

   Steps 5 and 6 are built together, in slices (Paul's choice):
   1. Whole numbers, bools, `if`, loops, `switch`, functions, and printing. **Done (8 Dec 2026).**
   2. Strings, templates and decimals (`float`, moved here from slice 1: turning text into decimals and back exactly needs its own code, which libgs didn't have). Pieces: exact decimals in libgs (done), decimals in Tinker (done), the Maths library (done), strings kept and compared (done), templates (done), `.length`, `s[i]` and `.bytes` (done), `switch` on strings (done, with piece 4).
   3. Lists and records, with counting, and arrow functions (Paul's choices, 8 Dec 2026). Pieces: lists (done), records (done), arrows with `filter` and `map` (done, 9 Dec 2026).
   4. `none`, errors, `try`, files and `input`. **Done (9 Dec 2026).**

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
   - **Piece 3, the Maths library. Done.** `tinker/lib/Maths.tnkl`, on the disk as `/Libraries/Maths` (TNKL, locked): `pi`, `sqrt`, `abs`, `floor`, `ceil`, `round`, `pow`, `sin`, `cos`, `tan`, `atan2`, `log`, `exp`, and (12 Dec 2026, for `tk`'s code maker) `floatBits` and `bitsFloat`, a decimal's 64 bits as an int and back, copied, not converted (bits that aren't a real number stop the program, as any decimal result does; `maths.tnkr` tests them, and `tools/tests/maths-test.sh` puts it on the disk as a project; in GS/OS, 12 Dec 2026, it printed the six new lines exactly and stopped on line 39), each made in C (`tinker/runtime/maths.c`, in libtinker; a program carries only what it imports). `floor`, `ceil` and `round` give an `int` (Paul's choice); `round` sends halves away from zero, worked out from the cut-off part so `0.49999999999999994` rounds to 0. A decimal result is checked by the made code, so `sqrt(-1)` stops with the caller's line.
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
   - **Piece 3, step 1: functions as values, and arrows that use only their own inputs. Done (9 Dec 2026).** A named function's name is a value (`let pick = twice;`), and so is an arrow, `(n: int) => { return n * n; }`. Either can go in a variable, an input, a list or a record, be handed back, and be called from any of them: `f(x)`, `steps[1](7)`, `ok.onClick(2)`, `adder()(10, 20)`. Function types are written `(n: int) => int`, or `(name: string) => void` for one giving back nothing. An arrow's untyped inputs, and its outputs, take their types from where it goes; with nothing there, its outputs come from its first `return` (all of these Paul's choices).
   - **How a function is kept:** a counted value like the rest (`struct tk_function` in `runtime.h`: count, shape, code). A named function or an arrow is one kept in the program's read-only data (count -1, never freed), made once, its code's address filled in by the linker (an ABS64 fix-up against `tinker.code`, whose place is known once the code is laid out). It's called with its inputs in x0 up and itself in x9, ready for step 2, where an arrow will find the variables it sees through it. The caller holds its reference until the call is done.
   - **Arrows are made after the code they're in:** each arrow met gets a label, and its code is made as a function once the function around it is finished, with its own frame, so it gives up its own strings at its own `ret`.
   - **What step 1 can't make yet:** an arrow using a variable from the function or `{ }` around it says so, with its line (`an arrow using bonus, from around it, isn't made yet (the next step)`). Top-level variables are globals, so arrows and named functions can already use those. Each variable now notes the function or arrow it belongs to (`owner` in `tree.h`), so the code maker can tell. A function made in C can't be a value, nor be handed a function, yet.
   - Tested: `make test-tinker`, with `tinker/tests/run/functions.tnkr` and `tinker/tests/check/arrows.tnkr` (11 messages, including the inputs with no type, a missing `return`, `void` in the wrong place, `break` inside an arrow and `==` on functions). Code made for 892 damaged programs, none crashing. In QEMU on a fresh disk, `tinker Functions` built inside GS/OS (80 to 133 ms) and matched `functions.expected` exactly, including 300,000 rounds each handing a new 10 KB string through an arrow kept in a list and a function kept in a variable. With the giving up of an arrow's strings taken out on purpose, it stopped with `Functions, line 40: stopped: out of memory` (inside the `shout` arrow, in the loop). `Decimals`, `Edges`, `Lists`, `Maths Test`, `Records`, `Strings`, `Templates` and `Text` still matched. Pictures: `Claude outputs/Tinker slice 3 functions in GS-OS.png`, `Tinker slice 3 functions leak test.png`.
   - **Piece 3, step 2: arrows that see the variables around them. Done (9 Dec 2026).** An arrow sees the variables of the function or `{ }` around it, live, both ways: a change made after the arrow is made is seen, and an arrow's change is seen outside. A variable outlives the function that made it, so `makeCounter()` can hand back a counter. Arrows inside arrows see variables any number of levels out. Each round of a loop is its own variable, as in JavaScript.
   - **How:** the checker notes each variable an arrow sees (`see` in `check.c`) and marks it `boxed`; each arrow between it and the variable's own function keeps it too (`captures` in `tree.h`). A boxed variable's place holds a counted box (`struct tk_box`: count, shape, value, the value's shape); every read and write goes through one path (`value_place` in `gen.c`), so a box is just another place. A `let` makes a new box (so does each round of a `for ... of`, and a `for` loop's variable before each step); an input an arrow sees is boxed as the function starts. An arrow that sees variables is made each time it's met (`tk_rt_function_new`) holding a reference to each box; when called, it finds them through itself, in x9, which it keeps in its frame. Giving up the last reference to a function gives up its boxes, and a box gives up its value. `tinker/runtime/functions.c`.
   - **Nothing can leak through a loop of references** (Paul's choice A): a variable that can hold a function can't be seen by an arrow, with the message `an arrow can't use action from around it, since action can hold a function (it could hold the arrow itself, and never be freed): hand it in as an input`.
   - Tested: `make test-tinker` with `tinker/tests/run/closures.tnkr` (code for 916 damaged programs, none crashing) and the new message in `arrows.tnkr`. In QEMU, `tinker Closures` built inside GS/OS (120 ms) and matched `closures.expected` exactly: live changes both ways, two counters, an input seen, a string changed after, loops giving each round its own, arrows two levels deep, setting inside a list an arrow sees, and 300,000 rounds each with a new 10 KB string seen by a new arrow and a new counter. With a function's boxes not given up, on purpose, it stopped with `Closures, line 120: stopped: out of memory`. `Functions`, `Lists`, `Records` and `Strings` still matched. Pictures: `Claude outputs/Tinker slice 3 closures in GS-OS.png`, `Tinker slice 3 closures leak test.png`.
   - **Piece 3, step 3: `filter` and `map`. Done (9 Dec 2026).** `numbers.filter((n) => { return n % 2 == 0; })`, `names.map((name, i) => { return `${i + 1}. ${name}`; })`, chained, on lists of any kind, with arrows, arrows that see variables, or named functions (`numbers.map(twice)`). Each gives a new list; the list it's called on is unchanged.
   - **C calls Tinker:** the runtime walks the list and calls the function for each item through `tk_rt_call` (`functions.c`), a few instructions that put the inputs in x0 up and the function in x9, as made code does, and jump to its code. The same will let handlers (`onClick`) be called from the event loop. Each item handed over gets its own reference (the function takes it over), and the caller's file and line are put back after each call, so a stop names the right line.
   - Tested: `make test-tinker` with `tinker/tests/run/filters.tnkr` (code for 844 damaged programs, none crashing) and four new mistakes in `arrows.tnkr` (a filter giving back an int, `map()` with nothing, three inputs, the wrong item type). In QEMU on a fresh disk, `tinker Filters` built inside GS/OS (109 ms) and matched `filters.expected` exactly, including 300,000 rounds each filtering and mapping a list holding a new 10 KB string. With `map` not giving up its list, on purpose, it stopped with `Filters, line 92: stopped: out of memory`. `Closures`, `Functions`, `Lists`, `Records`, `Strings`, `Templates`, `Text`, `Decimals` and `Edges` still matched. Pictures: `Claude outputs/Tinker slice 3 filters in GS-OS.png`, `Tinker slice 3 filters leak test.png`. **Slice 3 is complete.**

   **Slice 4 (9 Dec 2026), built while Paul was away, under his rule (the modern JavaScript way, the TypeScript way, one way only):**
   - **`none`.** A value that may be none (`Player | none`, `string | none`, `int | none`) is kept as the other type is, with none as 0: a string, list, record or function is a pointer, so 0 is free. An `int`, `float` or `bool` that may be none goes into a small counted box (`T_BOXED` in the code maker, `struct tk_box` in the runtime), so 0 is none for those too; the box is opened where the checker has proved it isn't none (`if (n != none) { n + 1 }`, `n ?? 0`). `x == none` compares with 0. `let p: Player | none;` starts as none. `==` on lists and records holding none works. Narrowing now works on `const` names too (`for (const m of marks) { if (m != none) { ... } }`).
   - **Errors are values.** An error is its words underneath, a counted string, and no error is none (0). `error("age can't be below 0")` makes one; `string(err)` gives its words, or `none`. A function may give back an error as its last result.
   - **`try f(...)`:** when f's error isn't none, a function hands it straight back as its own last result, its other results empty, giving up whatever f gave; in loose code the program stops with the error and its line, in the system log too: `Errors, line 97: stopped: No Such File: Not found`.
   - **Files** (`tinker/runtime/files.c`): `readFile(name): string, error` and `writeFile(name, text): error`, from the program's current folder, as the shell finds names. Errors use GS/OS's own words: `No Such File: Not found`. A file written is a TXT. **`input(prompt): string`** reads a line (Ctrl-C ends the program, as at any prompt). **`args(): string[]`** gives the words typed after the program's name, quotes respected (`Ask one "two words"`); made code hands the runtime `main`'s argc and argv first (`tk_rt_start`).
   - **Text into numbers** (Paul's choice A, 9 Dec 2026): `let n, err = int("42");` and `float("1.5")`, with an error when the text isn't one: `"12abc" isn't a whole number`, `"9223372036854775808" is too big for an int`, `"ten" isn't a number`. Spaces around it are allowed, as JavaScript's `Number()` allows them. `int(2.5)` is unchanged: a decimal can always become an int, text can't, so text gives an error with it.
   - **C hands back two results** in x0 and x1 (`struct tk_two`, the ARM64 C rule for a 16-byte struct), as a Tinker function with two results does, so `readFile` and `int("42")` need nothing special.
   - Tested: `make test-tinker` with `errors.tnkr`, `reading.tnkr` and `maybe.tnkr`. In QEMU, each built inside GS/OS and matched its `.expected` exactly (see the last bullet of this slice for the full run); `Ask` read a typed name and printed its words. Each has a 300,000-round leak loop; `errors` and `reading` make a new 10 KB error or text each round, `maybe` makes and gives up 40 boxes each round. With, on purpose, `string(err)` not giving up its error, `int(text)` not giving up its text, `replaceAll` not giving up its string, and a box not freed, each stopped with `out of memory` (`Errors, line 83`, `Reading, line 54`, `Methods, line 76`, `Maybe, line 61`). Pictures: `Claude outputs/Tinker slice 4 errors in GS-OS.png`, `Tinker slice 4 input in GS-OS.png`, `Tinker Methods in GS-OS.png`, `Tinker Maybe in GS-OS.png`, `Tinker Choices in GS-OS.png`, `Tinker Reading in GS-OS.png`, and `Tinker leak test Errors.png`, `... Reading.png`, `... Methods.png`, `... Maybe.png`.
   - Found and fixed: running out of memory while making a box said `line 0`; the code maker now notes the line of the value or statement it's making (`here` in `gen.c`), so it says `Maybe, line 61`.
   - Found and fixed: `int("0123...x")` (digits, then a letter) said "too big for an int"; it now checks the text is a number before its size.

   **Beyond the slices (9 Dec 2026, made under Paul's rule; he checked each and kept them, except the change below):**
   - **`a ? b : c`, `a ?? b`, `a?.name`**, as in JavaScript. `? :`'s two choices must be one type (an int and a float make a float; either with none makes `T | none`), and each side sees the names the condition checked for none. `??` is only for a value that may be none, and `?.` only on one that may be (otherwise `.`, with a message), so there's one way for each. `?.` can't be set. `tinker/tests/run/choices.tnkr`, `tinker/tests/check/choices.tnkr`.
   - **Strings and lists**: the modern JavaScript functions that give a new value and leave the old one as it was, one table (`tinker/methods.h`) read by both the checker and the code maker, made in `tinker/runtime/methods.c`. Strings: `includes`, `startsWith`, `endsWith`, `indexOf`, `slice`, `trim`, `trimStart`, `trimEnd`, `toUpperCase`, `toLowerCase`, `split`, `replaceAll`, `repeat`, `padStart`, `padEnd`. Lists: `includes`, `indexOf`, `join` (a list of strings only), `slice`, `find`, `findIndex`, `some`, `every`, `toReversed`, `toSorted`. Places count characters, as `.length` does, and one below 0 counts from the end, as in JavaScript. `toSorted` takes a comparison (`(a, b) => { return a - b; }`), and keeps equal items in order. `s.repeat(-1)` stops, as a bug. Left out as other ways of doing what Tinker already has: `push`, `pop`, `sort`, `reverse` (they change the list), `forEach` (`for ... of`), `concat` (`[...a, ...b]`), `at` (`s[i]`), `substring` and `substr` (`slice`), `replace` (`replaceAll`). `list.reduce((sum, item, index) => { ... }, start)` as in JavaScript, with the starting value always written (one way), whose type, made wider as a let's is, is the sum's. Not made yet: `flatMap`, and `join` on numbers (map them to text first: the message says how). Bytes and maps have theirs in the same table (12 Dec 2026): see "Before Tinker is written in Tinker", pieces 3 and 4.
   - **`{ name, lives }`** is `{ name: name, lives: lives }`, as in JavaScript.
   - **Narrowing after an early exit**, as TypeScript does: after `if (p == none) { return; }`, or `continue` or `break`, the rest of the `{ }` knows `p` isn't none. (The "Not done yet" list above loses "narrowing after an early `return`".)
   - **C calls Tinker one way** (`tk_rt_hand` in `functions.c`), with up to four inputs, for `reduce`'s sum, item, index and list.
   - **The list as a third input (Paul's choice B, 9 Dec 2026).** `tens.map((n, i, list) => { return `${n}/${list.length - i}`; })`. Each call hands the item, its index and the list, each with a reference of its own (`tk_rt_ask`).
   - **Found and fixed: a leak.** A function handed fewer inputs than it takes (`words.filter(() => { return true; })`) never gave up the ones it skipped, so a counted item leaked. Now each function value knows how many inputs it takes (`inputs` in `struct tk_function`, written by the code maker, copied by `tk_rt_function_new`), and `tk_rt_hand` gives up the ones it won't take. One path for every call from C, so `filter`, `map`, `find`, `some`, `every`, `findIndex`, `reduce` and `toSorted` all get it.
   - Tested: `make test-tinker`, with `filters.tnkr` using the list in each function and skipping inputs in its 300,000-round loop, and `arrows.tnkr` now refusing four inputs to `map`; the reader's `mistakes.tnkr` has the `??` mixes (two refused, two in brackets allowed). In QEMU on a fresh disk, built inside GS/OS: `Filters` matched `filters.expected` exactly. With the giving up of skipped inputs taken out on purpose, it stopped with `Filters, line 120: stopped: out of memory` (the `map((w) => ...)` taking one of three). Then `Functions`, `Closures`, `Methods`, `Maybe`, `Errors`, `Reading`, `Choices`, `Library`, `Lists`, `Records`, `Strings`, `Templates`, `Text`, `Decimals`, `Maths Test` and `Edges` all still matched. Pictures: `Claude outputs/Tinker list input in GS-OS.png`, `Tinker list input leak test.png`.
   - **`++` and `--` (Paul's choice A, 9 Dec 2026).** `tinker/tests/run/steps.tnkr`: a `for` loop's step, a countdown, decimals, a field, list items inside lists, copies left unchanged, and the overflow stop on line 55. `mistakes2` has `++` on a string, a bool, an `int | none` and a const; the reader's `mistakes.tnkr` has four in the wrong place. `make test-tinker` passes. In QEMU, a set-up disk with the new `tinker`: `Steps` built inside GS/OS (126 ms) and matched `steps.expected`; `Wrong Steps` gave the four messages; `Counting` still right. Pictures: `Claude outputs/Tinker plus plus in GS-OS.png`, `Tinker plus plus mistakes in GS-OS.png`.
   - **A Tinkle file written in Tinker:** `tinker/tests/run/Shapes.tnkl` (an exported type, const and functions, and one not exported), imported by `library.tnkr`. In GS/OS the file sits beside the program, as `Shapes` (TNKL).
   - Known differences from JavaScript: `toUpperCase` changes each character on its own, by musl's tables, so `ß` becomes `ẞ` (JavaScript makes `SS`); `trim` takes off spaces, tabs and line ends, not every Unicode space.
   - **The full run in QEMU (9 Dec 2026):** on a fresh disk, built inside GS/OS and compared line by line with their `.expected` files: `Library` (with `Shapes` beside it), `Maybe`, `Methods`, `Choices`, `Reading`, `Errors`, `Filters`, `Closures`, `Functions`, `Lists`, `Records`, `Strings`, `Templates`, `Text`, `Decimals`, `Maths Test` and `Edges`: all matched. (Edges' stop names its file `Edges` in GS/OS, `edges` in its `.expected`, made on the Mac.)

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

## Milestone 2: windows

**Step 1, a window, buttons and a label (9 Dec 2026). Done.**

```
import { newWindow, newButton, newLabel, setText, onClick, run } from "Toolbox";

let count = 0;
let win = newWindow("Clicker", 10, 40);       // title, rows, columns
let add = newButton(win, 2, 2, "Add one");     // window, row, column, name
let label = newLabel(win, 5, 2, 36, "Clicked 0 times");

function addOne(): error {
    count++;
    setText(label, `Clicked ${count} times`);
}

onClick(add, addOne);
run();
```

- **`tinker/lib/Toolbox.tnkl`**, on the disk as `/Libraries/Toolbox` (TNKL, locked): `Window`, `Button` and `Label`, and `newWindow`, `newButton`, `newLabel`, `setText`, `onClick` and `run`, each made in C (`tinker/runtime/toolbox.c`, in libtinker), wrapping the Toolbox's own calls.
- **Types made in C:** `export type Window;`, a name and `;`, as a function made in C is written, and only in a Tinkle file. Underneath it's a pointer C made (`T_HANDLE` in `check.h`). Each such type fits only itself (a `Button` isn't a `Window`), can go in variables, lists, records and inputs, and can be compared with `==`, but has no fields, no empty value (`let w: Window;` needs a starting value), and can't be printed or added to. Not yet: `Window | none`.
- **`run()`** starts nothing itself: the first `newWindow` starts the Toolbox. It waits for events; a pressed button calls its handler through `tk_rt_hand` (as `filter` does), and an error the handler gives back is shown in a Stop alert with OK. Closing a window hides it (it isn't freed, so a `Button` or `Label` still held can't point at freed memory) and gives up its buttons' handlers; closing the last one ends `run()`, the Toolbox gives the screen back, and the program carries on below it. A second `onClick` on a button replaces the first.
- **C borrows what it's handed:** a function made in C may now be handed a function, and any counted value (a list, a record...) is given up by the caller after the call, as strings always were (`borrowed` in `gen.c`). C keeps its own reference to anything it holds on to (`onClick` does).
- **Every Tinker program is linked with the Toolbox libraries too:** `libtb`, `libink` and `libfoundry` sit beside `libgs` in `tinker`'s package. One list, `tinker/libraries.h`, read by the `tinker` command and `tkbuild`; one Makefile rule makes each. The linker takes only what a program reaches, so text programs are unchanged in size (`Steps` 44,451 bytes before and after); a windowed one is about 244 KB, most of it the Toolbox, Ink and the font reader.
- **A stop gives the screen back first:** a program that stops while its windows are open used to print its stop where nobody saw it (the Toolbox had the screen, and that output is thrown away); it went only to the system log. Now there's one way out, `tk_rt_stopped` in `runtime.c`, which first calls whatever has the screen (`tk_rt_before_stop`, set by toolbox.c to `tb_end`), so the stop is on screen and in the log. `try` in loose code goes the same way.
- Tested: `make test-tinker`, with `tinker/tests/check/handles.tnkr` (types made in C, from `Gadgets.tnkl`: five mistakes), `tinker/tests/run/ending.tnkr` (functions giving back only an error reaching their end, an arrow too, `try` on one), `tinker/tests/run/clicker.tnkr` (built, not run: it waits for clicks), `Toolbox.tnkl` checked, and the reader's `mistakes.tnkr` with `type Made;` in a program. In QEMU, in text, on a fresh disk: `tinker Clicker` built inside GS/OS in about 200 ms; the window showed; Space on Add one counted; Go wrong with fewer than 3 clicks gave a Stop alert with the handler's error, Return closed it; three clicks later Go wrong gave no error and set the label. Its 300,000 `onClick` calls, each replacing the last with a new arrow seeing a new 10 KB string, finished; with the giving up of the old handler taken out on purpose it stopped with `Clicker, line 31: stopped: out of memory`, on screen. Then `Ending`, `Steps`, `Filters`, `Functions`, `Closures`, `Maybe`, `Errors`, `Reading`, `Choices`, `Library`, `Lists`, `Records`, `Strings`, `Templates`, `Text`, `Decimals`, `Maths Test`, `Edges` and `Methods` all matched. Pictures: `Claude outputs/Tinker Clicker window in GS-OS.png`, `Tinker Clicker alert in GS-OS.png`, `Tinker Clicker no error in GS-OS.png`, `Tinker Toolbox leak test.png`.
- Not tested yet: on the desktop (`open Clicker`); the test scripts drive GS/OS over serial, in text.
- **Quitting:** Quit is now the Toolbox's, in every program (Paul's choice, 9 Dec 2026; toolbox-spec, "Quit is the Toolbox's"): a Tinker window with no menus gets File with Quit, and Ctrl-Q (the system key and Q on the desktop) ends `run()`. Tested in QEMU, in text: `Clicker` printed `Closed after 1 clicks.` after Ctrl-Q.

**Step 2, windows placed in points (9 Dec 2026). Done.** For the desktop only, wrapping the Toolbox's `_at` calls (toolbox-spec, "Windows placed in points"):

```
import { newWindowAt, newButtonAt, newLabelAt, moveAt, setSizeLimitsAt, onClick, onResize, setText, run } from "Toolbox";

let win = newWindowAt("Points", 320, 140);              // title, width, height
let add = newButtonAt(win, 16, 100, 96, 24, "Add one"); // window, x, y, width, height, name
setSizeLimitsAt(win, 240, 100, 0, 0);                   // smallest, largest (0: the screen)
onResize(win, (width, height) => {
    moveAt(add, 16, height - 40, 96, 24);
});
run();
```

- **Calls that match the Toolbox's** (Paul's choice A): `newWindowAt`, `newButtonAt`, `newLabelAt`, `moveAt`, `setSizeLimitsAt` and `onResize`, one for each job, no flags.
- **Run in text, `newWindowAt` stops the program** (Paul's choice A): `Points, line 12: stopped: this window needs the desktop: start the program there, or with open` (`TK_STOP_NEEDS_DESKTOP`).
- **`onResize`'s handler is handed the new width and height** (Paul's choice A): `(width: int, height: int) => error`, an error shown in a Stop alert as for `onClick`. *Claude's, for Paul to check: only a points window keeps a resize handler; given a window in cells, `onResize` does nothing.*
- **`setSizeLimitsAt`**, as the Toolbox's (Paul's choice A): with no smallest size the window keeps its size and has no grip.
- **`moveAt(control: Button | Label, ...)`** (Paul's choice A): a choice of types made in C is itself one underneath, a pointer C made, as a choice of texts is a string (`kind` in `gen.c`). `Window | none` is still not made.
- **One list of handlers** in `toolbox.c`, a button's and a window's alike (`struct handler`), so closing a window gives up both kinds, and every handler is called one way (`call`).
- Tested: `make test-tinker`, with `tinker/tests/run/points.tnkr` (built, not run: it waits for clicks) and `handles.tnkr` (a `Gadget | Knob` input taking either, and refusing a record). In QEMU: `tinker Points` built inside GS/OS in 190 ms; typed in text, it stopped at line 12 with the message above; with `open Points`, two clicks counted, and resizing with the grip moved the button and the size label and showed `620 by 291`. Its 300,000 `onResize` calls, each replacing the last with a new arrow seeing a new 10 KB string, finished; with the giving up of the old handler taken out on purpose it stopped with `Points, line 38: stopped: out of memory`, in the system log. That stop didn't show on screen at first (a program started with `open` has nowhere to print); now every stop gives up through the kernel, which names it in a Stop alert (system-log-spec, "Programs that stop"), and it does. Pictures: `Claude outputs/Tinker Points in text.png`, `Tinker Points on the desktop.png`, `Tinker Points resized.png`.

**Step 3, check boxes, radio sets, drop-downs and text fields (9 Dec 2026). Done.** On the grid and in points, wrapping the Toolbox's calls (Paul's choice 1: the value controls now, menus as their own step). Paul's rule for this step: make everything consistent with what's there, and ask only what the rules don't answer; so the choices below are *Claude's, for Paul to check*.

```
import { newWindow, newCheck, newRadio, newField, onCheck, onChoose, onEdit, setText, newLabel, run } from "Toolbox";

let win = newWindow("Controls", 10, 40);
let bold = newCheck(win, 1, 2, "Bold");                                   // window, row, column, name
let size = newRadio(win, 3, 2, ["Small", "Medium", "Large"], false);     // names, down
let name = newField(win, 5, 2, 30, "notes.txt");                          // columns, text
let said = newLabel(win, 7, 2, 36, "");
onCheck(bold, (on) => { setText(said, `Bold: ${on}`); });
onChoose(size, (choice) => { setText(said, `Size: ${choice}`); });
onEdit(name, (text) => { setText(said, `Name: ${text}`); });
run();
```

- **Calls that match the Toolbox's,** as step 2's do: `newCheck`, `newRadio`, `newDropdown`, `newField`, `newPasswordField`, and each with `At` for points (a box in place of row, column and size). Four new types made in C: `Check`, `Radio`, `Dropdown` and `Field` (a password field is a `Field`).
- **Names are a `string[]`,** the modern way, not the Toolbox's `"a|b"`. A `|` in a name shows as `¦`, as Standard File shows one, so the choices still count right.
- **A radio set's direction is `down: bool`,** in place of the Toolbox's `TB_RADIO_DOWN` flag (Tinker has no flags: `newButton` dropped the default-button one).
- **Handlers are handed the new value** (Paul's choice 1, and as `onResize` is handed its size): `onCheck(check, (on: bool) => error)`, `onChoose(control: Radio | Dropdown, (choice: int) => error)`, `onEdit(field, (text: string) => error)`, after each change typed. An error shows in a Stop alert, as for `onClick`. The program's own `setChecked`, `setChoice` and `setText` don't call them (the Toolbox sends no event for them).
- **Reads and sets for any time:** `isChecked` and `setChecked`, `getChoice` and `setChoice` (from 0), `getText`, and `setText` now takes `Label | Field` (a label still works as before). `moveAt` takes all six control types.
- **One kind of handler for everything** (`struct handler` in `toolbox.c`): each control or window that can have one gets its place when it's made, with what it's handed (`hand_nothing`, `hand_value`, `hand_text`, `hand_size`), so run() calls every handler one way (`happened`), for `TB_EVENT_CONTROL`, `TB_EVENT_TEXT` and `TB_EVENT_RESIZE` alike.
- Tested: `make test-tinker`, with `tinker/tests/run/controls.tnkr` (on the grid) and `points.tnkr` (now with a check box, a radio set, a drop-down and a field placed in points); both built, not run, as they wait for the person. In QEMU, in text: `tinker Controls.tnkr` built inside GS/OS in 131 ms; ticking Bold showed `Bold: true`, Space on the radio set `Size: 1`, the drop-down opened and `b` then Return gave `Who: 1`, typing in the field `Name: X`, in the password field `Password: 3 letters` (dots shown), and Reset put everything back (`Reset (bold false, size 0, name notes.txt)`). Its leak loop (300,000 rounds, each giving the field a new 10 KB string, reading it back, and a new `onEdit` handler seeing both) finished in about 27 seconds; with `getText`'s string kept on purpose it stopped with `Controls.tnkr, line 49: stopped: out of memory`, on screen. On the desktop, `open Points.tnkr`: clicks on Loud (`Loud: true`), Fast (`Speed: 1`), the drop-down's menu and bob (`Who: 1`), and typing in the field (`Name: notes.txt-two`). The arrow keys weren't tried then: the test sent each byte of one apart, so it arrived as Esc; sent whole, as in step 5, they work. Not tried: `Controls` on the desktop (the same calls as in text, drawn as `Points` is). Pictures: `Claude outputs/Tinker Controls in text.png`, `Tinker Points controls on the desktop.png`.

**Step 4, menus (9 Dec 2026). Done.** A window's bar, wrapping the Toolbox's Menu Manager. Paul's rule: consistent with what's there, ask only what the rules don't answer; so every choice below is *Claude's, for Paul to check*.

```
import { newWindow, newMenu, addItem, addSeparator, setMenuBar, setTicked, isTicked, onClick, run } from "Toolbox";

let win = newWindow("Menus", 10, 50);
let view = newMenu("View");
let bold = addItem(view, "Bold", "B");     // menu, name, shortcut ("" for none)
setMenuBar(win, [view]);
onClick(bold, () => {
    setTicked(bold, !isTicked(bold));
});
run();
```

- **Calls that match the Toolbox's:** `newMenu`, `addItem`, `addSeparator`, `setMenuBar`. Two new types made in C: `Menu` (the Toolbox's) and `MenuItem` (Tinker's own small record of a menu and the Toolbox's item number, as the Toolbox knows an item by those).
- **Choosing an item is `onClick`,** as pressing a button is: `onClick(control: Button | MenuItem, () => error)`, an error shown in a Stop alert. No new kind of handler.
- **A shortcut is one letter, or `""` for none** (as a drop-down with no names is `""`). Anything else stops the program: `Bad.tnkr, line 4: stopped: a shortcut is one letter, A to Z, or "" for none` (`TK_STOP_NOT_A_SHORTCUT`), so a wrong one is never quietly dropped. Reserved letters are the Toolbox's to warn about, as for any program.
- **The bar is a list,** `setMenuBar(window, menus: Menu[])`, as a radio set's names are; windows can share menus. The Toolbox still puts Quit at the end of the first menu itself.
- **Ticks and greying out:** `isTicked` and `setTicked` for an item; `isEnabled` and `setEnabled` for any control or item (`Button | Label | Check | Radio | Dropdown | Field | MenuItem`), one pair for both, as the Toolbox greys either out.
- **Handlers:** an item's handler is kept with the others (`struct handler`, now keyed by any control, item or window), with no window of its own, as a menu can be on several. It's given up when `run()` ends.
- Tested: `make test-tinker`, with `tinker/tests/run/menus.tnkr` (built, not run: it waits for the person). In QEMU, in text: Ctrl-O gave `Open chosen`; Ctrl-B ticked Bold (`Bold: true`, and the tick showed in the menu); Ctrl-G ran Big's last handler only (`Big chosen (10001 bytes seen)`); Lock greyed out Big and Loud (`false, false`), after which Ctrl-G did nothing; Ctrl-Space opened the bar, with Bold ticked and Big greyed. Its leak loop (300,000 new handlers for Big, each seeing a new 10 KB string) finished in about 3 seconds; with the old handler kept on purpose it stopped with `Menus.tnkr, line 47: stopped: out of memory`. On the desktop, `open Menus.tnkr`: File and View on the bar at the top, with the shortcuts shown, and choosing Bold showed `Bold: true`. Not tried: About's error alert from a menu (the same `call` as `onClick`'s, already tested). Pictures: `Claude outputs/Tinker Menus in text.png`, `Tinker Menus on the desktop.png`.

**Step 5, tabs, bars, lists and text areas (9 Dec 2026). Done.** Every Toolbox control is now in Tinker, on the grid and in points. Paul's rule: consistent with what's there; every choice below is *Claude's, for Paul to check*.

```
import { newWindow, newList, newTextArea, setRows, onChoose, onClick, run } from "Toolbox";

let win = newWindow("Panels", 20, 60);
let files = newList(win, 2, 2, 6, 56, ["Name", "Size"], [30]);   // headings, widths of all but the last
let notes = newTextArea(win, 9, 2, 0, 0);                         // 0: the rest of the window
setRows(files, [["Letter.txt", "2 K"], ["Jetmobile", "120 K"]]);
onChoose(files, (row) => { ... });      // a row picked
onClick(files, () => { ... });          // a row opened: Return, or a click on the row already picked
run();
```

- **Calls that match the Toolbox's:** `newTabs`, `newBar`, `newList`, `newTextArea`, each with `At`. Four new types made in C: `Tabs`, `Bar`, `List` and `TextArea`.
- **The same reads and handlers, widened:** tabs and a list's picked row are a choice (`getChoice`, `setChoice`, `onChoose`), as a radio set's are; a text area's text is `getText`, `setText` and `onEdit`, as a field's is; a bar's is `getPercent` and `setPercent`. `moveAt`, `isEnabled` and `setEnabled` take every control.
- **A list's rows are a `string[][]`,** each row its cells, replacing all of them (`setRows`), and its headings a `string[]` (`[]` for none), a `|` showing as `¦` as in names. Its widths are an `int[]` for all but the last column, which takes what's left, as the Toolbox's do (in points for `newListAt`); 8 columns at most, the Toolbox's limit.
- **A list has two handlers:** `onChoose` for a row picked (the Toolbox's `TB_EVENT_SELECT`) and `onClick` for a row opened (`TB_EVENT_CONTROL`), as a button's press is. So each handler now says which event it answers (`struct handler`'s `event`), and `run()` finds a handler by its control and event, one way for all.
- **A text area is the control it is:** the Toolbox gained `tb_text_control(t)` (it was private, `tbt_control`), so `setText`, `getText`, `moveAt` and the rest take a text area as they take any control. `tb_move_text_at`, which did the same, is gone (Paul's choice, 9 Dec 2026): one way to move a control.
- **Text area options:** none when it's made, as `newButton` dropped the default-button flag; set afterwards (milestone 3, step 8).
- **A value past an int's range goes to its nearest end** before the Toolbox keeps it in range (`small` in `toolbox.c`), so `setPercent(bar, 5000000000)` is 100, never a wrapped number.
- Tested: `make test-tinker`, with `tinker/tests/run/panels.tnkr` (on the grid) and `points.tnkr` (now with tabs, a bar, a list and a text area placed in points, the list and text area following the window's size). In QEMU, in text: Right moved the tabs (`Tab 1, bar 50%`, the bar half full); Down picked a row (`Row 1 picked (20002 seen before)`: only the last of 300,000 handlers kept); Return opened it (`Opened row 1`); typing in the text area gave `Notes: 27 characters`; `Song|One.mid` showed as `Song¦One.mid`. Its leak loop (300,000 rounds of a new list row and a new 10 KB text, read back, and a new handler) took about 55 seconds; with each row's cells kept on purpose it stopped with `Panels.tnkr, line 43: stopped: out of memory`. On the desktop, `open Points.tnkr`: tab Two (`Page: 1`, the bar full), a row clicked (`File: 1`), typing in the text area, and resizing to 564 by 552 with the text area following. Pictures: `Claude outputs/Tinker Panels in text.png`, `Tinker Points panels on the desktop.png`, `Tinker Points panels resized.png`.

**Step 6, combo boxes and search boxes (11 Dec 2026). Built, not yet tried in QEMU.** The Toolbox's two newest controls (toolbox-spec, "Combo box" and "Search box over a list", tested by Paul 11 Dec 2026), on the grid and in points. Paul's rule: consistent with what's there; the choices below are *Claude's, for Paul to check*, but for the `At` calls.

```
import { newWindow, newCombo, newList, setRows, newSearch, newLabel, setText, getText, onChoose, onEdit, run } from "Toolbox";

let win = newWindow("Combos", 16, 50);
let look = newCombo(win, 1, 2, 24, ["Keycap", "Keys", "Phosphor"]);     // window, row, column, columns, names
let people = newList(win, 5, 2, 8, 46, ["Name", "Town"], [20]);
setRows(people, [["Sam", "Ryde"], ["Bob", "Cowes"], ["Ann", "Ryde"]]);
let find = newSearch(win, 3, 2, 30, people);                            // ..., the list it narrows
let said = newLabel(win, 14, 2, 46, "");
onChoose(look, (place) => { setText(said, `Look ${place}: ${getText(look)}`); });
onEdit(find, (text) => { setText(said, `Finding: ${text}`); });
onChoose(people, (row) => { setText(said, `Row ${row}`); });          // "ryde", then Ann: row 2, not 1
run();
```

- **Calls that match the Toolbox's:** `newCombo` and `setNames` (`tb_new_combo`, `tb_combo_names`), `newSearch` (`tb_new_search`), and `newComboAt` and `newSearchAt`. Two new types made in C: `Combo` and `Search`.
- **The `At` calls needed two new Toolbox calls,** `tb_new_combo_at` and `tb_new_search_at` (Paul's choice, 11 Dec 2026; toolbox-spec, "Combo and search boxes in points").
- **Names are a `string[]`,** a `|` showing as `¦`, as a drop-down's are.
- **A combo box is also a field:** `getText`, `setText`, `onEdit`, `isEnabled`, `setEnabled` and `moveAt` take it. It has two handlers, as a list has: `onChoose` for a name picked, handed the name's place in its names (from 0; the Toolbox keeps no choice for a combo box, so it's the event's `item`, `hand_item`), and `onEdit` for its words, after each change typed. Picking a name puts it in the field without calling `onEdit`. `setNames` leaves its words alone. `getChoice` doesn't take one: what's in it is its words.
- **A search box is a field too** (`getText`, `setText`, `onEdit`...). The list keeps its own `onChoose` and `onClick`, unchanged, and while it's narrowed every row keeps its number: `getChoice`, `setChoice`, `setRows` and both handlers count every row, shown or not, as the Toolbox's calls do. `setText` on the box narrows the list, as typing does.
- **One search box to a list:** a second stops the program, `stopped: a list has one search box at most` (`TK_STOP_TWO_SEARCHES`), rather than as out of memory. `toolbox.c` marks a list with a box among its handlers (`SEARCHED`, never called).
- Tested: `tools/tests/combos-test.sh` puts `tinker/tests/run/combos.tnkr` on the disk as Combos (built, not run, by `make test-tinker`: it waits for the person). Its leak loop gives the combo box 300,000 new names (one a new 10 KB string) and a new `onChoose` seeing them, and the search box new words, read back; `combos-test.sh leak` keeps `setNames`' joined names on purpose and must stop with `out of memory`. Not yet run: Paul builds and runs it.

### The person's look (Paul, 11 Dec 2026)

```
import { getControlsTheme, getTitleBarTheme, getPointerTheme, isLight } from "Toolbox";
print(`${getControlsTheme()}, ${isLight() ? "light" : "dark"}`);   // "Keycap, dark"
```

- **Four calls, none taking anything:** `getControlsTheme`, `getTitleBarTheme` and `getPointerTheme` give the chosen theme's name as in `System/Themes` (`"None"` for the built-in look); `isLight` is true when Appearance's Light or Dark is Light. For a program that draws its own and wants to match.
- **Made in C** from `tb_theme_name` and `tb_look_light` (toolbox-spec, "The person's look"). Read fresh each call, so they're right after Appearance saves; there's no handler for a change yet.
- Tried: `tinker/tests/run/look.tnkr`, a window showing all four, with Again to read them afresh. Checked by `tkcheck`; not yet run: Paul builds and runs it.

## Milestone 3: drawing and sound

Ink first, then Foundry (it builds on Ink's pictures), then Music Shop (Paul's choice 1, 9 Dec 2026). Paul's rule while he's away: decide by the language's rules, and stop and ask where they don't answer; so every choice below is *Claude's, for Paul to check*, and what the rules don't answer is under "Still to ask Paul".

**Step 1, drawing with Ink (9 Dec 2026). Done.**

```
import { newWindow, onPaint, redraw, onMouseDown, run } from "Toolbox";
import { Canvas, rect, circle, text } from "Ink";

let win = newWindow("Draw", 20, 60);
let x = 100.0;
onPaint(win, (canvas, width, height) => {
    rect(canvas, 0, 40, width, height - 40, 0xFF202830);   // colours are 0xAARRGGBB
    circle(canvas, x, 100, 30, 0x80E04040);                // half see-through
    text(canvas, 16, 180, "Hello", "Ada.64", 24, 0xFFFFFFFF);
});
onMouseDown(win, (mx, my) => {
    x = mx;
    redraw(win);
});
run();
```

- **A new Tinkle file, `/Libraries/Ink`,** as the Toolbox's is: `import { rect } from "Ink";`, wrapping `ink.h` (`tinker/runtime/ink.c`). Calls that match Ink's: `fill`, `rect`, `roundRect`, `circle`, `text` and `textWidth`. (A `line` call, with round ends, came first; it went when paths came, step 5.)
- **A canvas comes from the window, in its paint handler:** `onPaint(window, (canvas: Canvas, width: float, height: float) => error)` in the Toolbox, handed the window's canvas and its size, as `onResize` is handed its size. `redraw(window)` asks for it to be called soon. It draws over any controls (the Toolbox calls the painter after them). In text there's no canvas, so it's never called, and the program runs on (rule 2: text is a cut-down version).
- **A canvas is drawn on only while its window paints.** Ink's canvas lasts only that long, so a `Canvas` is Tinker's own small record (`struct tk_canvas`, one per window, never freed, as windows aren't), live only during the handler; drawing on it at any other time stops: `draw on a canvas only in its window's onPaint handler` (`TK_STOP_NOT_PAINTING`). Nothing ever draws into dots that are gone.
- **Places and sizes are `float`s,** in points from the window's top left, as Ink's are (an `int` fits a `float`, so `rect(canvas, 10, 10, 50, 50, ...)` is fine).
- **A colour is an `int`, `0xAARRGGBB`, as Ink's `ink_colour` is** (Paul's choice, 9 Dec 2026; it was solid `0xRRGGBB`): AA is how solid, `FF` solid and `00` not drawn, so solid red is `0xFFFF0000` and half see-through red `0x80FF0000`. Handed to Ink as it is. Outside `0x00000000` to `0xFFFFFFFF` it stops (`TK_STOP_NOT_A_COLOUR`). Not chosen: JavaScript's canvas takes CSS strings ("#2080c0"); an `int` is checked by the type checker and costs nothing to read. Tested: `draw.tnkr` and `game.tnkr` changed to match, with a half see-through circle in `draw.tnkr`, built inside GS/OS and seen over the blue on the desktop (`Claude outputs/Tinker see-through colours.png`). Not tested on screen: the stop for a colour out of range.
- **A font is named, as in `System/Fonts`** ("Ada.64", "Ada.64 Mono"), as CSS names a font family: opened the first time it's named and kept, so there's nothing to free. A name that isn't there, or won't open, stops (`TK_STOP_NO_FONT`).
- **The mouse:** `onMouseDown`, `onMouseMove` (while held) and `onMouseUp`, each handed `(x: int, y: int)`, in points from the window's top left, as the Toolbox gives them; pressed where no control is. A window's handlers are found by what they answer (`event` and now `how`, for the mouse's three).
- **A handler's error is shown once it's back in `run()`,** not inside it, since a paint handler runs while the Toolbox draws and can't open an alert there (`show_error`); one way for every handler.
- Tested: `make test-tinker`, with `tinker/tests/run/draw.tnkr` (built, not run: it waits for the person). In QEMU, on the desktop: `open Draw.tnkr` drew a rounded rectangle, a circle, a line and words in Ada.64 and Ada.64 Mono; a drag drew dots where the pointer went, each press and move redrawing the window. In text it ran on with an empty window and closed with Ctrl-Q. Its leak loop (300,000 new painters, each seeing a new 10 KB string, with the words measured each time) finished; with the old painter kept on purpose it stopped at its `onPaint` line with `stopped: out of memory`, on screen. Pictures: `Claude outputs/Tinker Draw on the desktop.png`.

**Step 2, a game's frames and held keys (9 Dec 2026). Done.** The Toolbox's game calls that need no Foundry: frames come as fast as the screen shows them, and the program asks which keys are held.

```
onFrame(win, (time) => {               // milliseconds since the program's windows started
    let step = (time - last) * speed;
    last = time;
    if (isKeyDown("ArrowLeft")) { x -= step; }
    redraw(win);
});
```

- **`onFrame(window, (time: float) => error)`,** handed the time in milliseconds, as JavaScript's `requestAnimationFrame` hands its time, so a game moves on by the time since the last frame and runs at one speed however many frames come (the Toolbox's own advice). It turns on the window's frames (`tb_want_frames`); the handler answers each with `redraw`. In text there are no frames.
- **`isKeyDown(code: string): bool`,** by JavaScript's key codes (`KeyboardEvent.code`): "KeyA" to "KeyZ", "Digit0" to "Digit9", "F1" to "F12", "ArrowLeft" and the other arrows, "Space", "Enter", "Escape", "Tab", "Backspace" and the punctuation keys, each the same key whatever the keyboard's letters (the Toolbox follows keys by their USB number). Shift, Ctrl, Alt and the system key never come as keys, so their codes aren't there; any code that isn't followed stops: `not a key code the Toolbox follows: ...` (`TK_STOP_NOT_A_KEY`), never quietly false. The front window's keys only; always false in text.
- Tested: `make test-tinker`, with `tinker/tests/run/game.tnkr`. In QEMU, on the desktop: `open Game.tnkr` drew a ball; holding Right for 1.5 seconds moved it about 300 points (0.2 a millisecond), then holding Down moved it down; frames came at about 30 a second in QEMU. `BadKey.tnkr` (`isKeyDown("ShiftLeft")`) stopped with the message. The leak loop (300,000 new frame handlers, each seeing a new 10 KB string, and four keys asked about each round) finished; with the old handler kept on purpose it stopped at its `onFrame` line with `out of memory`. Picture: `Claude outputs/Tinker Game on the desktop.png`.

**Foundry: Paul's choice (9 Dec 2026): match the C Toolbox.** `onPaint` stays Ink's, drawn as now; the window's `onPaint` is what's drawn when the GPU can't, as in C. Built in steps from step 9 on.

**Step 3, sound through Music Shop (9 Dec 2026). Done.** A new Tinkle file, `/Libraries/MusicShop` (`tinker/runtime/music.c`), in text and on the desktop alike.

```
import { playSound, playSong, stopSong } from "MusicShop";

let err = playSound("Sounds/Boing.wav");                   // a WAV file
err = playSong("Music/Theme.mid", true);                   // a MIDI song, round for ever
```

- **Calls that match Music Shop's:** `playSound` (a WAV), `playSong(file, loop: bool)`, `pauseSong(paused: bool)`, `stopSong`, and `stopSounds` (every WAV playing now; the song goes on, so there's one way to stop each).
- **Each gives back an `error`,** as `writeFile` does: a file that can't be played names it, as GS/OS words it (`Nowhere.wav: Not found`), and no sound at all is `Music Shop: ...`. The words are made one way for files and sound alike (`tk_rt_error_about`, moved out of `files.c`).
- **The library is called `MusicShop`,** with no space, so `import ... from "MusicShop";` reads as the other libraries do.
- **Not wrapped:** the Ensoniq chip's registers and memory and the Apple II speaker's clicks: they're for programs written as a IIgs program is, and Tinker has no use for them yet.
- Tested: `make test-tinker`, with `tinker/tests/run/sounds.tnkr`. In QEMU, in text, with the sound recorded through QEMU's WAV output: the startup chime and Little Foxcroft's theme were both in the recording; `Nowhere.wav: Not found` came back as an error. Not seen: the pause, as QEMU's WAV recorder drops time when the computer running it falls behind ("Resetting rate control"), so the recording's timing can't show where the pause was. The leak loop (300,000 tries at a missing song, each error naming a new 10 KB string) finished; with the error's words kept on purpose it stopped with `Sounds.tnkr, line 25: stopped: out of memory`. Tested by Paul on the Mac (10 Dec 2026, `tools/tests/sounds-test.sh`, which counts the tries on screen): the song went quiet at the pause and went on where it left off; memory stayed at 256K through the tries; Return stopped it. With `leak` it stopped with `out of memory`, but the song played on: found a kernel race. A program's end rang its watchers (`GS_BELL_ON_END`) inside `release`, before the task was marked Done, so Music Shop's sweep found it still alive and kept its song. Now `current_done` in `sched.c` marks it Done, then rings (`task_watch_ended` moved out of `process.c`), so a watcher woken by an end always finds it Done. Paul ran the leak test again (10 Dec 2026): stopped with `out of memory`, and the song stopped too.

**Step 4, things made in C are counted, and SVG pictures (9 Dec 2026). Done.** Paul's choice 1: Tinker frees things made in C itself, as it frees strings.

- **Every value of a type made in C is counted** (`struct tk_handle` in `runtime.h`): a small record holding C's thing (`c`) and what giving it up means (`give_up`), with its count and shape (`TK_SHAPE_HANDLE`) as strings have, so the generated code keeps and gives up references to it as to any counted value (`counted` in `gen.c` now takes `T_HANDLE`). When the last reference goes, `give_up(c)` is called, then the record is freed.
- **What giving up does is the library's:** a picture is disposed (`ink_dispose_picture`); a window's canvas is freed; a window, control, menu or menu item gives up nothing, as the Toolbox keeps it while it's on the screen (closing a window still only hides it). *Claude's, for Paul to check.*
- **One record for each thing,** so `a == b` says whether they're the same thing (the runtime's `tk_rt_equal`, as for lists; handles no longer compare as bare pointers).
- **C is handed the record,** and takes `c` from it; every Toolbox, Ink and Music Shop call was changed to match (`toolbox.c`, `ink.c`). A thing C makes goes back to Tinker as a new record (`tk_rt_handle`).
- **A side gain:** `Window | none` and the like are now kept as the type is, with none as 0, as for any counted value, so that gap is closed.
- **SVG pictures, the first thing freed:** `openPicture(file): Picture | none, error` (none and the error if it can't be read or uses what GS/OS can't draw, as Ink says why), `drawPicture(canvas, picture, x, y, width, height, opacity)` (fitted, centred, keeping its shape) and `pictureSize(picture): float, float`, matching Ink's calls.
- Tested: `make test-tinker`, with `tinker/tests/run/pictures.tnkr` and `Confetti.svg` beside it. In QEMU, on the desktop: the picture drawn at two sizes, the smaller half see-through, its size `100.0 by 100.0`, and `Nowhere.svg: isn't there` as the error. Every earlier test program still builds, and `Menus.tnkr` (menus, items, greying out, a list of menus handed to C) behaves as before in text. **Freeing shown directly:** 20,000 pictures opened and dropped left the program at 384 KB (Ctrl-T's Tasks); with giving up turned off on purpose, 503.1 MB.
- **Running out of memory in a library now stops the program** (found by this step's leak test). With the leak put in on purpose, the program reached 503 MB and then went on for ever: Ink, out of memory, gave back "couldn't be read: out of memory" as an ordinary reason, so `openPicture` handed it to the program as an error, which the test passed over (in a 30,000-round check, 20,614 opens failed that way). The root cause is that running out of memory looked like a fault in the file. Now:
  - Ink gives one reason for it, always the same, `ink_out_of_memory` (`ink.h`), wherever it runs out (reading a file, a font, a picture, checking a font), so a caller can tell it apart.
  - Tinker stops on it, as it does when its own memory runs out: `openPicture` and fonts compare with `ink_out_of_memory`, and every GS/OS error Tinker turns into a value (`readFile`, `writeFile`, Music Shop) goes through one function, `tk_rt_gs_error`, which stops on `GS_ERR_NO_MEMORY`.
  - Tested: with the leak on purpose, `Pictures.tnkr, line 30: stopped: out of memory`, on screen. (Memory running out inside Ink's drawing calls: closed in step 6.)
- The full 300,000-round loop without the leak takes about 25 minutes, as each round reads the file from disk.

**Step 5, paths (10 Dec 2026). Done.** Any outline, as Ink's, and lines drawn with a pen.

```
import { newPath, moveTo, lineTo, stroke, fillPath, capRound, joinRound } from "Ink";

let pen = newPath();
moveTo(pen, 260, 40);
lineTo(pen, 360, 92);
let wire = newPath();
stroke(wire, pen, 6, capRound, joinRound, 4);    // the line's outline, as a shape
// in onPaint:
fillPath(canvas, wire, 0xFF40C060);
```

- **Calls that match Ink's paths:** `newPath`, `clearPath`, `moveTo`, `lineTo`, `quadTo`, `cubicTo`, `arc`, `close`, `addRect`, `addRoundRect`, `addCircle`, `fillPath` and `stroke`, each the C call without `ink_`, in Tinker's camel case. A `Path` is a thing made in C, freed once nothing holds it (`ink_dispose_path`), so there's no dispose call. It can be built at any time; only `fillPath` needs the canvas.
- **`line` is gone** (Paul's choice, 10 Dec 2026): Ink in C has no line call, and with paths it was a second way to draw one. A line is a path drawn with `stroke`.
- **`stroke(out, line, width, cap, join, miterLimit)`, as `ink_stroke`:** every setting given each time, so there's no default to choose (JavaScript's butt ends against the old `line`'s round ones). Ends and corners are Ink's numbers, as constants in `Ink.tnkl`: `capButt`, `capRound`, `capSquare`, `joinMiter`, `joinRound`, `joinBevel`. Anything else stops (`TK_STOP_NOT_A_CAP`, `TK_STOP_NOT_A_JOIN`), as a colour does. *Claude's, for Paul to check: the constants' names, as `pi` is named in Maths.*
- **`out` and `line` must be two paths:** `ink_stroke` adds to `out` while it reads `line`, so one path as both would read memory that has moved. Tinker stops (`TK_STOP_SAME_PATH`), and `ink.h` now says so. *Claude's, for Paul to check.*
- **Running out of memory while building a path now shows, and stops** (the rule from step 4). Ink used to drop the point and carry on, so a path could quietly lose part of its shape. Now Ink remembers it (`ink_path_out_of_memory(p)`, new in `ink.h`, cleared by `ink_clear_path`), and every Tinker path call checks it. *Claude's, for Paul to check: a change to Ink's C side; nothing else in the system calls it yet.*
- Filling with a cut-out, within other paths, and with gradients: step 7.
- Tested: `make test-tinker`, with `tinker/tests/run/paths.tnkr` (built, not run: it waits for the person) and `draw.tnkr` (its line is now a stroked path). In QEMU, both built inside GS/OS; on the desktop `open Paths.tnkr` drew a heart from two curves, a ring with a hole (a circle with one drawn the other way inside it), three zig-zags showing each end and corner, a wave from two quadratic curves, a closed rounded box drawn as a line, and a half see-through square. Its leak loop (300,000 paths made, built, stroked into another and dropped, and one path cleared and rebuilt) finished (within about four minutes; not timed closely). With the path freeing taken out on purpose it stopped with `Paths.tnkr stopped: out of memory (line 76 of Paths.tnkr)`, on screen: the `stroke` line, so Ink's new flag is what caught it. Pictures: `Claude outputs/Tinker paths.png`, `Claude outputs/Tinker paths leak caught.png`. *Not tested:* the three new stops on screen.

**Step 6, Ink's drawing running out of memory stops too (10 Dec 2026). Done.** Paul's choice: close the last gap in the rule from step 4.

- **The root cause:** Ink's drawing calls (a shape, words, a path filled) drew nothing, or part of it, when memory ran out, and said nothing, so Tinker couldn't tell.
- **Now the canvas remembers it:** `ink_canvas` has `out_of_memory` (new in `ink.h`), set by any drawing call that couldn't finish and cleared by `ink_canvas_init`. It's set where Ink's memory is taken while drawing: filling a shape (`fill`, and its GPU form), the path a round rectangle or circle is made from, the path words are made from, a letter's outline (`font.c`), and filling any path that had itself lost points (step 5's flag), so pictures and strokes are covered through it. Plain rectangles and `fill` take no memory.
- **Tinker checks it after every drawing call** (`drawn` in `tinker/runtime/ink.c`): `fill`, `rect`, `roundRect`, `circle`, `text`, `fillPath` and `drawPicture`, and stops with `out of memory` at the program's line. The Toolbox makes the window's canvas afresh for each paint, so it starts clear.
- *Claude's, for Paul to check:* a field on the canvas, as its other settings are (`zoom`, `engine`), where a path, whose insides are hidden, has a call.
- **A picture whose working paths can't be made** (`ink_new_path` giving NULL in `svg.c`'s `draw`) marks the canvas too, added in step 7 once `svg.c` was committed. **Not covered:** what Foundry's GPU engine does with no memory.
- Tested: `make test-tinker`; the whole system built (`make all`). In QEMU, with Ink's circle path left undisposed on purpose, a temporary program (not merged) drawing 2,000 circles a frame stopped with `Inkleak.tnkr stopped: out of memory (line 9 of Inkleak.tnkr)`, the `circle` line, on screen. Before this step it would have gone on drawing nothing. Picture: `Claude outputs/Tinker drawing out of memory caught.png`.

**Step 7, filling with a cut-out, within other paths, and with gradients (10 Dec 2026). Done.**

```
let across: Gradient = {
    radial: false, spread: spreadPad,
    a: 160, b: 0, c: 0, d: 1, e: 20, f: 0, fx: 0, fy: 0,     // (0,0) to (1,0) placed from x 20 to 180
    offsets: [0, 1], colours: [0xFFE04040, 0xFF2080C0],
};
// in onPaint:
fillCut(canvas, square, hole, 0xFF2080C0);
fillWithinAll(canvas, full, [track], 0xFF40C060);       // a bar's fill kept in its rounded track
fillGradient(canvas, box, [], across, 1);
```

- **`fillCut(canvas, shape, cut, colour)`,** as `ink_fill_cut`. `cut` is a `Path`, never none: a fill with nothing cut is `fillPath`, so there's one way. *Claude's, for Paul to check.*
- **Only `fillWithinAll(canvas, shape, within: Path[], colour)`** (Paul's choice, 10 Dec 2026): it does what `ink_fill_within` does with a list of one, so that one isn't wrapped. Up to 4 paths, Ink's limit; more stops (`TK_STOP_TOO_MANY_WITHIN`). An empty list fills all of it, as "inside every one of none" means.
- **A gradient is a record matching C's `ink_gradient`** (Paul's choice, 10 Dec 2026: it follows the rules most closely): `Gradient` in `Ink.tnkl`, with C's fields by name (`radial`, `spread`, `a` to `f`, `fx`, `fy`), its stops as two lists, `offsets` and `colours`, as C's two arrays are, and `spreadPad`, `spreadReflect` and `spreadRepeat` as constants. `fillGradient(canvas, shape, within: Path[], gradient, opacity)` as `ink_fill_gradient`. The first record handed to C: C reads its fields by place, which is the order of their names (`gen.c`'s `field_place`), named once in `ink.c` (`enum gradient_field`).
- **A gradient Ink can't draw stops** (`TK_STOP_NOT_A_GRADIENT`): no stops or more than 16, a different number of offsets and colours, an offset outside 0 to 1 or less than the one before, or a spread that isn't one of the three. Colours are checked as everywhere (`TK_STOP_NOT_A_COLOUR`).
- Tested: `make test-tinker`, with `tinker/tests/run/fills.tnkr` (built, not run: it waits for the person). In QEMU, built inside GS/OS; on the desktop `open Fills.tnkr` drew a square with a round hole cut out past its edge, a bar's fill inside its rounded track, a circle cut by a rounded track's end (within two paths), a red-to-blue gradient across a box, a round gradient lit from the top left, and a reflected stripe gradient inside a rounded lane. Its leak loop (300,000 fills on the first paint, each handed a new gradient with new lists and a new list holding a new path) finished. With C keeping hold of each path it's handed, on purpose, it stopped with `Fills.tnkr stopped: out of memory (line 80 of Fills.tnkr)`, the line making the next path, on screen. Pictures: `Claude outputs/Tinker fills and gradients.png`, `Claude outputs/Tinker fills leak caught.png`. *Not tested:* the two new stops on screen.

**Step 8, a text area's options (10 Dec 2026). Done.** Paul's order: A, then C, then this.

```
let notes = newTextArea(win, 1, 0, 12, 0);
setWordWrap(notes, true);
setLineNumbers(notes, true);
setTabWidth(notes, 2);
```

- **One call for each of the Toolbox's options, on or off:** `setWordWrap`, `setLineNumbers`, `setReadOnly`, `setTabSpaces`, `setAutoIndent` and `setInfoBar`, each a `TB_TEXT_` flag; and `setTabWidth(area, columns)`, as `tb_text_set_tab_width` (1 to 16; others go to the nearest, as the Toolbox keeps it, past an int's range first going to its nearest end, `small`). Tinker has no `|` for numbers, so a flag is a `bool`, as a menu item's tick (`setTicked`) and a control's greying (`setEnabled`) already are.
- **Set after it's made, never when it's made:** `newTextArea` stays as it was, so there's one way. A single-line area is a field (`newField`) and a hidden one a password field, so those two flags aren't offered.
- *Claude's, for Paul to check:* the names; and no `is...` calls to read them back, as the program set them and knows (a menu item's tick has one because the person changes it).
- **The Toolbox gained `tb_control_text(c)`,** the text area a control is (NULL for any other), the other way from `tb_text_control`: Tinker keeps a text area as its control, so every control call takes it, and needs the text area back for these.
- Tested: `make test-tinker`, with `tinker/tests/run/notes.tnkr` (built, not run: it waits for the person). In QEMU, built inside GS/OS; on the desktop `open Notes.tnkr` showed the first area with its words wrapped, line numbers, a tab two columns wide, and the window's info bar ("Line 1 of 3 · Column 1"), and the second read-only, unwrapped and unnumbered. Typing in the first: Return kept the line's indent, Tab put in spaces to the next stop, and the info bar followed ("Line 5 of 5 · Column 13"). Its leak loop (300,000 new 10 KB texts put in, every option turned off and on) finished. With each text kept on purpose it stopped with `Notes.tnkr stopped: out of memory (line 27 of Notes.tnkr)`, the `setText` line, on screen. Pictures: `Claude outputs/Tinker text area options.png`, `Tinker text area typing.png`, `Tinker text area leak caught.png`. *Not tested:* read-only refusing a key (seen only as made), and the options in text.

**Step 9, Foundry step 1: a game's painter on the GPU (10 Dec 2026). Done.** Paul's choices (10 Dec 2026): the GPU painter, then kept pictures (sprites), then layers, one step at a time, 3D later; split as C splits them, the Toolbox's GPU calls in `Toolbox` (`onGpuPaint`, layers) and Foundry's in a new `Foundry` library (from step 10).

```
onPaint(win, (canvas, width, height) => {
    return scene(canvas, width, height);        // whenever the GPU can't
});
let onGpu = onGpuPaint(win, (canvas, width, height) => {
    return scene(canvas, width, height);        // every Ink call drawn by the GPU
});
```

- **`onGpuPaint(window, handler): bool`, as `tb_set_gpu_painter`:** handed a canvas and the window's size in points, as `onPaint`'s handler is, and drawn on with Ink's calls, which the GPU draws (the frame's Ink canvas). False, and the handler isn't kept, with no GPU (always in text). The program still gives `onPaint` the same picture, as C's games do.
- **The Toolbox now says which window it's painting:** `tb_gpu_frame` has `window` (it had none, so a painter for several windows couldn't tell; Tinker's one painter serves every window, as for `onPaint`). *Claude's, for Paul to check.*
- **Text Size on the GPU (Paul's choice, 10 Dec 2026: one meaning of a point everywhere):** the GPU frame's Ink canvas now has the window's zoom, as the window's own canvas has, so a point is the same on both and the mouse's points match. The five C games (Rex Rocket, Ratbags, Little Foxcroft, Oceanus, Bastard Cat) worked out points from the screen's scale alone, so without a GPU they drew too big at a larger Text Size: each now counts dots per point with `ink_dots`, its scale and Text Size, in one place (and Foxcroft's and Oceanus's clicks the same way).
- **Found on the way: the games didn't open at all at a larger Text Size.** Each chose its window's size from the screen's real size, and Text Size then made the window bigger than the screen, so `tb_new_window` refused it and the game ended without a word. Each now asks the Toolbox for the screen in its own cells (`tb_screen_size`, Text Size and all), the units `tb_new_window` takes.
- Tested: `make test-tinker`, with `tinker/tests/run/gpu.tnkr` (built, not run: it waits for the person). In QEMU with virgl (a software OpenGL here, so slow), built inside GS/OS: `open Gpu.tnkr` was drawn by the GPU ("Drawn by the GPU, 400.0 by 260.0"), the ball moving each frame. Its leak loop (300,000 new GPU painters, each seeing a new 10 KB string) finished; with each painter kept on purpose it stopped with `Gpu.tnkr stopped: out of memory (line 55 of Gpu.tnkr)`, on screen. At Text Size 1.5, with the GPU and without: the window 1.5 times the size, a click at the same place giving `pressed at 90, 93` both ways, and all five games opening and filling their windows the same with and without the GPU. Rex Rocket also seen on the GPU at the usual size. Pictures: `Claude outputs/Tinker drawn by the GPU.png`, `Games at Text Size 1.5 on the GPU.png`, `Games at Text Size 1.5 without the GPU.png`, `Tinker GPU leak caught.png`. *Not tested:* the games played past their title screens at 1.5; Text Size 1.25.

**Step 10, Ink's new calls (10 Dec 2026). Done.** Ink gained calls (the other session's theming work, `76f01d5`, and `13b390c` before it); Paul: Tinker needs them too.

- **`pathEvenOdd(path, on)`, as `ink_path_even_odd`:** filled by the even-odd rule, so an outline inside another is a hole whichever way round it goes; used when the path is filled, cut or one of `within`. `clearPath` goes back to the usual rule, as Ink's does.
- **`drawPictureStretched(canvas, picture, x, y, width, height, left, top, right, bottom, opacity)`, as `ink_draw_picture_stretched`:** the picture fills the box with its edges (in its own units, a point each) keeping their size, so a panel's round corners and border stay as they are.
- **Calls into C with more than 8 values, found by it** (11 values, 9 of them decimals). The compiler gave values only in registers (8 for whole numbers, 8 for decimals), so it refused. Now, as C does (AAPCS64), a call into C puts any past those on the stack, 8 bytes each in order (`call` in `gen.c`, room `spill` made below the values and given back after the call). Calls between Tinker's own functions still take 8 at most. *Claude's, for Paul to check.*
- **`blurred(canvas, sx, sy, draw): error`, for `ink_blur` and `ink_draw_dots`** (Paul's choice, 10 Dec 2026: simpler than C, nothing lost; and consistent, as handlers and `filter` take functions): everything `draw` draws on its canvas, shapes, words or pictures, comes out blurred, `sx` points across and `sy` down (the blur's standard deviation, as CSS's `blur()`; 0 for none), laid over what's there. Underneath, the canvas lends `draw` a clear block of dots its size; only what was drawn, with three standard deviations of room round it, is blurred and laid down (`ink_draw_dots`, on the window's canvas or the GPU's). Blurs nest. It gives back `draw`'s error, so it's written `try blurred(...)`, as errors are everywhere. A blur below 0 stops (`TK_STOP_BELOW_ZERO`). Not chosen: `setBlur` (drawing settings held between calls), as no Ink call holds settings.
- **`addText(path, x, y, words, font, size, spacing): float`, for `ink_text_outline`** (Paul's choice, 10 Dec 2026): the words' outlines added to a path, as `addRect` and `addCircle` add theirs, giving back their width; then the usual calls fill them with a gradient, outline them with `stroke` or keep drawing within them. Only changing each point by hand (bending letters) is left out. A letter Ink couldn't read into memory stops.
- Tested: `make test-tinker`, with `paths.tnkr` (a five-pointed star drawn in one outline, filled the usual way and by even-odd, side by side; its leak loop now turning even-odd on and off) and `fills.tnkr` with `Panel.svg` beside it (a panel stretched wide and tall). In QEMU, both built inside GS/OS: the star solid and with a pentagon hole; the panel's corners and border kept wide and tall, only its middle stretched, the tall one half see-through (its 11th value, the opacity, came from the stack). Both leak loops finished. Pictures: `Claude outputs/Tinker even-odd star.png`, `Tinker stretched picture.png`. `blurred`: `tinker/tests/run/glow.tnkr`, built inside GS/OS: a soft shadow under a panel, glowing words, a blur across only, and a blur inside a blur, all as drawn; its leak loop (300,000 blurs in a small second window's first paint) finished, and with each block kept on purpose it stopped with `Glow.tnkr stopped: out of memory (line 41 of Glow.tnkr)`, the `blurred` line. Pictures: `Tinker blur and glow.png`, `Tinker blur leak caught.png`. *Not tested:* `blurred` on the GPU's canvas. `addText`: in `paths.tnkr`, "Tinker" as a shape, filled and outlined with `stroke`, in QEMU; its leak loop now adds words to the kept path each round, and finished. Picture: `Tinker words as shapes.png`. *Not leak-proved separately:* it makes nothing but points in the path, which the loop clears and reuses. *Not leak-proved separately:* the two calls make nothing, and the loops already cover the paths and pictures they're handed.

**Step 11, Foundry step 2: sprites (10 Dec 2026).** Paul: kept pictures, in a new Foundry library, drawn once with Ink and by the GPU often, turned and see-through; simple and consistent, nothing lost.

```
import { newSprite, drawSprite } from "Foundry";

let ship = try newSprite(win, 40, 40, (c) => {       // drawn once, now, with Ink
    fillPath(c, hull, 0xFFE0E0F0);
});
// in onGpuPaint, and the same in onPaint:
drawSprite(canvas, ship, x, y, 40, 40, 1, turn, true);   // opacity 1, turned, smooth
```

- **A new Tinkle file, `/Libraries/Foundry`** (`tinker/runtime/foundry.c`), as C splits it: the Toolbox's GPU calls stay in `Toolbox`.
- **`newSprite(window, width, height, draw): Sprite, error`:** `draw` is run once, now, on a clear canvas of the sprite's own (its top left at 0, 0), at the window's dots per point, so the sprite is as sharp as the window's other drawing. It takes the canvas only, as `blurred`'s function does. It gives back `draw`'s error, with the sprite as far as `draw` got (as `readFile` gives its text and an error), so it's written `try newSprite(...)`. A width or height of 0 or less is an empty sprite, as Ink draws nothing for such a box. *Claude's, for Paul to check.*
- **Drawn when made, holding no function** *(Claude's, for Paul to check)*: kept, `draw` would let a sprite hold an arrow that holds the sprite, which could never be freed (Paul's choice A's reason), and every `drawSprite` would need `try`. Not chosen: drawing it the first time it's shown. The cost: the window is named, to know its dots per point (`tb_window_dots`, new in the Toolbox). Text Size is read once as a program starts and a screen's scale doesn't change, so a sprite never needs drawing again.
- **`drawSprite(canvas, sprite, x, y, width, height, opacity, turn, smooth)`,** one call for C's `foundry_draw_kept` and `foundry_draw_kept_turned`: stretched to fill the box, turned `turn` degrees clockwise round its middle (degrees, as `arc`'s angles), `opacity` 0 to 1. `smooth` true blends dots, for smooth stretching and smooth turned edges; false keeps each dot square and sharp, for pixel art. Every setting given each time, as Ink's calls hold none: Foundry's `foundry_smooth` and `foundry_premultiplied` are set for the one draw and put back. *Claude's, for Paul to check.*
- **The same picture on either canvas:** in `onGpuPaint`, the GPU draws it from a Foundry sheet, where it's kept the first time it's drawn there; in `onPaint`, inside `blurred`, or when Foundry has no room left, Ink draws it. Positions on the GPU go to the nearest dot; Ink places them exactly.
- **Freed once nothing holds it:** its dots, and its room on Foundry's sheet. C could only let every kept picture go at once, so Foundry gained **`foundry_drop_kept`**: each sheet counts its pictures, and once the last goes all its room is used again. Room is now cleared as it's handed out (once per picture), not a whole sheet at a time. A sheet holding one long-kept sprite stays as full as it got; the next sprites go on other sheets, or to Ink if all 16 are full. *Claude's, for Paul to check.*
- **Ink gained `ink_draw_dots_turned`,** dots laid stretched and turned (as Foundry turns them), see-through, sharp or smooth, on any canvas, the GPU's too. Running out of memory marks the canvas, so Tinker stops.
- Tested: `make test-tinker`, with `tinker/tests/run/sprites.tnkr` (built, not run: it waits for the person). In QEMU, built inside GS/OS; on the desktop without the GPU, `open Sprites.tnkr` drew a ship (a path and a circle) plain, turning smooth and sharp, half see-through, stretched wide, and turned 90 degrees half off the window; an 8 by 8 invader stretched 8 times, sharp, smooth, and turned 45 degrees sharp; and a glow blurred once inside its own `draw`. The ships turned with each frame. Its leak loop (a small second window's first paint making 300,000 sprites, each drawn by an arrow seeing a new 10 KB string, drawn turned and dropped) finished, in about 10 minutes. Picture: `Claude outputs/Tinker sprites by Ink.png`. With freeing a sprite's dots taken out on purpose, it stopped with `Sprites.tnkr stopped: out of memory (line 82 of Sprites.tnkr)`, the `newSprite` line, on screen (`Tinker sprites leak caught.png`).
- Tested on the GPU (QEMU with virgl): the same picture, "Drawn by the GPU", the invaders dot for dot as Ink's, the ships turning each frame (`Tinker sprites by the GPU.png`). The leak loop finished in under 3 minutes. For this run only, Foundry having no room stopped the program rather than handing the sprite to Ink, so finishing shows room really is reused; with `foundry_drop_kept` taken out on purpose as well, it stopped with `out of memory (line 85 of Sprites.tnkr)`, the `drawSprite` line, on screen (`Tinker sprites GPU room leak caught.png`). Both put back.
- **The stray word on the GPU: found (10 Dec 2026), not Foundry's.** In the small window, after its 300,000 sprites in one frame, a turned blue copy of the word "Drawn" showed over the sprites (`Tinker sprites GPU stray word.png`): one sprite drawn from the top left of Ink's sheet of words (picture 35, where "Drawn by the GPU" sits) instead of its own sheet (43). Seen in 2 runs of 2. What was found:
  - Every picture made was logged: none dropped or reused, so the numbers were right.
  - No list failed to send, and virgl reported no bad command.
  - Foundry binding the picture again before every batch: gone. Binding again only at the start of each list sent: gone too. So the binding is lost between lists, where uploads go (Ink's sheets, sent as each list is).
  - The cause is a known bug in virgl itself (QEMU's side; here virglrenderer 1.0.0): it skips binding a texture again when it thinks nothing changed, but an upload binds another texture behind its back ([virglrenderer issue 526](https://gitlab.freedesktop.org/virgl/virglrenderer/-/issues/526), fixed in virglrenderer 1.1.0, whose notes list "stop clobbering the texture bindings"). The cloud tests run 1.0.0, so they show it; the Mac's QEMU takes Homebrew's virglrenderer (gpu-spec notes 1.3.0), which Paul confirmed is 1.3.0 (10 Dec 2026), so it's fixed there. Paul's choice (10 Dec 2026): Foundry stays as it is. C games mixing kept pictures and Ink's words could show it too. The Pi has no virgl, so it can't happen there.
  - Every experiment taken out: Foundry is as committed.
- *Not tested:* Text Size 1.25 or 1.5 with sprites; sprites with no room on the GPU drawn by Ink there.

**Step 12, Foundry step 3: layers (10 Dec 2026).** Paul: layers, scrolling ones too, in `/Libraries/Toolbox` as C has them (`tb_new_layer` and the rest); simple and consistent, nothing lost.

```
import { newLayer, drawLayer, redrawLayer, layerKept } from "Toolbox";

let ground = newLayer(win, layerKept, true);              // kept, solid
// in the scene onPaint and onGpuPaint both draw:
try drawLayer(canvas, ground, 0, 30, width, height - 30, camX, camY, 1, (c, x, y, w, h) => {
    // draw the map from (x, y), w by h, moved up and left by x and y
});
```

- **Two kinds, C's:** `layerRedrawn` (drawn whole each time it's drawn) and `layerKept` (kept, so only what's new is drawn), constants with C's numbers, as `capRound` is; anything else stops (`TK_STOP_NOT_A_LAYER_KIND`). `solid` is a `bool`, as Toolbox flags are: no see-through dots, so quicker, and black where nothing's drawn.
- **Every kept layer can scroll** *(Claude's, for Paul to check)*: Tinker's kept layer is the Toolbox's scrolling layer (`TB_LAYER_SCROLL`); a kept layer that never moves is one that never scrolls. So C's three kinds are two in Tinker, and nothing is lost.
- **One call draws a layer, saying everything** (as Ink's calls hold no settings): `drawLayer(canvas, layer, x, y, width, height, left, top, opacity, draw): error`. The view is `x, y, width by height`, in points on the window, cut by its edges; the layer's point `(left, top)` is at the view's top left, so moving `left` and `top` scrolls it. `draw` is handed each part to draw, `(canvas, x, y, width, height)`: a canvas whose 0, 0 is the layer's point `(x, y)`, and the part's size, so it draws what's there moved up and left by `x` and `y` (as C's `tb_layer_part` hands parts). A function handed over, as `blurred` and `newSprite` take one; it gives back `draw`'s error, so it's written `try drawLayer(...)`. It does what C's `tb_layer_canvas`, `tb_layer_changed` (for what's drawn: Ink's own changed area says where), `tb_scroll_layer`, `tb_layer_part` and `tb_draw_layer` do.
- **What `draw` is handed:** a redrawn layer, all of the view, each time. A kept layer on the GPU: the strips that came into view, what `redrawLayer` asked for, and all of it the first time and at a new view size. Each part comes clear.
- **`redrawLayer(layer, x, y, width, height)`:** that part of a kept layer (in its own points) is handed to `draw` again next time, as C's `tb_layer_changed`. Nothing to do for a redrawn layer, nor for a part out of view (drawn as it comes in).
- **The same picture in both painters** (as sprites): on a canvas the GPU doesn't draw (`onPaint`, inside `blurred`, a sprite's), the canvas lends `draw` a clear block the view's size (black for a solid layer, as the GPU shows it), handed all of it at once, then laid down with the opacity (`ink_draw_dots_turned`). So `onPaint` draws a kept layer whole every time, as C games' Ink painters do.
- **A layer the GPU can't have dots for stops** with `out of memory` (no memory for them, or no room for another GPU picture), as running out of memory does everywhere (step 4). Found by the leak test: at first such a layer was drawn by Ink instead, as a sprite with no room on Foundry's sheets is, and that hid the leak (300,000 layers kept on purpose finished without a word). A sprite's room is a few sheets, so drawing it with Ink is right there; a layer's dots are the program's own memory.
- **A layer's view is in whole dots,** on both painters, to the nearest, as the GPU draws it. Its dots past an int's 32 bits stop (`TK_STOP_LAYER_TOO_FAR`).
- **A layer is its window's:** drawn on another window's canvas, it stops (`TK_STOP_OTHER_WINDOW`), in both painters. Freed once nothing holds it (`tb_dispose_layer`).
- **On the GPU a layer is one picture,** so drawn twice in a frame it shows its last drawing both times, as in C. Said in `Toolbox.tnkl`, not stopped. *Claude's, for Paul to check.*
- **C hands a Tinker function up to 7 values now** (`TK_HAND_MOST`, a Tinker function's 8 registers less the one C names it in; it was 4), for `draw`'s five. `tk_rt_call` takes them as an array.
- **The Toolbox's layers, three fixes** (`userland/toolbox/gpu.c`) *(Claude's, for Paul to check)*:
  - A layer made during a frame can be drawn in that frame: it gets its dots then (it had none until the next frame).
  - A scrolling layer's parts are handed out clear. The ring still held the dots that were there before, so a see-through scrolling layer showed old drawing under new; a solid one was always drawn over (Oceanus' ground), so it looks the same.
  - `tb_scroll_layer` gives back a `bool`: false if the layer has no dots (no memory, or no GPU), so a caller knows to draw it another way.
- Tested: `make test-tinker`, with `tinker/tests/run/layers.tnkr` (built, not run: it waits for the person), and `Closures`, `Filters` and `Functions` built and run inside GS/OS, matching their `.expected` (handing values to arrows changed). In QEMU, built inside GS/OS; on the desktop without the GPU, `open Layers.tnkr` drew a kept, solid ground of tiles scrolling across and down, a see-through kept panel counting clicks, and three circles in a redrawn layer at half opacity (no darker where they cross) beside the same circles each half see-through (darker where they cross). Ink drew the ground and panel whole each paint, as it should (`Claude outputs/Tinker layers by Ink.png`). On the GPU (QEMU with virgl): the same picture; the panel drawn only on its first frame and once for each click (3 after 2 clicks), and the ground in strips, about two a frame (`Tinker layers by the GPU.png`). The leak loop (a small second window's first paint making 300,000 layers of both kinds, solid and not, each drawn by an arrow seeing a new 10 KB string, asked to draw again, drawn again and dropped) finished, with Ink (under 7 minutes) and on the GPU (15 to 20 minutes). With freeing a layer taken out on purpose, on the GPU, it stopped with `Layers.tnkr stopped: out of memory (line 90 of Layers.tnkr)`, the `drawLayer` line, on screen (`Tinker layers leak caught.png`).
- Tested by Paul on the Mac (10 Dec 2026, `tools/tests/layers-test.sh`, virgl 1.3.0, the final code): on the GPU, the leak loop ran through with the program steady at 15 MB, and the panel drawn once until clicked; with `leak`, it stopped with `out of memory` at once.
- *Not tested:* the three new stops on screen; Text Size 1.25 or 1.5 with layers; a see-through scrolling layer showing its parts come clear; Oceanus with the Toolbox's changes.

**Step 13, Foundry step 4: 3D (10 Dec 2026).** Paul: "Go on" (3D after layers, as planned). In `/Libraries/Foundry`, as C has it in `foundry.h`.

```
import { Corner, Camera, Light, Lamp, newMesh, draw3d, drawMesh } from "Foundry";

let rock = newMesh(corners, []);                     // every three corners a triangle
// in onGpuPaint:
try draw3d(canvas, 0, 0, width, height, camera, light, [lamp], (scene) => {
    drawMesh(scene, rock, x, y, z, yaw, pitch, scale, none, false);
});
```

- **A mesh, `newMesh(corners: Corner[], triangles: int[]): Mesh`,** as `foundry_new_mesh`: `Corner` is a record with C's `foundry_corner` fields (`x, y, z, nx, ny, nz, u, v, colour`), and `triangles` three corner numbers each, `[]` for every three corners (C's NULL), so there's one call. Triangles not in threes, or naming a corner it hasn't, stop (`TK_STOP_NOT_A_MESH`). It keeps its corners and is sent to Foundry's pools the first time it's drawn, as a sprite is kept on a sheet the first time, so it can be made with or without a GPU. Freed once nothing holds it.
- **Foundry can let one mesh go** (`foundry_drop_mesh`, new in `foundry.h`): each pool counts its meshes and is used again from the start once the last has gone, as sheets of kept pictures are (step 11). *Claude's, for Paul to check.*
- **One call draws a scene, saying everything** (as Ink's calls hold no settings): `draw3d(canvas, x, y, width, height, camera, light, lamps, draw): error`, the view in points on the window, `Camera`, `Light` and `Lamp` records with C's values, up to 16 lamps (more stop, `TK_STOP_TOO_MANY_LAMPS`). `draw` is handed the scene to draw meshes into, as `blurred` hands a canvas; it gives back `draw`'s error. Foundry's `foundry_3d`, `foundry_camera`, `foundry_light`, `foundry_lamps` and `foundry_2d` are all inside it.
- **`drawMesh(scene, mesh, x, y, z, yaw, pitch, scale, texture, smooth)`,** as `foundry_place_at` and `foundry_draw_mesh`: `texture` a `Sprite` or `none`, `smooth` given each time (`foundry_smooth_3d` set for the one draw and put back).
- **Degrees, as everywhere in Tinker:** yaw turns right of north (clockwise seen from above, as `arc` and `drawSprite` turn), pitch up, fov top to bottom. A camera's fov must be between 0 and 180 and `0 < near < far` (`TK_STOP_NOT_A_CAMERA`).
- **Colours are `0xAARRGGBB`, as everywhere.** A corner's alpha is Foundry's glow. A light's or lamp's colour less than solid is that much dimmer (Foundry takes `0xRRGGBB`). *Claude's, for Paul to check.*
- **The depth picture is Tinker's to keep:** one for each window drawn in 3D, the size of its frame, made again at a new size (Foundry has 8; a ninth window stops, `TK_STOP_TOO_MANY_3D`).
- **Only on the GPU:** `draw3d` on any other canvas stops (`TK_STOP_NEEDS_GPU`), as `onGpuPaint`'s `false` already tells a program there's no GPU. While `draw` runs, the canvas can't be drawn on (3D and Ink would mix); drawing on it stops, and the words for drawing outside a paint now say so. A scene kept after `draw3d` stops if drawn into (`TK_STOP_NOT_IN_3D`).
- **No room or no memory stops** with `out of memory`: a mesh over a pool's 4 MB, all 32 MB of pools full, a texture with no room on Foundry's sheets, no memory for a depth picture.
- Tested: `make test-tinker`, with `tinker/tests/run/scene3d.tnkr` (built, not run: it waits for the person). In QEMU with virgl (the cloud), built inside GS/OS: two cubes turning over a lit ground, one coloured face by face, one with an 8 by 8 checkerboard sprite laid on it sharp, the camera going round, words over the 3D after (`Claude outputs/Tinker 3D by the GPU.png`); its leak loop (1,000 meshes a frame from new lists, drawn under the ground and dropped, 300,000 in all, counted on screen) finished. Tested by Paul on the Mac (10 Dec 2026, `tools/tests/3d-test.sh`), with the loop's meshes ten triangles each: it ran through steady at 41.5 MB; with `leak` (dropping a mesh taken out) it stopped with `out of memory`.
- *Not tested:* the new stops on screen; Text Size 1.25 or 1.5 in 3D. Lamps and two windows: `tools/tests/lamps-test.sh` (`lamps.tnkr`: no sun, three coloured lamps going round over a floor and a wall, seen from the south in one window and from above in another, with a mesh leak loop counted on screen). Paul ran it on the Mac (10 Dec 2026): the lamps clear in both windows; with `leak` it stopped with `out of memory`.

**Checks (10 Dec 2026).** `tools/tests/checks-test.sh SIZE GPU` sets Text Size and "Draw with the GPU" on the disk and adds two programs. `Looks` (`tinker/tests/run/looks.tnkr`) shows a scrolling kept layer, sprites turning sharp and smooth, a blur, 3D on the GPU and a ring to click that says where. `Stops` (`stops.tnkr`) has a button for each of milestone 3's stops. Seen in the cloud: `Looks` at Text Size 1.5 on the GPU, the blur drawn on the GPU's canvas (`Claude outputs/Tinker looks at Text Size 1.5 on the GPU.png`). Paul ran both on the Mac (10 Dec 2026): all worked. Test programs on the disk now have plain names (`Layers`, not `Layers.tnkr`): `tinker` goes by the file's type (TNKR), never its name.

**Tidying up (10 Dec 2026).** The leak loops in `sprites.tnkr`, `glow.tnkr`, `gpu.tnkr` and `layers.tnkr` ran all at once and froze the window. Now each does a batch a frame (500 sprites, 1,000 blurs, 1,000 painters, 200 layers) and counts on screen up to 300,000, as `scene3d.tnkr` does. Each has a script: `tools/tests/sprites-test.sh`, `glow-test.sh`, `gpu-test.sh` (GPU on), `layers-test.sh`, `3d-test.sh`, each with `leak`. They share `tools/tests/tinker-test.sh`: a test names its program, its C file and the exact lines the leak takes out, which must be there once (*Claude's, for Paul to check*). Checked: all four still pass Tinker's checker on the Mac. Paul ran all four on the Mac (10 Dec 2026): they look good.

**Step 14, music, random numbers and keys (10 Dec 2026).** For Little Code Person's title screen. Paul: the music written in Tinker too. Every choice here is *Claude's, for Paul to check*.

```
import { Note, Song, drums, playMusic, saveSong } from "MusicShop";
let song: Song = { tempo: 118, beats: 16, loopFrom: 0, parts: [
    { instrument: 38, notes: [{ at: 0, pitch: 45, length: 0.4, loudness: 0.9 }] },
] };
try playMusic(song, true);
```

- **A song is records:** `Song` (tempo, beats, loopFrom, parts), `Part` (a General MIDI instrument, or `drums`) and `Note` (at, pitch, length, loudness). Times in beats. Pitches are MIDI's (60 is middle C).
- **Why a MIDI file underneath:** the runtime turns the song into a MIDI file in memory (`gs_midi_write`) and hands it to Music Shop (`gs_play_song_data`). Music Shop already plays MIDI to the millisecond, so there's one kind of song, and `saveSong` writes a real `.mid` (type MIDI) that GarageBand opens. Not chosen: a new kind of letter with notes (a second song format to check), or notes sent each frame (timed by the frame rate).
- **What's left out:** pitch bends, controllers and tempo changes. A MIDI file played with `playSong` still has them all, so nothing C can do is lost.
- **A song MIDI can't hold stops** (`TK_STOP_NOT_A_SONG`): a tempo out of MIDI's range, a note outside 0 to 127, past the song's end or shorter than 1/960 of a beat, more than 15 parts that aren't drums. Too many notes for Music Shop (65,536 events) is an error, not a stop.
- **`random(): float`** in Maths, as JavaScript's `Math.random()`: 0 or more, below 1. xoshiro256**, seeded once from GS/OS's random numbers, so it's quick enough for thousands a frame.
- **`onKeyDown(window, (key, shift, ctrl, alt) => error)`** in Toolbox: the key as JavaScript's `KeyboardEvent.key` names it ("a", "A", "Enter", "ArrowUp"...). Characters past ASCII are gathered from their UTF-8 bytes. Ctrl-H, Ctrl-I and Ctrl-M arrive as Backspace, Tab and Enter, as in a terminal. A key a control uses (Return on a button) doesn't come.
- **The clock and date** came with the game's step 1: step 16.
- Tested: `music.tnkr` in QEMU on the desktop (`tools/tests/title-test.sh` on the Mac): the song played; 600,000 random numbers in ten even buckets, none outside 0 to 1; keys shown as named (a, B, ArrowUp). The theme saved from Tinker read by Python's mido: 96 beats, 48.8 s, `loopStart` at beat 32.
- *Not tested:* `onKeyDown` in text; the leak loop on the Mac.

**Step 15, VoxBox: speaking and singing (11 Dec 2026).** Paul: a robot voice of our own in Music Shop, British, that can sing in a song. `docs/voxbox-spec.md` has the voice itself. Every choice here is *Claude's, for Paul to check*.

```
import { plainVoice, say } from "MusicShop";
let ms, err = say("Hello! I live inside the code.", { ...plainVoice(), lively: 2.0 });
```

- **`say(words, voice): float, error`** gives back how long the line takes, in milliseconds (as `onFrame`'s time is), so a game can time a speech bubble or a mouth. One line at a time; `stopSaying()` stops it.
- **`Voice` is a record** with every dial (`voice`, `robot`, `speed`, `pitch`, `lively`); `plainVoice()` gives the usual one to change with `...`, so there's no default hidden anywhere.
- **A `Song` now has `voice` and `lines`** (a `Line` is `words` and `notes`): one way to make a song, sung or not (`lines: []`). Every song written before needs the two new fields.
- A voice out of range stops (`TK_STOP_NOT_A_VOICE`); a sung line with no notes, or a note outside the song, stops as a bad song does.
- Tested: `speech.tnkr` (text) and the title's theme (desktop) in QEMU, heard back by a speech recogniser from the recording. `tools/tests/speech-test.sh` for the Mac.

**Step 16, the clock and the date (11 Dec 2026).** For Little Code Person's day. Paul: UK time first, more zones later (libgs's time zones: design-notes, "Time zones"). Every name here is *Claude's, for Paul to check*.

```
import { now, dateOf } from "Clock";
let d = dateOf(now());
print(`${d.hour}:${d.minute}, ${d.day}/${d.month}/${d.year}`);
```

- **A library of its own, `Clock`** (`tinker/lib/Clock.tnkl`, `tinker/runtime/clock.c`), as random numbers went in Maths. Not in `Tinker.tnkl`'s built-ins: a program that doesn't tell the time doesn't carry it.
- **`now(): int`**, whole milliseconds since 1970 in UTC, as JavaScript's `Date.now()`. An `int`, as the count is whole and exact. It never goes back: GS/OS's clock counts seconds, so `now()` is the uptime plus the latest start time those seconds allow, which soon lands within a frame of the truth.
- **`uptime(): int`**, milliseconds since GS/OS started, for timing things (it doesn't jump if the clock is set).
- **`dateOf(time): DateTime`** in the computer's time zone, **`utcDateOf(time)`** in UTC. A `DateTime` has Temporal's names (JavaScript's newer dates): `year`, `month` (1 to 12, as people count, not `Date`'s 0 to 11), `day`, `hour`, `minute`, `second`, `millisecond`, `dayOfWeek` (1 Monday to 7 Sunday), `offset` (minutes ahead of UTC) and `timeZone` ("Europe/London"). The calendar is worked out in Tinker itself (Howard Hinnant's days-to-date, public domain); only the time, the zone and its offset come from C (`offsetAt(time)`, `timeZone()`).
- **Not made:** turning a date back into a time, formatting, and other zones by name. A program can do them from these.
- **`\u{...}` in strings** (11 Dec 2026, for the speech bubble's cursor): a character by its Unicode number, 1 to 6 hex digits, as JavaScript writes it, made into UTF-8 (`"\u{F814}"` is GS/OS's cursor). Refused with a message: no `{ }` (JavaScript's older `\u0041`), no digits, more than 6, past 10FFFF, and the halves UTF-16 pairs up (D800 to DFFF). After a bad escape the reader now skips the rest of that string, so the next message is a real mistake, not the string's end read as code. Tested: `tinker/tests/parse/escapes.tnkr` (its tree has the right bytes) and five bad ones in `mistakes.tnkr`; the damaged-file test, 3,000 rounds, nothing crashed; in QEMU, the bubble's cursor drawn from it.
- Found on the way: Tinker's `/` gives a decimal, as JavaScript's does, so whole-number division is `int(a / b)` (with a check for negatives).
- Tested: `tinker/tests/run/clock.tnkr` (the program `Dates`) in QEMU: 10 known dates right (worked out with Python's zoneinfo), the clocks going forward and back in 2026 among them; `now()` never went back; the leak loop counted 300,000 dates, and with the leak put in it stopped with no memory. `tools/tests/home-test.sh` for the Mac. *Not tested:* the Mac.

**Step 17, the text cursor (11 Dec 2026).** Paul: one text cursor for all of GS/OS, owned by the Toolbox, and Tinker reaching it in one call (toolbox-spec, "The text cursor"). Every name here is *Claude's, for Paul to check*.

```
import { drawCursor, cursorTyped } from "Toolbox";
let x = 16 + text(canvas, 16, y, typed, "Woz.40", 16, colour);
let w = drawCursor(canvas, x, y, "Woz.40", 16, colour);
```

- **In Toolbox, not Ink:** the Toolbox owns the cursor (its blink, its setting, drawing it again), as it does in C (`tb_draw_cursor`). It takes Ink's `Canvas`, as `drawTitleBar` does.
- **`drawCursor(canvas, x, y, font, size, colour): float`** takes what Ink's `text` takes, so the cursor goes where the next letter would. It draws only while lit, so a program draws it every paint, and the window is drawn again as it blinks: no timer, no `onFrame`. Gives back its width, lit or not. A bad colour or a missing font stops, as Ink's calls do (Ink's `tk_font_named` and `tk_colour`, now shared through `runtime.h`).
- **`cursorWidth(font, size)`**, **`cursorTyped()`** (keep it lit: text was typed or arrived), **`isCursorLit()`** and **`cursorWait()`** (milliseconds to the next change, -1 if it never blinks), for a cursor of your own that blinks in step. So nothing C can do is lost.
- Tested: `tinker/tests/run/cursors.tnkr` (the program `Cursors`) in QEMU on the desktop: five cursors in Ada.64, Ada.64 Mono and Woz.40, sizes 13 to 32, each its own colour, blinking in step with the Toolbox's own cursor in another window (28 screenshots, the one difference at a blink's edge); typing keeps them lit; the leak loop counted 300,000, and with the leak put in it stopped with no memory. `tools/tests/cursor-test.sh` for the Mac. *Not tested:* the Mac; a font without U+F814 (every font GS/OS has, has one).
- Little Code Person's bubble uses it (Paul, 11 Dec 2026): `drawCursor` in place of its own `text(..., cursor, ...)` and 250 ms count, with `cursorTyped()` each frame he's still typing, so it's lit until his voice ends. Checked by `tkcheck`; *not tested:* in QEMU or on the Mac.

**Step 18, for the promo film (11 Dec 2026).** Three things C could do that Tinker couldn't, found building Little Code Person's film (code-person-spec, "The promo film"). Every name is *Claude's, for Paul to check*.

```
import { songBeat } from "MusicShop";
import { addEllipse, pictureOf } from "Ink";
let beat = songBeat();                       // where the song is, as heard: -1 if none
addEllipse(path, 100, 60, 40, 20);           // rx across, ry down, as SVG's <ellipse>
let picture, err = pictureOf(`<svg ...>...</svg>`);
```

- **`songBeat(): float`** in MusicShop: where the program's song is now, as it's heard, in beats from its start (going back as it loops), so pictures keep time with the music rather than counting frames. -1 when no song is playing, or there's no sound; the first call is -1 until the song's next 20 ms, as Music Shop starts keeping the clock then. C's is `gs_song_beat` (music-shop-spec, "The song's clock").
- **`addEllipse(path, cx, cy, rx, ry)`** in Ink, as the SVG reader draws `<ellipse>` (four curves). C had no call for it either: `ink_add_ellipse` is new, beside `ink_add_circle`.
- **`pictureOf(svg): Picture | none, error`** in Ink: a picture from an SVG's own text, as `openPicture` reads a file (C's `ink_picture_from_memory`). So a picture can be written into a program: the cast's are their designs' SVG.
- Found on the way, not changed: a function or call with more than 8 inputs isn't made yet, so Him's parts take their box as a record, and the film's bursts theirs.
- **`appFolder(): string, error`**, a built-in: the folder the program's app is in (its package), wherever it's been moved, as C's `gs_my_package`. Little Code Person finds its project's source from it (build/NAME sits inside the project).
- **`syllables(words): int[]`** in MusicShop: how many syllables VoxBox sings in each word (split at spaces): `[1, 1, 1, 2, 1, 2]` for "I am a little code person". Sung, each takes the next note, so subtitles can show the words in time. C's is `gs_syllables`; both use VoxBox's own reading (`vox_syllables` in voxtext.h). For Little Code Person's subtitles. *Claude's, for Paul to check.*
- **A try's error path made once a function** (gen.c, `failed`): a `try` that meets an error used to make the function's empty results at every `try`. For a function returning a big record (Little Code Person's `newFilm`, a record holding records), that was most of its code: over 1 MB, past how far a conditional branch reaches, and the compiler stopped ("a conditional branch too far"). Now each `try` jumps to one place after the body that makes them. The project's code went from 3.3 MB to 1.5 MB. Every program in tinker/tests/run builds. *Not tested in GS/OS yet:* `tools/tests/tinker-test.sh` runs them.
- **Test scripts and projects:** `tools/tests/tinker-test.sh` takes `PROJECTS`, Tinker projects for `Documents/Tinker/Projects`: a project's folder from the repo, or a single test program made into one (its `source/main`, with a project.info). `ALSO` now comes after, so a project can be given more files.
- Tested: built on the Mac's side by tkbuild (`-project`). *Not tested:* in GS/OS (`tools/tests/promo-test.sh`), on the Mac.

## Before Tinker is written in Tinker

The compiler (`tinker/*.c`) is to be rewritten in Tinker itself. Tinker needs four things first, built in this order, each tested before the next (12 Dec 2026). All of them go in the compiler and libtinker; the kernel doesn't change.

1. **Bit operators.** **Done (12 Dec 2026).**
2. **Fast list growth.** **Built (12 Dec 2026); waiting for Paul's test run.**
3. **Bytes:** a type for raw bytes, and reading and writing a binary file, so the compiler can write ELF files. **Built (12 Dec 2026); waiting for Paul's test run.**
4. **Maps:** a dictionary from string (and maybe int) keys to values, for symbol tables. **Built (12 Dec 2026); waiting for Paul's test run.**
5. **Handing state over** (added 12 Dec 2026, optional but recommended): two speed-ups in the code maker, so a compiler that hands its state from function to function isn't slow. **Built (12 Dec 2026); waiting for Paul's test run.**

**Piece 1, bit operators (12 Dec 2026).** `a & b`, `a | b`, `a ^ b`, `~a`, `a << n`, `a >> n` (the sign kept, as JavaScript's `>>`) and `a >>> n` (filled with 0, as JavaScript's), and `&=`, `|=`, `^=`, `<<=`, `>>=`, `>>>=` as `+=` is. On `int` only, in JavaScript's order (see the reader's rules above), all of them stronger than `&&` and `||`, so `(a & 4) == 4 && ok` reads as it should.

- **The reader:** the new tokens in `lex.c` (longest first, so `>>>=` wins over `>>>`, `>>=` and `>=`); `|` is the same token as in types (`Player | none`), since a type and a value are never read in the same place. Their strengths in `binary_strength` (`parse.c`), and `~` with `!` and `-`. `tk_plain_op` (`lex.c`) gives the operator inside one that sets (`TK_SHL` for `TK_SHL_EQ`), for the checker and the code maker. `a & b == c` and `a < b | c` get the message above (`weaker_than_compare`), the same way `??` next to `||` is caught, while brackets can still be seen.
- **The checker** (`bits` in `check.c`): only ints. Messages say what to use instead: `'&' works on whole numbers (int), not bool and bool: to join two bools, use &&` (`||` for `|`, `!=` for `^`), `... not float and int: make a decimal whole first, as in int(x)`, `~ turns over the bits of a whole number (int), and this is bool: to turn a bool round, use !`. A shift by a number written out must be 0 to 63: `a shift moves 0 to 63 places, and this is 64` (`-1` too).
- **The code** (`operate` in `gen.c`): one instruction each (`and`, `orr`, `eor`, `mvn`, `lslv`, `asrv`, `lsrv`, all already in `a64.c` and checked against clang). Bits never overflow: what goes past the top is dropped, so `0x7FFFFFFFFFFFFFFF << 1` is `-2` and `1 << 63` is the smallest int. A shift by a number worked out as it runs is checked first (`cmp` with 63 and `b.hi`, which catches below 0 too, as a big number unsigned), and stops with `a shift moves 0 to 63 places` (`TK_STOP_SHIFT`); one written out isn't checked again.
- A hex number is still at most `0x7FFFFFFFFFFFFFFF`; all 64 bits set is `-1`, or `~0`.
- Tested: `make test-tinker`, with `tinker/tests/parse/taste.tnkr` (a line mixing every operator, its tree checked for JavaScript's order) and `mistakes.tnkr` (two mixes with `==` and `<` refused, two in brackets allowed); `tinker/tests/check/bits.tnkr` (a part that must check cleanly, and 16 mistakes in `bits.out`); and `tinker/tests/run/bits.tnkr`. Code made for 926 damaged programs, none crashing. In QEMU on a fresh disk, `tinker` built Bits inside GS/OS (76 ms) and its output matched `bits.expected` exactly (worked out separately in Python with 64-bit wrapping): JavaScript's order, building and taking apart an ARM64 instruction's bits and bytes, the `=` forms on a variable and inside a list of lists, shifts by every amount from 0 to 63, 300,000 rounds of xorshift64 and a hash, and the stop on line 73 when a shift reaches 64. Wrong Bits gave the same 16 messages as the Mac. There's no leak test: bit operators make no counted values. As `+=` and `++` now go through the same path, Steps, Edges, Counting, Lists and Records were rebuilt in GS/OS too, and still matched. `tools/tests/bits-test.sh` sets up the same run.
- Found, not from this piece: on the Mac, `tkbuild` can't build nine of `tinker/tests/run` (`clock`, `maths` and seven that import Maths), so `make test-tinker` stops at `clock`. The Mac's disk ignores capitals, so `import ... from "Maths"` finds the test program `maths.tnkr` beside it before `tinker/lib/Maths.tnkl`. It fails the same way at the last commit.

**Piece 2, fast list growth (12 Dec 2026).** Paul's choice A: no new syntax. `names = [...names, x];` adds one item without copying the list, so building a list one item at a time takes time in step with its length, not its length squared. Also `v = [...v, a, b]` and `v = [...v, ...more]`.

- **Why it copied before:** `[...names, x]` started from a new, empty list and copied every item of `names` into it. And while it was being made, `names` still held its list, so the list counted as shared, and growing it in place wasn't allowed.
- **A list that starts with `...a`** is now made from `a` itself (`list_from` in `gen.c`): one held only there grows where it is; a shared one is copied first, as any change to a list is, so copies never see the change. Only when `a`'s items are laid out as the new list's are (`same_layout`, which follows `shape_of`); otherwise it's made as before.
- **`v = [...v, x]`** (one plain variable, set to a list starting with `...v`): every value is worked out first, in order, so `v` is read before `x` as in JavaScript. Then `tk_rt_list_take` (`lists.c`): if `v` still holds that list and nobody else does (two references: `v`'s and the one being made), `v` lets go of it, so it's held once and grows in place. `v` is set straight after, so it's never read empty. A function called inside that changes `v` (`log = [...log, note()]`) means `v` no longer holds the list, so it's copied, and `note`'s change is lost, as in JavaScript. A variable an arrow sees (in a box), a global and an input all work the same way.
- **Spare room that doubles:** a list held only once grows with `realloc`, asking for a power of two of bytes (`longer` in `lists.c`). libgs's `realloc` keeps a piece while what's asked for fits, so the list is moved only when it doubles. No change to a list's layout.
- Not made fast: a list inside something else, as in `p.items = [...p.items, x]` or `grid[i] = [...grid[i], x]` (right, but copied each time). Keep a list being built in a variable of its own, then set it in place.
- Tests: `tinker/tests/run/growing.tnkr` and `growing.expected`: copies made before left unchanged, the list read inside its own new value, a function changing it while the new one is made, arrows that see it, an input, lists of lists, records, decimals and maybe-none items, a million ints added one at a time, and a leak loop of 300,000 rounds each growing a list of ten new 1 KB strings. `tools/tests/growing-test.sh` runs it in GS/OS; with `leak`, `tk_rt_list_take` lets the variable go without lowering the count, so each list is never freed, and the leak loop must stop with out of memory.
- Seen so far: a first run in QEMU, built inside GS/OS, gave `growing.expected`'s first 14 lines exactly, the million items included; the test driver moved on before the leak loop ended, so that line wasn't seen. `Lists`, `Records`, `Filters`, `Closures`, `Functions`, `Choices`, `Errors`, `Reading`, `Templates` and `Text`, which build lists with `...`, still matched. *Not yet run:* `make test-tinker`, the whole of `growing`, its leak test, and `Methods`, `Strings` and `Maybe`.

**Piece 3, bytes (12 Dec 2026).** Paul's choice A: a type `bytes` that works like a list of `int`, each item one byte, kept as one real byte (Paul's choice), so the compiler can build an ELF file in memory and write it out.

```
let head: bytes = [0x7F, 0x45, 0x4C, 0x46];
head = [...head, 2, 1, 1];          // grows in place, as a list does
head[5] |= 0x80;
let text = string(head.slice(1, 4)); // "ELF"
let err = writeBytes("Hello", head);
```

- **The type:** `bytes`, a word of its own as `int` and `string` are (`T_BYTES` in `check.h`). A list written where bytes are wanted is bytes (`let b: bytes = [...]`, an input or result typed `bytes`, `b == [1, 2]`), and so is one starting with `...b` where nothing says (`let c = [...b, 1];`). Each item is an `int`; each `...` must be bytes. `let b: bytes;` starts empty. `bytes` and `int[]` don't fit each other: they're kept differently.
- **What works,** as for lists: `b[i]`, `b[i] = x` and `b[i] |= x` (and the rest of the `=` forms), `b.length`, `b.slice(a, z)`, `b.with(i, x)`, `b.indexOf(x)`, `b.includes(x)`, `for (const x of b)`, `==` and `!=`, `b = [...b, x]` and `[...a, ...b]`, bytes inside records and lists (`chunk.data[0] = 9`, `parts[2][0] = 4`). `slice` counts from the end below 0, as JavaScript's; `with` outside the bytes stops, as a list's does.
- **A byte outside 0 to 255 stops the program** (Paul's choice), with `a byte is 0 to 255` (`TK_STOP_NOT_A_BYTE`). One written as a number is a mistake when checking: `a byte is 0 to 255, and this is 300`, in a list, `b[i] = 300` and `b.with(0, 999)`. One worked out is checked as it goes in: by the runtime when bytes are made or grown (`tk_rt_bytes_put`, `tk_rt_bytes_add`, `tk_rt_bytes_with`), and by made code for `b[i] = x` and `b[i] += x` (`cmp` with 255, `b.hi`, which catches below 0 too). `indexOf` and `includes` of a number outside 0 to 255 just find nothing.
- **Text:** `bytes("text")` gives its UTF-8 (a string held only there becomes the bytes, as they're laid out alike). `string(b)` decodes it as JavaScript's TextDecoder does (the WHATWG decoder): each byte that can't start or carry on a character, and each character cut short, is one U+FFFD (`tk_rt_text_bytes` in `bytes.c`).
- **16, 32 and 64-bit numbers:** nothing built in (Paul's choice): `[...b, x & 0xFF, (x >> 8) & 0xFF]` and `b[i] | b[i + 1] << 8`, as `bytes.tnkr` shows.
- **Files:** `readBytes(name): bytes, error` and `writeBytes(name, b): error` in `Tinker.tnkl`, made in `files.c`, sharing the reading and writing with `readFile` and `writeFile`. `writeBytes` keeps an existing file's type; a new one is BIN if it starts 7F 45 4C 46 (an ELF program), else DAT.
- **Underneath** (`runtime.h`, `bytes.c`): `struct tk_bytes` is laid out as a string is (count, shape, length, then the bytes), with its own shape, `tk_rt_shape_bytes`. Counted and copied on change as a list is. Growing doubles the spare room, as lists do since piece 2, and `b = [...b, x]` lets go of `b`'s bytes first (`tk_rt_bytes_take`), so adding a byte at a time doesn't copy them. In `gen.c`, the list-making code takes bytes too (`list_of`, `list_from`, with the runtime's functions chosen by `builder`); `set_inside` takes bytes as the last step only (`tk_rt_bytes_slot` gives where the byte is, then `strb`), and `for ... of` reads each with `ldrb`.
- Messages say what to do: `bytes have no function push: add a byte with b = [...b, x]`, `'+' works on numbers, not bytes and bytes: to join them, use [...a, ...b]`, `a template shows numbers, bools and strings, not bytes: for the text bytes hold, use string(b)`, `bytes(...) can't turn int into bytes: bytes(...) gives text's UTF-8; for numbers, write them as a list, as in let b: bytes = [72, 105];`, `... in bytes takes bytes, and this is int[]`.
- Found on the way: `a ?? []` and `a ?? { ... }` now give the right side the left's type, as a `let` would (`groups["pets"] ?? []` was refused before, as `[]` had no type).
- The Workshop's debugger shows bytes (and maps) as `...` for now.
- Tests: `tinker/tests/run/bytes.tnkr` and `bytes.expected` (worked out separately in Python): setting with `|=`, `+=` and `^=`, copies left unchanged, growing, walking, `slice`, `with`, `indexOf`, bytes in records and lists, UTF-8 both ways with six kinds of bad bytes, 16, 32 and 64-bit numbers, a 64-byte ELF header written with `writeBytes` and read back, a missing file, 100,000 bytes added one at a time, a leak loop of 300,000 rounds each making 4,000 bytes, and the stop on the last line. `tinker/tests/check/bytes.tnkr` (a part that checks cleanly, and 20 mistakes in `bytes.out`). `tools/tests/bytes-test.sh` runs it in GS/OS, and `filetype` shows BIN and DAT; with `leak`, `tk_rt_bytes_take` lets the variable go without lowering the count, so each step copies and loses the bytes, and it must stop with out of memory.
- Seen so far, on the Mac: the checker test files, old and new, give exactly their `.out` and `.types`; `tkbuild` makes and links `bytes`, `maps` and the right half of each check file. `bytes.c`'s decoder, built on the Mac, matched Python's (which follows the same rule) on 20,002 inputs, most of them broken UTF-8. *Not yet run:* `make test-tinker`, and anything in GS/OS: `bytes-test.sh` and its leak test.

**Piece 4, maps (12 Dec 2026).** `Map<K, V>`, as TypeScript writes it (Paul's choice), for the compiler's symbol tables.

```
let counts: Map<string, int>;
for (const w of words) {
    counts[w] += 1;                 // starts from 0 for a new word
}
let n = counts["the"] ?? 0;
for (const w of counts.keys()) {    // in the order first added
    print(`${w}: ${counts[w] ?? 0}`);
}
```

- **The type:** the reader takes a type's inputs in `< >` after its name (`N_TYPE_NAME` with items; only `Map` has any). In `Map<string, Map<string, int>>` the reader's `>>` is two `>`; so are `>>>`, `>=` (`Map<string, int>= m`), `>>=` and `>>>=` split (`close_angle` in `parse.c`). `T_MAP` in `check.h`, its keys' type in `key`, its values' in `of`. Keys are `string` or `int` (Paul's choice): `a map's keys are string or int, not float`. A choice of texts is strings, so `Map<Mode, int>` is allowed too (*for Paul to check*). Two map types fit only if their keys and values are the same, as inside a list.
- **What works** (Paul's choices): `let m: Map<K, V>;` starts empty. `m[k] = v`; `m[k] += 1` (and the other `=` forms), starting from the empty value (`0`, `0.0`, `""`) when `k` isn't there (Paul's choice A); `m[k]` gives `V | none`; `m.has(k)`; `m.size`; `m.keys()` and `m.values()` as lists, in the order the keys were first added, setting a key again keeping its place; `m.without(k)` gives a new map, and `k` added again goes last. `==` is true for the same keys with the same values, in any order (*for Paul to check*: JavaScript has no `==` for maps; this is the value way, as lists and records compare). Maps go in records, lists and maps, and `rec.m[k] = v` and `list[0][k] = v` work.
- **Not allowed:** setting inside a map's value, `m[k].lives = 1` or `m[k][i] = 1`, as `m[k]` may not be there: `a value inside a map can't be changed where it is: copy it out, change the copy, then put it back with m[k] = copy`. `for (const k of m)`: walk `m.keys()` or `m.values()`. No `set`, `get` or `delete` (Paul's choice), each with a message saying what to use. `m[k] = none`: `a map's value can't be set to none: to take the key out, use m = m.without(k)`. `m[k] + 1`: `... this may be none (as m[k] is, for a key that isn't there): give a value for none with ??, as in (x ?? 0)`.
- **Underneath** (`runtime.h`, `maps.c`): `struct tk_map` keeps its entries (key, value and hash) in the order added, and a table, at least twice as big as the entries, of where each key is, by its hash (FNV-1a for strings, splitmix64's mixing for ints), so `m[k]` stays quick however big it grows. Counted and copied on change as a list is. Its shape's parts: the keys' shape, the values', and a list of each, which `keys()` and `values()` make their lists with. `m[k]` is `tk_rt_map_get`, which gives the value and whether it was there, so an `int`, `float` or `bool` value goes into a box only when found (`map_get` in `gen.c`). Setting is `tk_rt_map_slot`: the map made held only there, then where the value is kept, added with `empty` if the key's new: 0 for `=`, and the empty value, made by the code, for `+=`. `without` makes a new map (no deleting in place).
- Tests: `tinker/tests/run/maps.tnkr` and `maps.expected` (worked out separately in Python): setting and reading, the order kept, `without`, copies left unchanged, `+=` on new keys for ints, strings and decimals, `==` in any order, lists, records and maps inside maps, maps in and out of functions, keys from a choice of texts, 100,000 int keys, 5,000 string keys counted 100,000 times, and a leak loop of 300,000 rounds each making a map of four 1 KB strings. `tinker/tests/check/maps.tnkr` (a part that checks cleanly, and 24 mistakes in `maps.out`). `tinker/tests/parse/maps.tnkr` and `.tree` (maps in maps, `>>`, `>>>`, `>=` and `>>=` split), and two mistakes in `parse/mistakes.tnkr`. `tools/tests/maps-test.sh` runs it in GS/OS; with `leak`, a freed map doesn't give up its values, so the leak loop must stop with out of memory.
- Seen so far, on the Mac: `maps.c`, built with a small harness, matched a Python `dict` exactly over 240,000 random changes and questions (four sizes, from 5 keys to 3,000: setting, `+=`, reading, `has`, `without`, `keys`, `values`, `size`, copies kept and compared), with no string left over at the end, under the address sanitizer. *Not yet run:* `make test-tinker`, and anything in GS/OS: `maps-test.sh` and its leak test.

**Piece 5, handing state over (12 Dec 2026).** A Tinkle file holds no variables, so a compiler written in Tinker keeps its state in a record and hands it on: `p = advance(p);`, `p, n = parseValue(p);`. Before this piece each of those copied the state, as the function was handed a second reference to it (the caller's variable still held it), so the first change inside copied the record, and growing a list inside it copied the list: reading a file took time in step with its length squared. Two speed-ups in `gen.c`, no new syntax, nothing a program can see but the speed:

- **Moved, not shared** (`moves` and `call`): in `v = f(v)` and `v, x = f(v)` (and either with `try`), when `v` is a plain local (in the function's own frame: not a global, not in a box an arrow sees), it holds a counted value (a string, list, record, bytes, map or function), `f` is a Tinker function of the program's own (not made in C, not a function value), and `v` is named only once on the right, as one of `f`'s inputs, then `v`'s reference is handed to `f` and `v` is left empty (`str xzr`), so `f` holds the value once and changes it in place. Nothing can read `v` while it's empty: `f` can't see it, setting is a statement so nothing else on the right can change it, it's set again straight after the call, and on an error `try` leaves the function. A global isn't moved (a function could read it), nor one an arrow sees, nor `v` named twice (`b = twice(b, b.items.length)`). `return f(v)` hands `v` over in the same way (added while writing the checker in Tinker, 12 Dec 2026, which returns `return value(c, n, 0);` everywhere): the function is ending, so any plain local named once in the call may go, and the empty place is given up at the end as any other (`tk_rt_release` of nothing does nothing).
- **Grown in place** (`set_inside`, `same_place`): `p.items = [...p.items, x]`, where the path starts at a plain local and each index is an int written out or a plain local (`grid[i] = [...grid[i], x]`, `t.rows[0].cells = [...]`), so nothing on the right can move it. As piece 2's `v = [...v, x]`: every value is worked out first, then the place is found (making each record and list on the way one held only there, as setting always does), then the place lets go of its list if nobody else holds it (`tk_rt_list_take`, or `tk_rt_bytes_take`), the rest are added, and the list goes back in the place. A shared list is copied, as before, so copies made earlier never see the change. `list_from` is split in two (`list_values`, `list_finish`) so both kinds share it.
- **Found on the way** (compiler, not this piece): a template refused a choice of texts (`${kind}` with `kind: Tok`: `a template shows numbers, bools and strings, not Tok`), though a choice of texts is a string everywhere else. `check.c` now uses `is_text` there too.
- The Workshop is built with these too (it hands its state the same way), so it's part of the test.
- Debugging: while `f` runs, the caller's `v` shows as empty in the debugger (it's been handed over). *For Paul to check.*
- Tests: `tinker/tests/run/handing.tnkr` and `handing.expected` (worked out by hand): copies made before left unchanged, a global (not moved, still right), two results and `try` with and without an error, `v` named twice, an input handed on and the caller's copy unchanged, a variable an arrow sees, strings and lists handed over, growing inside records, lists of lists and bytes with copies kept, a place read on its own right side, a million items added through a function one at a time (quick only if nothing is copied: before this piece, hours), and a leak loop of 300,000 rounds handing a record of new 1 KB strings through a function ten times, keeping a copy halfway. `tools/tests/handing-test.sh` runs it in GS/OS; with `leak`, each value handed over keeps one reference too many (`retain` before `str xzr`), so it's never freed and the leak loop must stop with out of memory.
- Seen so far, on the Mac: `tkbuild` makes `handing` (and every run test it made before, the nine the Mac can't build aside), and the program has the 15 hand-overs worked out by hand, no more; 20 once `return f(v)` hands over too (the test gained a case for it, `7 | 7, 8`, and half its million items now go in through a `return`). *Not yet run:* `make test-tinker`, `handing-test.sh` and its leak test.

## Tinker in Tinker

The compiler is being written again in Tinker, a part at a time, each part's output matching the C compiler's on the tests that are there before the next is begun (12 Dec 2026). The order: the reader (`lex.c`, `parse.c`, the tree printer in `tree.c`), then the checker (`check.c`: the same `.out` and `.types`), then the code maker (`gen.c`, `a64.c`: the same machine code), then the linker and ELF writer (`link.c`, `elf.c`). Everything stays in the compiler, libtinker and Tinker code; the kernel doesn't change.

| Question | Choice |
| --- | --- |
| The new compiler's command | `tk` (Paul, 12 Dec 2026). The C one stays `tinker` until `tk` does all it does |
| Where its source is | `userland/commands/tk`, a Tinker project laid out as the Workshop is (12 Dec 2026) |
| The reader's and the checker's parts, which call each other | Small files that import each other in a circle, inside one job (Paul, 12 Dec 2026). Best practice allows it now |
| Testing the code maker on the Mac | `tkjs` gets exact whole numbers (JavaScript's `BigInt`, guided by the C checker's types), so the code maker runs on the Mac too, with mixed-up files, not only in GS/OS (Paul, 12 Dec 2026: left to the plan) |

**Where it is.** `userland/commands/tk/project.info`, `source/main.tnkr`, `source/reader/` and `source/checker/`. The Makefile builds it as it builds the Workshop (`TINKER_COMMAND_PROGS`, `$(BUILD)/programs/tk`: `tkbuild -same ... -info ... -project userland/commands/tk`), and puts it on the disk as the package `System/Commands/tk`, locked, with its description, version and copyright from its `project.info` (beside the C commands' loop). A folder in `userland/commands` isn't taken for a C command: that's `*.c`. `make` builds it on the Mac.

**What it does so far: reading and checking types.**

```
tk [-lib] [-tree] FILE...    each mistake, then with -tree the tree, exactly as tkparse and tinker -tree print them
tk -deep N                   a made-up file nested N levels deep, as tkparse -deep
tk -builtin FILE [-lib FOLDER]... [-types] FILE
                             checks a program's types, exactly as tkcheck: each mistake, then with -types
                             the type of every name set; FILE the built-in Tinkle file
tk check LIST                the reader's and the checker's checks (below)
```

- **`reader/tokens`** (`lex.c`): `lexNext(lx): Lexer, Token`. The text is the file's bytes (`readBytes`), never copied; a token is where it starts and how many bytes, with its line and column (characters, not bytes). A token's kind is a choice of texts written as the token is (`Tok`: `"let"`, `">>="`, `"name"`, `"tmpl-start"`...), so a message or the tree shows it as it is, and the checker catches a misspelt one. Punctuation is matched longest first by hand (`punct`), keywords by a `switch`.
- **`reader/nodes`** (`tree.h`): the tree is one list of `Node` records, its arena; a node points at others by their place in it, and place 0 is no node (C's `NULL`, printed `?`). A node's kind is a choice of texts too (`Kind`), named as the tree prints it (`"for-of"`, `"list-of"`).
- **`reader/state`** (the first half of `parse.c`): the reader's state is one record (`Parser`: the lexer, the token, the nodes, the mistakes...) handed to each function and handed back, `p = advance(p);`, which piece 5 makes free. Messages, going quiet after a mistake, `recover`, names, string escapes and whole numbers. A whole number is checked against 2^63 by its digits, so nothing overflows; 2^63 itself is kept as the smallest int (the same bits) and printed as the C reader prints it.
- **`reader/values`, `operators`, `types`, `setting`, `statements`** (the rest of `parse.c`): values (Pratt parsing in `operators`), types, let and setting, and the other statements, each under 400 lines. They call each other (an arrow holds statements, which hold values), so they import each other in a circle, which Tinker allows; best practice allows it inside one job (Paul, 12 Dec 2026), not one file of 1,100 lines.
- **`reader/reader`**, the face: the top of a file, `readTinker(text, library): Tree` (mistakes sorted down the file as the C reader sorts them), `readInto(nodes, text, library)` (the same, adding to a list of nodes, as the checker reads every file into one), and `readReport`, the lines `tk` prints. **`reader/print`**: the tree as text (`tree.c`).
- **`reader/checks`**: `tk check LIST`. Each line of LIST is `SOURCE|EXPECTED|program` (or `library`), EXPECTED being what `tkparse -tree` printed for SOURCE, or `SOURCE|EXPECTED|types|BUILTIN|LIB...`, EXPECTED being what `tkcheck -types` printed; each file gives an `ok` or `FAIL` line (the first line that differs, both ways), then `N of M files didn't match`.
- About 2,700 lines of Tinker for the reader. `reader/tokens` is 642 lines, past 400, and stays one file (Paul, 12 Dec 2026): it does one job, and its 50 character names and its punctuation are used by it alone, so splitting it would only export them.
- **Not the same, on purpose or not yet:** a string written with bytes that aren't UTF-8 inside it is kept by `string(...)` with each bad byte as U+FFFD, where the C reader keeps the bytes as they are, so its tree would differ (no test file has one). That's right (Paul, 12 Dec 2026): a Tinker string is always UTF-8, and bytes that aren't go in `bytes`. C's out-of-memory path isn't there: Tinker stops the program with its line.
- **Stack:** a level of nesting (a call inside a call) is five Tinker functions, whose frames add up to about 450 bytes in the code `tkbuild` makes (frames of 16 to 176 bytes, read with `llvm-objdump`), so 64 levels need about 29 KB, as the C reader does. `tk -deep 63` in GS/OS is the test.

**How it's tested.**

- **On the Mac, `tools/tests/tk-reader.sh`:** builds `tk` with `tkbuild` (so the checker has passed it), then runs its reader on the Mac itself: `tkjs -values` (the promo film's translator, `tools/promo/tkjs.c`, given a mode that copies a value taken from a variable, as Tinker does, and grows `v = [...v, x]` in place) turns its Tinker files into JavaScript, and the Mac's own `jsc` runs them with `tools/promo/tk.js` and `tools/tests/tk-reader.js` (files, bytes, `exit`). It reads every `.tnkr` and `.tnkl` in the repo (154) with both readers, and `tk check` compares them byte for byte. With `fuzz [N]` it adds N damaged copies (`tools/tests/tk-damage.py`: bytes cut, pieces of Tinker and stray bytes put in, runs doubled), for the messages and finding its feet again.
- **Seen so far, on the Mac (12 Dec 2026):** every file in the repo matched, the 8 with a number past 2^53 aside (all of them only that number); then 13,000 damaged files across five runs, all matching but those with a number past 2^53. `-deep 63`, `64` and `100000` gave what `tkparse -deep` gives. `make` builds `tk` and puts it on the disk.
- **Exact whole numbers (12 Dec 2026).** JavaScript keeps a whole number past 2^53 only roughly, and its `&`, `|` and shifts work on 32 bits, so `tkjs` has a mode for `tk`, `-values -exact`: it checks the whole program with the C checker first, and every int becomes a JavaScript `BigInt` (`5n`). The checker's types say where one meets JavaScript's own numbers, which `tools/tests/tk-reader.js` turns back and forth: a length, a byte, a string's or list's function (`s.slice(1n)` can't be), a decimal. `+`, `-` and `*` stop past 64 bits (`tk.ck`), and `<<` and `>>>` keep 64 bits, as Tinker's do; `floatBits` gives every bit. `tools/tests/tk-js.sh FOLDER` builds `tk` both ways (for GS/OS with `tkbuild`, and as `FOLDER/tk.js`), for `tk-reader.sh`, `tk-checker.sh` and the tests after them. The promo film's mode is as it was (all 169 files translate byte for byte as before). **Seen:** `tk-reader.sh` 169 of 169 matched, the 8 with a number past 2^53 now among them; `tk-checker.sh` 179 of 179.
- **In GS/OS, `tools/tests/tk-test.sh`:** runs the Mac test, then puts the 154 files, what `tkparse` said about each, and the list in `tk-check`, and starts GS/OS, for `tk check tk-check/list` and `tk -deep 63` built for GS/OS by the real compiler (where whole numbers are exact). Seen in GS/OS below.

**Checking types** (`check.c`, 12 Dec 2026). The same three passes, in the same order, with the same words, so every message matches `tkcheck`'s byte for byte:

- **`checker/types`**: the state, one record (`Checker`) handed on as the reader's is, `c, t = value(c, n, want);`: every file's nodes (one list: a name in one file points at what it names in another), the types, the names, the files, the `{ }` being checked, the mistakes. A type is a `Type` record in a list, and points at others by its place, as nodes do; a type's place is what tells it apart (C's pointers), 0 is no type (C's `NULL`, as for `[]`'s item type), and the basic types sit at fixed places (`tInt`...). A type's name in words is cut at 255 bytes, as `check.c`'s buffer cuts it. **`checker/fitting`**: whether a value fits where another type is wanted (a pair being compared is taken as fitting, so types holding themselves don't loop), none taken off and put on, widening, `either`.
- **`checker/names`**: a name (`Sym`) in a list too; each `{ }` being checked is a list of names' places, innermost last; a file's top level and its imports are lists. The newest name of a list is found first, as `check.c`'s lists are newest first. Types written in a file, and narrowing (`if (x != none)`), which adds a copy of the name without none.
- **`checker/values`, `calls`, `methods`, `operators`, `shapes`, `setting`, `statements`**: pass 3, a file a part, under 400 lines each, importing each other in a circle as the reader's do. The methods' table is `methods.h`'s, written out.
- **`checker/checker`**, the face: loading each file once (by its path, tidied: no `./`, a folder and `..` taken out; `check.c` uses `realpath`), passes 1 and 2, the mistakes sorted as `check.c` sorts them, and `checkReport`, the lines `tk` prints (with `-types`, as `tkcheck -types` lists them).
- The reader's `Node` gained `check.c`'s last fields: `type`, `decl`, `owner`, `up`, `global`, `boxed`, `captures`, ready for the code maker. An `import` node has `value` 1 once its name is read, so an import of `""` is told apart from one the reader gave up on.
- **Not the same yet:** a decimal written out is checked as `check.c` checks it (too big for a float), and its 64 bits are kept in its node's `value` for the code maker (12 Dec 2026). Maths now has `floatBits(x): int` and `bitsFloat(bits): float` for it (Paul, 12 Dec 2026: built-ins, not the digits read by hand). Imports are found by their endings (`Player.tnkl`, then `Player.tnkr`) as `tkcheck` finds them on the Mac; in GS/OS files have no endings and a file's type says which it is, and Tinker can't read a file's type yet (*for Paul to check*: a built-in for a file's type, when `tk` takes over from `tinker`). The built-in Tinkle file is given with `-builtin`.
- About 3,400 lines of Tinker for the checker; `tk` is about 700 KB of code.

**How the checker is tested.**

- **On the Mac, `tools/tests/tk-checker.sh`:** builds `tk` with `tkbuild`, turns it into JavaScript as `tk-reader.sh` does, and for every `.tnkr` and `.tnkl` in the repo (168) runs `tk -builtin ...` and `tkcheck`, side by side, comparing what they print byte for byte (the checker's own tests with `-types`). With `mixup [N]` it adds N mixed-up copies (`tools/tests/tk-mixup.py`: a name swapped for another from the same file, a value for one of another kind, `let` for `const`, an operator or a type changed, one to three each), most of which still read but slip on types, each looking for its imports where its file came from. The translator (`tools/promo/tkjs.c`, `tools/promo/tk.js`) now lets two files import each other, as Tinker does: each file hands out its functions before its imports run.
- **Seen so far, on the Mac (12 Dec 2026):** every one of `tinker/tests/check`'s `.out` and `good.types` matched; every file in the repo matched (168); 3,000 mixed-up files, 1,200 of them with type mistakes alone, all matched; after splitting the files, 1,500 more, all matched. `tk-reader.sh` still matches (157, and 8 with a number past 2^53).
- **In GS/OS, `tools/tests/tk-test.sh`** now also puts the checker's tests, the run tests and their Tinkle files (with their endings), the built-in Tinkle file and what `tkcheck -types` said about each in `tk-check`, and adds them to the list, so `tk check tk-check/list` checks them with `tk` built for GS/OS. The nine run tests the Mac can't tell from a library (`maths.tnkr` beside `Maths.tnkl`) are left out. The last is `deep`: the deepest program the reader takes (calls, brackets and lists 63 deep, then 63 `{ }`), checked, to show the checker fits GS/OS's stack. **Seen in GS/OS (12 Dec 2026):** the Mac half matched (161, and 8 with a number past 2^53; then 179 of 179); in GS/OS `tk check tk-check/list` gave "0 of 224 files didn't match", `tk -deep 63` "63 levels: 0 errors" and `tk -deep 100000` "100000 levels: 2 errors".

**Next:** the code maker (`gen.c`, `a64.c`), its machine code matching `tkbuild`'s; then the linker.

**The code maker's plan (Paul agreed, 12 Dec 2026).** What's compared is the made object `gen.c` hands the linker: the code, the read-only data, the globals' size, the symbols, the fix-ups and its messages, printed as text a line each by `tkbuild -made`. In `source/maker/`, each piece tested before the next:

0. `tkbuild -made`; the checker keeps a decimal's 64 bits in its node (`floatBits`); `tkjs` with exact whole numbers. *Done (12 Dec 2026):* `tkbuild [-debug] -made -builtin FILE [-lib FOLDER]... (-project FOLDER | FILE)` links nothing and prints the made object as `lk_made_lines` (link.h) gives it, in hex: `section 0 code .text.tinker align 4 size 1e48`, then the code an instruction a line (`4 d503201f`) and other bytes 16 a line; `symbol main section 0 at 0 global`; `fixup section 0 at 8 type 113 tinker.data 18`. The exact whole numbers are above. **Seen in GS/OS (12 Dec 2026):** `tk check tk-check/list` still gave "0 of 224 files didn't match".
1. `a64` (a64.c): `tk a64` writes the bytes `a64_list` does, which clang already checks. *Done on the Mac (12 Dec 2026):* `maker/a64` is `a64.c` in Tinker (about 500 lines): the state is a record `A64` (the code as a list of 32-bit words, the labels, the branches to fill in, the first mistake) handed in and back, `a = nop(a)`; conditions are words (`"eq"`, `"lt"`); `b` is `branch`. `tk a64 FILE` (`maker/checks`) writes every instruction `tinker/tests/a64_list.c` does, in the same order, compares them with `a64_list.bin`, and makes the same 13 mistakes, each of which must be caught. **`tools/tests/tk-maker.sh`** runs it on the Mac (exact numbers, via `tk-js.sh`); `tk-test.sh` runs that too and puts `a64_list.bin` in GS/OS as `tk-check/a64_list`, for `tk a64 tk-check/a64_list`. **Seen on the Mac:** "ok: a64: 3099 instructions match a64_list's" and "ok: a64: 13 of 13 mistakes caught"; a file with one bit changed gives `FAIL: a64: instruction 100 differs: 1f2003d5, a64_list 1e2003d5`. **Seen in GS/OS (12 Dec 2026):** the same two `ok` lines, and `tk check tk-check/list` "0 of 226 files didn't match".
2. `state`, `types`, `functions`: the data, fix-ups, stack, stops and frames; programs of whole numbers, bools, let, if, loops and functions.
3. `operators`, `values`: decimals, strings, templates, conversions.
4. `lists`, `records`: lists, records, maps, bytes, methods.
5. `calls`, `setting`, `statements`: arrows, boxes, try, handing a value over, setting inside a value, switch, for-of.
6. `debug`: the tables `-debug` makes.
7. `tk` makes its own code, matching `tkbuild`'s.

Each file gives `ok`, `FAIL` (the first line that differs) or "not made by tk yet"; a piece is done when none fails. In GS/OS, `tk-test.sh` adds the line `SOURCE|EXPECTED|made|BUILTIN|LIB...` to `tk check`'s list.

## Still to ask Paul

- Tinker in Tinker, for `tk` in GS/OS: a way to read a file's type (TNKL or TNKR), as a built-in?
- Piece 5 (12 Dec 2026): a variable handed over shows as empty in the debugger while the function it was handed to runs: all right?
- Maps (12 Dec 2026): may a choice of texts (`Map<Mode, int>`) be a map's key, as built? And is `==` on two maps right as built: the same keys and values, in any order?



