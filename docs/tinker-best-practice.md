# Tinker: best practice

How a Tinker project is laid out and written. One page, so every project (the Workshop's own, the games, people's own) looks the same.

Paul's choice, 11 Dec 2026: Tinker's best practice follows **TypeScript's**, as the language does, and so does the folder design. The rules below are TypeScript's usual ones, turned into Tinker's words. *Claude's, for Paul to check* (12 Dec 2026), where a rule had to be picked.

The language itself is in `docs/tinker-spec.md`; the Workshop and `tinker init` in `docs/workshop-spec.md`.

## The rules everything follows

These were already GS/OS 64's rules. They come first, before any style.

- **Consistent with what's there.** One way to do each thing. A new file looks like the files beside it.
- **No hard-coded values.** A number that means something is a named `const`, with its unit in a comment.
- **No special cases.** If one place needs something different, the shared code changes for everyone.
- **Root causes, never workarounds.** Fix the thing that's wrong, not the thing that shows it.
- **No arbitrary limits.** Lists grow as needed.
- **Small and tight.** Reuse before writing again.

## The project folder

The source of truth for the layout (moved here from workshop-spec, 12 Dec 2026). Tidy like a TypeScript project: `project.info` is the `package.json`, `source/` is `src/`, `build/` is `dist/`.

```
space rocks/                  the folder: lowercase
    project.info              name, id, version, description, copyright, licences
    source/
        main.tnkr             the program starts here, and only here
        shared/               what several jobs use: the screen's size, colours
            screen.tnkl
        ship/                 one folder for each job (a "feature folder")
            ship.tnkl         its face: what the rest of the game imports
            scene.tnkl        its parts: drawing it, and so on
            checks.tnkl       its checks (below)
        rocks/
            rocks.tnkl
    assets/
        icon.svg
        licences/gsos64.txt
    build/                    made by the compiler, safe to delete
    .project-settings/        hidden, kept by the Workshop (stop points)
```

- **Folders by job, not by kind.** `ship/` holds everything about the ship (its type, how it moves, how it's drawn), as TypeScript groups by feature. No `types/` or `drawing/` folders that every job reaches into.
- **A job's face is the file named after its folder:** `ship/ship`. Other jobs import from it, and only from it (`import { Ship, newShip } from "ship/ship";`), as TypeScript's `index.ts` is a folder's face. Tinker can't import a folder, so the face has the folder's name.
- **A job's parts sit beside its face:** `ship/thrust`, `ship/scene` (its drawing), `ship/checks`. A part may import its face; the face never imports a part that imports it back. Tinker has no re-exporting, so main imports the parts it needs (a scene, the checks) straight from the folder; other jobs don't.
- **`shared/` for what several jobs use,** and nothing else: the screen's size, the colours, small helpers. A job never imports another job's parts.
- **Names are lowercase letters and digits,** as `tinker add` makes them: `doorstep`, `hyperdairy`. Short, one word where it can be.
- **No circles:** if `ship` imports `rocks`, `rocks` doesn't import `ship`. What both need goes in `shared/`. The one exception: parts of one job may import each other when their work calls itself back, as a reader's or a checker's does (a value holds a statement, which holds values). The face is never in the circle, and jobs never are (Paul, 12 Dec 2026).

## Files

- **One job a file.** About 400 lines at most; past that, split it into parts in its folder. A file a tool makes (pictures, say) may be longer: it isn't edited by hand.
- **The top of every file says what it's for,** in a few lines, and how it's used if that isn't plain.
- **Imports first:** GS/OS's libraries (`Toolbox`, `Ink`...), then the project's own, `shared/` first.
- **Export only what other files use.** Everything else stays private to its file, as TypeScript's modules do.
- **Main is thin:** the window, the state, the handlers, and joining the jobs up. The work is in the Tinkle files.

## Names

As TypeScript's, and as Tinker's own libraries already name things:

| What | How | Example |
|---|---|---|
| Functions, variables, consts | camelCase | `bottlesLeft`, `laneSpeed` |
| Types | PascalCase | `Doorstep`, `RoundPlan` |
| Folders and files | lowercase | `doorstep/hazards` |
| Yes-or-no values | a question | `isSlipping`, `hasCoin` |
| Making a record | `new` and its type | `newDoorstep(...)` |
| Moving it on in time | its type and `Step` | `doorstepStep(d, keys, seconds)` |
| Drawing it | `draw` and its type | `drawDoorstep(c, art, d)` |

- Words, not letters: `bottles`, not `b`. A one-letter name only for a loop's counter or a canvas (`c`).
- `on...` is the Toolbox's, for handlers. Don't name your own functions `onSomething`.

## Types

- **Every record that crosses a file has a `type`,** exported from the job that owns it.
- **Choices are strings, not numbers:** `type Scene = "title" | "dairy" | "road";`, as TypeScript prefers string unions to enums. The checker then catches a wrong word, and the code reads as it means.
- **Write the type when nothing says it:** `let names: string[] = [];`. Let `let` work out the rest.
- **`none` only where it's really "maybe":** `Ship | none`, checked with `if (s != none)`.
- **A record holding a choice gets its type written:** `let car: Car = { kind: "bus", ... };`. Written out bare, `"bus"` is just a string, so the record doesn't fit `Car`. The same for `? :`: `x ? "house" : "dairy"` is a string, so a function giving back a choice uses `if` and `return`.

## State

- **A Tinkle file holds no variables** (Tinker's rule), so the program's state lives in main, as records.
- **Functions give back new records, they don't change old ones:** `play = doorstepStep(play, keys, seconds);`. Records are values in Tinker, so this is free, and it's TypeScript's `readonly` way. Use `{ ...d, bottles: d.bottles - 1 }` to change one field.
- **The outside world stays at the edges.** Main reads the keys, the clock and files, and hands them in as records (`Keys`). The jobs' functions only work things out, so they can be checked in text.
- **Time is seconds since the last frame,** handed in. Never move things a fixed amount a frame: the game must run at one speed however many frames come.

## Errors

- **Never drop one.** Take it (`let x, err = ...`) or hand it up with `try`.
- **Handled once, at the top:** main shows it, or the Toolbox's alert does for a handler.
- **A bug stops the program** with its line (Tinker does this). Don't hide one with a default.

## Checks

TypeScript projects keep their tests beside the code. So do Tinker projects:

- **A job's checks are in its folder,** in `checks.tnkl`, one exported function named after the job: `export function doorstepChecks(): string[]`.
- **Each line starts `ok` or `FAIL`,** then says what was checked: `ok: a bottle makes you slower`.
- **Main runs them all with the word `check`:** `open "Space Rocks" check` prints every line, in text, before any window, and ends with 1 if any failed (as Little Code Person does).
- **Check the rules, not the pictures:** what a step does to the state. Drawing is checked by looking.

## Pictures, music and words

- **Pictures are SVG,** drawn by Ink, so they're sharp at any size. While a build copies only the icon and licences, a project keeps them as `const` strings in an `art/` folder (`pictureOf`), as Little Code Person does. If a tool made them, the file's top says which tool, and the tool is run again rather than the file edited.
- **Music is written in Tinker** (Paul, 11 Dec 2026), in `music/`, as records Music Shop plays.
- **A game is laid out in its own units** (`shared/screen.tnkl`: say 320 by 200), scaled to the window, never in the window's points.

## Layout of the code

- Four spaces. Braces and semicolons always (the language says so).
- Lines up to about 110 characters.
- One blank line between functions; a comment line before each exported one, saying what it does.
