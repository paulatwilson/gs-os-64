# More than one drive

8 Dec 2026 · Paul Wilson · draft 1, all questions answered

## Why

The Pi has an SD card and USB sticks. QEMU can have more than one disk. Today GS/OS 64 mounts one drive and nothing else.

## What's there now

- `common/virtio_blk.c` finds the **first** virtio disk and stops (one `struct block_device`).
- `kernel/core/files.c` mounts it into **one** `struct gsfs fs`. Every file call goes through `files_lock()`, which hands back that one.
- `struct gsfs` is already a self-contained instance, so several can exist side by side. That's the easy part.
- Ids are UUIDs with random bits, so they don't clash between drives. Claims (by id) already work across drives.
- The index (`GS_OPEN_BY_ID`) is per drive, inside each `gsfs`.
- `gs_volume` describes one drive. `online` lists one.
- Drive 0 is the one GS/OS starts from. The crash report lives on it.
- Network shares and Apple II images are browsed by programs (Scout, `smb`, `mount`), not mounted by the kernel. That stays.

## The design

**A drive table in the kernel, with no fixed limit** (Paul's choice: no arbitrary limits). It grows as drives are added; each drive (a `block_device`, its `gsfs`, its name and a lock) costs about 16 KB of the kernel's memory.

**Paths pick the drive by name**, as ProDOS did: `/Games/Rex Rocket` is on the drive called Games. The first part of every full path is a drive name. Nothing else changes for programs.

**Drive 0 is still the start-up drive.** System, Users, the crash report and the names list live there only.

**One lock per drive**, not one for everything, so copying to a USB stick doesn't hold up the main drive.

**Moving between drives is a copy then a delete.** Rename can't cross drives. `move`, Scout and `gs_rename` say so (`GS_ERR_OTHER_DRIVE`) and the libgs `gs_move` does the copy for them.

**Opening by id** looks on every drive (in order, drive 0 first).

**Same name twice:** the second drive is shown as "Games (2)", a third "Games (3)", until one is renamed (Paul's choice). Only the name in the drive table changes, not the name on the disk.

**Calls**

- `gs_volume` gains a drive number: `gs_volume_n(n, &info)` (n from 0). `gs_volume` stays as drive 0.
- `struct gs_volume_info` gains `flags`: start-up drive, read-only, removable.
- Later: `gs_eject(name)` for USB sticks and SD cards.

**Programs**

- `online` lists every drive, with size and free space.
- Scout already stacks disk icons down the right. Each drive gets one, in its own colour.
- `format` makes a new GS/OS drive on a blank one.

**QEMU**

- `make run` attaches `hard-disk.img` as drive 0, plus `second-disk.img` if it's there (`make second-disk` makes one, 64 MB).

## Steps

1. **Driver:** `virtio_blk.c` finds every virtio disk (the loader still only needs the first).
2. **Kernel drive table:** mount every GS/OS drive found; paths pick the drive; a lock each. Drive 0 behaves exactly as now.
3. **Calls:** `gs_volume_n`, the flags, `GS_ERR_OTHER_DRIVE`, opening by id on every drive.
4. **`online`**, and `move` / `gs_move` copying across drives.
5. **Scout:** an icon for each drive; dragging between drives copies.
6. **`format`** for a blank drive.
6b. **FAT and exFAT, outside the kernel** (Paul's choice): a system program, `System/fatserver`, holds FatFs (borrowed unchanged, `userland/third_party/fatfs`), as netserver holds lwIP. The kernel's drive table marks a FAT drive as the server's; a file call on its path is handed to fatserver and the answer handed back, so programs use the same calls as ever. A bad stick can only crash fatserver. A FAT or exFAT drive keeps each file's type, resource fork and access in a hidden `.resource` folder, as in the design notes ("Copying to FAT or exFAT disks").
7. **Later, with the Pi:** the SD card and USB drivers plug into the same table; eject and drives coming and going while running.

## Questions

1. ~~How many drives at most?~~ No limit: the table grows (Paul, 8 Dec 2026).
2. ~~Same name twice?~~ Add " (2)" (Paul, 8 Dec 2026).
3. ~~Dragging between drives in Scout?~~ Copy, as the Mac does (Paul, 8 Dec 2026).
4. ~~Drives that aren't GS/OS format?~~ GS/OS reads and writes FAT (12, 16, 32) and exFAT too (Paul, 8 Dec 2026).
6. ~~FAT and exFAT code?~~ Borrow FatFs, in a system program, not the kernel (Paul, 8 Dec 2026). exFAT is Microsoft's patent: fine for a hobby OS, a licence needed if GS/OS were ever sold.
5. ~~Who may use a second drive?~~ A GS/OS drive keeps its security, like a Linux, NTFS or Mac drive: each item's owner and C R U D X, wherever it's plugged in (Paul, 8 Dec 2026). Owners from another computer show as "unknown" (design notes, "Accounts and access"), so an admin can take them over with `owner`.
7. ~~FAT and exFAT sticks?~~ Anyone logged in may use them, as on a Mac or Windows (Paul, 8 Dec 2026). Guests too; nothing a guest writes there is kept by GS/OS anyway.

## Later

- **Encrypted GS/OS drives** (Paul, 8 Dec 2026): access rules only hold while GS/OS is running; another computer can read the blocks. Encryption is the real lock. Its own spec.
