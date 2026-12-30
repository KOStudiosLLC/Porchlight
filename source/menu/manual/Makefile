#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------
ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

ifeq ($(strip $(PROJECT)),)
export PROJECT	:=	$(CURDIR)/../
endif

export TARGET	:=	manual
NITRODATA		:=	nitrofiles

include $(DEVKITARM)/ds_rules

.PHONY: bootloader bootstub clean makearm7 makearm9

all:	bootloader bootstub $(TARGET).nds

# The ARM7 of the Settings: the manual asks no more of it.
makearm7:
	$(MAKE) -C ../settings/arm7 TARGET=settings
	cp ../settings/arm7/settings.elf $(TARGET).arm7.elf

makearm9:
	$(MAKE) -C arm9
	cp arm9/$(TARGET).elf $(TARGET).arm9.elf

dist:	all
	@mkdir -p ../7zfile/debug
	@cp $(TARGET).nds ../7zfile/_nds/TWiLightMenu/manual.srldr
	@cp $(TARGET).arm7.elf ../7zfile/debug/$(TARGET).arm7.elf
	@cp $(TARGET).arm9.elf ../7zfile/debug/$(TARGET).arm9.elf

# No -u 00030004, matching the menu: a DSi-exclusive unitcode sends Calico's
# crt0 down its TWL load-list path, which this ndstool cannot supply (see the
# modern-toolchain note above the menu's own ndstool line).
# Version 1: Home's loader may let the console open it directly (home_close.h); it takes its colour and its request itself.
$(TARGET).nds:	makearm7 makearm9
	ndstool	-g SRLA 01 "TWLMENUPP" 1 -c $(TARGET).nds -7 $(TARGET).arm7.elf -9 $(TARGET).arm9.elf -d $(NITRODATA) \
			-b icon.bmp "Instruction Manual;TWiLight Menu++;Rocket Robz, Evie & NightScript"

pages:
	@$(MAKE) -C resources inifiles
	@$(MAKE) -C resources

clean:
	@echo clean ...
	@rm -fr data
	@rm -fr $(BUILD) $(TARGET).elf $(TARGET).nds
	@rm -fr $(TARGET).arm7.elf
	@rm -fr $(TARGET).arm9.elf
	@$(MAKE) -C $(PROJECT)/universal/bootstub clean
	@$(MAKE) -C arm9 clean

data:
	@mkdir -p data

# The boot helper of the menu and of the Settings (settings/Makefile says why it is a finished file).
# Give it: make LEGACY_BOOT_HELPER=<path to load.bin>
LEGACY_BOOT_HELPER ?=
bootloader: data
	@test -f "$(LEGACY_BOOT_HELPER)" || { echo "Set LEGACY_BOOT_HELPER to the boot helper (load.bin)"; exit 1; }
	@cp "$(LEGACY_BOOT_HELPER)" $(CURDIR)/data/load.bin

bootstub: data
	@$(MAKE) -C $(PROJECT)/universal/bootstub BOOTSTUB=$(CURDIR)/data/bootstub.bin
