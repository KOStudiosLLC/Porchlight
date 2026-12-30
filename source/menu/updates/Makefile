# updates.srldr: Porchlight looks for a new version over Wi-Fi and fetches it (arm9/source/main.cpp).
#   make LEGACY_BOOT_HELPER=<load.bin> UPDATES_PAGE=<address>      trials also: PORCH_TEST_KEY=1 UPDATES_LOG=1
.SUFFIXES:
include $(DEVKITARM)/ds_rules
.PHONY: all data arm7 arm9
all: updates.nds
data:
	@mkdir -p data
	@test -f "$(LEGACY_BOOT_HELPER)" || { echo "Set LEGACY_BOOT_HELPER to the boot helper (load.bin)"; exit 1; }
	@cp "$(LEGACY_BOOT_HELPER)" data/load.bin
	@$(MAKE) --no-print-directory -C ../universal/bootstub BOOTSTUB=$(CURDIR)/data/bootstub.bin
arm7:
	@$(MAKE) --no-print-directory -C arm7
arm9: data
	@$(MAKE) --no-print-directory -C arm9
# no DSi unit code, as for the menu (manual/Makefile). UPDATES_ALONE is started from the row: with the menu's own code (SRLA) the menu takes it for itself and refuses
updates.nds: arm7 arm9
	ndstool $(if $(UPDATES_ALONE),,-g SRLA 01 "TWLMENUPP") -c $@ -7 arm7/updates.elf -9 arm9/updates.elf -b ../manual/icon.bmp "$(if $(UPDATES_ALONE),Dev Update;Trial only,Porchlight;Updates)"
