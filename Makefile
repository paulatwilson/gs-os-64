# GS/OS 64 build
#   make            build everything
#   make run        boot GS/OS 64 in QEMU, via our own boot loader
#   make run-kernel boot the kernel directly (skips the boot loader)
#   make new-disk   throw away the disk image and make a fresh one
#   make clean      remove build files (keeps the disk image)
# Quit QEMU with Ctrl-], then X. (Ctrl-] rather than QEMU's usual Ctrl-A,
# so Ctrl-A reaches GS/OS: GS/Edit uses it for Select All.)

.DEFAULT_GOAL := all

BOARD ?= qemu-virt
BUILD := build

# Tools. On a Mac these come from Homebrew (see README.md).
ifeq ($(shell uname),Darwin)
  # Apple's own clang can't link for bare ARM, so use Homebrew's LLVM.
  LLVM    := $(shell brew --prefix llvm 2>/dev/null)/bin
  CC      := $(LLVM)/clang
  OBJCOPY := $(LLVM)/llvm-objcopy
  AR      := $(LLVM)/llvm-ar
  LD      := $(shell command -v ld.lld 2>/dev/null || echo $(shell brew --prefix lld 2>/dev/null)/bin/ld.lld)
else
  CC      := clang
  OBJCOPY := llvm-objcopy
  AR      := llvm-ar
  LD      := ld.lld
endif
HOSTCC := cc
QEMU   := qemu-system-aarch64

INCLUDES := -Ikernel/include -Icommon/include -Ikernel/hal/$(BOARD)
CFLAGS := --target=aarch64-none-elf -mcpu=cortex-a72 \
          -ffreestanding -fno-builtin -nostdlib -fno-stack-protector \
          -mgeneral-regs-only -mstrict-align \
          -O2 -g -Wall -Wextra -std=gnu11 $(INCLUDES) $(EXTRA_CFLAGS)
ASFLAGS := --target=aarch64-none-elf -mcpu=cortex-a72 -g $(INCLUDES)

# ---- What goes into each program ----

# gsdb.c and gsnames.c (databases, names) need malloc, so only libgs and
# mkvol use them.
COMMON_SRCS := $(filter-out common/gsdb.c common/gsnames.c,$(wildcard common/*.c))
LIB_SRCS    := $(wildcard kernel/lib/*.c)
HAL_SRCS    := $(wildcard kernel/hal/$(BOARD)/*.c)

KERNEL_SRCS := $(wildcard kernel/arch/aarch64/*.S kernel/arch/aarch64/*.c kernel/core/*.c) \
               $(LIB_SRCS) $(HAL_SRCS) $(COMMON_SRCS)
LOADER_SRCS := $(wildcard loader/*.S loader/*.c) $(LIB_SRCS) $(HAL_SRCS) $(COMMON_SRCS)

obj = $(patsubst %,$(BUILD)/obj/%.o,$(1))

KERNEL     := $(BUILD)/gsos64.elf
LOADER_ELF := $(BUILD)/loader.elf
LOADER_BIN := $(BUILD)/loader.bin
MKVOL      := $(BUILD)/tools/mkvol
DISK       := hard-disk.img

HEADERS := $(wildcard kernel/include/*.h common/include/*.h kernel/hal/$(BOARD)/*.h)

# ---- Programs (they run in user mode, using only libgs) ----

USER_INCLUDES := -Iuserland/include -Icommon/include -Iuserland/toolbox
USER_CFLAGS := --target=aarch64-none-elf -mcpu=cortex-a72 \
               -ffreestanding -fno-builtin -nostdlib -fno-stack-protector -fno-pic \
               -mgeneral-regs-only -O2 -g -Wall -Wextra -std=gnu11 $(USER_INCLUDES) $(EXTRA_CFLAGS)
LIBGS_SRCS := userland/lib/crt0.S $(wildcard userland/lib/*.c) common/format.c common/date.c common/sha256.c \
              common/filetypes.c common/gsdb.c common/gsnames.c
LIBGS_OBJS := $(patsubst %,$(BUILD)/user/%.o,$(LIBGS_SRCS))
USER_HEADERS := $(wildcard userland/include/*.h common/include/*.h userland/toolbox/*.h)

# The Toolbox (windows, menus, controls, dialogs) is a library: a program
# gets only the parts it uses, so programs without windows stay small.
LIBTB_SRCS := $(wildcard userland/toolbox/*.c)
LIBTB_OBJS := $(patsubst %,$(BUILD)/user/%.o,$(LIBTB_SRCS))
LIBTB      := $(BUILD)/libtb.a
USER_LIBS  := $(LIBTB) $(LIBGS_OBJS)

SYSTEM_PROGS  := init login shell taskmenu tidy nameupdate
COMMAND_PROGS := $(basename $(notdir $(wildcard userland/commands/*.c)))
APP_PROGS     := $(basename $(notdir $(wildcard userland/apps/*.c)))
USER_BINS := $(patsubst %,$(BUILD)/programs/%,$(SYSTEM_PROGS) $(COMMAND_PROGS) $(APP_PROGS))

$(BUILD)/user/%.c.o: %.c $(USER_HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(USER_CFLAGS) -c $< -o $@

$(LIBTB): $(LIBTB_OBJS)
	@rm -f $@ 2>/dev/null || true
	$(AR) rcs $@ $^

$(BUILD)/user/%.S.o: %.S
	@mkdir -p $(dir $@)
	$(CC) --target=aarch64-none-elf -c $< -o $@

# Each folder's rule is for its own programs only, so an object left from
# a renamed program (system/names.c.o, say) can't build the wrong one.
$(patsubst %,$(BUILD)/programs/%,$(SYSTEM_PROGS)): $(BUILD)/programs/%: $(BUILD)/user/userland/system/%.c.o $(USER_LIBS) userland/user.ld
	@mkdir -p $(dir $@)
	$(LD) -T userland/user.ld -nostdlib -S -z max-page-size=4096 -o $@ $< $(USER_LIBS)

$(patsubst %,$(BUILD)/programs/%,$(APP_PROGS)): $(BUILD)/programs/%: $(BUILD)/user/userland/apps/%.c.o $(USER_LIBS) userland/user.ld
	@mkdir -p $(dir $@)
	$(LD) -T userland/user.ld -nostdlib -S -z max-page-size=4096 -o $@ $< $(USER_LIBS)

$(patsubst %,$(BUILD)/programs/%,$(COMMAND_PROGS)): $(BUILD)/programs/%: $(BUILD)/user/userland/commands/%.c.o $(USER_LIBS) userland/user.ld
	@mkdir -p $(dir $@)
	$(LD) -T userland/user.ld -nostdlib -S -z max-page-size=4096 -o $@ $< $(USER_LIBS)

all: $(KERNEL) $(LOADER_BIN) $(MKVOL) $(USER_BINS) $(DISK)

$(KERNEL): $(call obj,$(KERNEL_SRCS)) kernel/arch/aarch64/linker.ld
	$(LD) -T kernel/arch/aarch64/linker.ld -nostdlib -o $@ $(call obj,$(KERNEL_SRCS))

$(LOADER_ELF): $(call obj,$(LOADER_SRCS)) loader/linker.ld
	$(LD) -T loader/linker.ld -nostdlib -o $@ $(call obj,$(LOADER_SRCS))

$(LOADER_BIN): $(LOADER_ELF)
	$(OBJCOPY) -O binary $< $@

$(BUILD)/obj/%.c.o: %.c $(HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/obj/%.S.o: %.S
	@mkdir -p $(dir $@)
	$(CC) $(ASFLAGS) -c $< -o $@

# The Mac disk tool, built with the same filesystem code as GS/OS 64.
MKVOL_SRCS := tools/mkvol.c common/gsfs.c common/filetypes.c common/gsdb.c common/gsnames.c \
              common/format.c
$(MKVOL): $(MKVOL_SRCS) common/include/gsfs.h common/include/gsfs_format.h \
          common/include/filetypes.h common/include/gsdb.h common/include/gsnames.h
	@mkdir -p $(dir $@)
	$(HOSTCC) -O2 -Wall -Itools/host -Icommon/include $(MKVOL_SRCS) -o $@

# The disk image. Made once; after that only the system files on it are
# updated, so files saved by GS/OS 64 are kept between builds.
$(DISK): $(KERNEL) $(MKVOL) $(USER_BINS) disk/readme.txt disk/file-types.txt
	@if [ ! -f $@ ]; then \
	  echo "Making a new disk image: $@"; \
	  $(MKVOL) new $@ 64 "Hard Disk" && \
	  for d in System Apps Users; do $(MKVOL) folder $@ $$d; done && \
	  $(MKVOL) add $@ disk/readme.txt "Read Me" TXT; \
	fi
	@$(MKVOL) folder $@ System/Startup
	@$(MKVOL) folder $@ System/Commands
	@$(MKVOL) add $@ disk/file-types.txt "System/File Types" TXT
	$(MKVOL) add $@ $(KERNEL) System/kernel SYS
	@$(MKVOL) add $@ $(BUILD)/programs/init System/init SYS
	@$(MKVOL) add $@ $(BUILD)/programs/login System/login SYS
	@$(MKVOL) add $@ $(BUILD)/programs/shell System/shell SYS
	@$(MKVOL) add $@ $(BUILD)/programs/taskmenu System/taskmenu SYS
	@$(MKVOL) add $@ $(BUILD)/programs/tidy System/Startup/tidy SYS
	@# System/names was renamed nameupdate in names step 8 (the names
	@# command has that name now); take the old one off older disks.
	@$(MKVOL) delete $@ System/names 2>/dev/null || true
	@$(MKVOL) add $@ $(BUILD)/programs/nameupdate System/nameupdate SYS
	@$(MKVOL) access $@ System/nameupdate "-RUDX -R--X -R--X" run-as-owner
	@# Each command is a package. Its aliases and description lines are
	@# in the comment at the top of its .c file; the binary is locked.
	@for c in $(COMMAND_PROGS); do \
	  src=userland/commands/$$c.c; \
	  a="$$(sed -n 's/^ \*   aliases = //p' $$src | head -1)"; \
	  d="$$(sed -n 's/^ \*   description = //p' $$src | head -1)"; \
	  [ -n "$$d" ] || echo "Warning: $$src has no \"description =\" line"; \
	  $(MKVOL) app $@ System/Commands/$$c $(BUILD)/programs/$$c $$c "$$a" "$$d" && \
	  $(MKVOL) lock $@ System/Commands/$$c/$$c || exit 1; \
	done
	@$(MKVOL) delete $@ System/Commands/defrag 2>/dev/null || true
	@$(MKVOL) app $@ Apps/Defrag $(BUILD)/programs/defrag defrag defrag
	@$(MKVOL) app $@ "Apps/GS Edit" $(BUILD)/programs/gsedit gsedit gsedit
	@$(MKVOL) app $@ "Apps/System Settings" $(BUILD)/programs/settings settings settings
	@$(MKVOL) access $@ System/Commands/password/password "-RUDX -R--X -R--X" run-as-owner
	@$(MKVOL) access $@ Users "CRUD- -R--- -R---"
	@$(MKVOL) names $@
	@echo "Disk updated: kernel, system programs, File Types, $(words $(COMMAND_PROGS)) commands (packages, locked), the Defrag, GS Edit and System Settings apps, and System/Names"
	@touch $@

# The emulated CPU is a Cortex-A76 (ARMv8.2), which has PAN. The code itself
# is still built for the Cortex-A72 (ARMv8.0) and checks for PAN at start-up.
# file.locking=on: QEMU locks the disk image while GS/OS runs, so mkvol
# (and so make) won't change it underneath a running system. On a Mac,
# QEMU says it's using "POSIX file locks" because of this: that's fine.
QEMU_FLAGS := -M virt -cpu cortex-a76 -m 512M -nographic -echr 0x1d \
              -global virtio-mmio.force-legacy=false \
              -drive file=$(DISK),format=raw,if=none,id=hd0,file.locking=on \
              -device virtio-blk-device,drive=hd0

run: $(LOADER_BIN) $(DISK)
	$(QEMU) $(QEMU_FLAGS) -bios $(LOADER_BIN)

run-kernel: $(KERNEL) $(DISK)
	$(QEMU) $(QEMU_FLAGS) -kernel $(KERNEL)

new-disk:
	rm -f $(DISK)
	$(MAKE) $(DISK)

clean:
	rm -rf $(BUILD)

.PHONY: all run run-kernel new-disk clean

# Keep object files made on the way to a program (make would otherwise
# delete them). Only these: a bare ".SECONDARY:" marked every file as
# in-between, so after "make clean" make could decide the old disk image
# was up to date and never rebuild the kernel and programs.
.PRECIOUS: $(BUILD)/user/%.c.o $(BUILD)/user/%.S.o $(BUILD)/obj/%.c.o $(BUILD)/obj/%.S.o
