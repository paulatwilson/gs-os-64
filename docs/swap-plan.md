# Paging to disk on GS/OS 64

**Status, 10 December 2026.** Stages 1 to 6 are implemented and tested.

Work in the main tree for AArch64 on QEMU virt. Use `kernel/` and `common/` for the OS changes and `tools/mkvol.c` for disk preparation. Ignore `video-worktrees/`.

**Hard requirement.** Waiting for disk must only pause the task that is waiting. The desktop, sound and other runnable tasks must keep running. Build and test each stage before starting the next.

## 1. Interrupt-driven virtio block I/O

- Keep polling for the loader, early kernel boot and panic writes. In panic, account for any request already in flight and bound the polling wait.
- Enable the block IRQ once normal scheduling is available. In `kernel/arch/aarch64/exceptions.c`, handle it alongside input and network IRQs. Acknowledge completions and wake the task waiting for the request.
- Add a scheduler wait for completion in `kernel/core/sched.c`. Check the completion predicate and enrol the waiter with IRQs masked so a fast completion cannot be missed. Audit the calling contexts and keep DMA buffers valid until the device finishes.
- Make contenders for `files_lock` sleep until their turn. Preserve ticket order and GSFS serialisation while the holder sleeps for disk. Check callers that access GSFS directly, as well as mount and crash report handling.
- Allow two requests in flight. The eight-entry queue fits two three-descriptor chains. Each request keeps its chain and DMA buffer until its caller collects the result.
- Build the kernel and loader. In QEMU, run sustained reads and writes while using the desktop and playing sound. Check responsiveness, file integrity and concurrent callers. Verify loader boot and panic report writes, including a panic with I/O outstanding.

### Stage 1 handover

- `files_enable_disk_irqs()` switches to task waits after early boot disk access. The caller checks its condition and the scheduler registers the wait with IRQs masked, then switches tasks. The IRQ drains completed chains and wakes the matching waiters. GSFS callers sleep in ticket order when they need its lock.
- The panic path polls for outstanding DMA before reusing the queue. It gives the drain and the report write up to two seconds each. The panic buffer is separate from the previous report.
- Normal requests wait for device completion. A disk that never completes a request leaves its callers and callers queued for their filesystem lock asleep. Other runnable tasks can continue.
- Built the kernel and loader and passed `make test-btree`. In QEMU, booted through the loader and tested on copies of the disk. At 250 IOPS, three raw block workers and two GSFS workers completed 1,406 write/read pairs with matching data. Three raw workers were observed asleep together, with two queue slots available.
- Repeated the workload while playing a test tone and dragging an open window. Used QEMU's `block_set_io_throttle` monitor command to lower the disk from 250 to 2 IOPS for nine seconds while the workers were active. Screenshots confirmed the window moved during that interval, and the PCM capture showed continuous test audio.
- Triggered a panic while three raw workers were waiting. The report was readable with `mkvol crash-log`. A subsequent GICv3 boot recovered it and logkeeper saved it to the volume.

## 2. Reserve a swap area

Add `swap_start` and `swap_blocks` to the GSFS superblock. Follow `gsfs_crash_area()` in `common/gsfs.c` and the crash area command in `tools/mkvol.c`. The initial reservation tool is mkvol. The kernel uses a bitmap of free slots, one 4 KB GSFS block per page. Check that older volumes mount and run with swap disabled, and that the allocator leaves the reserved blocks alone.

### Stage 2 results

- Run `mkvol swap-area <image> <size MB>` to reserve swap on an unmounted image. Reservation is opt-in. The command marks a contiguous run used in the GSFS allocation bitmap and records it in the superblock's reserved bytes. The format version and root offset stay the same. Like crash-area reservation, the bitmap is written before the superblock, so an interrupted reservation can leave blocks marked used without a recorded area.
- Built the kernel, loader and mkvol. Passed `make test-btree`.
- Booted two throwaway copies through the loader in QEMU. The existing volume reported swap disabled and the volume with a 16 MB swap area reported 4,096 slots. Both reached the serial login prompt.
- On a freshly formatted 12 MB image, reserved 4 MB. Repeating the command with a 2 MB request left the image byte-for-byte identical. Existing file contents survived. A test file consumed all 2,025 remaining free blocks and read back correctly. An extra file was rejected as disk full, and a test pattern in all 1,024 reserved blocks stayed intact.
- A temporary QEMU kernel test task allocated every slot, checked exhaustion, released and reused slots across a bitmap word boundary, and released all slots. Three passes succeeded with 4,096 slots. The same test confirmed allocation was disabled on the old volume and checked rejection of invalid and duplicate releases.
- Slot operations are in memory only. Runtime disk access still uses Stage 1's interrupt-driven task waits.

## 3. Represent swapped pages in the page table

Use an invalid leaf PTE with a software marker and swap slot. Add helpers in `kernel/arch/aarch64/mmu.c` and `kernel/include/mmu.h` to mark a page swapped and read its slot. Preserve the original page permissions for restoration. Test slot encoding, ASID-tagged TLB invalidation and slot release when a block or process is freed.

### Stage 3 results

- An invalid leaf encodes the slot and the original write and execute flags. Marking it swapped invalidates the resident translation by virtual address and ASID. Freeing a memory block or tearing down a process map releases its slots.
- Built the kernel, loader and mkvol and passed `make test-btree`. The production kernel reached the serial login prompt in QEMU on throwaway volumes with and without swap.
- A temporary QEMU kernel loaded the same virtual address in two ASIDs, then marked one mapping swapped while the other was active. A load in the affected map raised a leaf translation fault and the other map still read its own page. The test also checked round trips for slot 0 and the last slot on a 4,096-slot volume, all four permission combinations, and slot reuse after `memory_free()` and process map teardown.
- Stage 3 adds no disk I/O. Runtime disk access still uses interrupt-driven task waits.

## 4. Page in on a fault

In `sync_handler()`, recognise swap entries on user data or instruction aborts. Allocate a page, read it through the interrupt-driven driver, and block the faulting task until the read completes. Restore the mapping and retry the instruction. Use per-page busy state for simultaneous faults and for access during write-out. Real bad accesses still stop the program. Test with a deliberately swapped page, including concurrent faults and disk errors.

### Stage 4 results

- EL0 leaf translation faults page in through the interrupt-driven block driver. The original permissions are restored, executable pages get instruction-cache maintenance, and the faulting instruction is retried. The slot stays reserved until the read completes. A failed read leaves the entry for process teardown to reclaim.
- The busy bit serialises I/O per entry. Faults and teardown wait on that entry. A future write-out can mark and claim the entry with IRQs masked, then publish it after the write or restore the old page on failure.
- Built the kernel, loader and mkvol and passed `make test-btree`. Production kernels booted to the serial login prompt from throwaway volumes with and without swap.
- In QEMU, a temporary kernel test paged in executable code and writable data. With the disk throttled to 8 IOPS, two callers waited on the same busy page and generated one read. A separate fault and the test task made progress during the overlap. Process exit waited for a busy mapping and then reclaimed its slot.
- QEMU injected a disk read error at a swap slot. The faulting program stopped, its slot was reusable and tests continued. A write to a swapped read-only page and an instruction fetch from a swapped non-executable page stopped their programs without issuing reads.
- Page-in is wired to EL0 fault handling. Kernel copies of user buffers still require resident pages.

## 5. Evict pages under memory pressure

Run a background kernel task when free memory approaches `RESERVE_PAGES` in `kernel/core/memory.c`. Maintain a reverse map from physical page to process and virtual address. Use a clock algorithm with the ARM Access Flag. Clear the flag and handle access flag faults, or use hardware updates if supported.

Evict ordinary counted heap pages and program data and stack pages. Exclude lent, shared, kernel and framebuffer pages. Test under memory pressure with desktop and sound active. Check that swapped data survives repeated eviction and that slots are reclaimed when programs exit.

### Stage 5 results

- A reverse map identifies the address space and virtual address of each pageable physical page. The clock clears the ARM Access Flag for a second chance. User access flag faults and kernel copies set it again. Ordinary counted heap, non-executable program segments and stacks can be evicted. Lent, shared, framebuffer and kernel memory stay resident.
- A background task reclaims pages near the 2 MB reserve or when a user allocation needs more room. Page-in waits for reclaim at the reserve. Writes use the interrupt-driven driver, with the page busy until DMA completes. Failed writes restore the resident mapping and return the slot.
- Kernel copies accept swapped buffers in normal syscall context. They resolve one page at a time and keep it resident through the copy with IRQs masked. Copies made from an already IRQ-masked context, such as a crash backtrace, use the pages already resident.
- Built the kernel, loader and mkvol and passed `make test-btree`. Both volume layouts booted through the loader to the serial login prompt.
- With usable RAM capped at 128 MB in a temporary QEMU test kernel, a 144 MB workload passed two full data checks and a file write/read using its pageable buffer. It issued 57,653 swap writes and 52,227 reads. Freeing half the blocks and exiting returned all 24,576 slots.
- With a 1 MB swap area, the workload received an allocation failure and all 256 slots were reusable after exit. An injected write failure preserved the workload's existing data and released every slot.
- The graphical run passed the same checks while a tone played. With disk I/O capped at 1,500 IOPS during the drag, screenshots showed the window move from (300, 220) to (420, 320) while the workload was active. The PCM capture had no quiet interval during the drag. An earlier 300 IOPS run did not show movement in the immediate capture.

## 6. Lazy heap allocation and early eviction

- `memory_new()` reserves virtual addresses. The kernel supplies a zeroed writable page on the first data access, including a syscall copying to or from that page. The reservation can exceed the backing memory available at first touch. Task memory figures count resident pages.
- When all of a task's shown windows are tucked into the switcher, the screen owner can hint to the reclaimer. After a 500 ms grace period the worker can write up to 64 cold pages per tuck, paced at one page per worker iteration. A visible window cancels further early eviction. Pressure reclaim takes precedence, and all writes still use interrupt-driven I/O.
- Built the kernel, loader, mkvol and window server and passed `make test-btree`. In QEMU, a 600 MB reservation on a 512 MB guest left free RAM unchanged until touched, with and without swap. First-touch zeroing, syscall buffers and resident-memory reporting passed. Guard-page, use-after-free and instruction-fetch probes stopped only the test programs.
- In the QEMU desktop test, a task with two windows generated zero early writes while either window was visible. After both were tucked, 50 pages were written before a new window appeared. No further early writes occurred, and the task read its original data back correctly.
- Repeated the 144 MB pressure workload with 128 MB usable RAM. Both integrity passes succeeded and all 24,576 swap slots were reusable after the program ended.

## End-to-end regression pass, 10 December 2026

- Rebuilt the kernel, loader, mkvol and window server. `make test-btree` passed. The production binaries booted through the loader in QEMU virt, reached the graphical desktop and responded to the File menu on separate throwaway copies with swap disabled and with a 96 MiB swap area.
- The pressure runs used the same loader and window server with a temporary kernel that capped usable RAM at 128 MiB and instrumented swap I/O and slot ownership. A windowed task touched 120 MiB and checked every word twice in different block orders. It also wrote and read a 4 KiB file using its pageable buffer. A separate task checked 48 file write/read cycles of 16 KiB while a 22-second tone played. Both final files matched their expected bytes when extracted from the stopped guest's image.
- In both the unthrottled run and the 1,500 IOPS run, QEMU input and screenshots confirmed that the app tucked away and restored through the switcher during pressure and file I/O. Both transitions were visible within 1.3 seconds from the start of the unthrottled interaction and within 5.8 seconds with throttling held throughout. The captured test tone had no quiet 20 ms intervals in either run. The unthrottled run issued 46,568 swap writes and 42,089 reads. The throttled run issued 43,809 writes and 40,397 reads. The bitmap and ownership probe found zero slots belonging to the three workload processes after they exited. Other desktop processes were still running.
- At 8 IOPS, the tuck did not become visible during the eight-second observation window, with or without swap. The no-swap control used 36 MiB so the workload fitted in RAM. A kernel observer and the tone continued while disk callers slept. Sampled stacks showed the window server waiting for reclaim on a first-touch fault under pressure, and waiting for the filesystem lock during a file info call in the no-swap control. Severe disk throttling can delay the desktop when the window server itself needs memory reclaimed or filesystem access.
- Runtime block I/O used the interrupt-driven driver throughout. The stress runs used GICv2 and a temporary RAM cap. The 1,500 IOPS limit covered the desktop interaction, then was lifted for the remainder of the integrity pass. The harness stopped QEMU after collecting the results. During offline verification, mkvol rebuilt an out-of-date index on one throwaway image and both test files still matched. No test data mismatch, test-owned slot leak or system-wide disk stall was reproduced.

## 7. Idle desktop apps

- After 30 seconds of continuous scheduler sleep, a desktop app is eligible for proactive eviction even with a visible window. Waking makes it ineligible immediately. Disk and reclaim wait events do not count as idle time, and periodically waking apps must sleep for another full interval before qualifying.
- Idle eviction uses the same page eligibility, Access Flag second chance and interrupt-driven I/O as pressure reclaim. The worker writes at most one idle page per pass, paces idle work with a 20 ms sleep and leaves at least a quarter of the swap area available to other eviction paths. Pressure reclaim can interrupt the sleep, and tuck hints take priority over idle eviction.
- In QEMU, a visible app with a 2 MiB test buffer had zero swapped pages after 26 seconds and 230 after 36 seconds. At 100 IOPS it had 235 swapped pages after 36 seconds. In both runs, an app waking every 50 ms had zero swapped pages. Both apps verified their data and released every slot they owned on exit. The no-swap control kept both apps resident and passed the data checks. The kernel build and `make test-btree` passed.
- On a 1 MiB swap area, idle eviction stopped with 64 of 256 slots free. The pressure regression with the switcher interaction capped at 1,500 IOPS also passed, including the data checks, audio capture and workload slot reclamation.

## 8. Task Manager swap figures

- Tasks shows resident memory and swapped bytes separately for each visible task. Activity shows used and total swap, or Disabled when the volume has no swap area. The existing task and system calls keep their original layouts.
- In QEMU, a sleeping app showed 1.0 MB swapped and Activity reported 1.2 MB of 96.0 MB used at the next refresh. The no-swap control showed zero usage and Disabled. The new Task Manager also ran on the previous kernel and showed swap as Unavailable.

## 9. Enable swap from System Settings

- In System Settings, select Storage, choose 16, 32, 64 or 96 MiB, then choose Enable Swap. The administrator prompt authorises a one-time reservation on the main drive. Swap starts on the next boot. The panel shows whether swap is disabled, reserved or enabled. An existing area keeps its size.
- Reservation holds the filesystem lock while updating the allocation bitmap and volume header through the interrupt-driven disk path. The bitmap is written before the header. An interrupted reservation can leave blocks allocated without a recorded area.
- In QEMU, a direct request without admin on was rejected, as was a request larger than the disk. The Storage panel prompted for the administrator password and reserved 64 MiB. The production kernel enabled all 16,384 slots on the next boot, and the allocation bitmap covered the whole area. The offline mkvol path and `make test-btree` passed.
