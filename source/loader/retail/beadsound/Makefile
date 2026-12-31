# The bead scene's sound (voice.h): one piece for the ARM7, carried by arm9/. The level pill's code for the ARM9 lies in it too.
ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif
CROSS	:=	$(DEVKITARM)/bin/arm-none-eabi-
CFLAGS	:=	-Wall -Os -mthumb -mthumb-interwork -mcpu=arm7tdmi -fomit-frame-pointer -ffreestanding -fno-tree-loop-distribute-patterns -fno-jump-tables -std=gnu99

all: voice.bin

# the level pill, for the ARM9 (no function of the ARM7's calls into it or it into them)
pill9.o: pill9.c voice.h ../common/include/home_hud.h ../common/include/hudCore.h ../homehud/source/hud_art.h ../homehud/source/hud_look.h ../waitscene/waitscene.h
	@$(CROSS)gcc $(subst -mcpu=arm7tdmi,-march=armv5te -mtune=arm946e-s,$(CFLAGS)) -c -o $@ $<

voice.elf: voice.c voice.h pill7.h beadsound.c beadsound.h pill9.o voice.ld V1.snd
	@echo voice
	@$(CROSS)gcc $(CFLAGS) -nostartfiles -nostdlib -Wl,-T,voice.ld,-Map,voice.map -o $@ voice.c beadsound.c pill9.o -lgcc

voice.bin: voice.elf
	@$(CROSS)objcopy -O binary -j .voice $< $@

clean:
	@rm -f voice.elf voice.bin voice.map pill9.o

.PHONY: all clean
