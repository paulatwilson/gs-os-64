# Scout

Scout is the GS/OS 64 desktop file manager. Paul chose the name on 6 December 2026.

## Agreed design

- Scout browses disks and folders, opens files and launches programs. Desktop mode starts Scout at login.
- Scout is a Toolbox program with a graphical version and a text version where the same controls make sense.
- GUI launches use the kernel's desktop launch flag via `gs_spawn_on_desktop`, as `open` does today.
- One GUI copy of each program runs per person. Opening another file in a running program will use `TB_EVENT_OPEN` once stage 6, piece 3, step 5 is built.
- The desktop has disk icons down the right and the Bin at bottom right. The Bin's icon changes when full. Folder colours and symbols follow the [design notes](design-notes.md#scout-folders-and-bin) and [approved mock-ups](designs.html).
- Scout draws the desktop icons and handles their clicks (Paul's choice, 6 December 2026). The window server keeps Scout's desktop layer behind ordinary windows and routes clicks on exposed parts to Scout.
- The agreed menus are File, Edit, View, Jump and Special. Shortcuts show the system badge. On Paul's Mac, Ctrl-Option stands in for the system key.
- Scout uses the Toolbox's automatic Window menu whenever two or more Scout windows are open (Paul's choice, 6 December 2026).
- APP packages appear as applications. See the [names specification](names-spec.md) for packages and aliases.

## Where Scout lives, and its icons

- Scout is a system app: the package `System/Utilities/Scout`, run as `scout` (Paul's choice, 6 December 2026). System Settings and Defrag are in its Control Panel folder (7 Dec 2026), shown as a folder in the Apps view with its own icon, `Folder Control Panel`. `System/Utilities` is searched after `System/Commands` and before `/Apps`, and its names can't be taken by anyone's own app.
- The Makefile builds the package; it is no longer packaged by hand. Older disks with `Apps/Scout`, `Apps/System Settings` or `Apps/Defrag` have them moved, keeping their ids and run lists.
- Verified Scout's move in local QEMU on a copy of the original test disk. The standard build moved the old package, preserved its id and installed the SVG icon byte for byte. `open scout` launched the migrated package and Return opened the System folder.
- Scout's own icon is the system badge with a smiling face, in its package's hidden `Icon`.
- Where Scout finds icons (all SVG, drawn with Ink; rules in the [names specification](names-spec.md#icon)):
  - An app package: `gs_app_icon(package, path, size)` from `icons.h`. It gives the package's `Icon`, or `System/Icons/App`.
  - Folders: `System/Icons/Folder`, or `Folder System` and `Folder Apps` and `Folder Common` at the top of the drive, `Folder Commands` for System/Commands (added 6 Dec 2026), `Folder Control Panel` for System/Utilities/Control Panel (added 7 Dec 2026), `Folder Home` for your home, and in your home `Folder Apps`, `Folder Desktop`, `Folder Documents`, `Folder Games`, `Folder Music`, `Folder Pictures`, `Folder Settings` and `Folder Startup` (Desktop, Startup and Settings added 6 Dec 2026).
  - Drives: `Drive SSD`, `Drive NVMe`, `Drive HDD`, `Drive SD`, `Drive USB` or `Disk Image`, by the kind of drive; `Drive SSD` when it can't tell. `Drive Linux`, `Drive Pi`, `Drive Windows` and `Drive Mac` (added 6 Dec 2026) are for mounted local drives from those systems; Local Host on the desktop uses the one for the host's system once it has been opened.
  - The network: `Network` (three computers on a rainbow cable) for the desktop's Network icon, and `Server` for each server in the Network window (added 8 Dec 2026; docs/network-spec.md, "Scout's Network view").
  - The Bin: `Bin`, or `Bin Full`.
  - Files: `Document <TYPE>`, then `Document Text`, `Document Picture` or `Document Sound` by the MIME type in `System/File Types`, then `Document`.
  - `gs_standard_icon(name, path, size)` gives the full path of any of these.
- If Ink can't read an icon, show the standard one in its place. A bad icon never stops an item being listed or opened.

## First build

- Browse the boot volume in an ordinary Toolbox list. Return or **File → Open** opens the selected folder. **Jump** goes to Home, Apps, the volume root or the parent folder. Left and Backspace also go up.
- From graphical Scout, Open launches a selected APP package or BIN through `gs_spawn_on_desktop`. From text Scout, the same list browses folders. Hidden entries are omitted.
- Use a closed app when testing a launch. Reopening a running app depends on stage 6 step 5. Document opening, the desktop icon layer and starting Scout at login are later work.
- **Stage 7, bit 2 (7 Dec 2026):** File > Duplicate (the system key and D; also in the right-click menu) makes "name copy" beside the item; Jump > System; View > Show Hidden Files, one switch for all windows, kept in Scout.ini as `show hidden`; Special > Restart and Shut Down through `gs_end_session`. See desktop-spec, "Stage 7: what's left".
- **Stage 7, bit 3 (7 Dec 2026):** an Edit menu on the desktop: Select All (the system key and A) picks every row of the front window or every Desktop folder item; Undo, Cut, Copy and Paste are greyed for now.
- **Opening documents (stage 7, bit 1, 7 Dec 2026):** a document opens in the first app whose package.info `opens` line lists its type, looking in Home/Apps, then /Apps, then System/Utilities, by name in each (libgs `gs_app_for_type`). If none does, Scout says "No app opens WAV files." See desktop-spec, "Stage 7: what's left".
- Verified on 6 December 2026 in local QEMU on a fresh test disk with Scout manually packaged. Opened Scout from the GUI launch command, browsed from the volume root into Apps with Return, and launched GS Edit with Ctrl-Option-O. Also browsed into Apps and back from the text shell.

## List and icon views

- **Default List view (Paul's choice):** show Name, Type, Size, Modified, Owner, Group and Access, with the file flags shown by `cat -v`. Regular file sizes include both forks. Application sizes include the package contents.
- Show the application's own icon beside its name, with a standard application icon when the package has none. The icon is the package's hidden `Icon` file (SVG), found with `gs_app_icon`; see the [names specification](names-spec.md#icon).
- Verified the 29 draft SVGs with Ink on the Mac. Each was within the 64 KB limit, parsed with a 64 × 64 viewBox and produced visible pixels when drawn at 16 dots.
- Clicking a column heading sorts by that field. Clicking the same heading reverses the order. The heading shows the sort direction.
- **Icon view built (6 Dec 2026, Paul's choice):** View → As Icons shows a grid with larger icons and names centred underneath. The grid reflows as the window resizes. It shares the order and selection with As List. Arrow keys move between tiles, Page Up and Page Down move a screenful, and Return opens the selection. Mouse selection and activation follow List view. Text Scout keeps the list.
- The reusable Toolbox call is `tb_list_icon_grid`. It presents the current list's pictures and first-column labels as tiles, using the same row indices and selection events.
- Verified in local QEMU on a private test disk: switched to Icon view, narrowed the window to wrap the tiles, clicked Apps and opened it with Return, moved the selection with the arrow keys, and switched back to List. All 27 Toolbox text captures matched the pre-grid build byte for byte.
- The Toolbox owns reusable list headers, sort indicators, row icons and icon views. Scout supplies the entries, the selected sort field and the actions to take when an item is opened.
- The Scout session takes the Toolbox work after the window resizing session hands over the shared files. Start with opt-in list row icons, then add clickable headings and a sort indicator. Run the Toolbox byte-for-byte text checks against the pre-change build after each change.
- **Row icons built (6 Dec 2026):** `tb_list_icons(list, true)` and `tb_list_set_icon(list, row, picture)` in `toolbox.h`. The graphics version draws each icon 16 points square (a row high, two cells wide) at the start of the first column and moves that column's text along; text shows none and lays out as before (all 27 Toolbox text checks byte for byte the same). The list only points at the pictures. Scout turns icons on when it's on the desktop (Name column two cells wider), finds each icon by the lookup order above, and keeps every icon read, keyed by path and modified date. The Bin and drives aren't listed by Scout yet.
- Read metadata through the existing `gs_read_folder` and `gs_info` APIs, with `gs_volume` for volume information. Reuse the existing account name and access formatting helpers. Share any new filesystem helpers in userland, including package size if needed. Kernel changes require Paul's approval.
- Verified the row icons in local QEMU on a private test disk. GS Edit, GS BASIC and Window Test displayed their package icons and a test package without an `Icon` displayed the standard app icon. Independently reproduced the 27 byte-for-byte text checks against the preceding commit.
- The first Full Details layout uses the existing Toolbox list. It shows file sizes in bytes, local modification dates and the existing access letters. Package sizes are blank pending the shared size helper. Narrow text terminals clip the rightmost columns. Verified the layout and text folder navigation in local QEMU on the Scout test disk.
- **Clickable columns built (6 Dec 2026):** click any heading or choose its sort item in View. The first click sorts ascending, and another click on the same column reverses it. The arrow shows the direction, the highlighted item follows its row, and the sort applies to folders opened afterwards. The Toolbox exposes opt-in heading clicks as `TB_EVENT_COLUMN`. Scout compares the underlying metadata, so byte counts and modification times sort numerically.
- A single click selects an item. Double-click the same item to open a folder or launch an app, in List view, Icon view and on the desktop. Return and File → Open also activate the selection.
- On a Scout window behind another app, the first click raises the window. A second click on the same item within 500 ms completes the double-click.
- Verified Name in both directions, numeric Size ordering (9, 314 and 1000 bytes), and keyboard sorting via View in local QEMU. All 27 Toolbox text output files matched the baseline byte for byte.

## File actions

- **New Folder** creates a named folder in the current folder, refreshes the current view and selects the new item. The name stays in the dialog if the filesystem refuses it, so it can be corrected. Scout uses the existing `gs_create_folder` call.
- **Get Info** reads the current metadata with `gs_info`. The read-only view shows the name, type, dates, owner, group, access and flags. For a file it shows the total and both fork sizes. For a folder or app package it shows the item count.
- **Rename** starts with the current name selected, keeps the item in its folder and selects it again under the new name. It shares the name dialog with New Folder. Rename reports a collision if a file or folder already has that name.
- The File menu uses the system key with N for New Folder, I for Get Info and R for Rename (Ctrl-Option on Paul's Mac).
- Scout and the CLI `rename` command use `gs_rename_in_folder(path, name)`. This is an explicit mode of the existing rename/move call, approved by Paul. The kernel checks the name and collision under the filesystem lock. `move` keeps path mode, which can move an item into an existing folder.
- Verified in local QEMU on a private test disk: created and inspected folders in both views and in the text shell, and confirmed that a duplicate name leaves the existing folder intact.
- Verified Rename in both desktop views and in the text shell, including a collision with the existing Apps folder. The CLI checks covered a successful file rename with its contents preserved, a folder-name collision, a locked file and moving a file into Apps.

## One Apps view

- **Jump → Apps** combines the application packages in `/Apps`, `Home/Apps` and `System/Utilities`. It uses the names library's locations for the signed-in person, so System Settings appears alongside shared and personal apps.
- Show every package when app names clash, including names differing only by case (Paul's choice). Prefix the clashing names with Shared, Personal or System so the origin stays visible on a narrow icon label. Open uses the exact package path. The shell keeps its existing name and alias rules.
- Get Info shows the package's real folder. New Folder and Rename are disabled in this combined view. Browse the real folders to manage their contents.
- Verified in local QEMU on a private test disk with two packages named GS Edit. Both appeared in List and Icon views. Opening Shared launched GS Edit, while opening Personal launched the separate test binary in the personal package.
- The desktop's single Apps icon opens this same view.

## Desktop login and icons

- Desktop login starts Scout as the signed-in person through the existing `open` launcher. CLI login continues to use GS/Term. No kernel changes are needed for Scout startup or the desktop layer.
- The Toolbox's `tb_new_desktop` creates one frameless layer per session, below ordinary windows. Scout reuses the Toolbox icon grid for Apps, Home, Common, Documents and the visible contents of `Home/Desktop`. The startup drive appears on the right under its volume name.
- Common opens the real shared folder and uses its existing access controls. Apps opens the combined view. Closing a Scout browser window leaves the desktop icons available, and logout clears the layer.
- The Apps, Home and Common shortcuts use the real folder's metadata and the same `gs_item_icon` lookup as browser rows. The generic Folder icon is the fallback.
- This step covers the startup drive. The Bin and additional drive icons are still planned.
- Verified in local QEMU on a private test disk at 2560 × 1440. Signed in graphically, opened every desktop shortcut and a folder from the signed-in user's Desktop, and logged out. Ordinary windows received clicks over covered icons. A separate CLI-mode boot showed GS/Term. All 27 Toolbox text captures matched the baseline byte for byte.

## Desktop icons where they're put (built 8 Dec 2026, not yet tested)

Two bugs Paul found: a new folder on the desktop jumped to a set spot, and a desktop item couldn't be renamed (typing went nowhere).

- **Placement (Paul's choice, 7 Dec 2026):** an icon lands exactly where it's dropped, as on every desktop, rather than snapping to a grid. Chosen over snapping to grid cells.
- **Fixed icons (Paul's choice, 7 Dec 2026):** Home, Documents, Apps and Common, in that order, keep the first four spots across the top and can't be moved. Everything else on the desktop can go anywhere.
- **Kept** in `Scout.ini` by the item's file id, in points from the desktop's top left: `Desktop 0a1b... = 120, 340`. A rename keeps the spot. Spots of items no longer on the desktop are dropped when it's next read.
- **New items** land under the point they were dropped on, or where the desktop was right-clicked for New Folder (several dropped at once step 16 points down and right). Otherwise they take the first free spot, across then down, and keep it from then on.
- **A place off the screen** (a smaller screen since) is drawn just inside it; the saved place stays as it was.
- **The Toolbox** (reusable): `tb_list_free_places` turns an icon grid into tiles where they're put; `tb_list_place`, `tb_list_place_under`, `tb_list_place_of`, `tb_list_free_spot`, `tb_list_clear_places`. Dragging a list's own picked tiles to an empty spot (or onto one of them) moves them there and gives `TB_EVENT_PLACED`; the program keeps the places. Clicks find the tile on top, by the point. The arrow keys go to the nearest tile that way. The drag picture shows the tiles where they really are. `TB_EVENT_DROP` now carries the pointer's `x`, `y` too.
- **Renaming:** clicking the desktop (left or right) now brings it to the front for keys, as clicking the Mac's desktop makes the Finder active. Before, keys stayed with the front window, so a desktop rename got none.

## A window for each folder (built 6 Dec 2026)

Two bugs Paul found: every folder opened in the same window, and windows didn't keep their place, size or view.

- **Paul's choices (6 Dec 2026):** each folder opens in a window of its own, from the desktop and from inside other windows, as the IIgs Finder did. Up a Folder (and Backspace or Left) opens the folder it's in. Opening a folder that's already open brings its window to the front. In text there's still one window, which goes wherever it's sent.
- **Its place and size** are kept by the window server in `Windows.ini`, under the folder's id: `Scout: 01a24d6b... = 264, 136, 83, 10`. So a folder keeps its window when it's renamed or moved. Apps is kept as `Scout: Apps`; a Mac folder by a number made from its path.
- **Its view and sort** are kept by Scout in `Home/Settings/Scout.ini`, hidden, one line a folder: `01a24d6b... = icons, Size, reversed`. Written when you change them.
- **File:** Close Window (the system key and W) on the desktop; Quit Scout too when Scout wasn't started for the desktop. A window whose folder goes away (moved, binned) closes.
- **New calls:** the Toolbox's `tb_keep_place_as(window, key)`, and libgs's `gs_window_new_kept` (a `keep` key in `ws_new_window`). No kernel change.
- **Window server fixes:** the desktop layer no longer counts as a program's first window (so Scout's windows were never put back); and a window put back at a smaller size now goes exactly where it was left (it was pushed left while it still had its first, bigger size).
- Changed: `apps/scout.c`, `system/windowserver.c`, `lib/windowserver.c`, `include/windowserver.h`, `toolbox/window.c`, `toolbox/graphics.c`, `toolbox/tb_private.h`, `include/toolbox.h`.
- Tested in QEMU (hvf, a fresh test disk, 2560 by 1440): Home then Documents from the desktop, two windows; Documents set to As Icons, made smaller and moved; both closed; after a restart and a new login both came back where and how they were left, Documents as icons. Double-clicking Documents inside Home brought the open Documents window forward, with no second copy. Up a Folder and Backspace in Home opened Users. Text Scout (`scout` on the serial shell) went into System in its one window and quit. Not run: the 27 Toolbox text checks (text code untouched: one new field and one call that text ignores).

## Network and Local Host drag and drop (built 8 Dec 2026)

- Drag a file from a network or Local Host window onto the desktop or any GS/OS folder: it's copied there.
- Drag a GS/OS file into a network folder: it's copied there, if the server lets you write.
- Files only; always a copy; not the Bin or apps. See docs/network-spec.md, "Drag and drop".
