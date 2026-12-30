#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------

ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

include $(DEVKITARM)/ds_rules

CURRENT_SCREEN_MODE := 3

#---------------------------------------------------------------------------------
# TARGET is the name of the output
# BUILD is the directory where object files & intermediate files will be placed
# SOURCES is a list of directories containing source code
# INCLUDES is a list of directories containing extra header files
# DATA is a list of directories containing binary files embedded using bin2o
# GRAPHICS is a list of directories containing image files to be converted with grit
# MAXMOD_SOUNDBANK contains a directory of music and sound effect files
#---------------------------------------------------------------------------------
UNIVERSAL	:=	../../universal
TARGET		:=	romsel_dsimenutheme
BUILD		:=	build
# Home guest variant: own output name and build folder (set before sdk.mk,
# which compares BUILD with the current folder). See the block further down.
HOME_GUEST ?= 0
ifeq ($(HOME_AUDIO_PROBE),1)
ifneq ($(HOME_GUEST),1)
$(error HOME_AUDIO_PROBE=1 requires HOME_GUEST=1)
endif
endif
ifeq ($(HOME_GUEST),1)
TARGET		:=	romsel_dsimenutheme-guest
BUILD		:=	build-guest
endif
# Hardware guest (stage 1b): the Home guest that draws with the console's own two 2D engines
# (graphics/draw2d.cpp) instead of the software painter; homeGuestAbi.h section 6c. Own name and folder.
HOME_GUEST_HW ?= 0
ifeq ($(HOME_GUEST_HW),1)
ifneq ($(HOME_GUEST),1)
$(error HOME_GUEST_HW=1 requires HOME_GUEST=1)
endif
TARGET		:=	romsel_dsimenutheme-guesthw
BUILD		:=	build-guesthw
endif
# Guest hello (Stage 1): HOME_GUEST=1 HOME_GUEST_HELLO=1, see the guest runtime block below.
HOME_GUEST_HELLO ?= 0
ifeq ($(HOME_GUEST_HELLO),1)
TARGET		:=	romsel_dsimenutheme-guest-hello
BUILD		:=	build-guest-hello
# HG_HELLO_CONTROL=stray|irqstack|mainstack|cachewrite builds an emulator negative
# control (a stray write into game RAM; an IRQ-stack overflow; a main-stack
# overflow; an SD read and a store into the card-cache slot past the write
# window, ABI 2.2);
# HG_HELLO_CONTROL=light builds hello without its heap self-test (the gates' guest).
ifeq ($(HG_HELLO_STRAY),1)
HG_HELLO_CONTROL := stray
endif
ifneq ($(HG_HELLO_CONTROL),)
TARGET		:=	romsel_dsimenutheme-guest-hello-$(HG_HELLO_CONTROL)
BUILD		:=	build-guest-hello-$(HG_HELLO_CONTROL)
endif
endif
# Stage 0c frame-time probe (normal menu + source/stage0/frameProbe.cpp).
STAGE0_FRAMEPROBE ?= 0
ifeq ($(STAGE0_FRAMEPROBE),1)
TARGET		:=	romsel_dsimenutheme-probe
BUILD		:=	build-probe
endif
include $(dir $(abspath $(firstword $(MAKEFILE_LIST))))../../universal/wlan_diag/sdk.mk
SOURCES		:=	source source/common source/graphics source/tool $(UNIVERSAL)/source $(UNIVERSAL)/arm9/source $(UNIVERSAL)/source/common $(UNIVERSAL)/source/processorMessages $(UNIVERSAL)/source/flashcard $(UNIVERSAL)/source/nds_loader $(UNIVERSAL)/source/tonccpy $(UNIVERSAL)/source/lodepng $(UNIVERSAL)/sdmmc/arm9/source
# WIDE_TILES=menu: the pages of wide tiles in the menu only, Home stays as it is
ifeq ($(WIDE_TILES)$(HOME_GUEST),menu1)
override WIDE_TILES :=
endif
SOURCES += $(UNIVERSAL)/lidSleep/arm9 $(if $(WIDE_TILES),$(UNIVERSAL)/source/tilepage source/pages,)
INCLUDES	:=	include source $(UNIVERSAL)/include $(UNIVERSAL)/arm9/include $(UNIVERSAL)/sdmmc/arm9/include $(UNIVERSAL)/sdmmc/arm7/include
DATA		:=	../data
GRAPHICS	:=  ../gfx
MUSIC       :=  ../music
MUSIC2      :=  ../musicShop

#---------------------------------------------------------------------------------
# Home guest build variant (Stage 0a of STUDY-A-MENU-AS-HOME.md).
#   make -C romsel_dsimenutheme guest CALICO=... DEVKITPRO=/opt/devkitpro
# links the SAME sources into the Home arena (universal/arm9/ds9_guest.ld) as
# arm9/romsel_dsimenutheme-guest.elf, in its own build-guest/ folder, and
# compiles out what cannot run while a game is paused. Each lever can be
# switched off on the command line to measure it (=0):
#   HOME_GUEST_NO_FLASHCARD   L3: DLDI space, legacy boot helper, flashcard I/O,
#                                 the menu's own .nds loaders (Home launches
#                                 through the supervisor's swap path instead)
#   HOME_GUEST_ASSETS_ON_STORAGE  L4: compiled-in assets read from NitroFS
# The normal build (HOME_GUEST unset) is byte-for-byte unaffected.
#---------------------------------------------------------------------------------
ifeq ($(HOME_GUEST),1)
HOME_GUEST_NO_FLASHCARD ?= 1
HOME_GUEST_ASSETS_ON_STORAGE ?= 1
SOURCES		+=	source/homeGuest
ifeq ($(HOME_GUEST_NO_FLASHCARD),1)
SOURCES		:=	$(filter-out $(UNIVERSAL)/source/flashcard,$(SOURCES))
endif
endif

#---------------------------------------------------------------------------------
# Guest Home runtime (Stage 1, universal/home_guest/README.md): every guest
# build links Calico in guest mode (the vendored members in home_guest/calico)
# and the guest entry, heap, service and top publisher (home_guest/runtime).
#   HOME_GUEST_HELLO=1   guest hello: source/homeGuest/hello only, no menu
#   HG_HEAP_BUDGET_BYTES header.heapBudgetBytes (ABI 2.2): the most heap the guest
#                        takes; the supervisor lends its span plus this, and the
#                        heap refuses (fail-soft) past it. The menu's measured
#                        high-water plus margin; guest hello 1 MiB.
#   HG_MIN_HEAP_BYTES    header.minHeapBytes (default: the budget)
#   HG_GUEST_FLAGS       header.flags: 1 = HGA_GUEST_F_TIMERS23 (Calico ticks)
#   HG_HARDWARE_SESSION=1  with HOME_GUEST_HW=1: the image asks for a hardware session (interface 2.5,
#                        HGA_GUEST_F_HARDWARE) and says minor 5: it starts only under a 2.5 supervisor
#                        built for it. Without it the same code says minor 4 and no flag, and starts
#                        under a 2.4 supervisor as a bring-up image (nothing puts the game's screens back).
#   HG_MENU_TWL_HEADER_MBK  the word the menu reads at 0x02FFE1A0: its own .nds
#                        header's ARM7 MBK6 setting (offset 0x1A0; ndstool 2.3.1
#                        writes 0x080037C0 for this menu)
#---------------------------------------------------------------------------------
ifeq ($(HOME_GUEST),1)
HG_DIR		:=	$(UNIVERSAL)/home_guest
ifeq ($(HOME_GUEST_HELLO),1)
SOURCES		:=	source/homeGuest/hello
DATA		:=
GRAPHICS	:=
MUSIC		:=
MUSIC2		:=
HG_HEAP_BUDGET_BYTES ?= 0x100000
endif
SOURCES		+=	$(HG_DIR)/runtime $(HG_DIR)/calico/source/nds $(HG_DIR)/calico/source/system $(HG_DIR)/calico/guest
INCLUDES	+=	$(HG_DIR)/include
# The 2 MiB cap fits the existing high write window for the qualified menu
# span; the supervisor still verifies cache-slot coverage and excludes DTCM.
# The paused-frame reservation stays inside this cap. Keep min == budget.
ifeq ($(HOME_GUEST_HW),1)
# Stage 1b: room for the 21-cover pool (1.7 MiB by navTierBytes) on top of what Home takes
# without a pool. 2 MiB, the painted guest's figure, leaves no cover pool at all (emulator, 17 Dec:
# 1,001,024 bytes free when the count is chosen, the smallest pool needs more after the reserve).
# 96 KiB more for what is drawn ahead of a press (navAhead.h). Home is made ready before the game runs, with the game's
# fast memory taken to lie at 0x02FE0000; the high range and the small low heap (512 KiB) must hold variables and heap
# there. With the 1.5 MiB low heap the window is another one than in the game, where that memory lies elsewhere, and the
# loader drops the Home that was ready: it started anew at every tap, 40 frames of blank bottom screen (sv_window.h;
# tools/home-guest/pack_guest.py refuses such an image). 208 KiB more on 25 Dec: what the variables gave back (one title of
# each banner instead of eight, the scroll reading in the drawings' room); 28 KB of that window are left.
# 12 KB less than n9 (0x38C000) as long as today's options, which can be changed while a game waits, lie in Home beside all else:
# their code takes them from the same window. Back to 0x38C000 when the pages of wide tiles have taken their place.
# 8 KB less again where Home writes for itself (HOME_WRITES=1): that code lies in the same window.
# 92 KB less with the pages of wide tiles (WIDE_TILES=1): they are loaded into a place of their own in it (source/coldTiles.cpp).
# 8 KB less again for the folder the row stands in (source/coldPages.h, "shelf").
# 84 KB less again for the second place, where the large cover and the manual run, or Settings (source/coldPages.h): their code left the image.
# 12 KB less again for what reads the pictures a program brings (ownBox.cpp), a loaded piece in Home as in the menu.
# 4 KB less again for the variables of the scene that ends a held game.
HG_HEAP_BUDGET_BYTES ?= $(if $(WIDE_TILES),0x355000,$(if $(filter 1,$(HOME_WRITES)),0x387000,0x389000))
endif
HG_HEAP_BUDGET_BYTES ?= 0x200000
HG_MIN_HEAP_BYTES ?= $(HG_HEAP_BUDGET_BYTES)
ifeq ($(HG_HARDWARE_SESSION),1)
ifneq ($(HOME_GUEST_HW),1)
$(error HG_HARDWARE_SESSION=1 needs HOME_GUEST_HW=1)
endif
# 121 = TIMERS23 + HARDWARE + LID_SLEEP (a shut lid is Home's when the loader says so: menuHomeLid*)
#      + STANDS (the hidden visit under the loader's own picture: hgScreenWords) + LENDS (hgHeap.c: more heap when it is wanted)
#      + from interface 2.9 on PAGE (the page is on its screen before Home is read: menuHome.cpp) + LOWER (the lower screen's picture at the press: quickSwapCard.h)
HG_GUEST_FLAGS ?= $(if $(filter 9,$(HG_SAYS_ABI_MINOR)),1017,121)
# What the heap takes until the first page is up, with a little room (header.heapFirstBytes).
HG_HEAP_FIRST_BYTES ?= 0xC0000
HG_SAYS_ABI_MINOR ?= 5
endif
HG_GUEST_FLAGS ?= 1
HG_HEAP_FIRST_BYTES ?= 0
HG_SAYS_ABI_MINOR ?= 4
HG_MENU_TWL_HEADER_MBK ?= 0x080037C0
HG_DEFS		:=	-DCALICO_GUEST_MODE=1 -DHG_SAYS_ABI_MINOR=$(HG_SAYS_ABI_MINOR) -DHG_MIN_HEAP_BYTES=$(HG_MIN_HEAP_BYTES) -DHG_GUEST_FLAGS=$(HG_GUEST_FLAGS) \
			-DHG_MENU_TWL_HEADER_MBK=$(HG_MENU_TWL_HEADER_MBK) -DHG_HEAP_BUDGET_BYTES=$(HG_HEAP_BUDGET_BYTES) \
			-DHG_HEAP_FIRST_BYTES=$(HG_HEAP_FIRST_BYTES)
# HG_PROFILE=1: the rig's sampling profiler (runtime/hgProfile.c); rig runs only.
# make does not track -D changes: remove build-guest/{hgStartup,hgProfile,irq_handler.32}.o around such a build.
ifeq ($(HG_PROFILE),1)
HG_DEFS		+=	-DHG_PROFILE=1
endif
endif

#---------------------------------------------------------------------------------
# options for code generation
#---------------------------------------------------------------------------------
ARCH	:=	-mthumb -mthumb-interwork

# One section per function: the link (--gc-sections, universal/arm9/*.specs)
# then leaves out each function that nothing in that program calls, where it
# could only leave out whole files before. The menu and Home each lose what
# only the other one uses. It changes no instruction of a function.
# Kept: whatever code, a table or an assembler file refers to, and the KEEP
# lines of the linker scripts (Home's header and entry, .hg_keep, .init_array).
# A function that only something OUTSIDE the program reaches (the loader, the
# ARM7, an address as a number) needs such a KEEP line: __attribute__((used))
# does not hold it here.
CFLAGS	:=	-g -Wall -O2 -ffunction-sections \
 			-march=armv5te -mtune=arm946e-s -fomit-frame-pointer\
			-ffast-math \
			$(ARCH)

# Porchlight's own updates (source/porchlight): make PORCH_UPDATES=1. The regular menu only. PORCH_TEST_KEY=1: takes updates signed with the test key,
# which everybody knows. Never in a release. Its big files are called *.twl.*: calico's linker script puts those behind everything a DS has room for, into the
# memory only a DSi has. The loader brings that part along (bootloader_menu, ARM9i), and the menu runs on nothing else.
# Under ordinary names they do not fit: calico allows a program file of 0x27c000 bytes (ds9.ld, lma9), and these are 56 KB of it.
PORCH_UPDATES ?=
PORCH_CFLAGS :=
ifeq ($(PORCH_UPDATES),1)
ifneq ($(HOME_GUEST),1)
SOURCES += source/porchlight
PORCH_CFLAGS += -DPORCH_UPDATES=1 $(if $(filter 1,$(PORCH_TEST_KEY)),-DPORCH_TEST_KEY=1,) $(if $(UPDATES_PAGE),-DPORCH_ONLINE=1)
else
PORCH_CFLAGS += -DHOME_UPDATES=1 $(if $(UPDATES_PAGE),-DPORCH_ONLINE=1)# Home has the lines of "Your DSi"; the menu does it
endif
endif

# A part of one's own (common/navHooks.h): `make NAV_HOOKS=<folder, relative to this one>` takes its hooks9.mk, which may add
# to SOURCES, INCLUDES, HOOKS_CFLAGS and HOOKS_LIBS. Unset, and in Home always: nothing of it is compiled.
NAV_HOOKS ?=
HOOKS_CFLAGS :=
HOOKS_LIBS :=
ifneq ($(NAV_HOOKS),)
ifneq ($(HOME_GUEST),1)
include $(dir $(abspath $(firstword $(MAKEFILE_LIST))))$(NAV_HOOKS)/hooks9.mk
HOOKS_CFLAGS += -DNAV_HOOKS=1
endif
endif

# Reproducible builds: when SOURCE_DATE_EPOCH is set, GCC already honours it for
# __DATE__/__TIME__, and these prefix-map flags strip the absolute build directory
# out of __FILE__ (assert messages etc.) and out of the DWARF source paths, so two
# clean builds in different directories are byte-identical. A single
# -ffile-prefix-map cannot cover two unrelated roots, so we map every source
# directory to its own relative path (relative to the arm9 tree, which is where
# the compiler runs). The compiling (inner) make runs with CURDIR = <arm9>/<build>,
# so that source root is one directory up; the outer make (which only spawns the
# inner one) uses its own CURDIR. Without SOURCE_DATE_EPOCH the flags are empty
# and the build behaves exactly as before.
ifeq ($(BUILD),$(notdir $(CURDIR)))
# CURDIR is <arm9>/<build>; make does not collapse the ".." in "$(CURDIR)/..",
# so strip the trailing build dir to match the clean <arm9>/... VPATH paths.
REPRO_ROOT := $(patsubst %/$(BUILD),%,$(CURDIR))
else
REPRO_ROOT := $(CURDIR)
endif
ifneq ($(SOURCE_DATE_EPOCH),)
REPRO_FLAGS := $(foreach dir,$(SOURCES),-ffile-prefix-map=$(REPRO_ROOT)/$(dir)=$(dir) -fmacro-prefix-map=$(REPRO_ROOT)/$(dir)=$(dir))
endif

CFLAGS		+=	$(REPRO_FLAGS) $(HOOKS_CFLAGS) $(PORCH_CFLAGS) $(INCLUDE) -DARM9 -DSTANDALONE -DCURRENT_SCREEN_MODE=$(CURRENT_SCREEN_MODE)

# SELECT sheet: owner-selected Glide (1); preserve Spring (2) and legacy (0).
NAV_SELECT_SHEET ?= 1
CFLAGS += -DNAV_SELECT_SHEET=$(NAV_SELECT_SHEET)

# Drawing lane, test builds only: log each frame's sprite load to spare video memory (graphics/draw2d.cpp)
# and count the lowest free heap (graphics/d2TestLog.cpp).
ifeq ($(D2_LIMITS),1)
CFLAGS += -DD2_LIMITS=1
PROBEWRAP += -Wl,--wrap=_malloc_r,--wrap=_free_r,--wrap=_realloc_r,--wrap=_calloc_r,--wrap=_memalign_r
endif
# Test build (make D2_OWNER_CONTROL=1): the icon queue's window as the 3D drawing had it, and every tile's
# icon shown whatever its slot holds; d2Stats.ownerWrong counts the sprite-frames the product build hides.
ifeq ($(D2_OWNER_CONTROL),1)
CFLAGS += -DD2_OWNER_CONTROL=1
endif
# What of the menu makes the pictures of the prepared theme: its decoders and its own pictures and fonts. An update that changes
# none of it leaves the prepared theme as it is (source/graphics/themePackIo.cpp).
MAKERS := $(addprefix source/graphics/,Texture.cpp Texture.h paletteEffects.cpp paletteEffects.h FontGraphic.cpp FontGraphic.h fontMapRead.h fontTileBlocks.h themePack.h themePackIo.cpp) source/tool/colortool.h \
	$(UNIVERSAL)/source/lodepng/lodepng.cpp $(UNIVERSAL)/include/common/lodepng.h ../nitrofiles/themes ../nitrofiles/graphics/font
$(foreach f,$(MAKERS),$(if $(wildcard $(REPRO_ROOT)/$(f)),,$(error MAKERS: $(f) is not there)))
THEME_MAKERS := $(shell cd $(REPRO_ROOT) && find $(MAKERS) -type f | LC_ALL=C sort | while read -r f; do echo "$$f"; cat "$$f"; done | cksum | cut -d' ' -f1)
CFLAGS += -DTHEME_MAKERS=$(THEME_MAKERS)u
# Shipping suggestions-first keyboard. Set 0 for a clean rollback build.
NAV_RENAME_PROTOTYPE ?= 1
# Home has the folder's sheet, also where it writes nothing itself (after a Close, navRenameFolderMenu): then the keyboard and the writing are the menu's alone.
ifeq ($(HOME_GUEST),1)
HOME_WRITES ?= 0
CFLAGS += -DHOME_WRITES=$(HOME_WRITES)
# After a Close the launch voice sounds at the click, out of Home and on through the start (hgVoice7.h). VOICE_AT_CLICK=0: when the start has
# taken the sound over, as before; should it be silent or crackle on a console. Build Home anew when this changes.
VOICE_AT_CLICK ?= 1
CFLAGS += -DVOICE_AT_CLICK=$(VOICE_AT_CLICK)
endif
CFLAGS += -DNAV_RENAME_PROTOTYPE=$(NAV_RENAME_PROTOTYPE)

ifeq ($(STAGE0_FRAMEPROBE),1)
CFLAGS += -DSTAGE0_FRAMEPROBE=1
SOURCES += source/stage0 source/homeGuest
PROBEWRAP := -Wl,--wrap=irqSet,--wrap=threadIrqWait,--wrap=scanKeys,--wrap=keysDown,--wrap=keysHeld,--wrap=keysUp,--wrap=keysDownRepeat,--wrap=keysCurrent
endif
# The pictures of boot.nds stay on until the menu's first page (source/startPicture.h). The regular menu only, off by default.
# make does not track -D changes: a build with it wants fresh objects.
ifneq ($(HOME_GUEST),1)
SOURCES += $(if $(START_PICTURE),start-picture/porch,)
CFLAGS := $(if $(START_PICTURE),-DSTART_PICTURE -DPORCH_GOES_ON -I$(REPRO_ROOT)/start-picture -I$(REPRO_ROOT)/start-picture/porch,) $(CFLAGS)
endif
# Test images only (emulator, never a card): the regular menu and Home at a console's speeds, processor and card.
CFLAGS += $(if $(NAV_LAUNCH_CARD),-DNAV_LAUNCH_CARD=$(NAV_LAUNCH_CARD),)   # 0: a start as it was until Dec 2026 (graphics/launchCard.h)
CFLAGS += $(if $(WIDE_TILES),-DWIDE_TILES,) $(if $(TILE_COUNTS),-DTILE_COUNTS,) $(if $(TILE_TESTS),-DTILE_TESTS,)   # the page of wide tiles. TILE_COUNTS=1: with its counters; TILE_TESTS=1: with its test pages behind SELECT in Details (graphics/tilePageMenu.h), 9 KB and what only they call
# START_PAD=n: n bytes nobody reads at the menu's end, when tools/start-room.py asks for them
CFLAGS += $(if $(START_PAD),-DSTART_PAD=$(START_PAD),)
CFLAGS += $(if $(NAV_TEST_SLOW),-DNAV_TEST_SLOW=$(NAV_TEST_SLOW),) $(if $(NAV_TEST_CARD),-DNAV_TEST_CARD=$(NAV_TEST_CARD),) $(if $(NAV_TEST_FAULT),-DNAV_TEST_FAULT=$(NAV_TEST_FAULT),) $(if $(THEME_TRIAL),-DTHEME_TRIAL,) $(if $(START_PICTURE_NO_ROOM),-DSTART_PICTURE_NO_ROOM,)
# QUICK_SWAP=1: more than one game open, hopping between them from Home (quickSwapPile.h). 2: trial, without the loader's part.
CFLAGS += $(if $(QUICK_SWAP),-DQUICK_SWAP=$(QUICK_SWAP),) $(if $(QUICK_SWAP_START),-DQUICK_SWAP_START=$(QUICK_SWAP_START),)
ifeq ($(HOME_GUEST),1)
CFLAGS += -DHOME_GUEST=1 -DHOME_GUEST_NO_FLASHCARD=$(HOME_GUEST_NO_FLASHCARD) -DHOME_GUEST_ASSETS_ON_STORAGE=$(HOME_GUEST_ASSETS_ON_STORAGE)
# Who draws in a guest: HG_PAINTED = the software painter (hgGl2d, hgVideo, hgCompose) into frames for
# present(); HOME_GUEST_HW = the menu's own drawing on the real screen hardware. Exactly one of the two.
ifeq ($(HOME_GUEST_HW),1)
CFLAGS += -DHOME_GUEST_HW=1
else
CFLAGS += -DHG_PAINTED=1
endif
CFLAGS += $(if $(filter 1,$(HOME_AUDIO_PROBE)),-DHOME_AUDIO_PROBE=1,)
# Test images only (emulator, never a card): a refused memory request that many vertical blanks into a visit.
# make does not track -D changes: touch source/main.cpp around such a build.
CFLAGS += $(if $(HG_TEST_REFUSE_AT),-DHG_TEST_REFUSE_AT=$(HG_TEST_REFUSE_AT),) $(if $(HG_TEST_PASS_LINES),-DHG_TEST_PASS_LINES=$(HG_TEST_PASS_LINES),) $(if $(HG_TEST_SCROLL_PLANT),-DHG_TEST_SCROLL_PLANT=$(HG_TEST_SCROLL_PLANT),) $(if $(HG_FS_CACHE_PAGES),-DHG_FS_CACHE_PAGES=$(HG_FS_CACHE_PAGES),) $(if $(HG_FS_CACHE_SECTORS),-DHG_FS_CACHE_SECTORS=$(HG_FS_CACHE_SECTORS),)
# Test images only (emulator, never a card): one forbidden hardware write planted in a hardware guest, for the
# write watch and the image check (hgHwPlant.h; kinds 0-14). Touch source/main.cpp around such a build as well.
CFLAGS += $(if $(HG_HW_PLANT),-DHG_HW_PLANT=$(HG_HW_PLANT),) $(if $(ENDING_TIMES),-DENDING_TIMES=1,) $(if $(GAME_COVER_TEST_NO_ROOM),-DGAME_COVER_TEST_NO_ROOM=1,) $(if $(HG_TEST_KEEP_STANDIN),-DHG_TEST_KEEP_STANDIN=$(HG_TEST_KEEP_STANDIN),) $(if $(HG_TEST_KEEP_NOSUM),-DHG_TEST_KEEP_NOSUM=1,)
CFLAGS += $(HG_DEFS)
# Every guest translation unit sees homeGuestFixed.h first: it replaces libnds'
# fixed PersonalData and defines the HG_* forms the fixed-address sites use.
# Then homeGuestVideo.h: the display hardware the menu's code sees in a guest
# is RAM (Stage 2; the Home display backend renders it).
CFLAGS += -include common/homeGuestFixed.h -include common/homeGuestVideo.h
ifneq ($(HG_HELLO_CONTROL),)
CFLAGS += -DHG_HELLO_CONTROL_$(HG_HELLO_CONTROL)=1
endif
# The whole-menu guest retains the exact captured picture before start-up
# (hgStartup.c, hgEntryCapture); guest hello draws its own.
ifneq ($(HOME_GUEST_HELLO),1)
# (not a hardware guest: no game picture is captured for it and it never calls present())
CFLAGS += $(if $(filter 1,$(HOME_GUEST_HW)),,-DHG_ENTRY_BEAT=1) -DHOME_GUEST_MENU=1
HG_DEFS += -DHOME_GUEST_MENU=1
endif
endif
# Emulator frame-time probe (source/renderProbe.cpp): `make RENDER_PROBE=1` is
# the normal menu plus a per-frame timer the emulator rig reads out of a
# savestate. It presses nothing and writes nothing. Off (and absent) by default.
RENDER_PROBE ?= 0
ifeq ($(RENDER_PROBE),1)
CFLAGS += -DRENDER_PROBE=1
PROBEWRAP += -Wl,--wrap=irqSet,--wrap=threadIrqWait
endif

# HUD spec step 7: `make MENU_POWER_TAP_REPLY=1` builds the POWER-tap reply
# (navPowerReply.h, universal/include/common/powerTapReply.h).
# ON by default since v59e36 (the test DSi, 2026-09-23: the accepted reply was never in
# a card build because no cut passed the flag). MENU_POWER_TAP_REPLY=0 turns it off.
ifneq ($(HOME_GUEST),1)
MENU_POWER_TAP_REPLY ?= 1
else ifeq ($(HOME_GUEST_HW)$(WIDE_TILES),11)
MENU_POWER_TAP_REPLY ?= 1
endif
ifeq ($(MENU_POWER_TAP_REPLY),1)
CFLAGS += -DMENU_POWER_TAP_REPLY=1
endif

# Crash records (lane G6, source/navCrashRecord.cpp): `make CRASH_TEST_KEYS=1`
# builds a DEBUG image that crashes on purpose when L+R+SELECT+DOWN are held at
# boot, to check the record end to end on a console. Never in a card build.
CRASH_TEST_KEYS ?= 0
ifeq ($(CRASH_TEST_KEYS),1)
CFLAGS += -DCRASH_TEST_KEYS=1
endif

# -fpermissive: modern libnds's own nds/arm9/exceptions.h has a real,
# confirmed C-vs-C++-linkage mismatch inside setExceptionHandler() itself
# (EXCEPTION_VECTOR = __libnds_excpt assigns a locally-declared, C++-
# linkage `void __libnds_excpt(void)` to the extern-"C"-linked VoidFn
# type) - a bug in the installed, third-party header, not in this
# project's own code. -fpermissive is the standard, well-known devkitPro
# remedy for this exact class of header issue; it is a broad relaxation
# (downgrades this whole file's strict-conformance errors of this kind to
# warnings), not a narrow one, since C++ has no per-header way to silence
# just this one conversion - flagged here rather than silently added.
# Chosen per-kind cameras are the default; 1 restores Today for diagnosis.
NAV_SHARED_CAMERA ?= 0
CFLAGS += -DNAV_SHARED_CAMERA=$(NAV_SHARED_CAMERA)

CXXFLAGS	:= $(CFLAGS) -fno-rtti -fno-exceptions -std=gnu++17 -fpermissive

ASFLAGS	:=	-g $(ARCH) $(INCLUDE)
ifneq ($(HOME_GUEST),1)
ASFLAGS	+=	$(if $(START_PICTURE),-DSTART_PICTURE,)
endif
ifeq ($(HOME_GUEST),1)
ASFLAGS	+=	-march=armv5te -mtune=arm946e-s -DHOME_GUEST=1 $(HG_DEFS)
endif
# FSWRAP: every newlib/libfat entry point that can change what a folder listing
# says, so the RAM listings hear about each write whoever makes it - see
# source/navFsHooks.cpp. Dropping a flag here while its wrapper stays is a link
# error (the wrapper names __real_<symbol>), never a silent stale listing.
FSWRAP	:=	-Wl,--wrap=_open_r,--wrap=_unlink_r,--wrap=_rename_r,--wrap=_rmdir_r,--wrap=rmdir,--wrap=mkdir,--wrap=FAT_setAttr,--wrap=_stat_r
ifeq ($(HOME_GUEST),1)
LDSPECS	:=	ds_arm9_guest.specs
COLDLD	:=	cold_pages_guest.ld
else
LDSPECS	:=	ds_arm9_menu.specs
COLDLD	:=	cold_pages_ds9.ld
# The start page: out of the program file, read before the menu begins (start_page_ds9.ld)
STARTLD	:=	-Wl,-T,../start_page_ds9.ld
endif
# The interrupt stack. Calico runs every interrupt handler in IRQ mode on its
# IRQ stack, and its ds9.ld gives that stack 256 bytes of DTCM
# (0x02FF3E80-0x02FF3F80), directly above the main thread's stack. This menu's
# VBlank handler needs 480-560 bytes on every frame, 1,504 measured in macro
# mode and 1,824 at worst (the macro clock is formatted from VBlank), so it
# wrote into the top of the main stack on nine frames in ten. Keep __sp_irq
# where Calico puts it - so the SVC stack and the BIOS IRQ words at DTCM+3FF8h
# stay put - and start the main stack IRQ_STACK_SIZE bytes lower (it keeps
# 13,344 bytes; its deepest measured use is 10,488). It was 0x900 until the
# folder toss put its row of 512 bytes next to the main stack: the 64 bytes
# come from here, where 1,824 and the guard's 256 to spare still fit.
# tools/host-tests/irq_stack_guard.py holds both numbers. Not for the Home
# guest, whose ds9_guest.ld places its own stacks.
IRQ_STACK_SIZE	:=	0x8c0
# source/navNoMemory.cpp counts every refused memory request for the crash
# record. Menu only: the file is empty in the Home guest.
ifneq ($(HOME_GUEST),1)
MEMWRAP	:=	-Wl,--wrap=_malloc_r
endif
ifneq ($(HOME_GUEST),1)
IRQSTACK	:=	'-Wl,--defsym=__sp_irq=ORIGIN(dtcm)+LENGTH(dtcm)+0x100,--defsym=__sp_usr=__sp_irq-$(IRQ_STACK_SIZE)'
endif
ifneq ($(HOME_GUEST),1)
# the menu begins with both screens white (source/menuEntry.s), or in one colour (source/homePaper.c)
IRQSTACK	+=	-Wl,-e,menuEntry,--wrap=pmInit,--wrap=systemStartup
endif
# The ways into the pages of wide tiles, which Home loads (source/coldTiles.cpp).
ifeq ($(HOME_GUEST)$(HOME_GUEST_HW)$(WIDE_TILES),111)
TILEDOORS := _Z7pageSay3SaySt17basic_string_viewIcSt11char_traitsIcEES3_St8functionIF6TileGovEE \
	_Z7pageWhyRKN10NavFileOps7RefusalE \
	_Z8pageNewsRKN10NavFileOps8RecoveryESt17basic_string_viewIcSt11char_traitsIcEE \
	_Z11pageNoStart3Sayib \
	_Z9pageLeaveSt17basic_string_viewIcSt11char_traitsIcEES2_RK8LastSaveSt8functionIF6TileGovEE \
	_Z9pageFirstSt17basic_string_viewIcSt11char_traitsIcEEbRK8LastSaveSt8functionIF6TileGovEE \
	_Z10pageChoiceSt17basic_string_viewIcSt11char_traitsIcEES2_St16initializer_listIS2_ESt8functionIF6TileGoiEE \
	_Z10pageRemoveSt17basic_string_viewIcSt11char_traitsIcEES2_S2_bSt8functionIFSt10unique_ptrI9TileSheetSt14default_deleteIS5_EEvEE \
	_Z8pageShowSt10unique_ptrI9TileSheetSt14default_deleteIS0_EEibPFvvE \
	_ZN9TilePages4openESt10unique_ptrI9TileSheetSt14default_deleteIS1_EEi \
	_Z9gameTilesRKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEES6_PbS7_ \
	_ZN9TilePages4passEv \
	_ZN9TilePages6isOpenEv \
	_ZN8TilePage6standsEv \
	_ZN9TilePages4dropEv \
	_Z14gameTilesAheadRKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEES6_ \
	_Z11tilePagePadj \
	_Z13tilePageSinksv \
	_Z13tilePageFrameRb \
	_Z13tilePageHoldsv \
	_Z13tilePageBlankv \
	_Z11tilePageIsrv \
	_ZN9WritePage4keysEjjii \
	_ZN9WritePage5sceneER9TileScene \
	_ZNK9WritePage3rowEi \
	_ZN7YourDsi4showEv \
	_Z11folderTilesRKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEERSt10unique_ptrIN10NavFileOps7OutcomeESt14default_deleteIS9_EE \
	_Z17folderTilesForgetv \
	_Z16folderTilesAheadRKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEE \
	_ZN10CheatPages5aheadERKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEE \
	_ZN10CheatPages2onERKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEE \
	_ZN10CheatPages4pageERKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEENS1_IDsS2_IDsESaIDsEEE \
	_ZN10CheatPages6forgetEv \
	_Z11optionsPageNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEENS0_IDsS1_IDsESaIDsEEE \
	_Z13boxAboveTherev \
	_Z14boxAboveBeginsv \
	_Z8boxAbovev \
	_Z12boxAboveEndsb \
	_ZN7BoxPage4pageENSt7__cxx1112basic_stringIDsSt11char_traitsIDsESaIDsEEES5_bb \
	_Z14navInFolderRowv \
	_Z20navInFolderThemeCamev \
	_Z17navInFolderStandsv \
	_Z16navInFolderNamedv \
	_Z16navInFolderCountv \
	_Z17navInFolderLiftedb \
	_Z16navInFolderFronti \
	_Z16navInFolderAheadRKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEEi \
	_Z21navInFolderAheadStaysv \
	_Z17navInFolderBehindiiii \
	_Z16gameCoverInspectRKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEEbj \
	_Z17gameManualInspectRKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEEj15GameManualWords \
	_Z15gameManualAheadRKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEE \
	_Z21gameCoverMemoryReportPv \
	_Z16gameManualVBlankb \
	_Z15gameManualTurnsv \
	_Z16gameManualBesidei \
	_Z19navSelectViewVBlankv \
	_Z18navSelectViewEarlyv \
	_Z16navSelectViewEndPFvvEb \
	_Z18navSelectViewTouchii \
	_Z20navSelectViewObservejRKN6NavArb6IntentE \
	_Z19navSelectViewReportPv \
	_Z13homeEndingAskRKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEES6_ \
	_Z14homeEndingStepv \
	_Z15homeEndingWholev \
	_Z16homeEndingCancelv \
	_Z15homeEndingRestsv \
	_Z14homeEndingPlayPFvbbEPFbvEPFvPKcE \
	_Z15homeEndingStaysv \
	_Z17homeEndingPutBackv \
	_Z15homeEndingAheadi \
	_Z15homeEndingAheadv \
	_Z19homeEndingAheadDropv \
	_Z14homeEndingBackv \
	_Z16homeEndingVBlankv \
	_Z10coverSheetNSt7__cxx1112basic_stringIDsSt11char_traitsIDsESaIDsEEES4_NS0_IcS1_IcESaIcEEEj \
	_Z10coverAboveR9CoverPagePFvvE \
	_Z10coverLooksRKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEEj \
	_Z12coverLooksOnj \
	_Z14coverLooksAwayv \
	_Z10coverFramev \
	_ZN9CoverPage4keysEjjii \
	_ZN9CoverPage5sceneER9TileScene \
	_Z13homeEndingHopRKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEES6_PK14HomeEndingGone \
	_Z12quickSwapRunv \
	_Z14quickSwapToRowv \
	_Z14quickSwapReadyv \
	_Z14quickSwapAheadRKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEEb \
	_Z13quickSwapGonev \
	_Z14quickSwapStandv \
	_Z12themeLookNowv \
	_Z17themeLookHomeMakeRK9TileThemeR8TileKeptPv \
	_ZN8HomePage8settingsEv \
	_ZN8HomePage6manualEv
comma := ,
TILEWRAP := $(addprefix -Wl$(comma)--wrap=,$(TILEDOORS))
endif
# Cold pages (source/coldPages.h): an INSERT script on top of the specs' own
# linker script. The link runs in $(BUILD), one folder below this Makefile.
LDFLAGS	=	-specs=../$(UNIVERSAL)/arm9/$(LDSPECS) -Wl,-T,../$(COLDLD) $(STARTLD) -g $(ARCH) -Wl,-Map,$(notdir $*.map) -Wl,--wrap=svcCpuSet $(FSWRAP) $(TILEWRAP) $(MEMWRAP) $(PROBEWRAP) $(IRQSTACK)
ifeq ($(HOME_GUEST_HELLO),1)
# guest hello links none of the menu, so none of the menu's own wrappers and no cold pages
LDFLAGS	=	-specs=../$(UNIVERSAL)/arm9/$(LDSPECS) -g $(ARCH) -Wl,-Map,$(notdir $*.map)
endif

#---------------------------------------------------------------------------------
# any extra libraries we wish to link with the project (order is important)
#---------------------------------------------------------------------------------
LIBS	:= 	$(HOOKS_LIBS) -lfat -lmm9 -lnds9
ifeq ($(HOME_GUEST_HELLO),1)
LIBS	:= 	-lnds9
endif
 
 
#---------------------------------------------------------------------------------
# list of directories containing libraries, this must be the top level containing
# include and lib
#---------------------------------------------------------------------------------
LIBDIRS	:=	$(CURDIR) ../ $(LIBNDS)

#---------------------------------------------------------------------------------
# no real need to edit anything past this point unless you need to add additional
# rules for different file extensions
#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------

export OUTPUT	:=	$(CURDIR)/$(TARGET)

export AUDIOFILES	:=	$(foreach dir,$(notdir $(wildcard $(MUSIC)/*.*)),$(CURDIR)/$(MUSIC)/$(dir))
export AUDIOFILES2	:=	$(foreach dir,$(notdir $(wildcard $(MUSIC2)/*.*)),$(CURDIR)/$(MUSIC2)/$(dir))

export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir)) \
					$(foreach dir,$(DATA),$(CURDIR)/$(dir)) \
					$(foreach dir,$(GRAPHICS),$(CURDIR)/$(dir))

export DEPSDIR	:=	$(CURDIR)/$(BUILD)

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
BMPFILES	:=	$(foreach dir,$(GRAPHICS),$(notdir $(wildcard $(dir)/*.bmp)))
PNGFILES	:=	$(foreach dir,$(GRAPHICS),$(notdir $(wildcard $(dir)/*.png)))
SFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
BINFILES	:=	$(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.*)))

#---------------------------------------------------------------------------------
# use CXX for linking C++ projects, CC for standard C
#---------------------------------------------------------------------------------
ifeq ($(strip $(CPPFILES)),)
#---------------------------------------------------------------------------------
	export LD	:=	$(CC)
#---------------------------------------------------------------------------------
else
#---------------------------------------------------------------------------------
	export LD	:=	$(CXX)
#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------

export OFILES	:=	$(addsuffix .o,$(BINFILES)) \
					$(BMPFILES:.bmp=.o) \
					$(PNGFILES:.png=.o) \
					$(CPPFILES:.cpp=.o) \
					$(CFILES:.c=.o) \
					$(SFILES:.s=.o)

# L3 (guest only): the DLDI space, the legacy boot helper and the menu's own
# .nds loaders. Launching from Home goes through the supervisor (study 4g).
ifeq ($(HOME_GUEST),1)
ifeq ($(HOME_GUEST_NO_FLASHCARD),1)
export OFILES	:=	$(filter-out my_dldi.o dldi_internal.o nds_loader_arm9.o nds_bootstrap_loader.o,$(OFILES))
endif
# Modules whose every line drives what the paused game owns, never linked into
# a guest; source/homeGuest/guestOff.cpp stands in for their entry points:
#   my_gurumeditation.o  the exception screen (libnds writes 0x02FFFD9C)
#   my_rumble.o          the GBA-slot rumble pak (0x08000000..)
#   reset_compat.o       resetARM7 (writes 0x02FFFE34, signals the menu's ARM7)
#   DSpicoLauncher.o     the Pico loader launch (maps VRAM C/D to the ARM7)
export OFILES	:=	$(filter-out my_gurumeditation.o my_rumble.o reset_compat.o DSpicoLauncher.o,$(OFILES))
# The menu's out-of-memory stop (source/navNoMemory.cpp) is empty in a guest;
# it is left out of the link as well, so the guest's bytes do not change with
# it (one more object file, even an empty one, reorders the linker's stubs).
export OFILES	:=	$(filter-out navNoMemory.o,$(OFILES))
# A hardware guest has no painter and no stand-ins for the library's sprite and layer code.
ifeq ($(HOME_GUEST_HW),1)
export OFILES	:=	$(filter-out hgGl2d.o hgCompose.o hgVideo.o guestVideoStubs.o,$(OFILES))
else
export OFILES	:=	$(filter-out hgCopy.o hgHwVisit.o,$(OFILES))
endif
endif
# A guest's first stand-in motion frame, drawn at build time from
# helloScene.cpp (tools/home-guest/make_hello_first_frame.py): with no capture
# of the paused game the supervisor shows it itself on the frame after the
# press (header.firstFrame = hgGuestFirstFrame, ABI 2.2). The whole-menu guest
# uses the same designed beat as guest hello until Home's own entry design.
ifeq ($(HOME_GUEST),1)
# (not a hardware guest: its screens are full black from the tap until Home brings its own picture up)
ifneq ($(HOME_GUEST_HW),1)
export OFILES	+=	helloFirstFrame.o
endif
endif

# Whole objects in cold pages carry weak standard-library templates also emitted by
# resident files. Link them last so the shared resident copy wins COMDAT selection.
ifneq ($(HOME_GUEST_HELLO),1)
TILE_OBJECTS := tilePage.o tilePages.o tileLook.o tileAsk.o tileText.o tileTextPage.o tilePageMenu.o themeLook.o pageAsk.o pageButtons.o pageWords.o pageGame.o pageGameMenu.o pageNews.o pageUpdate.o pageYourDsi.o pageYourDsiMenu.o pageThemes.o pageLanguages.o pageCheats.o plainCheats.o pageOptions.o pageOptionsMenu.o pageFolder.o pageFolderMenu.o writePage.o writePageMenu.o writeName.o
export OFILES := $(filter-out navFolderPopWhole.o ownBox.o gameOverview.o $(TILE_OBJECTS),$(OFILES)) $(filter $(TILE_OBJECTS),$(OFILES)) ownBox.o gameOverview.o navFolderPopWhole.o
# The large cover and the manual, how a held game ends, quick swap's page and Settings are loaded in Home (source/coldPages.h, ColdPageCover, ColdPageScene, ColdPageChoice, ColdPageSettings): last of all, for the same reason.
ifeq ($(HOME_GUEST)$(HOME_GUEST_HW)$(WIDE_TILES),111)
export OFILES := $(filter-out coverPage.o coverAbove.o quickSwapPage.o homeEnding.o gameCover.o homeSettings.o homeManual.o themeLookHome.o,$(OFILES)) coverPage.o coverAbove.o $(filter quickSwapPage.o,$(OFILES)) homeEnding.o gameCover.o homeSettings.o homeManual.o themeLookHome.o
endif
# The work on files is taken from the file that is built for size (cold_pages_guest.ld, "files"): of equal functions the first one counts.
ifeq ($(HOME_GUEST)$(HOME_WRITES),11)
export OFILES := navFileOpsMenu.o $(filter-out navFileOpsMenu.o,$(OFILES))
endif
endif

export INCLUDE	:=	$(foreach dir,$(INCLUDES),-iquote $(CURDIR)/$(dir)) \
					$(foreach dir,$(LIBDIRS),-I$(dir)/include) \
					-I$(CURDIR)/$(BUILD)

export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib)


export OUTPUT	:=	$(CURDIR)/$(TARGET)

.PHONY: $(BUILD) clean

all : $(BUILD)

#---------------------------------------------------------------------------------
$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile
	@python3 $(CURDIR)/../../tools/cold-pages/pack-cold-pages.py $(OUTPUT).elf $(CURDIR)/$(BUILD)/cold
	$(if $(filter 1,$(HOME_GUEST)),,@python3 $(CURDIR)/../../tools/cold-pages/start-page-check.py $(OUTPUT).elf)
	$(if $(filter 111,$(HOME_GUEST)$(HOME_GUEST_HW)$(WIDE_TILES)),@python3 $(CURDIR)/../../tools/cold-pages/cold-cross.py $(OUTPUT).elf)
	$(if $(START_PICTURE),$(if $(filter 1,$(HOME_GUEST)),,@python3 $(CURDIR)/../../tools/start-room.py $(OUTPUT).elf))
#---------------------------------------------------------------------------------
clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).elf $(TARGET).nds *.bin 

#---------------------------------------------------------------------------------
else

DEPENDS	:=	$(OFILES:.o=.d)

# Files with cold pages (source/coldPages.h): one section per function and per
# constant, so each cold function's jump tables go into its page with it.
COLDPAGE_OBJECTS := perGameSettings.o gameOverview.o homeSettings.o cheat.o ownBox.o themeLookHome.o
$(COLDPAGE_OBJECTS): CXXFLAGS += -ffunction-sections -fdata-sections

# Home has the folder twice (source/navFolderPopGate.cpp): the small one under a name of its own, and the menu's, a page far below the image.
ifeq ($(HOME_GUEST_HW),1)
navFolderPop.o: CXXFLAGS += -DNavFolderPop=NavFolderPopSmall
# No jump tables in the page: their helper is a short call, and the bridge the linker lays for it would make the page part of the image.
navFolderPopGate.o navFolderPopWhole.o: CXXFLAGS += -mlong-calls -fno-jump-tables
# The page clears its room and then makes the object there. By the language's rules what lay there before is dead, so GCC left the
# clearing out and the first folder was drawn from the closed game's code.
navFolderPopWhole.o: CXXFLAGS += -fno-lifetime-dse
endif
ifeq ($(HOME_GUEST),1)
quickSwapPage.o: CXXFLAGS += -fdata-sections
endif

# One section per table as well, where a table alone kept unused code in:
# lodepng.o the PNG writer (neither program writes a PNG), main.o and
# homeSwitch.o the start-up and the launch hand-over that Home never runs,
# navStatusArt.o the pictures of linked computers (Home needs only the colours).
# Not for the files that draw: each variable then gets an address of its own
# in the code, which makes those functions longer.
lodepng.o main.o homeSwitch.o navStatusArt.o: CXXFLAGS += -fdata-sections
# The jump tables of SELECT's list go with it (source/coldPages.h, ColdPageList).
ifeq ($(HOME_GUEST)$(HOME_GUEST_HW)$(WIDE_TILES),111)
fileBrowse.o navSelectSheetView.o navLibrary.o: CXXFLAGS += -fdata-sections
endif

wlanManager9.o wlanSnapshot9.o: CFLAGS := -g -Wall -O2 -DNDEBUG -march=armv5te -mtune=arm946e-s -marm -ffunction-sections -fdata-sections $(REPRO_FLAGS) $(INCLUDE) -DARM9

# A program's own box pictures, dot by dot; and with single functions as ARM code the compiler (16.1) breaks down over include/navPng.h.
# For size: a picture is read once, then its box is kept on the card, and the menu's room is short (-O2: some 7 KB more).
# Long calls: a page may hold no branch helper of the linker's (ARM code to Thumb), it would make the whole page part of the program (pack-cold-pages.py refuses that).
ownBox.o: CXXFLAGS += -Os -marm -mlong-calls

# Vendored Calico (universal/home_guest/calico): the flags libcalico_ds9.a was
# built with (its DWARF producer string), plus guest mode.
ifeq ($(HOME_GUEST),1)
newlib_syscalls.o: CFLAGS := -g -O2 -std=gnu23 -march=armv5te -mtune=arm946e-s -marm -ffunction-sections -fdata-sections -Wall -Werror $(INCLUDE) -DARM9 -DCALICO_GUEST_MODE=1
endif

# The two files of Home for the second processor (header.pen7): its own instruction set, and small.
hgPen7.o hgVoice7.o: CFLAGS := -g -Wall -Os -mthumb -mthumb-interwork -march=armv4t -mtune=arm7tdmi -fomit-frame-pointer -ffunction-sections -fdata-sections $(REPRO_FLAGS) $(INCLUDE)

# Cold, journalled file operations fit within the DS-mode image too. Do not
# change the flags of the browser, carry motion or renderers to make room.
# Quick swap's painter: long multiplications by the thousand, which the short instructions only have as calls.
quickSwapPile.o: CXXFLAGS += -march=armv5te -mtune=arm946e-s -marm
navFileOpsMenu.o navFileOpsCard.o navGameTitle.o: CXXFLAGS += -Os
navRenamePrototype.o: CXXFLAGS += -Os
writeName.o writePageMenu.o pageFolderMenu.o pageNews.o tileText.o coverPage.o: CXXFLAGS += -Os
# Home: what a page does between two presses, never what the vertical blank or a movement calls (tilePage.o, tilePageMenu.o, tileLook.o, writePage.o stay).
ifeq ($(HOME_GUEST),1)
tilePages.o tileAsk.o tileTextPage.o themeLook.o pageAsk.o pageButtons.o pageGame.o pageGameMenu.o pageOptions.o pageOptionsMenu.o pageCheats.o plainCheats.o \
	pageYourDsi.o pageYourDsiMenu.o pageThemes.o pageLanguages.o pageFolder.o coldTiles.o: CXXFLAGS += -Os
# Fit the after-Close reply without changing animation, sound or interrupt code.
lodepng.o navPowerReply.o ndsheaderbanner.o: CXXFLAGS += -Os
# and what a list or a page does when it is opened or left
navUndo.o navGames.o navLetters.o navFolderPreview.o menuHome.o encryption.o navFolderContents.o cardStart.o: CXXFLAGS += -Os
# what the card is asked at the start and when something is kept, the theme's pictures at the start; and the state of the box's layer (its rows say -O2 themselves)
homeNotes.o Texture.o topBox.o: CXXFLAGS += -Os
# what a start asks for while the menu only waits (the player, the game's icon, the paper)
gameWait.o: CXXFLAGS += -Os
# and what opens the theme's files
nitrofs.o: CFLAGS += -Os
endif
# Built for size: files that run at the start, when settings are read or written,
# on a settings page, when a folder is listed or when a game is handed over -
# never while something moves. Smaller also means less to read at every start.
# Not here although they are large, because the row, a page turn or a fade calls
# them: fontHandler.o, navCatalogue.o, navGameIdentity.o, iconTitle.o, sound.o.
# Nor themePackIo.o: it sums every word of the theme's pictures at every start,
# and with -Os the first picture came 2 refreshes later (emulator, 24 Dec 2026).
SIZE_OBJECTS := homeSettings.o homePage.o homePageSettings.o language.o twlmenusettings.o main.o perGameSettings.o inifile.o ThemeConfig.o bootstrapsettings.o \
	themefilenames.o homeSettingsStore.o navCrashRecord.o cheat.o homeSwitch.o gameLaunch.o navLibrary.o \
	navHistory.o navListingCache.o navKeptNames.o homeStart.o homeAhead.o
$(SIZE_OBJECTS): CXXFLAGS += -Os

#---------------------------------------------------------------------------------
# main targets
#---------------------------------------------------------------------------------
$(OUTPUT).elf	:	$(OFILES)

ifneq ($(HOME_GUEST),1)
# Calico's linker script with the gates of the cold pages named behind .main (universal/arm9/ds_arm9_menu.specs says why).
MENU_LD	:=	../../../tools/cold-pages/make-menu-ld.py
$(OUTPUT).elf	:	ds9_menu.ld
ds9_menu.ld	:	$(DEVKITPRO)/calico/lib/ds9.ld $(MENU_LD)
	@python3 $(MENU_LD) $< $@
endif

ifeq ($(HOME_GUEST),1)
HG_HELLO_SRC	:=	../source/homeGuest/hello
helloFirstFrame.s	:	$(HG_HELLO_SRC)/helloScene.cpp $(HG_HELLO_SRC)/helloScene.h ../../../tools/home-guest/make_hello_first_frame.py
	python3 ../../../tools/home-guest/make_hello_first_frame.py --asm --out $@
endif

# #---------------------------------------------------------------------------------
# # rule to build soundbank from music files
# #---------------------------------------------------------------------------------
# soundbank.bin : $(AUDIOFILES)
# #---------------------------------------------------------------------------------
# @mmutil $^ -d -osoundbank.bin -hsoundbank.h

# #---------------------------------------------------------------------------------
# soundbank_shop.bin : $(AUDIOFILES2)
# #---------------------------------------------------------------------------------
# 	@mmutil $^ -d -o"../../nitrofiles/soundbank_shop.bin" -h"soundbank_shop.h"

#---------------------------------------------------------------------------------
%.bin.o	:	%.bin
#---------------------------------------------------------------------------------
	@echo $(notdir $<)
	$(bin2o)

#---------------------------------------------------------------------------------
# This rule creates assembly source files using grit
# grit takes an image file and a .grit describing how the file is to be processed
# add additional rules like this for each image extension
# you use in the graphics folders 
#---------------------------------------------------------------------------------
%.s %.h	: %.bmp %.grit
#---------------------------------------------------------------------------------
	grit $< -fts -o$*


#---------------------------------------------------------------------------------
%.s %.h   : %.png %.grit
#---------------------------------------------------------------------------------
	grit $< -fts -o$*

-include $(DEPSDIR)/*.d

#---------------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------------

.SECONDARY:
