#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------
ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

ifeq ($(strip $(PROJECT)),)
export PROJECT	:=	$(CURDIR)/../
endif

export TARGET	:=	settings
NITRODATA		:=	nitrofiles

include $(DEVKITARM)/ds_rules

.PHONY: bootloader bootstub clean makearm7 makearm9

all:	bootloader bootstub $(TARGET).nds

makearm7:
	$(MAKE) -C arm7
	cp arm7/$(TARGET).elf $(TARGET).arm7.elf

makearm9:
	$(MAKE) -C arm9
	cp arm9/$(TARGET).elf $(TARGET).arm9.elf

dist:	all
	@mkdir -p ../7zfile/debug
	@cp $(TARGET).nds ../7zfile/_nds/TWiLightMenu/settings.srldr
	@cp $(TARGET).arm7.elf ../7zfile/debug/$(TARGET).arm7.elf
	@cp $(TARGET).arm9.elf ../7zfile/debug/$(TARGET).arm9.elf

# No -u 00030004, matching the menu: a DSi-exclusive unitcode sends Calico's
# crt0 down its TWL load-list path, which this ndstool cannot supply (see the
# modern-toolchain note above the menu's own ndstool line).
# Version 1: Home's loader may let the console open it directly (home_close.h); it takes its colour and its request itself.
$(TARGET).nds:	makearm7 makearm9
	ndstool	-g SRLA 01 "TWLMENUPP" 1 -c $(TARGET).nds -7 $(TARGET).arm7.elf -9 $(TARGET).arm9.elf -d $(NITRODATA) \
			-b icon.bmp "Settings;TWiLight Menu++;Rocket Robz"

clean:
	@echo clean ...
	@rm -fr data
	@rm -fr $(BUILD) $(TARGET).elf $(TARGET).nds
	@rm -fr $(TARGET).arm7.elf
	@rm -fr $(TARGET).arm9.elf
	@$(MAKE) -C $(PROJECT)/universal/bootstub clean
	@$(MAKE) -C arm9 clean
	@$(MAKE) -C arm7 clean

data:
	@mkdir -p data

# Modern-toolchain port: the same boot helper the menu embeds, byte for byte
# (see romsel_dsimenutheme/Makefile's LEGACY_BOOT_HELPER note for why it stays
# on its pinned legacy SDK). universal/source/nds_loader writes the same
# parameter block into either helper, and bootloader_menu is a superset of the
# older settings/bootloader copy (which upstream never merged, #2117/#2118),
# so Settings shares the menu's helper instead of keeping a second one.
# Give it: make LEGACY_BOOT_HELPER=<path to load.bin>
LEGACY_BOOT_HELPER ?=
bootloader: data
	@test -f "$(LEGACY_BOOT_HELPER)" || { echo "Set LEGACY_BOOT_HELPER to the boot helper (load.bin)"; exit 1; }
	@cp "$(LEGACY_BOOT_HELPER)" $(CURDIR)/data/load.bin

bootstub: data
	@$(MAKE) -C $(PROJECT)/universal/bootstub BOOTSTUB=$(CURDIR)/data/bootstub.bin
