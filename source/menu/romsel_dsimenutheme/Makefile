#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------
ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

ifeq ($(strip $(PROJECT)),)
export PROJECT	:=	$(CURDIR)/../
endif

export TARGET	:=	romsel_dsimenutheme
NITRODATA		:=	nitrofiles

include $(DEVKITARM)/ds_rules

.PHONY: bootloader bootstub clean makearm7 makearm9 guest guest-hello probe

all:	bootloader bootstub $(TARGET).nds

makearm7:
	$(MAKE) -C arm7
	cp arm7/$(TARGET).elf $(TARGET).arm7.elf

makearm9:
	$(MAKE) -C arm9
	cp arm9/$(TARGET).elf $(TARGET).arm9.elf

# Home guest variant: the menu linked as a Home guest image, never an .nds.
# Output: arm9/$(TARGET)-guest.elf, arm9/build-guest/$(TARGET)-guest.map and
# $(TARGET)-guest.hgi (the file the Home loader reads). The image check fails
# the build on any fixed address, forbidden Calico member or misplaced section.
guest: bootloader bootstub
	$(MAKE) -C arm9 HOME_GUEST=1
	python3 ../tools/home-guest/guest_image_check.py arm9/$(TARGET)-guest.elf arm9/build-guest/$(TARGET)-guest.map --kind menu
	python3 ../tools/home-guest/pack_guest.py arm9/$(TARGET)-guest.elf $(TARGET)-guest.hgi

# Guest hello (Stage 1): the smallest guest built from this tree with the guest
# runtime; draws its entry motion, reads keys through the Home service, returns
# on A. HG_HELLO_CONTROL=stray|irqstack|mainstack (HG_HELLO_STRAY=1 = stray)
# builds an emulator negative control: one stray write into the paused game's
# RAM (the image check must refuse it), an IRQ-stack overflow (check 5 must
# refuse it; the runtime's canary reports it), or a main-stack overflow (runs
# into the read-only arena and aborts). Pack a refused control with
# tools/home-guest/pack_guest.py directly. HG_HELLO_CONTROL=light is not a
# control: hello without its heap self-test, which hands out most of lent
# memory (the paused game's card cache); the Stage 1 gates run it.
HG_HELLO_NAME := $(TARGET)-guest-hello$(if $(filter 1,$(HG_HELLO_STRAY)),-stray,$(if $(HG_HELLO_CONTROL),-$(HG_HELLO_CONTROL)))
guest-hello:
	$(MAKE) -C arm9 HOME_GUEST=1 HOME_GUEST_HELLO=1
	python3 ../tools/home-guest/guest_image_check.py arm9/$(HG_HELLO_NAME).elf arm9/build$(patsubst $(TARGET)%,%,$(HG_HELLO_NAME))/$(HG_HELLO_NAME).map --kind hello
	python3 ../tools/home-guest/pack_guest.py arm9/$(HG_HELLO_NAME).elf $(HG_HELLO_NAME).hgi

# Stage 0c frame-time probe: the normal menu plus a scripted frame timer.
# Output: $(TARGET)-probe.nds (boots like the normal menu; writes
# sd:/_nds/TWiLightMenu/stage0-frameprobe.log after about two minutes).
probe: bootloader bootstub makearm7
	$(MAKE) -C arm9 STAGE0_FRAMEPROBE=1
	@rm -rf arm9/build-probe/nitrofs && mkdir -p arm9/build-probe/nitrofs && cp -R $(NITRODATA)/. arm9/build-probe/nitrofs/ && cp -R arm9/build-probe/cold arm9/build-probe/nitrofs/cold
	ndstool	-g SRLA 01 "TWLMENUPP" 1 -c $(TARGET)-probe.nds -7 $(TARGET).arm7.elf -9 arm9/$(TARGET)-probe.elf -d arm9/build-probe/nitrofs \
  -b icon.bmp "DSi-based themes;TWiLight Menu++;Rocket Robz"

dist:	all
	@mkdir -p ../7zfile/debug
	@cp $(TARGET).nds ../7zfile/_nds/TWiLightMenu/dsimenu.srldr
	@cp $(TARGET).arm7.elf ../7zfile/debug/$(TARGET).arm7.elf
	@cp $(TARGET).arm9.elf ../7zfile/debug/$(TARGET).arm9.elf

# Modern-toolchain finding (native-boot diagnosis, not yet lead-verified -
# see modern-toolchain/RESULT.md's own "Native boot rejection" section for
# the full evidence chain): the pre-existing -u 00030004 flag sets this
# ROM's unitcode header byte to 0x03 (DSi-exclusive - confirmed by
# inspecting the actual built .nds file's byte 0x12, both with and
# without this flag: 0x03 with it, 0x02 without). Calico's own real ARM9
# crt0 (source/nds/startup.crt0.c, fetched and read directly) branches
# heavily on an `is_twl` flag when starting up, INCLUDING processing a
# second "TWL load list" (crt0ProcessLoadList(&hdr->ll_twl)) that copies
# DSi-enhanced (ARM9i/ARM7i) binary content from ROM into RAM - content
# this toolchain's own ndstool (2.3.1, confirmed via its own -? help
# text) has NO WAY to actually supply: it has no -7i/-9i flags at all,
# unlike what a DSi-enhanced Calico title needs. A unitcode=0x03 title
# unconditionally commits to that is_twl=true path since it declares
# itself DSi-EXCLUSIVE; the observed native-boot symptoms (ARM9 stuck
# very early inside armWaitForIrq with SP=0; ARM7 corrupted when boosted
# via the real BOOT.NDS chain) are consistent with crt0 processing
# missing/malformed DSi-enhanced content it was told exists but that was
# never actually packed.
#
# unitcode=0x02 (NDS+DSi, achieved simply by omitting -u - confirmed via
# a local test build) declares DSi-COMPATIBLE rather than DSi-EXCLUSIVE:
# a real DSi bootloader can fall back to plain-NDS-mode boot
# (is_twl=false) for a title that does not actually carry valid DSi-
# enhanced content, which is the standard, well-supported way real
# DSi-enhanced commercial titles without genuine dual-binary content are
# built. This project's own DSi-specific behavior is gated entirely by
# its own runtime isDSiMode() checks throughout the codebase (confirmed:
# grepped, not derived from the ROM header's static unitcode/is_twl
# state) - so it should keep working unaffected by this header-level
# change, since isDSiMode() reads live hardware state, not this flag.
#
# This is a well-reasoned, evidence-backed hypothesis fix, not a
# confirmed one - it has not been verified on hardware/emulator this
# session (that stays lead-owned, per the task contract). The DSi high
# title ID field itself (-u's own stated purpose, ndstool's own help
# text) is used for DSiWare eShop/system-title cataloguing, not for
# titles run via BOOT.NDS chainloading or direct ROM loading (this
# project's actual deployment paths), so removing it is not expected to
# cost real functionality either way.
# NitroFS = nitrofiles/ plus the cold pages (arm9/source/coldPages.h), staged
# in the build folder so the source tree stays clean.
$(TARGET).nds:	makearm7 makearm9
	@rm -rf arm9/build/nitrofs && mkdir -p arm9/build/nitrofs && cp -R $(NITRODATA)/. arm9/build/nitrofs/ && cp -R arm9/build/cold arm9/build/nitrofs/cold
	ndstool	-g SRLA 01 "TWLMENUPP" 1 -c $(TARGET).nds -7 $(TARGET).arm7.elf -9 $(TARGET).arm9.elf -d arm9/build/nitrofs \
  -b icon.bmp "DSi-based themes;TWiLight Menu++;Rocket Robz"

clean:
	@echo clean ...
	@rm -fr data
	@rm -fr $(BUILD) $(TARGET).elf $(TARGET).nds
	@rm -fr $(TARGET).arm7.elf
	@rm -fr $(TARGET).arm9.elf
	@$(MAKE) -C $(PROJECT)/universal/bootloader_menu clean
	@$(MAKE) -C $(PROJECT)/universal/bootstub clean
	@$(MAKE) -C arm9 clean
	@$(MAKE) -C arm7 clean

data:
	@mkdir -p data

# Modern-toolchain note: this small freestanding-VRAM
# boot helper has its own old runtime/startup unrelated to the actual
# menu's ARM7/ARM9 code, and is not worth porting onto Calico just to
# satisfy this build - it is independently reproducible on the pinned
# legacy SDK and its output is embedded as opaque data either way. Kept
# on its proven pinned toolchain rather than ported; this rule copies the
# lead-verified, byte-identical reproduction
# (sha256 38df3a2f0f5ec2ddd96ce90a33c9089fa9739f15342b566d6d754013699717ad,
# matching the already-native-tested legacy candidate's own embedded
# helper) instead of invoking universal/bootloader_menu's own Calico
# build, which remains present but unused (see that directory's own
# RESULT.md for its separate, real progress and the two linker symbols
# it stops at, preserved as evidence, not deleted).
# Give it: make LEGACY_BOOT_HELPER=<path to load.bin>
LEGACY_BOOT_HELPER ?=
bootloader: data
	@test -f "$(LEGACY_BOOT_HELPER)" || { echo "Set LEGACY_BOOT_HELPER to the boot helper (load.bin)"; exit 1; }
	@cp "$(LEGACY_BOOT_HELPER)" $(CURDIR)/data/load.bin

bootstub: data
	@$(MAKE) -C $(PROJECT)/universal/bootstub BOOTSTUB=$(CURDIR)/data/bootstub.bin
