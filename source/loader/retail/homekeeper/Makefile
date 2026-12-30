#---------------------------------------------------------------------------------
# The keeper (HOME_KEEPER=1; common/include/home_keeper.h): Home's resident part in a program that owns all of main memory.
# Two programs, one for each processor, in one file of the loader's NitroFS (nitrofiles/homekeeper.bin), and behind them Home's
# supervisor as it is built for a visit inside the hold (a DS-mode game's is in homehud.bin). bootloaderi puts them into place.
# The pause, the exact timers and the card driver are the card engines' and the supervisor's own source files.
#---------------------------------------------------------------------------------
.SUFFIXES:
ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif
include $(DEVKITARM)/ds_rules

BUILD   := build
R       := $(CURDIR)/..
ifeq ($(BUILD),$(notdir $(CURDIR)))
R       := $(CURDIR)/../..
endif
COMMON  := -g -Wall -Os -fomit-frame-pointer -ffunction-sections -fdata-sections -fno-common -mthumb-interwork \
           -DHOME_GUEST -DKPR_PART=1 -DHOME_TIMER_PHASE=1 -I$(R)/common/include
FLAGS7  := $(COMMON) -Wno-unused-function -std=gnu99 -mthumb -march=armv4t -mtune=arm7tdmi -DARM7 -DTWOCARD -I$(R)/cardenginei/arm7/include -I$(R)/common/include_fat -I$(LIBNDS)/include
FLAGS9  := $(COMMON) -Wno-unused-function -std=gnu11 -mthumb -march=armv5te -mtune=arm946e-s -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns \
           -DARM9 -I$(R)/cardenginei/arm9/include -I$(LIBNDS)/include
AS7     := -g -x assembler-with-cpp -marm -mthumb-interwork -march=armv4t -DHOME_GUEST -DKPR_PART=1 -DHOME_TIMER_PHASE=1 -DARM7 -I$(R)/common/include -I$(LIBNDS)/include
AS9     := -g -x assembler-with-cpp -marm -mthumb-interwork -march=armv5te -DHOME_GUEST -DKPR_PART=1 -DHOME_TIMER_PHASE=1 -DHOME_HARDWARE=0 -DARM9 -I$(R)/common/include
LINK    := -nostartfiles -nostdlib -mthumb-interwork -Wl,--gc-sections -Wl,--no-warn-rwx-segments
BLX     := -Wl,--use-blx       # the first processor calls from one instruction set into the other without a detour (as in homesupervisor/Makefile)

# The compiler takes a register for untouched that a Thumb function's way back (pop {r0}; bx r0) overwrites: htpRestoreNow handed htpBurst5 a
# return address in place of its list, and the program's sound and a timer stayed off (lanes/Z/tools/lostreg.py finds such places).
FLAGS7  += -fno-ipa-ra
FLAGS7  += -DHOME_SWITCH=1 $(if $(filter 1,$(HOME_LID_STOP)),-DHOME_LID_STOP=1,)
FLAGS9  += -DKPR_CHECK=$(if $(filter 1,$(KPR_CHECK)),1,0)   # tests: sums of all of main memory before and after a visit, in its record
# the visit itself: homesupervisor/'s own sources for a visit inside the hold.
HV      := -DARM9 -DHOME_GUEST -DHSV_KEPT=1 -DHOME_HARDWARE=1 -DHOME_PREPARE=1 -DHOME_SWITCH=1 -DHOME_TIMER_PHASE=1 -I$(R)/common/include
# Use the same guarded audio clock and restoration path as homesupervisor.
HV      += $(if $(filter 1,$(HOME_DSP_CLOCK)),-DHOME_DSP_CLOCK=1,)
FLAGSV  := -g -Wall -Wextra -Wno-unused-function -O2 -std=gnu11 -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -fomit-frame-pointer \
           -ffunction-sections -fdata-sections -fno-common -marm -mthumb-interwork -march=armv5te -mtune=arm946e-s $(HV)
OV      := kv_start.o kv_main.o kv_phase.o kv_photo3d.o kv_photoobj.o kv_watch.o kv_paint.o kv_paint_tiles.o
HUD     := $(R)/homehud/source

S7      := $(R)/cardenginei/arm7/source
SV      := $(R)/homesupervisor/source
O7      := k7_start.o k7_main.o k7_phase.o k7_sdmmc.o k7_bios.o k7_spi.o k7_clock.o
O9      := k9_start.o k9_main.o k9_lines.o k9_hook.o k9_sv.o k9_phase.o k9_watch.o k9_watch_abort.o

ifneq ($(BUILD),$(notdir $(CURDIR)))
.PHONY: $(BUILD) clean
$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile
clean:
	@echo clean ...
	@rm -fr $(BUILD) keeper7.elf keeper9.elf
else
.PHONY: all force
all: $(R)/nitrofiles/homekeeper.bin
$(R)/nitrofiles/homekeeper.bin: keeper7.bin keeper9.bin homekept.bin cardkeys.bin
	@python3 -c "a,b,c,k=(open(n,'rb').read() for n in ('keeper7.bin','keeper9.bin','homekept.bin','cardkeys.bin')); open('$@','wb').write(a.ljust(0x5000,b'\0')+b.ljust(0x7800,b'\0')+c+b'\0'*(-len(c)%4)+k); print('built ... homekeeper.bin', len(a), len(b), len(c))"
# Room for the two tables behind the keys of game cards (0x1048 bytes each: the DS cards', the DSi cards'). They are not ours to give: the installer
# fills it from the person's own official copy. Left empty, the console's own menu inside Home starts no card; nothing else asks for them.
cardkeys.bin:
	@python3 -c "open('$@','wb').write(bytes(2 * 0x1048))"
homekept.bin: homekept.elf
	@$(OBJCOPY) -O binary -j .text -j .rodata -j .data -j .fast $< $@
homekept.elf: $(OV) kv_resident.ld
	@$(CC) -nostartfiles -nostdlib -T $(R)/homekeeper/homekept.ld -marm -mthumb-interwork -march=armv5te $(BLX) -Wl,--gc-sections -Wl,--no-warn-rwx-segments -Wl,-Map,homekept.map $(OV) kv_resident.ld -lgcc -o $@
# where the watch's notes lie in the part that stays (homehud/source/sv_watch.c NOTES)
kv_resident.ld: keeper9.elf
	@$(CC:gcc=nm) $< | awk '$$3 ~ /^hsvWatch(State|HookCode)$$/ { print $$3 " = 0x" $$1 ";" }' > $@
	@test `grep -c hsvWatch $@` = 2
kv_start.o: $(SV)/sv_start.s force
	@$(CC) -g -x assembler-with-cpp -marm -mthumb-interwork -march=armv5te $(HV) -c $< -o $@
kv_phase.o: $(SV)/sv_phase.s force
	@$(CC) -g -x assembler-with-cpp -marm -mthumb-interwork -march=armv5te $(HV) -c $< -o $@
kv_photo3d.o: $(SV)/sv_photo3d.s force
	@$(CC) -g -x assembler-with-cpp -marm -mthumb-interwork -march=armv5te $(HV) -c $< -o $@
kv_photoobj.o: $(SV)/sv_photoobj.s force
	@$(CC) -g -x assembler-with-cpp -marm -mthumb-interwork -march=armv5te $(HV) -c $< -o $@
# the painter of the top screen's picture, which in a DS-mode game is in the pill's file
kv_watch.o: $(HUD)/sv_watch.c force
	@$(CC) $(FLAGSV) -c $< -o $@
kv_paint.o: $(HUD)/sv_paint.c force
	@$(CC) $(subst -O2,-Os,$(FLAGSV)) -c $< -o $@
kv_paint_tiles.o: $(HUD)/sv_paint_tiles.s force
	@$(CC) -g -x assembler-with-cpp -marm -mthumb-interwork -march=armv5te $(HV) -c $< -o $@
k9_watch.o: $(HUD)/sv_watch.c force
	@$(CC) $(FLAGS9) -marm -O2 -c $< -o $@
k9_watch_abort.o: $(HUD)/sv_watch_abort.s force
	@$(CC) $(AS9) -c $< -o $@
kv_main.o: $(SV)/sv_main.c force
	@$(CC) $(FLAGSV) -c $< -o $@
k7_clock.o: $(S7)/clock.c force
	@$(CC) $(FLAGS7) -c $< -o $@
%.bin: %.elf
	@$(OBJCOPY) -O binary $< $@
keeper7.elf: $(O7)
	@$(CC) $(LINK) -mthumb -march=armv4t -T $(R)/homekeeper/keeper7.ld -Wl,-Map,keeper7.map $(O7) -lc -lgcc -o $@
keeper9.elf: $(O9)
	@$(CC) $(LINK) $(BLX) -marm -march=armv5te -T $(R)/homekeeper/keeper9.ld -Wl,-Map,keeper9.map $(O9) -lgcc -o $@
# (the headers of four directories: always built anew, it is a second's work)
force:
k7_start.o: $(R)/homekeeper/source7/k7_start.s force
	@$(CC) $(AS7) -c $< -o $@
k7_main.o: $(R)/homekeeper/source7/k7_main.c force
	@$(CC) $(FLAGS7) -c $< -o $@
k7_phase.o: $(S7)/homeTimerPhase.s force
	@$(CC) $(AS7) -c $< -o $@
k7_sdmmc.o: $(R)/common/source/my_sdmmc.c force
	@$(CC) $(FLAGS7) -c $< -o $@
k7_bios.o: $(S7)/libnds/biosCalls.s force
	@$(CC) $(AS7) -c $< -o $@
k7_spi.o: $(S7)/libnds/spi.c force
	@$(CC) $(FLAGS7) -c $< -o $@
k9_start.o: $(R)/homekeeper/source9/k9_start.s force
	@$(CC) $(AS9) -c $< -o $@
k9_main.o: $(R)/homekeeper/source9/k9_main.c force
	@$(CC) $(FLAGS9) -c $< -o $@
k9_lines.o: $(R)/homekeeper/source9/k9_lines.c force
	@$(CC) $(FLAGS9) -marm -c $< -o $@
k9_hook.o: $(R)/homekeeper/source9/k9_hook.c force
	@$(CC) $(FLAGS9) -c $< -o $@
k9_sv.o: $(SV)/sv_start.s force
	@$(CC) $(AS9) -c $< -o $@
k9_phase.o: $(SV)/sv_phase.s force
	@$(CC) $(AS9) -c $< -o $@
endif
