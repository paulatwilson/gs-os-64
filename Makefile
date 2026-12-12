# GS/OS 64 build
#   make            build everything
#   make run        boot GS/OS 64 in QEMU, via our own boot loader: a window
#                   shows the screen, the text login stays in Terminal
#   make run-text   the same with no screen at all (quick CLI, test scripts)
#   make run ACCEL=tcg   emulate the CPU (on a Mac, make run uses the M1 itself: hvf)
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
  SYMBOLIZER := $(LLVM)/llvm-symbolizer
else
  CC      := clang
  OBJCOPY := llvm-objcopy
  AR      := llvm-ar
  LD      := ld.lld
  SYMBOLIZER := llvm-symbolizer
endif
HOSTCC := cc
QEMU   := qemu-system-aarch64

INCLUDES := -Ikernel/include -Icommon/include -Ikernel/hal/$(BOARD)
CFLAGS := --target=aarch64-none-elf -mcpu=cortex-a72 \
          -ffreestanding -fno-builtin -nostdlib -fno-stack-protector \
          -mgeneral-regs-only -mstrict-align -fno-omit-frame-pointer \
          -O2 -g -Wall -Wextra -std=gnu11 $(INCLUDES) $(EXTRA_CFLAGS)
ASFLAGS := --target=aarch64-none-elf -mcpu=cortex-a72 -g $(INCLUDES)

# Ratbags' sounds, built from sounds/ratbags/ (see "Our sounds", below).
RATBAGS_SOUNDS := $(patsubst sounds/ratbags/%.py,$(BUILD)/sounds/ratbags/%.wav,$(wildcard sounds/ratbags/*.py))
# Little Foxcroft's sounds, from sounds/foxcroft/ the same way.
FOXCROFT_SOUNDS := $(patsubst sounds/foxcroft/%.py,$(BUILD)/sounds/foxcroft/%.wav,$(wildcard sounds/foxcroft/*.py))
# Bastard Cat's sounds, from sounds/bastardcat/ the same way.
BASTARDCAT_SOUNDS := $(patsubst sounds/bastardcat/%.py,$(BUILD)/sounds/bastardcat/%.wav,$(wildcard sounds/bastardcat/*.py))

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
# Programs may use decimals (floating point): the kernel saves each
# program's decimal registers when it switches (kernel/arch/aarch64/fp.S).
# The kernel itself still uses whole numbers only (-mgeneral-regs-only).
USER_CFLAGS := --target=aarch64-none-elf -mcpu=cortex-a72 \
               -ffreestanding -fno-builtin -nostdlib -fno-stack-protector -fno-pic \
               -fno-math-errno -ffunction-sections -fdata-sections \
               -O2 -g -Wall -Wextra -std=gnu11 $(USER_INCLUDES) $(EXTRA_CFLAGS)
# Every program is linked the same way. Each function and piece of data has
# its own section, and --gc-sections keeps only those the program reaches
# from _start, so a program carries only the parts of the libraries it uses.
USER_LDFLAGS := -T userland/user.ld -nostdlib -S -z max-page-size=4096 --gc-sections
LIBGS_SRCS := userland/lib/crt0.S userland/lib/setjmp.S $(wildcard userland/lib/*.c) common/format.c common/date.c common/sha256.c \
              common/filetypes.c common/gsdb.c common/gsnames.c userland/third_party/dtoa/dtoa.c \
              $(wildcard userland/third_party/musl-math/src/math/*.c) \
              $(wildcard userland/third_party/musl-text/src/*/*.c) userland/muslport/musl_glue.c
LIBGS_OBJS := $(patsubst %,$(BUILD)/user/%.o,$(LIBGS_SRCS))
# libgs is a library like the others: crt0 (where a program starts) goes in
# every program, and each of the rest only when something uses it.
CRT0_OBJ := $(BUILD)/user/userland/lib/crt0.S.o
LIBGS    := $(BUILD)/libgs.a
USER_HEADERS := $(wildcard userland/include/*.h common/include/*.h userland/toolbox/*.h userland/ink/*.h)

# David Gay's dtoa.c, borrowed unchanged (userland/third_party/dtoa): an
# exact strtod, and the digits for printf's %e %f %g. Its settings: IEEE
# decimals, lowest byte first, and int for its 32-bit Long. libgs builds
# the shared formatter with FORMAT_DECIMALS; the kernel never does.
DTOA_FLAGS := -DIEEE_8087 -DLong=int
$(BUILD)/user/userland/third_party/dtoa/dtoa.c.o: USER_CFLAGS += $(DTOA_FLAGS) -Wno-sign-compare
$(BUILD)/user/common/format.c.o: USER_CFLAGS += -DFORMAT_DECIMALS

# musl's maths, borrowed unchanged (userland/third_party/musl-math): sin,
# cos, tan, atan, atan2, acos, log, exp, pow and scalbn, within a unit in
# the last place. Each file sees features.h first, as in musl's own build;
# it and endian.h are ours, in userland/mathport.
MUSL_MATH := userland/third_party/musl-math
$(patsubst %,$(BUILD)/user/%.o,$(wildcard $(MUSL_MATH)/src/math/*.c)): USER_CFLAGS += \
  -include features.h -Iuserland/mathport -I$(MUSL_MATH)/src/internal -I$(MUSL_MATH)/arch/aarch64 \
  -Wno-unused-but-set-variable
$(patsubst %,$(BUILD)/user/%.o,$(wildcard $(MUSL_MATH)/src/math/*.c)): $(wildcard $(MUSL_MATH)/src/*/*.h userland/mathport/*.h)

# musl's iconv, regex and wide characters, borrowed unchanged
# (userland/third_party/musl-text), for NetSurf. Their glue is in
# userland/muslport.
MUSL_TEXT_OBJS := $(patsubst %,$(BUILD)/user/%.o,$(wildcard userland/third_party/musl-text/src/*/*.c) userland/muslport/musl_glue.c)
$(MUSL_TEXT_OBJS): USER_CFLAGS += -include features.h -Iuserland/muslport -Wno-unused-parameter -Wno-sign-compare \
  -Wno-implicit-fallthrough -Wno-parentheses -Wno-missing-field-initializers -Wno-missing-braces -Wno-string-plus-int
$(MUSL_TEXT_OBJS): $(wildcard userland/muslport/*.h userland/third_party/musl-text/src/*/*.h)

# zlib, borrowed unchanged (userland/third_party/zlib): gzip for curl and
# NetSurf, and PNG pictures.
ZLIB_DIR  := userland/third_party/zlib
ZLIB_OBJS := $(patsubst %,$(BUILD)/user/%.o,$(wildcard $(ZLIB_DIR)/*.c))
LIBZ      := $(BUILD)/libz.a
$(ZLIB_OBJS): USER_CFLAGS += -DZ_HAVE_UNISTD_H -Wno-unused-parameter -Wno-implicit-fallthrough -Wno-sign-compare
$(LIBZ): $(ZLIB_OBJS)
	@rm -f $@ 2>/dev/null || true
	$(AR) rcs $@ $^

# The Toolbox (windows, menus, controls, dialogs) is a library: a program
# gets only the parts it uses, so programs without windows stay small.
LIBTB_SRCS := $(wildcard userland/toolbox/*.c)
LIBTB_OBJS := $(patsubst %,$(BUILD)/user/%.o,$(LIBTB_SRCS))
LIBTB      := $(BUILD)/libtb.a
# Ink, the drawing library: the same, linked only where used.
LIBINK_SRCS := $(wildcard userland/ink/*.c)
LIBINK_OBJS := $(patsubst %,$(BUILD)/user/%.o,$(LIBINK_SRCS))
LIBINK      := $(BUILD)/libink.a
# Foundry, the GPU drawing library (docs/gpu-spec.md): the same.
LIBFOUNDRY_SRCS := $(wildcard userland/foundry/*.c)
LIBFOUNDRY_OBJS := $(patsubst %,$(BUILD)/user/%.o,$(LIBFOUNDRY_SRCS))
LIBFOUNDRY      := $(BUILD)/libfoundry.a
USER_LIBS  := $(CRT0_OBJ) $(LIBTB) $(LIBINK) $(LIBFOUNDRY) $(LIBGS)

# The HTTPS client only links into programs that use it.
TLS_DIR := userland/third_party/mbedtls
TLS_OBJS := $(patsubst %,$(BUILD)/user/%.o,$(wildcard $(TLS_DIR)/library/*.c userland/web/*.c))
LIBWEB := $(BUILD)/libweb.a
$(TLS_OBJS): USER_CFLAGS += -I$(TLS_DIR)/include -Iuserland/web -DMBEDTLS_CONFIG_FILE='"tls_config.h"'
$(TLS_OBJS): userland/web/tls_config.h $(wildcard userland/web/*.h)
HUB := userland/third_party/libhubbub
PU := userland/third_party/libparserutils
HTML_SRCS := $(wildcard $(HUB)/src/*.c $(HUB)/src/*/*.c $(PU)/src/*/*.c $(PU)/src/*/*/*.c)
HTML_OBJS := $(patsubst %,$(BUILD)/user/%.o,$(HTML_SRCS))
$(HTML_OBJS) $(BUILD)/user/userland/web/page.c.o: USER_CFLAGS += -I$(HUB)/include -I$(PU)/include -Iuserland/web -DWITHOUT_ICONV_FILTER
$(BUILD)/user/$(HUB)/src/treebuilder/element-type.c.o: USER_CFLAGS += -Wno-unused-function
$(filter $(BUILD)/user/$(HUB)/%,$(HTML_OBJS)): USER_CFLAGS += -DNDEBUG
$(filter $(BUILD)/user/$(HUB)/%,$(HTML_OBJS)) $(BUILD)/user/userland/web/page.c.o: USER_CFLAGS += -I$(HUB)/src
$(filter $(BUILD)/user/$(PU)/%,$(HTML_OBJS)): USER_CFLAGS += -I$(PU)/src
$(LIBWEB): $(TLS_OBJS) $(HTML_OBJS) $(BUILD)/user/userland/web/roots.S.o
	$(AR) rcs $@ $^

# NetSurf's page libraries for Beagle (userland/third_party, NOTICES.md):
# libwapcaplet (interned strings), libcss (CSS) and libdom (the page's
# tree, filled by libhubbub). Linked only into Beagle.
NSW := userland/third_party/libwapcaplet
NSC := userland/third_party/libcss
NSD := userland/third_party/libdom
NS_SRCS := $(wildcard $(NSW)/src/*.c) \
           $(filter-out %/css_property_parser_gen.c,$(wildcard $(NSC)/src/*.c $(NSC)/src/*/*.c $(NSC)/src/*/*/*.c)) \
           $(wildcard $(NSD)/src/*/*.c) $(NSD)/bindings/hubbub/parser.c
NS_OBJS := $(patsubst %,$(BUILD)/user/%.o,$(NS_SRCS))
LIBNS := $(BUILD)/libns.a
NS_INCLUDES := -Iuserland/web -I$(NSW)/include -I$(NSC)/include -I$(NSD)/include -I$(HUB)/include -I$(PU)/include
$(NS_OBJS): USER_CFLAGS += $(NS_INCLUDES) -DNDEBUG -Wno-unused-parameter -Wno-sign-compare -Wno-missing-field-initializers
$(filter $(BUILD)/user/$(NSC)/%,$(NS_OBJS)): USER_CFLAGS += -I$(NSC)/src -D_ALIGNED=
$(filter $(BUILD)/user/$(NSD)/%,$(NS_OBJS)): USER_CFLAGS += -I$(NSD)/src -I$(NSD)/include/dom -I$(NSD)
$(LIBNS): $(NS_OBJS)
	$(AR) rcs $@ $^

# NetSurf 3.11 itself, Beagle's engine (userland/third_party/netsurf, GPL 2),
# without a frontend: Beagle's is userland/beagle. With it, NetSurf's
# smaller libraries: libnsutils, utf8proc, libnsgif and libnsbmp. GS/OS's
# own pieces for it (testament.h) are in userland/nsport.
NSF := userland/third_party/netsurf
# How much NetSurf can log (with Beagle's -v): WARNING, or INFO or DEBUG to look into a problem.
BEAGLE_LOG ?= WARNING
NSF_SRCS := $(addprefix $(NSF)/content/,content.c content_factory.c fetch.c hlcache.c llcache.c mimesniff.c \
              textsearch.c urldb.c no_backing_store.c) \
            $(addprefix $(NSF)/content/fetchers/,data.c resource.c curl.c) \
            $(wildcard $(NSF)/content/fetchers/about/*.c $(NSF)/content/fetchers/file/*.c) \
            $(addprefix $(NSF)/content/handlers/css/,css.c dump.c internal.c hints.c select.c) \
            $(filter-out %/box_textarea_unused.c,$(wildcard $(NSF)/content/handlers/html/*.c)) \
            $(addprefix $(NSF)/content/handlers/image/,image.c image_cache.c bmp.c gif.c ico.c) \
            $(NSF)/content/handlers/text/textplain.c \
            $(NSF)/content/handlers/javascript/none/none.c $(NSF)/content/handlers/javascript/fetcher.c \
            $(addprefix $(NSF)/desktop/,cookie_manager.c knockout.c hotlist.c mouse.c plot_style.c print.c \
              search.c searchweb.c scrollbar.c textarea.c version.c system_colour.c local_history.c \
              global_history.c treeview.c page-info.c bitmap.c browser.c browser_window.c \
              browser_history.c download.c frames.c netsurf.c cw_helper.c save_complete.c save_text.c \
              selection.c textinput.c gui_factory.c save_pdf.c) \
            $(addprefix $(NSF)/utils/,bloom.c corestrings.c file.c filename.c filepath.c hashmap.c \
              hashtable.c idna.c libdom.c log.c messages.c nscolour.c nsoption.c punycode.c ssl_certs.c \
              talloc.c time.c url.c useragent.c utf8.c utils.c) \
            $(wildcard $(NSF)/utils/http/*.c $(NSF)/utils/nsurl/*.c) \
            $(filter-out %/unistd.c,$(wildcard userland/third_party/libnsutils/src/*.c)) \
            userland/third_party/libutf8proc/src/utf8proc.c \
            userland/third_party/libnsgif/src/gif.c userland/third_party/libnsgif/src/lzw.c \
            userland/third_party/libnsbmp/src/libnsbmp.c
NSF_OBJS := $(patsubst %,$(BUILD)/user/%.o,$(NSF_SRCS))
LIBNETSURF := $(BUILD)/libnetsurf.a
NSF_INCLUDES := -Iuserland/nsport -I$(NSF) -I$(NSF)/include -I$(NSF)/content/handlers -I$(NSF)/frontends \
                -Iuserland/third_party/libnsutils/include -Iuserland/third_party/libutf8proc/include -Iuserland/third_party/libutf8proc/include/libutf8proc \
                -Iuserland/third_party/libnsgif/include -Iuserland/third_party/libnsbmp/include \
                -Iuserland/third_party/curl/include -I$(ZLIB_DIR)
$(NSF_OBJS): USER_CFLAGS += $(NS_INCLUDES) $(NSF_INCLUDES) -DNDEBUG -DCURL_STATICLIB -fwrapv \
                 -DWITH_CURL -DWITH_UTF8PROC -DWITH_BMP -DWITH_GIF -DUTF8PROC_STATIC -D_POSIX_C_SOURCE=200809L \
                 -DNETSURF_UA_FORMAT_STRING='"Mozilla/5.0 (%s) NetSurf/%d.%d Beagle"' \
                 -DNETSURF_HOMEPAGE='"about:welcome"' -DNETSURF_LOG_LEVEL=$(BEAGLE_LOG) \
                 -DNETSURF_BUILTIN_LOG_FILTER='"(level:WARNING || cat:jserrors)"' \
                 -DNETSURF_BUILTIN_VERBOSE_FILTER='"(level:VERBOSE || cat:jserrors)"' \
                 -Wno-unused-parameter -Wno-sign-compare -Wno-missing-field-initializers \
                 -Wno-unused-but-set-variable -Wno-unused-variable
$(NSF_OBJS): $(wildcard userland/nsport/*.h)
$(LIBNETSURF): $(NSF_OBJS)
	@rm -f $@ 2>/dev/null || true
	$(AR) rcs $@ $^

# Beagle (Apps/Beagle): userland/apps/browser.c and its NetSurf frontend
# in userland/beagle, on libnetsurf, libns, curl, zlib and libweb (Mbed
# TLS and the trusted roots).
BEAGLE_OBJS := $(patsubst %,$(BUILD)/user/%.o,$(wildcard userland/beagle/*.c))
$(BEAGLE_OBJS) $(BUILD)/user/userland/apps/browser.c.o: USER_CFLAGS += $(NS_INCLUDES) $(NSF_INCLUDES) \
                 -Wno-unused-parameter -Wno-missing-field-initializers
$(BEAGLE_OBJS) $(BUILD)/user/userland/apps/browser.c.o: userland/beagle/beagle.h
$(BUILD)/programs/browser: $(BEAGLE_OBJS) $(LIBNETSURF) $(LIBNS) $(BUILD)/libcurl.a $(BUILD)/libz.a $(LIBWEB)

# curl, Beagle's fetcher (userland/third_party/curl, unchanged), on Mbed
# TLS. Its settings are in userland/curlport/curl_config.h.
CURL_DIR  := userland/third_party/curl
CURL_SRCS := $(wildcard $(CURL_DIR)/lib/*.c $(CURL_DIR)/lib/*/*.c)
CURL_OBJS := $(patsubst %,$(BUILD)/user/%.o,$(CURL_SRCS))
LIBCURL   := $(BUILD)/libcurl.a
$(CURL_OBJS): USER_CFLAGS += -Iuserland/curlport -I$(CURL_DIR)/include -I$(CURL_DIR)/lib -I$(ZLIB_DIR) \
                 -I$(TLS_DIR)/include -Iuserland/web -DMBEDTLS_CONFIG_FILE='"tls_config.h"' \
                 -DHAVE_CONFIG_H -DBUILDING_LIBCURL -DCURL_STATICLIB -DNDEBUG \
                 -Wno-unused-parameter -Wno-sign-compare
$(CURL_OBJS): userland/curlport/curl_config.h userland/web/tls_config.h
$(LIBCURL): $(CURL_OBJS)
	@rm -f $@ 2>/dev/null || true
	$(AR) rcs $@ $^

# lwIP, the TCP/IP we borrow (userland/third_party/lwip, unchanged), for
# netserver only. Its settings are netserver's (lwipopts.h, arch/cc.h).
LWIP_DIR     := userland/third_party/lwip/src
LWIP_SRCS    := $(wildcard $(LWIP_DIR)/core/*.c $(LWIP_DIR)/core/ipv4/*.c $(LWIP_DIR)/core/ipv6/*.c) \
                $(LWIP_DIR)/netif/ethernet.c
LWIP_OBJS    := $(patsubst %,$(BUILD)/user/%.o,$(LWIP_SRCS))
LWIP_INCLUDES := -Iuserland/system/netserver -I$(LWIP_DIR)/include
LIBLWIP      := $(BUILD)/liblwip.a
LWIP_HEADERS := $(wildcard userland/system/netserver/*.h userland/system/netserver/arch/*.h)
$(LWIP_OBJS): USER_CFLAGS += $(LWIP_INCLUDES) -Wno-unused-parameter -Wno-sign-compare \
                 -Wno-tautological-constant-out-of-range-compare -Wno-unused-but-set-global
$(LWIP_OBJS): $(LWIP_HEADERS)
$(BUILD)/user/userland/system/netserver.c.o $(patsubst %,$(BUILD)/user/%.o,$(wildcard userland/system/netserver/*.c)): \
  USER_CFLAGS += $(LWIP_INCLUDES)
$(LIBLWIP): $(LWIP_OBJS)
	@rm -f $@ 2>/dev/null || true
	$(AR) rcs $@ $^
$(BUILD)/programs/netserver: $(LIBLWIP)

# libsmb2, the SMB client we borrow (userland/third_party/libsmb2,
# unchanged, LGPL 2.1: kept as its own library). Its settings are in
# userland/smb2port/config.h. Programs that open network shares (smb,
# Scout) link it.
SMB2_DIR      := userland/third_party/libsmb2
SMB2_SRCS     := $(wildcard $(SMB2_DIR)/lib/*.c)
SMB2_OBJS     := $(patsubst %,$(BUILD)/user/%.o,$(SMB2_SRCS))
SMB2_INCLUDES := -I$(SMB2_DIR)/include
LIBSMB2       := $(BUILD)/liblibsmb2.a
SMB2_PROGS    := smb scout
$(SMB2_OBJS): USER_CFLAGS += -Iuserland/smb2port $(SMB2_INCLUDES) -I$(SMB2_DIR)/include/smb2 -DHAVE_CONFIG_H \
                 -Wno-unused-parameter -Wno-sign-compare
$(SMB2_OBJS): userland/smb2port/config.h $(wildcard $(SMB2_DIR)/lib/*.h $(SMB2_DIR)/include/*.h $(SMB2_DIR)/include/smb2/*.h)
$(LIBSMB2): $(SMB2_OBJS)
	@rm -f $@ 2>/dev/null || true
	$(AR) rcs $@ $^
# GS/OS's glue over it (gs_smb.h): sign in, list shares, copy files.
GSSMB_OBJS    := $(patsubst %,$(BUILD)/user/%.o,$(wildcard userland/smb2port/*.c))
LIBGSSMB      := $(BUILD)/libgssmb.a
$(GSSMB_OBJS) $(patsubst %,$(BUILD)/user/userland/commands/%.c.o,$(SMB2_PROGS)) \
$(patsubst %,$(BUILD)/user/userland/apps/%.c.o,$(SMB2_PROGS)): USER_CFLAGS += -Iuserland/smb2port $(SMB2_INCLUDES)
$(GSSMB_OBJS) $(patsubst %,$(BUILD)/user/userland/commands/%.c.o,$(SMB2_PROGS)) \
$(patsubst %,$(BUILD)/user/userland/apps/%.c.o,$(SMB2_PROGS)): userland/smb2port/gs_smb.h
# Finding servers by Bonjour (gs_find.c) uses mdns.h, borrowed unchanged.
$(GSSMB_OBJS): USER_CFLAGS += -Iuserland/third_party/mdns
$(GSSMB_OBJS): userland/smb2port/gs_find.h userland/third_party/mdns/mdns.h
$(LIBGSSMB): $(GSSMB_OBJS)
	@rm -f $@ 2>/dev/null || true
	$(AR) rcs $@ $^
$(patsubst %,$(BUILD)/programs/%,$(SMB2_PROGS)): $(LIBGSSMB) $(LIBSMB2)

# Tinker's compiler (tinker/: a64.c, elf.c, link.c, and lex.c, parse.c and
# tree.c for reading Tinker, check.c for its types, gen.c for making code;
# docs/tinker-spec.md),
# built for GS/OS as a
# library for the tinker command. The same files build on the Mac for
# make test-tinker.
TINKER_CORE_OBJS := $(patsubst %,$(BUILD)/user/%.o,tinker/a64.c tinker/elf.c tinker/link.c tinker/lex.c tinker/parse.c tinker/tree.c tinker/check.c tinker/project.c tinker/gen.c)
LIBTINKERCORE    := $(BUILD)/libtinkercore.a
$(TINKER_CORE_OBJS): $(wildcard tinker/*.h)
$(LIBTINKERCORE): $(TINKER_CORE_OBJS)
	@rm -f $@ 2>/dev/null || true
	$(AR) rcs $@ $^
$(BUILD)/user/userland/commands/tinker.c.o: USER_CFLAGS += -Itinker
$(BUILD)/user/userland/commands/tinker.c.o: $(wildcard tinker/*.h)
$(BUILD)/user/userland/commands/brain.c.o: tools/brain/brain_runtime.c tools/brain/brain_runtime.h tools/brain/llama2c/run.c
$(BUILD)/programs/tinker: $(LIBTINKERCORE)
# The libraries tinker links programs with, in its own package
# (System/Commands/tinker/Libraries, Paul's choice, 8 Dec 2026), each
# without its debug information. The list is tinker/libraries.h: crt0 (an
# OBJ), then LIBs: libtinker (Tinker's runtime, tinker/runtime/), the
# Toolbox with Ink and Foundry, which it draws with, and libgs.
TINKER_LIBS := $(BUILD)/tinker-libs
TINKER_RUNTIME_OBJS := $(patsubst %,$(BUILD)/user/%.o,$(wildcard tinker/runtime/*.c))
$(TINKER_RUNTIME_OBJS): tinker/runtime/runtime.h
$(BUILD)/user/tinker/runtime/toolbox.c.o: USER_CFLAGS += -Iuserland/toolbox
TINKER_ARCHIVES := libtinker libtb libink libfoundry libgs
TINKER_PACKAGE_LIBS := $(TINKER_LIBS)/crt0 $(addprefix $(TINKER_LIBS)/,$(TINKER_ARCHIVES))
$(TINKER_LIBS)/crt0: $(CRT0_OBJ)
	@mkdir -p $(dir $@)
	$(OBJCOPY) --strip-debug $< $@
$(TINKER_LIBS)/libtinker:  $(TINKER_RUNTIME_OBJS)
$(TINKER_LIBS)/libtb:      $(LIBTB_OBJS)
$(TINKER_LIBS)/libink:     $(LIBINK_OBJS)
$(TINKER_LIBS)/libfoundry: $(LIBFOUNDRY_OBJS)
$(TINKER_LIBS)/libgs:      $(filter-out $(CRT0_OBJ),$(LIBGS_OBJS))
$(addprefix $(TINKER_LIBS)/,$(TINKER_ARCHIVES)):
	@rm -rf $@ $@-parts && mkdir -p $@-parts
	@for o in $^; do $(OBJCOPY) --strip-debug $$o $@-parts/$$(echo $$o | sed 's#$(BUILD)/user/##; s#/#_#g'); done
	$(AR) rcs $@ $@-parts/*

SYSTEM_PROGS  := init musicshop bootscreen login loginwindow shell taskmenu history gsterm tidy nameupdate windowserver scrapserver logkeeper netserver bridge endsession about stopnote
# The version (System/about): "major.minor" and the stage from VERSION, set
# by hand when something big lands, then the build, the number of commits.
# gs_version.h is written only when the version changes, so nothing else
# rebuilds.
GS_VERSION := $(word 1,$(shell cat VERSION)).$(shell git rev-list --count HEAD 2>/dev/null || echo 0) $(word 2,$(shell cat VERSION))
$(BUILD)/include/gs_version.h: FORCE
	@mkdir -p $(dir $@)
	@echo '#define GS_VERSION "$(GS_VERSION)"' > $@.new
	@cmp -s $@.new $@ && rm -f $@.new || mv $@.new $@
$(BUILD)/user/userland/system/about.c.o: $(BUILD)/include/gs_version.h
# GS BASIC's jsbasic licence: its notice from NOTICES.md, then the Apache
# 2.0 text (the first part of Mbed TLS's LICENSE).
$(BUILD)/licences/jsbasic.txt: NOTICES.md userland/third_party/mbedtls/LICENSE
	@mkdir -p $(dir $@)
	@{ sed -n '/^## jsbasic/,/^## /p' NOTICES.md | sed '$$d'; \
	   printf '%s\n\n' '======================================================================'; \
	   sed -n '/Apache License/,/END OF TERMS AND CONDITIONS/p' userland/third_party/mbedtls/LICENSE; } > $@

# System/Licences.txt (About's Licences...): the notices of the code from
# elsewhere, GS/OS 64's own licence, and the full Apache, LGPL, GPL 2
# (NetSurf's, so Beagle's) and utf8proc texts.
$(BUILD)/Licences.txt: NOTICES.md LICENSE.md userland/third_party/mbedtls/LICENSE userland/third_party/libsmb2/LICENCE-LGPL-2.1.txt \
                      userland/third_party/netsurf/COPYING userland/third_party/libutf8proc/LICENSE.md
	@mkdir -p $(dir $@)
	@{ cat NOTICES.md; printf '\n%s\n\n' '======================================================================'; \
	   cat LICENSE.md; printf '\n%s\n\n' '======================================================================'; \
	   printf '%s\n\n' 'Mbed TLS licence (Apache 2.0 is also the licence of jsbasic):'; \
	   cat userland/third_party/mbedtls/LICENSE; printf '\n%s\n\n' '======================================================================'; \
	   printf '%s\n\n' 'libsmb2 licence:'; cat userland/third_party/libsmb2/LICENCE-LGPL-2.1.txt; \
	   printf '\n%s\n\n' '======================================================================'; \
	   printf '%s\n\n' 'NetSurf licence (and so Beagle'"'"'s: GNU GPL version 2):'; cat userland/third_party/netsurf/COPYING; \
	   printf '\n%s\n\n' '======================================================================'; \
	   printf '%s\n\n' 'utf8proc licence:'; cat userland/third_party/libutf8proc/LICENSE.md; } > $@
$(BUILD)/user/userland/system/about.c.o: USER_CFLAGS += -I$(BUILD)/include
.PHONY: FORCE
FORCE:

COMMAND_PROGS := $(basename $(notdir $(wildcard userland/commands/*.c)))
APP_PROGS     := $(basename $(notdir $(wildcard userland/apps/*.c)))
# Screen savers: each is saver.c (shared) and a file of its own, whose
# comment has a "name = " line: its name in System/Screen Savers.
SAVER_PROGS   := $(filter-out saver,$(basename $(notdir $(wildcard userland/savers/*.c))))
# Apps written in Tinker, each a Tinker project in userland/apps/NAME
# (project.info, source/main.tnkr and its Tinkle files: workshop-spec,
# "The project folder"), built on the Mac by tkbuild, Tinker's own
# compiler, with the libraries tinker links programs with in GS/OS.
# Tinker Workshop is the first. -same: the version is Paul's to move on.
# -info writes the app's package.info from its project.info, as tinker
# does; the disk step copies its version, description and copyright.
TINKER_APP_PROGS := workshop
WORKSHOP := userland/apps/workshop
# Commands written in Tinker, each a Tinker project in userland/commands/NAME
# (a folder, so the *.c wildcard above passes it by), built the same way.
# tk is Tinker's compiler written in Tinker (tinker-spec, "Tinker in Tinker").
TINKER_COMMAND_PROGS := tk
TK := userland/commands/tk
USER_BINS := $(patsubst %,$(BUILD)/programs/%,$(SYSTEM_PROGS) $(COMMAND_PROGS) $(APP_PROGS) $(SAVER_PROGS) $(TINKER_APP_PROGS) $(TINKER_COMMAND_PROGS))
TKBUILD := $(BUILD)/tools/tkbuild
$(TKBUILD): tinker/tests/tkbuild.c $(wildcard tinker/*.c tinker/*.h)
	@mkdir -p $(dir $@)
	$(HOSTCC) -O1 -Icommon/include -Itinker tinker/tests/tkbuild.c tinker/lex.c tinker/parse.c tinker/tree.c \
	  tinker/check.c tinker/project.c tinker/gen.c tinker/a64.c tinker/link.c tinker/elf.c -o $@
$(BUILD)/programs/workshop: $(WORKSHOP)/project.info $(shell find $(WORKSHOP)/source -name '*.tnk[rl]') \
  $(wildcard tinker/lib/*.tnkl) $(TKBUILD) $(TINKER_PACKAGE_LIBS)
	@mkdir -p $(dir $@)
	$(TKBUILD) -same -builtin $(CURDIR)/tinker/lib/Tinker.tnkl -lib $(CURDIR)/tinker/lib -libs $(TINKER_LIBS) \
	  -info $@.info -o $@ -project $(CURDIR)/$(WORKSHOP)
$(BUILD)/programs/tk: $(TK)/project.info $(shell find $(TK)/source -name '*.tnk[rl]') \
  $(wildcard tinker/lib/*.tnkl) $(TKBUILD) $(TINKER_PACKAGE_LIBS)
	@mkdir -p $(dir $@)
	$(TKBUILD) -same -builtin $(CURDIR)/tinker/lib/Tinker.tnkl -lib $(CURDIR)/tinker/lib -libs $(TINKER_LIBS) \
	  -info $@.info -o $@ -project $(CURDIR)/$(TK)

$(BUILD)/user/%.c.o: %.c $(USER_HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(USER_CFLAGS) -c $< -o $@

$(LIBGS): $(filter-out $(CRT0_OBJ),$(LIBGS_OBJS))
	@rm -f $@ 2>/dev/null || true
	$(AR) rcs $@ $^

$(LIBTB): $(LIBTB_OBJS)
	@rm -f $@ 2>/dev/null || true
	$(AR) rcs $@ $^

$(LIBINK): $(LIBINK_OBJS)
	@rm -f $@ 2>/dev/null || true
	$(AR) rcs $@ $^

$(LIBFOUNDRY): $(LIBFOUNDRY_OBJS)
	@rm -f $@ 2>/dev/null || true
	$(AR) rcs $@ $^

$(BUILD)/user/%.S.o: %.S
	@mkdir -p $(dir $@)
	$(CC) --target=aarch64-none-elf -c $< -o $@

$(BUILD)/user/userland/web/roots.S.o: disk/web/roots.pem

# Each folder's rule is for its own programs only, so an object left from
# a renamed program (system/names.c.o, say) can't build the wrong one.
$(patsubst %,$(BUILD)/programs/%,$(SYSTEM_PROGS)): $(BUILD)/programs/%: $(BUILD)/user/userland/system/%.c.o $(USER_LIBS) userland/user.ld
	@mkdir -p $(dir $@)
	$(LD) $(USER_LDFLAGS) -o $@ $< \
	  $(filter $(BUILD)/user/userland/system/$(notdir $@)/%,$^) $(filter %/liblwip.a,$^) $(USER_LIBS)

# A system program in more than one file keeps its other parts in a folder
# of its own name (userland/system/loginwindow/setup.c), with any headers
# they share there too.
SYSTEM_PARTS = $(patsubst %,$(BUILD)/user/%.o,$(wildcard userland/system/$(1)/*.c))
$(foreach p,$(SYSTEM_PROGS),$(eval $(BUILD)/programs/$(p): $(call SYSTEM_PARTS,$(p))))
$(foreach p,$(SYSTEM_PROGS),$(eval $(call SYSTEM_PARTS,$(p)) $(BUILD)/user/userland/system/$(p).c.o: \
  $(wildcard userland/system/$(p)/*.h)))

$(patsubst %,$(BUILD)/programs/%,$(APP_PROGS)): $(BUILD)/programs/%: $(BUILD)/user/userland/apps/%.c.o $(USER_LIBS) userland/user.ld
	@mkdir -p $(dir $@)
	$(LD) $(USER_LDFLAGS) -o $@ $< $(filter $(BUILD)/user/userland/beagle/%,$^) \
	  $(filter %/libnetsurf.a %/libns.a %/libcurl.a %/libz.a %/libweb.a %/libgssmb.a %/liblibsmb2.a %/libtinkercore.a,$^) $(USER_LIBS)

SAVER_SHARED := $(BUILD)/user/userland/savers/saver.c.o
$(patsubst %,$(BUILD)/user/userland/savers/%.c.o,$(SAVER_PROGS) saver): userland/savers/saver.h
$(patsubst %,$(BUILD)/programs/%,$(SAVER_PROGS)): $(BUILD)/programs/%: $(BUILD)/user/userland/savers/%.c.o $(SAVER_SHARED) $(USER_LIBS) userland/user.ld
	@mkdir -p $(dir $@)
	$(LD) $(USER_LDFLAGS) -o $@ $< $(SAVER_SHARED) $(USER_LIBS)

$(patsubst %,$(BUILD)/programs/%,$(COMMAND_PROGS)): $(BUILD)/programs/%: $(BUILD)/user/userland/commands/%.c.o $(USER_LIBS) userland/user.ld
	@mkdir -p $(dir $@)
	$(LD) $(USER_LDFLAGS) -o $@ $< $(filter %/libweb.a %/libgssmb.a %/liblibsmb2.a %/libtinkercore.a,$^) $(USER_LIBS)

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
MKVOL_SRCS := tools/mkvol.c common/gsfs.c common/btree.c common/filetypes.c common/gsdb.c \
              common/gsnames.c common/format.c
$(MKVOL): $(MKVOL_SRCS) common/include/gsfs.h common/include/gsfs_format.h \
          common/include/filetypes.h common/include/gsdb.h common/include/gsnames.h \
          common/include/btree.h
	@mkdir -p $(dir $@)
	$(HOSTCC) -O2 -Wall -Itools/host -Icommon/include $(MKVOL_SRCS) -o $@

# The disk image. Made once; after that only the system files on it are
# updated, so files saved by GS/OS 64 are kept between builds.
# Ada.64 Mono is built by the same rule as Ada.64 (see "fonts" below);
# its name has a space, so make is only told about Ada.64.
# Files for everyone, in /Common (BASIC programs and the like).
COMMON_FILES := $(wildcard disk/common/*)
# Tinker Workshop's own source, for Common/Tinker/Workshop.
WORKSHOP_SOURCE_FILES := $(shell cd $(WORKSHOP) && find project.info source assets -type f ! -name .DS_Store)

# Keyboard layouts (JSON): each goes on the disk under its own "name".
KEYBOARDS := $(wildcard disk/keyboards/*.json)
# Time zones (timezone.h): disk/timezones/*.json in System/Time Zones, by name.
TIME_ZONES := $(wildcard disk/timezones/*.json)

# Icons (SVG): the standard ones listed in disk/icons/standard.txt go in
# System/Icons; each app gets its own as the hidden Icon in its package.
ICONS := $(wildcard disk/icons/*.svg) disk/icons/standard.txt

$(BUILD)/user/userland/apps/ratbags.c.o: $(wildcard userland/apps/ratbags/*.h) $(wildcard userland/apps/common/*.h)
$(BUILD)/user/userland/apps/foxcroft.c.o: $(wildcard userland/apps/foxcroft/*.h) $(wildcard userland/apps/common/*.h)
$(BUILD)/user/userland/apps/oceanus.c.o: $(wildcard userland/apps/oceanus/*.h) $(wildcard userland/apps/common/*.h)
$(BUILD)/user/userland/apps/rexrocket.c.o: $(wildcard userland/apps/rexrocket/*.h) $(wildcard userland/apps/common/*.h)
$(BUILD)/user/userland/apps/bastardcat.c.o: $(wildcard userland/apps/common/*.h)

# The disk is up to date when its stamp is: QEMU writes to the disk
# when it runs, so its own date says nothing about what is on it. No
# disk (a new one wanted): the stamp goes too, so it is made afresh.
DISK_STAMP := $(BUILD)/disk-stamp$(subst /,_,$(abspath $(DISK)))
$(shell [ -f '$(DISK)' ] || rm -f '$(DISK_STAMP)')
$(DISK): $(DISK_STAMP)

# VoxBox's word list, for the disk.
$(BUILD)/voxbox/Words: tools/voxbox/words.py userland/third_party/britfone/britfone.main.3.0.1.csv
	@mkdir -p $(dir $@)
	python3 tools/voxbox/words.py $@

# Tinker's project templates (tinker/templates), each file and folder
# below a template's top, named from tinker/templates. No spaces in them.
TINKER_TEMPLATE_DIRS := $(sort $(patsubst tinker/templates/%,%,$(shell find tinker/templates -mindepth 1 -type d)))
TINKER_TEMPLATE_FILES := $(patsubst tinker/templates/%,%,$(shell find tinker/templates -mindepth 2 -type f))

$(DISK_STAMP): disk/icons/app-circuitstack.svg $(addprefix $(WORKSHOP)/,$(WORKSHOP_SOURCE_FILES)) $(addprefix tinker/templates/,$(TINKER_TEMPLATE_FILES)) userland/beagle/res/Messages $(TINKER_PACKAGE_LIBS) $(wildcard tinker/lib/*.tnkl) $(TIME_ZONES) $(wildcard disk/foxcroft/rooms/*.txt) $(wildcard disk/foxcroft/pictures/*.svg) docs/designs/foxcroft-icon.svg $(FOXCROFT_SOUNDS) $(wildcard disk/backgrounds/*.svg) $(wildcard disk/ratbags/*.txt) $(wildcard disk/ratbags/sprites/*.svg) $(wildcard disk/rexrocket/*.txt) $(wildcard disk/rexrocket/sprites/*.svg) $(wildcard disk/rexrocket/pictures/*.svg) $(wildcard disk/rexrocket/music/*.mid) $(wildcard disk/*/music/*.mid) docs/designs/rexrocket-icon.svg docs/designs/ratbags-icon.svg docs/designs/oceanus-icon.svg $(KERNEL) $(MKVOL) $(USER_BINS) disk/readme.txt $(BUILD)/voxbox/Words disk/file-types.txt $(BUILD)/fonts/Ada.64.ttf $(BUILD)/Licences.txt $(BUILD)/licences/jsbasic.txt disk/about/scout.svg \
         $(BUILD)/sounds/Startup.wav $(RATBAGS_SOUNDS) $(BASTARDCAT_SOUNDS) $(wildcard disk/bastardcat/sprites/*.svg) $(BUILD)/pictures/ok $(KEYBOARDS) disk/themes/keycap-controls.svg $(COMMON_FILES) $(ICONS)
	@if [ ! -f $(DISK) ]; then \
	  echo "Making a new disk image: $(DISK)"; \
	  $(MKVOL) new $(DISK) 640 "Main Drive" && \
	  for d in System Apps Users; do $(MKVOL) folder $(DISK) $$d; done && \
	  $(MKVOL) add $(DISK) disk/readme.txt "Read Me" TXT; \
	fi
	@$(MKVOL) folder $(DISK) System/Startup
	@$(MKVOL) folder $(DISK) System/Commands
	@$(MKVOL) folder $(DISK) System/Fonts
	@$(MKVOL) add $(DISK) "$(BUILD)/fonts/Ada.64.ttf" "System/Fonts/Ada.64" TTF
	@$(MKVOL) add $(DISK) "$(BUILD)/fonts/Ada.64 Mono.ttf" "System/Fonts/Ada.64 Mono" TTF
	@$(MKVOL) add $(DISK) "$(BUILD)/fonts/Woz.40.ttf" "System/Fonts/Woz.40" TTF
	@$(MKVOL) folder $(DISK) System/Sounds
	@$(MKVOL) add $(DISK) $(BUILD)/sounds/Startup.wav System/Sounds/Startup WAV
	@# VoxBox's word list (docs/voxbox-spec.md): British pronunciations, made
	@# from Britfone by tools/voxbox/words.py.
	@$(MKVOL) folder $(DISK) System/VoxBox
	@$(MKVOL) add $(DISK) $(BUILD)/voxbox/Words System/VoxBox/Words TXT
	@# Each person's picture (the login screen): named as in each SVG's
	@# aria-label, so "Vacuum tube".
	@$(MKVOL) folder $(DISK) System/Pictures
	@$(MKVOL) folder $(DISK) System/Pictures/People
	@# About GS/OS 64: Scout, and the licences.
	@$(MKVOL) add $(DISK) disk/about/scout.svg System/Pictures/Scout.svg SVG
	@$(MKVOL) add $(DISK) $(BUILD)/Licences.txt System/Licences.txt TXT
	@for f in $(BUILD)/pictures/*.svg; do \
	  n="$$(sed -n 's/.*aria-label="\([^"]*\)".*/\1/p' "$$f" | head -1)"; \
	  [ -n "$$n" ] || { echo "$$f has no aria-label"; exit 1; }; \
	  $(MKVOL) add $(DISK) "$$f" "System/Pictures/People/$$n" SVG || exit 1; \
	done
	@# Desktop pictures, named as in each SVG's aria-label ("Rolling Hills"),
	@# drawn by tools/backgrounds.py; and the screen savers.
	@$(MKVOL) folder $(DISK) System/Pictures/Desktop
	@for f in disk/backgrounds/*.svg; do \
	  n="$$(sed -n 's/.*aria-label="\([^"]*\)".*/\1/p' "$$f" | head -1)"; \
	  [ -n "$$n" ] || { echo "$$f has no aria-label"; exit 1; }; \
	  $(MKVOL) add $(DISK) "$$f" "System/Pictures/Desktop/$$n" SVG || exit 1; \
	done
	@$(MKVOL) folder $(DISK) "System/Screen Savers"
	@$(MKVOL) delete $(DISK) "System/Screen Savers/Rat Race" 2>/dev/null || true
	@for c in $(SAVER_PROGS); do \
	  n="$$(sed -n 's/^ \*   name = //p' userland/savers/$$c.c | head -1)"; \
	  [ -n "$$n" ] || { echo "userland/savers/$$c.c has no \"name =\" line"; exit 1; }; \
	  $(MKVOL) add $(DISK) $(BUILD)/programs/$$c "System/Screen Savers/$$n" SYS || exit 1; \
	done
	@$(MKVOL) add $(DISK) disk/file-types.txt "System/File Types" TXT
	@$(MKVOL) folder $(DISK) System/Keyboards
	@# Controls themes (docs/theme-format-spec.md): disk/themes/NAME-controls.svg
	@# goes in System/Themes/Controls as Name. Only Keycap is drawn at the
	@# Toolbox's sizes so far; the other five follow once they are.
	@$(MKVOL) folder $(DISK) System/Themes
	@$(MKVOL) folder $(DISK) System/Themes/Controls
	@$(MKVOL) add $(DISK) disk/themes/keycap-controls.svg "System/Themes/Controls/Keycap" SVG
	@# Title bar themes: disk/themes/NAME-title-bar.svg goes in
	@# System/Themes/Title Bars as Name. Soft first; Keys, Retro and Bare follow.
	@$(MKVOL) folder $(DISK) "System/Themes/Title Bars"
	@$(MKVOL) add $(DISK) disk/themes/soft-title-bar.svg "System/Themes/Title Bars/Soft" SVG
	@# Pointer themes: disk/themes/NAME-pointers.svg in System/Themes/Pointers.
	@$(MKVOL) folder $(DISK) System/Themes/Pointers
	@$(MKVOL) add $(DISK) disk/themes/soft-pointers.svg "System/Themes/Pointers/Soft" SVG
	@$(MKVOL) folder $(DISK) System/Settings
	@$(MKVOL) access $(DISK) System/Settings "CRUD- -RU-- -R---"
	@for f in $(KEYBOARDS); do \
	  n="$$(sed -n 's/^  "name": "\(.*\)",$$/\1/p' $$f | head -1)"; \
	  [ -n "$$n" ] || { echo "$$f has no \"name\" line"; exit 1; }; \
	  $(MKVOL) add $(DISK) $$f "System/Keyboards/$$n" JSON || exit 1; \
	done
	@$(MKVOL) folder $(DISK) "System/Time Zones"
	@for f in $(TIME_ZONES); do \
	  n="$$(sed -n 's/^  "name": "\(.*\)",$$/\1/p' $$f | head -1)"; \
	  [ -n "$$n" ] || { echo "$$f has no \"name\" line"; exit 1; }; \
	  $(MKVOL) add $(DISK) $$f "System/Time Zones/$$n" JSON || exit 1; \
	done
	$(MKVOL) add $(DISK) $(KERNEL) System/kernel SYS
	@$(MKVOL) add $(DISK) $(BUILD)/programs/init System/init SYS
	@$(MKVOL) add $(DISK) $(BUILD)/programs/bootscreen System/bootscreen SYS
	@$(MKVOL) add $(DISK) $(BUILD)/programs/windowserver System/windowserver SYS
	@$(MKVOL) add $(DISK) $(BUILD)/programs/musicshop System/musicshop SYS
	@$(MKVOL) add $(DISK) $(BUILD)/programs/login System/login SYS
	@$(MKVOL) add $(DISK) $(BUILD)/programs/loginwindow System/loginwindow SYS
	@$(MKVOL) add $(DISK) $(BUILD)/programs/shell System/shell SYS
	@$(MKVOL) add $(DISK) $(BUILD)/programs/taskmenu System/taskmenu SYS
	@$(MKVOL) add $(DISK) $(BUILD)/programs/history System/history SYS
	@$(MKVOL) add $(DISK) $(BUILD)/programs/scrapserver System/Scrap SYS
	@$(MKVOL) add $(DISK) $(BUILD)/programs/endsession System/endsession SYS
	@$(MKVOL) add $(DISK) $(BUILD)/programs/about System/about SYS
	@$(MKVOL) add $(DISK) $(BUILD)/programs/stopnote System/stopnote SYS
	@$(MKVOL) add $(DISK) $(BUILD)/programs/gsterm System/gsterm SYS
	@$(MKVOL) add $(DISK) $(BUILD)/programs/tidy System/Startup/tidy SYS
	@# The system log (docs/system-log-spec.md): logkeeper keeps it in
	@# System/Logs, which only the system and admins (admin on) may look in;
	@# the crash area is the 64 KB the kernel writes its report to.
	@$(MKVOL) folder $(DISK) System/Logs
	@$(MKVOL) access $(DISK) System/Logs "CRUD- ----- -----"
	@$(MKVOL) add $(DISK) $(BUILD)/programs/logkeeper System/Startup/logkeeper SYS
	@# netserver, TCP/IP (docs/network-spec.md): started as the system.
	@$(MKVOL) add $(DISK) $(BUILD)/programs/netserver System/Startup/netserver SYS
	@# GS/Bridge, the link to the host computer (docs/bridge-spec.md):
	@# started as the system; with no host channel it ends at once.
	@$(MKVOL) add $(DISK) $(BUILD)/programs/bridge System/Startup/bridge SYS
	@$(MKVOL) crash-area $(DISK)
	@# System/names was renamed nameupdate in names step 8 (the names
	@# command has that name now); take the old one off older disks.
	@$(MKVOL) delete $(DISK) System/names 2>/dev/null || true
	@$(MKVOL) add $(DISK) $(BUILD)/programs/nameupdate System/nameupdate SYS
	@$(MKVOL) access $(DISK) System/nameupdate "-RUDX -R--X -R--X" run-as-owner
	@# Each command is a package. Its aliases and description lines, and
	@# any access lines (run groups, run people, rights: see process.c),
	@# are in the comment at the top of its .c file; the binary is locked.
	@# Rights always come from the source. A run list changed in GS/OS
	@# (access, or System Settings > Apps) is kept: see mkvol runlist.
	@for c in $(COMMAND_PROGS); do \
	  src=userland/commands/$$c.c; \
	  a="$$(sed -n 's/^ \*   aliases = //p' $$src | head -1)"; \
	  d="$$(sed -n 's/^ \*   description = //p' $$src | head -1)"; \
	  [ -n "$$d" ] || echo "Warning: $$src has no \"description =\" line"; \
	  $(MKVOL) app $(DISK) System/Commands/$$c $(BUILD)/programs/$$c $$c "$$a" "$$d" && \
	  for k in "run groups" "run people"; do \
	    v="$$(sed -n "s/^ \*   $$k = //p" $$src | head -1)"; \
	    $(MKVOL) runlist $(DISK) System/Commands/$$c "$$k" "$$v" || exit 1; \
	  done && \
	  v="$$(sed -n "s/^ \*   rights = //p" $$src | head -1)"; \
	  $(MKVOL) setting $(DISK) System/Commands/$$c rights "$$v" || exit 1; \
	  $(MKVOL) lock $(DISK) System/Commands/$$c/$$c || exit 1; \
	done
	@# Commands written in Tinker: each package's description, version and
	@# copyright from its project.info (the package.info tkbuild -info made).
	@for c in $(TINKER_COMMAND_PROGS); do \
	  d="$$(sed -n 's/^description = //p' $(BUILD)/programs/$$c.info)"; \
	  $(MKVOL) app $(DISK) System/Commands/$$c $(BUILD)/programs/$$c $$c "" "$$d" && \
	  for k in version copyright; do \
	    v=$$(sed -n "s/^$$k = //p" $(BUILD)/programs/$$c.info); \
	    [ -z "$$v" ] || $(MKVOL) setting $(DISK) System/Commands/$$c $$k "$$v" || exit 1; \
	  done && \
	  $(MKVOL) setting $(DISK) System/Commands/$$c rights "" && \
	  $(MKVOL) lock $(DISK) System/Commands/$$c/$$c || exit 1; \
	done
	@# Tinker's libraries, inside its own package (see TINKER_LIBS).
	@$(MKVOL) folder $(DISK) System/Commands/tinker/Libraries
	@$(MKVOL) add $(DISK) $(TINKER_LIBS)/crt0 System/Commands/tinker/Libraries/crt0 OBJ
	@$(MKVOL) lock $(DISK) System/Commands/tinker/Libraries/crt0
	@for l in $(TINKER_ARCHIVES); do \
	  $(MKVOL) add $(DISK) $(TINKER_LIBS)/$$l System/Commands/tinker/Libraries/$$l LIB && \
	  $(MKVOL) lock $(DISK) System/Commands/tinker/Libraries/$$l || exit 1; \
	done
	@$(MKVOL) add $(DISK) tinker/lib/Tinker.tnkl System/Commands/tinker/Libraries/Tinker TNKL
	@# Project templates for tinker init and the Workshop's New Project
	@# (tinker/templates/README.md): Tinker files lose their ending.
	@$(MKVOL) folder $(DISK) System/Commands/tinker/Libraries/Templates
	@for d in $(TINKER_TEMPLATE_DIRS); do \
	  $(MKVOL) folder $(DISK) "System/Commands/tinker/Libraries/Templates/$$d" || exit 1; \
	done
	@for f in $(TINKER_TEMPLATE_FILES); do \
	  g="$$f"; case "$$f" in \
	    *.tnkr) t=TNKR; g="$${f%.tnkr}";; *.tnkl) t=TNKL; g="$${f%.tnkl}";; \
	    *.svg) t=SVG;; *.info) t=INI;; *) t=TXT;; esac; \
	  $(MKVOL) add $(DISK) "tinker/templates/$$f" "System/Commands/tinker/Libraries/Templates/$$g" $$t || exit 1; \
	done
	@$(MKVOL) folder $(DISK) Libraries
	@for l in Maths Toolbox Ink MusicShop Foundry Programs Clock Brain; do \
	  $(MKVOL) add $(DISK) tinker/lib/$$l.tnkl Libraries/$$l TNKL && $(MKVOL) lock $(DISK) Libraries/$$l || exit 1; \
	done
	@$(MKVOL) lock $(DISK) System/Commands/tinker/Libraries/Tinker
	@$(MKVOL) delete $(DISK) System/Commands/defrag 2>/dev/null || true
	@# The system's own apps live in System/Utilities (Paul's choice, 6 Dec
	@# 2026). Older disks had them in Apps: they're moved, so each keeps its
	@# id and any run list changed in GS/OS.
	@$(MKVOL) folder $(DISK) System/Utilities
	@for a in Defrag "System Settings" Scout; do \
	  $(MKVOL) move $(DISK) "Apps/$$a" System/Utilities 2>/dev/null || true; \
	done
	@# The system's tools are in Control Panel inside it (Paul's choice, 7 Dec
	@# 2026, desktop-spec "Stage 8"); older disks have them moved there.
	@$(MKVOL) folder $(DISK) "System/Utilities/Control Panel"
	@for a in Defrag "System Settings" "Log Viewer"; do \
	  $(MKVOL) move $(DISK) "System/Utilities/$$a" "System/Utilities/Control Panel" 2>/dev/null || true; \
	done
	@$(MKVOL) app $(DISK) "System/Utilities/Control Panel/Defrag" $(BUILD)/programs/defrag defrag defrag "Tidy a drive so files sit in one piece"
	@$(MKVOL) app $(DISK) "System/Utilities/Control Panel/System Settings" $(BUILD)/programs/settings settings settings "Change the system settings"
	@$(MKVOL) app $(DISK) "System/Utilities/Control Panel/Task Manager" $(BUILD)/programs/taskmenu taskmenu taskmanager "See and stop what's running"
	@$(MKVOL) app $(DISK) System/Utilities/Scout $(BUILD)/programs/scout scout scout "Browse disks and folders, and open apps"
	@$(MKVOL) app $(DISK) "System/Utilities/GS Term" $(BUILD)/programs/terminal terminal term "A new shell, in a window on the desktop"
	@$(MKVOL) app $(DISK) "System/Utilities/Control Panel/Log Viewer" $(BUILD)/programs/logviewer logviewer log "Read the system log and crash reports"
	@# The web browser is Beagle (Paul, 8 Dec 2026, after Beagle Bros); was "Web Browser".
	@# (A first try moved it into a plain folder Apps/Beagle: put it back.)
	@$(MKVOL) move $(DISK) "Apps/Beagle/Web Browser" Apps 2>/dev/null && $(MKVOL) delete $(DISK) Apps/Beagle || true
	@$(MKVOL) rename $(DISK) "Apps/Web Browser" Beagle 2>/dev/null || true
	@$(MKVOL) app $(DISK) Apps/Beagle $(BUILD)/programs/browser browser "browser, beagle" "Read web pages and follow links"
	@$(MKVOL) app $(DISK) "Apps/Tinker Workshop" $(BUILD)/programs/workshop workshop "workshop" "Design and write Tinker apps and games"
	@$(MKVOL) setting $(DISK) "Apps/Tinker Workshop" opens "TNKR, TNKL"
	@# Its version, description and copyright from its project.info (the
	@# package.info tkbuild -info made); its id stays the disk's own.
	@for k in version description copyright; do \
	  v=$$(sed -n "s/^$$k = //p" $(BUILD)/programs/workshop.info); \
	  [ -z "$$v" ] || $(MKVOL) setting $(DISK) "Apps/Tinker Workshop" $$k "$$v" || exit 1; \
	done
	@$(MKVOL) licence $(DISK) "Apps/Tinker Workshop" 1 "GS/OS 64 (PolyForm Noncommercial 1.0.0)" $(WORKSHOP)/assets/licences/gsos64.txt
	@$(MKVOL) app $(DISK) "Apps/GS Edit" $(BUILD)/programs/gsedit gsedit gsedit
	@# The file types an app opens: Scout lights its icon only for those
	@# (desktop-spec, "Drag and drop, bit 4").
	@$(MKVOL) setting $(DISK) "Apps/GS Edit" opens "TXT, BAS, INI, EXEC, MD, CSV, TSV, HTML, CSS, C, CPP, ASM, JS, PY, RB, PL, SWIFT, GO, RS, JAVA, KT, LUA, JSON, XML, SH, SVG"
	@$(MKVOL) app $(DISK) "Apps/GS BASIC" $(BUILD)/programs/gsbasic gsbasic "gsbasic, basic" "Applesoft BASIC"
	@# A text app: double-clicked on the desktop it opens in a GS/Term window.
	@$(MKVOL) setting $(DISK) "Apps/GS BASIC" text yes
	@# Each app's copyright and licences, for Get Info and About <App Name>
	@# (names-spec, "About the app").
	@$(MKVOL) setting $(DISK) "Apps/GS BASIC" copyright "Copyright © 2026 Nibble."
	@$(MKVOL) licence $(DISK) "Apps/GS BASIC" 1 "GS/OS 64 (PolyForm Noncommercial 1.0.0)" LICENSE.md
	@$(MKVOL) licence $(DISK) "Apps/GS BASIC" 2 "jsbasic (Apache 2.0)" $(BUILD)/licences/jsbasic.txt
	@$(MKVOL) setting $(DISK) Apps/Beagle copyright "Copyright © 2026 Nibble."
	@n=1; for l in "GS/OS 64 (PolyForm Noncommercial 1.0.0)|LICENSE.md" \
	    "NetSurf (GPL 2)|userland/third_party/netsurf/COPYING" \
	    "curl (MIT/X)|userland/third_party/curl/COPYING" \
	    "libcss (MIT)|userland/third_party/libcss/COPYING" \
	    "libdom (MIT)|userland/third_party/libdom/COPYING" \
	    "libhubbub (MIT)|userland/third_party/libhubbub/COPYING" \
	    "libparserutils (MIT)|userland/third_party/libparserutils/COPYING" \
	    "libwapcaplet (MIT)|userland/third_party/libwapcaplet/COPYING" \
	    "libnsutils (MIT)|userland/third_party/libnsutils/COPYING" \
	    "libnsgif (MIT)|userland/third_party/libnsgif/COPYING" \
	    "libnsbmp (MIT)|userland/third_party/libnsbmp/COPYING" \
	    "utf8proc (MIT)|userland/third_party/libutf8proc/LICENSE.md" \
	    "Mbed TLS (Apache 2.0)|userland/third_party/mbedtls/LICENSE"; do \
	  $(MKVOL) licence $(DISK) Apps/Beagle $$n "$${l%%|*}" "$${l#*|}" || exit 1; n=$$((n + 1)); done
	@# Window Test was taken out (Paul, 9 Dec 2026): delete it from older disks.
	@$(MKVOL) delete $(DISK) "Apps/Window Test" 2>/dev/null || true
	@# Games have their own folder in Apps (Paul's choice, 6 Dec 2026); older
	@# disks had Solitaire in Apps itself, so it's moved, keeping its id.
	@$(MKVOL) folder $(DISK) Apps/Games
	@$(MKVOL) move $(DISK) Apps/Solitaire Apps/Games 2>/dev/null || true
	@# Controls Lab: every control in each state, for trying themes (Paul, 10 Dec 2026).
	@$(MKVOL) app $(DISK) "Apps/Controls Lab" $(BUILD)/programs/controlslab controlslab controlslab "Every control in one window, for trying controls themes"
	@$(MKVOL) app $(DISK) Apps/Games/Solitaire $(BUILD)/programs/solitaire solitaire solitaire "Klondike, with four retro computers as the suits"
	@$(MKVOL) app $(DISK) "Apps/Games/Circuit Stack" $(BUILD)/programs/circuitstack circuitstack circuitstack "Falling circuit boards and little computer creatures"
	@$(MKVOL) icon $(DISK) "Apps/Games/Circuit Stack" disk/icons/app-circuitstack.svg
	@$(MKVOL) app $(DISK) Apps/Games/Ratbags $(BUILD)/programs/ratbags ratbags ratbags "A cheese heist in six houses"
	@$(MKVOL) icon $(DISK) Apps/Games/Ratbags docs/designs/ratbags-icon.svg
	@$(MKVOL) folder $(DISK) Apps/Games/Ratbags/Music
	@# Its music: the title's theme and each house's mood piece (ratbags/audio.h).
	@for f in disk/ratbags/music/*.mid; do $(MKVOL) add $(DISK) "$$f" "Apps/Games/Ratbags/Music/$${f##*/}" MIDI || exit 1; done
	@# Its effects and jingles: WAVs built from sounds/ratbags/ by tools/build-sounds.py.
	@$(MKVOL) folder $(DISK) Apps/Games/Ratbags/Sounds
	@for f in $(RATBAGS_SOUNDS); do $(MKVOL) add $(DISK) "$$f" "Apps/Games/Ratbags/Sounds/$${f##*/}" WAV || exit 1; done
	@$(MKVOL) folder $(DISK) Apps/Games/Ratbags/Houses
	@for f in disk/ratbags/*.txt; do $(MKVOL) add $(DISK) "$$f" "Apps/Games/Ratbags/Houses/$${f##*/}" TXT || exit 1; done
	@# Its pictures: SVGs drawn by tools/ratbags/sprites.py, in the game's units.
	@$(MKVOL) folder $(DISK) Apps/Games/Ratbags/Pictures
	@for f in disk/ratbags/sprites/*.svg; do $(MKVOL) add $(DISK) "$$f" "Apps/Games/Ratbags/Pictures/$${f##*/}" SVG || exit 1; done
	@# Little Foxcroft (docs/foxcroft-spec.md): rooms as text, pictures as SVG,
	@# music as MIDI, sounds as WAV, all read by the game from its package.
	@$(MKVOL) app $(DISK) "Apps/Games/Little Foxcroft" $(BUILD)/programs/foxcroft foxcroft foxcroft "The Unmaking of Little Foxcroft"
	@$(MKVOL) icon $(DISK) "Apps/Games/Little Foxcroft" docs/designs/foxcroft-icon.svg
	@for d in Music Sounds Rooms Pictures; do $(MKVOL) folder $(DISK) "Apps/Games/Little Foxcroft/$$d" || exit 1; done
	@for f in disk/foxcroft/music/*.mid; do $(MKVOL) add $(DISK) "$$f" "Apps/Games/Little Foxcroft/Music/$${f##*/}" MIDI || exit 1; done
	@for f in $(FOXCROFT_SOUNDS); do $(MKVOL) add $(DISK) "$$f" "Apps/Games/Little Foxcroft/Sounds/$${f##*/}" WAV || exit 1; done
	@for f in disk/foxcroft/rooms/*.txt; do $(MKVOL) add $(DISK) "$$f" "Apps/Games/Little Foxcroft/Rooms/$${f##*/}" TXT || exit 1; done
	@for f in disk/foxcroft/pictures/*.svg; do $(MKVOL) add $(DISK) "$$f" "Apps/Games/Little Foxcroft/Pictures/$${f##*/}" SVG || exit 1; done
	@# Bastard Cat (docs/bastard-cat-spec.md): pictures from tools/bastardcat/sprites.py,
	@# music from tools/bastardcat/music.py, sounds from sounds/bastardcat/.
	@$(MKVOL) app $(DISK) "Apps/Games/Bastard Cat" $(BUILD)/programs/bastardcat bastardcat bastardcat "Make the house worse, one glass at a time"
	@$(MKVOL) icon $(DISK) "Apps/Games/Bastard Cat" disk/bastardcat/sprites/icon.svg
	@for d in Music Sounds Pictures; do $(MKVOL) folder $(DISK) "Apps/Games/Bastard Cat/$$d" || exit 1; done
	@for f in disk/bastardcat/music/*.mid; do $(MKVOL) add $(DISK) "$$f" "Apps/Games/Bastard Cat/Music/$${f##*/}" MIDI || exit 1; done
	@for f in $(BASTARDCAT_SOUNDS); do $(MKVOL) add $(DISK) "$$f" "Apps/Games/Bastard Cat/Sounds/$${f##*/}" WAV || exit 1; done
	@for f in disk/bastardcat/sprites/*.svg; do $(MKVOL) add $(DISK) "$$f" "Apps/Games/Bastard Cat/Pictures/$${f##*/}" SVG || exit 1; done
	@$(MKVOL) app $(DISK) Apps/Games/Oceanus $(BUILD)/programs/oceanus oceanus oceanus "A colony on Titan"
	@$(MKVOL) icon $(DISK) Apps/Games/Oceanus docs/designs/oceanus-icon.svg
	@# Its theme: a MIDI file, which Music Shop plays.
	@$(MKVOL) folder $(DISK) Apps/Games/Oceanus/Music
	@$(MKVOL) add $(DISK) disk/oceanus/music/Theme.mid Apps/Games/Oceanus/Music/Theme.mid MIDI
	@$(MKVOL) app $(DISK) "Apps/Games/Rex Rocket" $(BUILD)/programs/rexrocket rexrocket rexrocket "Run and gun through Neon City"
	@$(MKVOL) icon $(DISK) "Apps/Games/Rex Rocket" docs/designs/rexrocket-icon.svg
	@$(MKVOL) folder $(DISK) "Apps/Games/Rex Rocket/Music"
	@# The theme, each level's tune and the record shop's songs (tools/rexrocket/music.py).
	@for f in disk/rexrocket/music/*.mid; do $(MKVOL) add $(DISK) "$$f" "Apps/Games/Rex Rocket/Music/$${f##*/}" MIDI || exit 1; done
	@$(MKVOL) folder $(DISK) "Apps/Games/Rex Rocket/Levels"
	@for f in disk/rexrocket/*.txt; do $(MKVOL) add $(DISK) "$$f" "Apps/Games/Rex Rocket/Levels/$${f##*/}" TXT || exit 1; done
	@# Its pictures: SVGs drawn by tools/rexrocket/sprites.py, in the game's units.
	@$(MKVOL) folder $(DISK) "Apps/Games/Rex Rocket/Pictures"
	@for f in disk/rexrocket/sprites/*.svg; do $(MKVOL) add $(DISK) "$$f" "Apps/Games/Rex Rocket/Pictures/$${f##*/}" SVG || exit 1; done
	@# The opening's big pictures of the stars, as star-NAME.
	@for n in rex shrapnel maddox reapers; do $(MKVOL) add $(DISK) "disk/rexrocket/pictures/$$n.svg" "Apps/Games/Rex Rocket/Pictures/star-$$n.svg" SVG || exit 1; done
	@# The record shop's posters: the Reapers', and the four bands' gig posters.
	@$(MKVOL) add $(DISK) disk/rexrocket/pictures/reapers.svg "Apps/Games/Rex Rocket/Pictures/poster-reapers.svg" SVG
	@$(MKVOL) add $(DISK) disk/rexrocket/pictures/bands.svg "Apps/Games/Rex Rocket/Pictures/poster-bands.svg" SVG
	@# Icons: the standard ones, then each app's own.
	@$(MKVOL) folder $(DISK) System/Icons
	@grep -v '^#' disk/icons/standard.txt | while IFS='|' read -r f n; do \
	  $(MKVOL) add $(DISK) "disk/icons/$$f.svg" "System/Icons/$$n" SVG || exit 1; \
	done
	@$(MKVOL) icon $(DISK) "System/Utilities/Control Panel/Defrag" disk/icons/app-defrag.svg
	@$(MKVOL) icon $(DISK) "System/Utilities/Control Panel/System Settings" disk/icons/app-settings.svg
	@$(MKVOL) icon $(DISK) System/Utilities/Scout disk/icons/app-scout.svg
	@$(MKVOL) icon $(DISK) "System/Utilities/GS Term" disk/icons/app-gsterm.svg
	@$(MKVOL) icon $(DISK) "System/Utilities/Control Panel/Log Viewer" disk/icons/app-logviewer.svg
	@$(MKVOL) icon $(DISK) "System/Utilities/Control Panel/Task Manager" disk/icons/app-taskmanager.svg
	@$(MKVOL) icon $(DISK) "Apps/Tinker Workshop" $(WORKSHOP)/assets/icon.svg
	@$(MKVOL) icon $(DISK) "Apps/GS Edit" disk/icons/app-gsedit.svg
	@$(MKVOL) icon $(DISK) Apps/Beagle disk/icons/app-beagle.svg
	@# Beagle's Resources: NetSurf's styles, pages and words (Messages, made
	@# from NetSurf's FatMessages: userland/beagle/res), and the trusted roots.
	@$(MKVOL) folder $(DISK) Apps/Beagle/Resources
	@$(MKVOL) add $(DISK) userland/beagle/res/Messages Apps/Beagle/Resources/Messages TXT
	@for f in default adblock quirks internal; do $(MKVOL) add $(DISK) $(NSF)/resources/$$f.css Apps/Beagle/Resources/$$f.css CSS || exit 1; done
	@for f in welcome credits licence; do $(MKVOL) add $(DISK) $(NSF)/resources/en/$$f.html Apps/Beagle/Resources/$$f.html HTML || exit 1; done
	@for f in favicon netsurf; do $(MKVOL) add $(DISK) $(NSF)/resources/$$f.png Apps/Beagle/Resources/$$f.png PNG || exit 1; done
	@$(MKVOL) add $(DISK) disk/web/roots.pem Apps/Beagle/Resources/roots.pem TXT
	@$(MKVOL) icon $(DISK) "Apps/GS BASIC" disk/icons/app-gsbasic.svg
	@$(MKVOL) icon $(DISK) Apps/Games/Solitaire disk/icons/app-solitaire.svg
	@$(MKVOL) icon $(DISK) System/Commands/mount disk/icons/app-mount.svg
	@$(MKVOL) access $(DISK) System/Commands/password/password "-RUDX -R--X -R--X" run-as-owner
	@$(MKVOL) access $(DISK) System/Commands/addo/addo "-RUDX -R--X -R--X" run-as-owner
	@$(MKVOL) access $(DISK) Users "CRUD- -R--- -R---"
	@# Common: files for everyone. Everyone may read; only admins write
	@# (admins pass every access check). Each file in disk/common goes on,
	@# its type worked out from System/File Types (features.bas: BAS).
	@$(MKVOL) folder $(DISK) Common
	@$(MKVOL) access $(DISK) Common "CRUD- -R--- -R---"
	@for f in $(COMMON_FILES); do \
	  n="$$(basename "$$f")"; \
	  $(MKVOL) add $(DISK) "$$f" "Common/$$n" auto && \
	  $(MKVOL) access $(DISK) "Common/$$n" "CRUD- -R--- -R---" || exit 1; \
	done
	@# Tinker Workshop's own source, a Tinker project, for everyone to
	@# read, copy and play with (Paul's choice, 12 Dec 2026). Each file is
	@# locked, so nobody writes over it, admins included; a copy isn't
	@# locked. Tinker files lose their ending.
	@$(MKVOL) folder $(DISK) Common/Tinker
	@$(MKVOL) access $(DISK) Common/Tinker "CRUD- -R--- -R---"
	@for d in . $$(cd $(WORKSHOP) && find source assets -type d); do \
	  p="Common/Tinker/Workshop"; [ "$$d" = . ] || p="$$p/$$d"; \
	  $(MKVOL) folder $(DISK) "$$p" && $(MKVOL) access $(DISK) "$$p" "CRUD- -R--- -R---" >/dev/null || exit 1; \
	done
	@for f in $(WORKSHOP_SOURCE_FILES); do \
	  g="$$f"; case "$$f" in \
	    *.tnkr) t=TNKR; g="$${f%.tnkr}";; *.tnkl) t=TNKL; g="$${f%.tnkl}";; *) t=auto;; esac; \
	  $(MKVOL) add $(DISK) "$(WORKSHOP)/$$f" "Common/Tinker/Workshop/$$g" $$t >/dev/null && \
	  $(MKVOL) access $(DISK) "Common/Tinker/Workshop/$$g" "CRUD- -R--- -R---" >/dev/null && \
	  $(MKVOL) lock $(DISK) "Common/Tinker/Workshop/$$g" || exit 1; \
	done
	@$(MKVOL) names $(DISK)
	@echo "Disk updated: kernel, system programs, File Types, keyboard layouts, fonts, the startup chime, the people's pictures, desktop pictures, $(words $(SAVER_PROGS)) screen savers, $(words $(COMMAND_PROGS) $(TINKER_COMMAND_PROGS)) commands (packages, locked), the Defrag, GS Edit, GS BASIC, System Settings, Task Manager, Log Viewer, Solitaire, Ratbags, Little Foxcroft, Oceanus and Rex Rocket apps, and System/Names"
	@touch $@

# The emulated CPU is a Cortex-A76 (ARMv8.2), which has PAN. The code itself
# is still built for the Cortex-A72 (ARMv8.0) and checks for PAN at start-up.
# file.locking=on: QEMU locks the disk image while GS/OS runs, so mkvol
# (and so make) won't change it underneath a running system. On a Mac,
# QEMU says it's using "POSIX file locks" because of this: that's fine.
# ACCEL=hvf: run GS/OS on the M1 itself through macOS's
# Hypervisor.framework, rather than QEMU working through every
# instruction in software (ACCEL=tcg). The default on a Mac (Paul's
# choice, 6 Dec 2026): about 60 frames a second against 50, and drawing
# four times quicker (desktop-spec, "Speed"). make run ACCEL=tcg gives
# the emulated way back: worth testing both now and then, since each
# catches mistakes the other forgives.
ifeq ($(shell uname),Darwin)
  ACCEL ?= hvf
else
  ACCEL ?= tcg
endif
ifeq ($(ACCEL),hvf)
  QEMU_CPU := -accel hvf -cpu host
else
  QEMU_CPU := -cpu cortex-a76
endif

# The network card (virtio-net; docs/network-spec.md). NET picks how it
# reaches the world:
#   user     (the default) QEMU's own little network, no set-up: GS/OS is
#            10.0.2.15, the Mac is 10.0.2.2 (fec0::2 on IPv6). GS/OS can
#            reach the Mac and the internet, but other machines can't reach it.
#   shared   the Mac's vmnet: GS/OS gets an address from the Mac and the
#            Mac can reach it (needs sudo).
#   bridged  vmnet on the Mac's Wi-Fi or Ethernet (NET_IF, en0): GS/OS is
#            a machine on the local network like any other (needs sudo).
#   none     no card.
NET ?= user
NET_IF ?= en0
ifeq ($(NET),user)
  QEMU_NET := -netdev user,id=net0,ipv4=on,ipv6=on -device virtio-net-device,netdev=net0
else ifeq ($(NET),shared)
  QEMU_NET := -netdev vmnet-shared,id=net0 -device virtio-net-device,netdev=net0
else ifeq ($(NET),bridged)
  QEMU_NET := -netdev vmnet-bridged,id=net0,ifname=$(NET_IF) -device virtio-net-device,netdev=net0
else
  QEMU_NET :=
endif

QEMU_FLAGS := -M virt $(QEMU_CPU) -m 512M -echr 0x1d \
              -global virtio-mmio.force-legacy=false \
              -drive file=$(DISK),format=raw,if=none,id=hd0,file.locking=on \
              -device virtio-blk-device,drive=hd0 -device virtio-rng-device $(QEMU_NET)

# make run: a QEMU window shows the GS/OS screen (virtio-gpu), and
# the serial line, with the text login, stays here in Terminal.
# signal=off passes Ctrl-C to GS/OS rather than quitting QEMU; mux=on
# keeps QEMU's own keys (Ctrl-] then X to quit) on the serial line.
# The keyboard and a tablet (virtio-input): with a tablet the Mac pointer
# moves in and out of the window freely, with no grabbing.
#
# The screen's size: the computer's screen size setting (System Settings,
# Display) wins; with none, GS/OS uses whatever size the display asks for, with
# 2 dots per point from 2560 by 1440 up. On a Mac, QEMU's window shows
# one GS/OS dot per screen dot, and a Retina screen has 2 dots per point,
# so 2560 by 1440 gives a window 1280 by 720 points, sharp (Paul's
# choice: 4K's 1920 by 1080 points was too big for his screen; 1080p was
# half size, 960 by 540 points). Elsewhere 1080p. Change it for one run
# with, say, make run SCREEN=3840x2160.
ifeq ($(shell uname),Darwin)
  SCREEN ?= 2560x1440
else
  SCREEN ?= 1920x1080
endif
SCREEN_W := $(word 1,$(subst x, ,$(SCREEN)))
SCREEN_H := $(word 2,$(subst x, ,$(SCREEN)))
# QEMU's control socket, used by make paste to type the Mac's
# clipboard into GS/OS (tools/paste.py). Test runs can move it.
QMP_SOCK ?= $(BUILD)/qmp.sock
LAYOUT ?= british-mac
# make run GPU=3d: the Mac's 3D QEMU (virtio-gpu-gl, virgl), built into
# ~/opt/qemu-3d by tools/qemu-3d/build.sh. Its window is SDL with OpenGL,
# not Cocoa, the same size and as sharp (our patch). screendump works; VNC doesn't (QEMU won't mix it with GL),
# so tests send keys through the control socket. docs/gpu-spec.md, "Build record".
# The default on a Mac once it's built (Paul's choice, 7 Dec 2026), so
# GS/OS draws with the GPU; make run GPU=2d gives the Cocoa window (and
# VNC, for test scripts) back. Elsewhere 2D.
QEMU_3D := $(HOME)/opt/qemu-3d/bin/qemu-system-aarch64
ifeq ($(shell uname)$(wildcard $(QEMU_3D)),Darwin$(QEMU_3D))
  GPU ?= 3d
else
  GPU ?= 2d
endif
ifeq ($(GPU),3d)
  QEMU := $(QEMU_3D)
  GPU_DEVICE := virtio-gpu-gl-device
else
  GPU_DEVICE := virtio-gpu-device
endif
QEMU_SCREEN := -device $(GPU_DEVICE),xres=$(SCREEN_W),yres=$(SCREEN_H) \
               -device virtio-keyboard-device -device virtio-tablet-device \
               -chardev stdio,id=serial0,mux=on,signal=off,logfile=build/serial.log \
               -serial chardev:serial0 -mon chardev=serial0 \
               -qmp unix:$(QMP_SOCK),server=on,wait=off
# On a Mac the window opens at GS/OS's own size. (zoom-to-fit was used
# before, but QEMU opens its window at 640 by 480, before GS/OS sets its
# size, and zoom-to-fit then keeps that small size.)
ifeq ($(shell uname),Darwin)
ifeq ($(GPU),3d)
  QEMU_SCREEN += -display sdl,gl=core
else
  QEMU_SCREEN += -display cocoa
endif
endif
# Dots per point: a Mac's screen is Retina, 2 screen dots a point, so
# GS/OS draws 2 dots a point at every screen size (1080p, 2K or 4K, the
# computer's screen size setting), sharp and the same size (Paul, 8 Dec
# 2026). Elsewhere GS/OS decides by size. make run DOTS=1 to try 1.
ifeq ($(shell uname),Darwin)
  DOTS ?= 2
endif
ifneq ($(DOTS),)
  QEMU_SCREEN += -fw_cfg name=opt/gsos/dots-per-point,string=$(DOTS)
endif
# The sound card (virtio-sound) plays through the Mac's selected output.
# Request 48 kHz from Core Audio for Bluetooth headphones such as AirPods.
# One stream, for playback only. Elsewhere it's silent unless requested:
# tests record it with
# QEMU_AUDIO="wav,path=chime.wav".
ifeq ($(shell uname),Darwin)
  QEMU_AUDIO ?= coreaudio,out.frequency=48000
else
  QEMU_AUDIO ?= none
endif
QEMU_SCREEN += -audiodev $(QEMU_AUDIO),id=sound0 -device virtio-sound-device,audiodev=sound0,streams=1
# make run-text: no screen at all, as before Phase 4.
QEMU_TEXT := -nographic

paste:
	python3 tools/paste.py --socket $(QMP_SOCK) --layout $(LAYOUT)
.PHONY: paste

# Extra QEMU options for a single run, e.g. for a test script:
#   make run DISK=/tmp/test.img QEMU_EXTRA="-display none"
# Set EXCHANGE_SOCKET to enable the second UART for an external exchange helper.
EXCHANGE_SOCKET ?=
ifneq ($(strip $(EXCHANGE_SOCKET)),)
QEMU_EXCHANGE := -chardev "socket,id=exchange,path=$(EXCHANGE_SOCKET),server=on,wait=off" -serial chardev:exchange
# Make the first serial port explicit so -serial below selects the second.
QEMU_TEXT := -display none -serial mon:stdio
endif

QEMU_EXTRA ?=

ifeq ($(shell uname),Darwin)
ifeq ($(strip $(EXCHANGE_SOCKET)),)
HOST_SHARE ?= 1
ifeq ($(HOST_SHARE),1)
HOST_EXCHANGE := $(BUILD)/tools/host-exchange
$(HOST_EXCHANGE): tools/host-exchange.m
	@mkdir -p $(dir $@)
	$(HOSTCC) -O2 -Wall -Wextra -fobjc-arc -framework Foundation -framework AppKit $< -o $@
endif
endif
endif

# Each start puts the Mac's Tinker projects (tinker/games) on the disk:
# tools/sync-projects.sh.
run: $(LOADER_BIN) $(DISK) $(HOST_EXCHANGE)
	tools/sync-projects.sh $(DISK)
	$(HOST_EXCHANGE) $(QEMU) $(QEMU_FLAGS) $(QEMU_SCREEN) $(QEMU_EXCHANGE) $(QEMU_EXTRA) -bios $(LOADER_BIN)

run-text: $(LOADER_BIN) $(DISK)
	tools/sync-projects.sh $(DISK)
	$(QEMU) $(QEMU_FLAGS) $(QEMU_TEXT) $(QEMU_EXCHANGE) $(QEMU_EXTRA) -bios $(LOADER_BIN)

run-kernel: $(KERNEL) $(DISK) $(HOST_EXCHANGE)
	tools/sync-projects.sh $(DISK)
	$(HOST_EXCHANGE) $(QEMU) $(QEMU_FLAGS) $(QEMU_SCREEN) $(QEMU_EXCHANGE) $(QEMU_EXTRA) -kernel $(KERNEL)

new-disk:
	rm -f $(DISK)
	$(MAKE) $(DISK)

# The last crash report on the disk, without booting (for when GS/OS 64
# stops again during start-up): docs/system-log-spec.md. The addresses in
# the call chain can be looked up with llvm-symbolizer and build/gsos64.elf.
crash-log: $(MKVOL)
	@$(MKVOL) crash-log $(DISK); \
	if [ -f $(KERNEL) ] && command -v $(SYMBOLIZER) >/dev/null 2>&1; then \
	  echo; echo "The call chain in the code (right if $(KERNEL) is the kernel that stopped):"; \
	  $(MKVOL) crash-log $(DISK) | sed -n '/^Call chain/,/^$$/p' | grep '^  [0-9a-f]' | \
	    sed 's/^  /0x/' | $(SYMBOLIZER) --obj=$(KERNEL) -p 2>/dev/null | \
	    sed -e 's|$(CURDIR)/||' -e 's/^/  /' -e '/^  $$/d'; \
	fi

clean:
	rm -rf $(BUILD)

# The B-tree (common/btree.c) on the Mac, under the address checker:
# random changes checked against a plain list, then damaged copies.
# make test-btree OPS=1000000 SEED=2 for a longer run (about 30 minutes).
OPS ?= 200000
SEED ?= 1
test-btree:
	@mkdir -p $(BUILD)
	$(HOSTCC) -g -O1 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined \
	  -Icommon/include tools/btree_test.c common/btree.c -o $(BUILD)/btree_test
	$(BUILD)/btree_test $(OPS) $(SEED)

# libgs's decimals on the Mac, under the address checker: our strtod and
# %e %f %g (David Gay's dtoa.c and common/format.c) against the Mac's own
# C library, for every kind of decimal. dtoa.c's names are changed, so
# both can be in one program. make test-decimals DECIMAL_ROUNDS=10000000
# for a longer run.
DECIMAL_ROUNDS ?= 1000000
test-decimals: $(USER_LIBS)
	@mkdir -p $(BUILD)
	$(HOSTCC) -g -O1 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined \
	  -Icommon/include -DFORMAT_DECIMALS $(DTOA_FLAGS) -Dstrtod=dt_strtod -Ddtoa=dt_dtoa -Dfreedtoa=dt_freedtoa \
	  -Dgethex=dt_gethex -Ddtoa_r=dt_dtoa_r -Wno-sign-compare -Wno-implicit-fallthrough \
	  tools/decimals_test.c common/format.c userland/third_party/dtoa/dtoa.c -lm -o $(BUILD)/decimals_test
	$(BUILD)/decimals_test $(DECIMAL_ROUNDS)
	$(HOSTCC) -O1 -Wall -Wextra tools/decimals_show.c -o $(BUILD)/decimals_show
	$(BUILD)/decimals_show > $(BUILD)/decimals.expected
	$(CC) $(USER_CFLAGS) -c tools/decimals_show.c -o $(BUILD)/decimals_show.o
	$(LD) $(USER_LDFLAGS) -o $(BUILD)/decimals.elf $(BUILD)/decimals_show.o $(USER_LIBS)
	@echo "In GS/OS: build/tools/mkvol app hard-disk.img Apps/Decimals $(BUILD)/decimals.elf decimals,"
	@echo "then type decimals: it must print exactly $(BUILD)/decimals.expected."

# Tinker's back end on the Mac (docs/tinker-spec.md), under the address
# checker: every instruction a64.c makes is checked against clang's own
# assembler, byte for byte, then a program is built by hand with nothing
# but a64.c and elf.c. Then the linker: every kind of fix-up against
# ld.lld, byte for byte; mistakes and damaged files (TINKER_ROUNDS each,
# 150 by default); and a program of made code calling libgs. Then the
# parser: tinker/tests/parse/*.tnkr and .tnkl against the trees and
# messages they should give (.tree, .out), the deepest nesting allowed,
# and TINKER_PARSE_ROUNDS damaged files (20,000 by default). Then the
# type checker: tinker/tests/check/*.tnkr against the types and messages
# they should give (.types, .out), and as many damaged programs checked,
# with their code made. Last, tinker/tests/run/*.tnkr are built into GS/OS
# programs in build/tinker-test (tkbuild), ready to try in QEMU:
#   build/tools/mkvol app hard-disk.img "Apps/Slice1" build/tinker-test/slice1.elf slice1
# To run the
# two programs in GS/OS:
#   build/tools/mkvol app hard-disk.img "Apps/Tinker Hello" build/tinker-test/hello.elf hello tkhello
#   build/tools/mkvol app hard-disk.img "Apps/Tinker Mixed" build/tinker-test/mixed.elf mixed tkmixed
# then type tkhello or tkmixed.
TINKER_TEST := $(BUILD)/tinker-test
TINKER_ROUNDS ?= 150
TINKER_PARSE_ROUNDS ?= 20000
TINKER_PARSER := tinker/lex.c tinker/parse.c tinker/tree.c tinker/check.c tinker/project.c tinker/gen.c tinker/a64.c tinker/link.c tinker/elf.c
TINKER_CHECK = -builtin $(CURDIR)/tinker/lib/Tinker.tnkl -lib $(CURDIR)/tinker/tests/check/libs
# The deepest a value may go: TK_MAX_DEPTH less one level for the value itself.
TK_MAX_DEPTH_LEFT = $(shell expr $$(sed -n 's/^\#define TK_MAX_DEPTH //p' tinker/parse.h) - 1)
TINKER_HOSTCC = $(HOSTCC) -g -O1 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined -Icommon/include
test-tinker: $(LIBGS_OBJS) $(LIBTB) $(TINKER_PACKAGE_LIBS)
	@mkdir -p $(TINKER_TEST)
	$(TINKER_HOSTCC) tinker/tests/a64_list.c tinker/a64.c -o $(TINKER_TEST)/a64_list
	cd $(TINKER_TEST) && ./a64_list && python3 $(CURDIR)/tinker/tests/a64_check.py $(CC) $(OBJCOPY)
	$(TINKER_HOSTCC) tinker/tests/hello.c tinker/a64.c tinker/elf.c -o $(TINKER_TEST)/hello
	$(TINKER_TEST)/hello $(TINKER_TEST)/hello.elf
	$(TINKER_HOSTCC) tinker/tests/tklink.c tinker/link.c tinker/elf.c -o $(TINKER_TEST)/tklink
	$(CC) --target=aarch64-none-elf -c tinker/tests/fixups/a.s -o $(TINKER_TEST)/fix-a.o
	$(CC) --target=aarch64-none-elf -c tinker/tests/fixups/b.s -o $(TINKER_TEST)/fix-b.o
	$(TINKER_TEST)/tklink -all -o $(TINKER_TEST)/fix-ours.elf $(TINKER_TEST)/fix-a.o $(TINKER_TEST)/fix-b.o
	$(LD) --no-relax -T userland/user.ld -nostdlib -S -z max-page-size=4096 \
	  -o $(TINKER_TEST)/fix-lld.elf $(TINKER_TEST)/fix-a.o $(TINKER_TEST)/fix-b.o
	python3 tinker/tests/link_check.py $(TINKER_TEST)/fix-ours.elf $(TINKER_TEST)/fix-lld.elf
	ROUNDS=$(TINKER_ROUNDS) python3 tinker/tests/link_tests.py $(TINKER_TEST)/tklink $(CC) $(TINKER_TEST)/cases \
	  $(BUILD)/user/userland/lib/gs.c.o $(BUILD)/user/userland/lib/crt0.S.o $(LIBTB)
	$(TINKER_HOSTCC) tinker/tests/mixed.c tinker/a64.c tinker/link.c tinker/elf.c -o $(TINKER_TEST)/mixed
	$(TINKER_TEST)/mixed $(TINKER_TEST)/mixed.elf $(LIBGS_OBJS)
	$(TINKER_HOSTCC) -Itinker tinker/tests/tkparse.c $(TINKER_PARSER) -o $(TINKER_TEST)/tkparse
	@for f in tinker/tests/parse/*.tnkr tinker/tests/parse/*.tnkl; do \
	  lib=; case $$f in *.tnkl) lib=-lib;; esac; \
	  if [ -f $${f%.*}.tree ]; then $(TINKER_TEST)/tkparse $$lib -tree $$f | diff -u $${f%.*}.tree - || exit 1; fi; \
	  if [ -f $${f%.*}.out ]; then $(TINKER_TEST)/tkparse $$lib $$f | diff -u $${f%.*}.out - || exit 1; fi; \
	done; echo "tkparse: every test file gives the tree and messages it should"
	$(TINKER_TEST)/tkparse -deep $(TK_MAX_DEPTH_LEFT) | grep -q "^$(TK_MAX_DEPTH_LEFT) levels: 0 errors"
	$(TINKER_TEST)/tkparse -deep 100000 | grep -q "nested too deeply"
	@echo "tkparse: $(TK_MAX_DEPTH_LEFT) levels read; 100,000 refused with a message"
	$(TINKER_HOSTCC) -Itinker tinker/tests/parse_fuzz.c $(TINKER_PARSER) -o $(TINKER_TEST)/parse_fuzz
	cd $(TINKER_TEST) && timeout 600 ./parse_fuzz $(TINKER_PARSE_ROUNDS) 1 $(wildcard $(CURDIR)/tinker/tests/parse/*.tnk?)
	$(TINKER_HOSTCC) -Itinker tinker/tests/tkcheck.c $(TINKER_PARSER) -o $(TINKER_TEST)/tkcheck
	$(TINKER_TEST)/tkcheck $(TINKER_CHECK) tinker/lib/Tinker.tnkl
	$(TINKER_TEST)/tkcheck $(TINKER_CHECK) tinker/lib/Maths.tnkl
	$(TINKER_TEST)/tkcheck $(TINKER_CHECK) tinker/lib/Toolbox.tnkl
	$(TINKER_TEST)/tkcheck $(TINKER_CHECK) tinker/lib/Ink.tnkl
	$(TINKER_TEST)/tkcheck $(TINKER_CHECK) tinker/lib/MusicShop.tnkl
	$(TINKER_TEST)/tkcheck $(TINKER_CHECK) tinker/lib/Foundry.tnkl
	$(TINKER_TEST)/tkcheck $(TINKER_CHECK) tinker/lib/Programs.tnkl
	$(TINKER_TEST)/tkcheck $(TINKER_CHECK) tinker/lib/Clock.tnkl
	@for f in tinker/tests/check/*.tnkr; do \
	  if [ -f $${f%.*}.types ]; then $(TINKER_TEST)/tkcheck $(TINKER_CHECK) -types $$f | diff -u $${f%.*}.types - || exit 1; fi; \
	  if [ -f $${f%.*}.out ]; then $(TINKER_TEST)/tkcheck $(TINKER_CHECK) $$f | diff -u $${f%.*}.out - || exit 1; fi; \
	done; echo "tkcheck: every test file gives the types and messages it should"
	@rm -rf $(TINKER_TEST)/libs && mkdir -p $(TINKER_TEST)/libs && cp tinker/tests/check/*.tnkl tinker/tests/check/libs/*.tnkl tinker/tests/run/*.tnkl tinker/lib/Maths.tnkl tinker/lib/Toolbox.tnkl tinker/lib/Ink.tnkl tinker/lib/MusicShop.tnkl tinker/lib/Foundry.tnkl tinker/lib/Programs.tnkl $(TINKER_TEST)/libs/
	cd $(TINKER_TEST) && timeout 600 ./parse_fuzz $(TINKER_PARSE_ROUNDS) 1 -check $(CURDIR)/tinker/lib/Tinker.tnkl libs \
	  $(wildcard $(CURDIR)/tinker/tests/check/*.tnkr) $(wildcard $(CURDIR)/tinker/tests/run/*.tnkr) \
	  $(CURDIR)/tinker/tests/parse/taste.tnkr
	$(TINKER_HOSTCC) -Itinker tinker/tests/tkbuild.c $(TINKER_PARSER) -o $(TINKER_TEST)/tkbuild
	@for f in tinker/tests/run/*.tnkr; do \
	  $(TINKER_TEST)/tkbuild -builtin $(CURDIR)/tinker/lib/Tinker.tnkl -lib $(CURDIR)/tinker/lib -libs $(TINKER_LIBS) -o $(TINKER_TEST)/$$(basename $$f .tnkr).elf $$f || exit 1; \
	done

.PHONY: all run run-text run-kernel new-disk clean test-btree test-decimals test-tinker crash-log

# Keep object files made on the way to a program (make would otherwise
# delete them). Only these: a bare ".SECONDARY:" marked every file as
# in-between, so after "make clean" make could decide the old disk image
# was up to date and never rebuild the kernel and programs.
.PRECIOUS: $(BUILD)/user/%.c.o $(BUILD)/user/%.S.o $(BUILD)/obj/%.c.o $(BUILD)/obj/%.S.o

# Our font, Ada.64 and Ada.64 Mono (TrueType), built on the Mac from
# fonts/ada64 with fontTools. The first run sets up Python libraries in
# build/fontenv (see tools/font-requirements.txt). Output: build/fonts.
FONT_ENV := $(BUILD)/fontenv
FONT_SRC := $(wildcard fonts/ada64/*.py fonts/woz40/*.py fonts/estridge86/*.py fonts/estridge64/*.py fonts/kare12/*.py fonts/kare64/*.py fonts/peddle8/*.py fonts/peddle64/*.py) tools/build-fonts.py

fonts: $(BUILD)/fonts/Ada.64.ttf

$(BUILD)/fonts/Ada.64.ttf: $(FONT_SRC) $(FONT_ENV)/ok
	$(FONT_ENV)/bin/python tools/build-fonts.py $(BUILD)/fonts

$(FONT_ENV)/ok: tools/font-requirements.txt
	python3 -m venv $(FONT_ENV)
	$(FONT_ENV)/bin/pip install -q -r tools/font-requirements.txt
	touch $@

.PHONY: fonts

# Our sounds (the startup chime), built from their recipes in sounds/ by
# tools/build-sounds.py: standard WAV files, made with Python's own
# library, so nothing needs setting up. Output: build/sounds.
SOUND_SRC := $(wildcard sounds/*.py) tools/build-sounds.py

sounds: $(BUILD)/sounds/Startup.wav $(RATBAGS_SOUNDS) $(FOXCROFT_SOUNDS) $(BASTARDCAT_SOUNDS)

$(BUILD)/sounds/Startup.wav: $(SOUND_SRC)
	python3 tools/build-sounds.py $(BUILD)/sounds startup

# Ratbags' effects and jingles: one recipe each, in sounds/ratbags/.
$(BUILD)/sounds/ratbags/%.wav: sounds/ratbags/%.py tools/build-sounds.py
	python3 tools/build-sounds.py $(BUILD)/sounds/ratbags ratbags/$*

# Little Foxcroft's: the same, from sounds/foxcroft/.
$(BUILD)/sounds/foxcroft/%.wav: sounds/foxcroft/%.py tools/build-sounds.py
	python3 tools/build-sounds.py $(BUILD)/sounds/foxcroft foxcroft/$*

# Bastard Cat's: the same, from sounds/bastardcat/.
$(BUILD)/sounds/bastardcat/%.wav: sounds/bastardcat/%.py tools/build-sounds.py
	python3 tools/build-sounds.py $(BUILD)/sounds/bastardcat bastardcat/$*

.PHONY: sounds

# The people's pictures, drawn by tools/user-pictures.py (Python's own
# library only) as standard SVG files, with a preview page. Output:
# build/pictures.
PICTURE_SRC := tools/user-pictures.py

pictures: $(BUILD)/pictures/ok

$(BUILD)/pictures/ok: $(PICTURE_SRC)
	python3 tools/user-pictures.py $(BUILD)/pictures
	@touch $@

.PHONY: pictures
