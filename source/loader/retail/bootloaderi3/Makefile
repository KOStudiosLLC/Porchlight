#---------------------------------------------------------------------------------
# The boot code for homebrew (HOME_KEEPER=1; source/main.brew.c), nitrofiles/loadi3.lz77: bootloaderi's own sources for the card, the first processor
# and Home's place, and a main file of its own; and the few hundred bytes that stay in memory with the program (resident/);
# and the memory card's driver for programs that ask for one (dldi/).
#---------------------------------------------------------------------------------
.SUFFIXES:
ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif
include $(DEVKITARM)/ds_rules
LZSS    ?= lzss

BUILD   := build
R       := $(CURDIR)/..
ifeq ($(BUILD),$(notdir $(CURDIR)))
R       := $(CURDIR)/../..
endif
I       := $(R)/bootloaderi
HOME    := -DHOME_RESIDENT_PROOF -DHOME_GUEST -DHOME_KEEPER=1 -DHOME_KEPT_ONLY=1 -DHOME_BREW=1 $(if $(filter 1,$(HOME_THEMED)),-DHOME_THEMED,) $(if $(filter 1,$(HOME_HUD)),-DHOME_HUD=1,) \
           $(if $(filter 1,$(HOME_AUDIO_PROBE)),-DHOME_AUDIO_PROBE=1,) $(if $(filter 1,$(HOME_PREPARE)),-DHOME_PREPARE=1,)
INCLUDE := -I$(R)/bootloaderi3/source -I$(I)/include -I$(R)/common/include -I$(R)/common/include_fat -I$(LIBNDS)/include
ARCH    := -mthumb -march=armv4t
FLAGS   := -g -Wall -O2 -mcpu=arm7tdmi -mtune=arm7tdmi -fomit-frame-pointer -ffast-math -ffunction-sections -fdata-sections -mthumb-interwork $(ARCH) $(INCLUDE) \
           -DARM7 -std=gnu99 -DTWOCARD -DBUILDFATTABLE -DLOADERTYPE3 $(HOME)
AFLAGS  := -g -x assembler-with-cpp $(ARCH) -mthumb-interwork $(INCLUDE) $(HOME)
O       := load_crt0.o booter.arm7.o main.brew.o hbPatch.o brewImage.o touchDs.o cardDriver.o driverImage.o ramDisk.o homeGuestInstall.o homeGuestPayload.o homeProtectBuilder.o my_fat.o my_sdmmc.o my_sd.o my_dldi.o debug_file.o \
           hex.o nds_header.o tonccpy.o biosCalls.o codec.o firmware.o i2c.o spi.o crt0.arm9.o clear_cache.arm9.o main.arm9.o errorScreen.arm9.o
VPATH   := $(R)/bootloaderi3/source:$(I)/source/arm7:$(I)/source/arm7/libnds:$(I)/source/arm9:$(R)/common/source:$(R)/common/source_general
S       := $(R)/bootloaderi3/resident
FLAGSR  := -g -Wall -Os -fomit-frame-pointer -ffunction-sections -fdata-sections -fno-common -mthumb-interwork -std=gnu99 $(ARCH) -DARM7 -DTWOCARD \
           -I$(R)/common/include -I$(R)/common/include_fat -I$(LIBNDS)/include
# (the first processor's, as homekeeper builds its half: KPR_PART says which link page is meant)
FLAGSO  := -g -Wall -Os -fomit-frame-pointer -ffunction-sections -fdata-sections -fno-common -fno-tree-loop-distribute-patterns -mthumb-interwork -std=gnu99 \
           -DKPR_PART=1 -mthumb -march=armv5te -mtune=arm946e-s -I$(R)/common/include -I$(R)/homekeeper/source9 -I$(LIBNDS)/include
# where the resident part begins, for the instructions of brew.s that can not take a header written for C
KPR_AT  := $(shell awk '$$2 == "BREW_BASE" { sub(/u$$/, "", $$3); print $$3 }' $(R)/common/include/home_brew.h)
OR      := r_brew.o r_brew7.o r_sum.o r_filed9.o r_other9.o r_save9.o r_self9.o r_lines9.o r_say9.o r_i2c.o r_spi.o r_bios.o
D       := $(R)/bootloaderi3/dldi
HB      := $(R)/../hb/dldi
FLAGSD  := -g -Wall -Os -fomit-frame-pointer -ffunction-sections -fdata-sections -fno-common -fno-tree-loop-distribute-patterns -fPIC -mthumb-interwork -std=gnu99 $(ARCH) -DARM7 \
           -I$(HB)/include -I$(R)/common/include_fat -I$(LIBNDS)/include
OD      := d_head.o d_card.o d_noted.o d_sum.o d_sdmmc.o

ifneq ($(BUILD),$(notdir $(CURDIR)))
.PHONY: $(BUILD) clean
$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile
clean:
	@echo clean ...
	@rm -fr $(BUILD) loadi3.elf resident/brew.bin
else
.PHONY: all force
all: $(R)/nitrofiles/loadi3.lz77
$(R)/nitrofiles/loadi3.lz77: $(R)/nitrofiles_dec/loadi3.bin
	@cp $< $@
	@$(LZSS) -ewn $@
$(R)/nitrofiles_dec/loadi3.bin: loadi3.elf
	@$(OBJCOPY) -O binary $< $@
loadi3.elf: $(O)
	@echo linking loadi3.elf
	@$(CC) -nostartfiles -T $(R)/bootloaderi3/load.ld -g $(ARCH) -mthumb-interwork -Wl,--nmagic -Wl,--gc-sections -Wl,-Map,loadi3.map $(O) -o $@
brewImage.o: brewImage.s $(S)/brew.bin
	@$(CC) $(AFLAGS) -c $< -o $@
driverImage.o: driverImage.s $(D)/card.bin
	@$(CC) $(AFLAGS) -c $< -o $@
# (the headers of several directories: always built anew)
force:
# (without a recipe: the toolchain's own rules, which know none of these directories, are off)
%.o: %.c
%.o: %.s
# the first processor's half has 4 KB for everything: without what the garbage collection of sections costs, as in the other boot codes; and
# small rather than fast: all of it runs once
%.arm9.o: %.arm9.c force
	@$(CC) $(filter-out -O2 -ffunction-sections -fdata-sections -mthumb-interwork,$(FLAGS)) -Os -c $< -o $@
%.o: %.c force
	@$(CC) $(FLAGS) -c $< -o $@
%.o: %.s force
	@$(CC) $(AFLAGS) -c $< -o $@
$(S)/brew.bin: brew.elf
	@$(OBJCOPY) -O binary $< $@
brew.elf: $(OR)
	@$(CC) -nostartfiles -nostdlib -mthumb -march=armv4t -mthumb-interwork -T $(S)/brew.ld -Wl,--gc-sections -Wl,--no-warn-rwx-segments -Wl,-Map,brew.map $(OR) -lgcc -o $@
$(D)/card.bin: card.elf
	@$(OBJCOPY) -O binary $< $@
card.elf: $(OD)
	@$(CC) -nostartfiles -nostdlib $(ARCH) -mthumb-interwork -T $(HB)/dldi.ld -Wl,--gc-sections -Wl,--no-warn-rwx-segments -Wl,-Map,card.map $(OD) -lgcc -o $@
d_head.o: $(D)/head.s force
	@$(CC) $(AFLAGS) -c $< -o $@
d_card.o: $(D)/card.c force
	@$(CC) $(FLAGSD) -c $< -o $@
d_noted.o: $(D)/noted.c force
	@$(CC) $(FLAGSD) -I$(R)/common/include -c $< -o $@
d_sdmmc.o: $(HB)/source/my_sdmmc.c force
	@$(CC) $(FLAGSD) -w -c $< -o $@
r_brew.o: $(S)/brew.s force
	@test -n "$(KPR_AT)"
	@$(CC) -g -x assembler-with-cpp -marm -mthumb-interwork -march=armv5te -DKPR_AT=$(KPR_AT) -I$(R)/common/include -c $< -o $@
r_brew7.o: $(S)/brew7.c force
	@$(CC) $(FLAGSR) -c $< -o $@
r_sum.o d_sum.o: %_sum.o: $(S)/sum.s force
	@$(CC) $(AFLAGS) -c $< -o $@
r_filed9.o: $(S)/filed9.c force
	@$(CC) $(FLAGSO) -c $< -o $@
r_other9.o: $(S)/other9.c force
	@$(CC) $(FLAGSO) -c $< -o $@
r_lines9.o: $(S)/lines9.c force
	@$(CC) $(FLAGSO) -c $< -o $@
r_save9.o: $(S)/save9.c force
	@$(CC) $(FLAGSO) -c $< -o $@
r_self9.o: $(S)/self9.c force
	@$(CC) $(FLAGSO) -c $< -o $@
r_say9.o: $(S)/say9.c force
	@$(CC) $(FLAGSO) -c $< -o $@
r_i2c.o: $(I)/source/arm7/libnds/i2c.c force
	@$(CC) $(FLAGSR) -c $< -o $@
r_spi.o: $(I)/source/arm7/libnds/spi.c force
	@$(CC) $(FLAGSR) -c $< -o $@
r_bios.o: $(I)/source/arm7/libnds/biosCalls.s force
	@$(CC) $(AFLAGS) -c $< -o $@
endif
