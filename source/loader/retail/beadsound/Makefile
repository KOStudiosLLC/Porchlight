# The bead scene's sound (voice.h): one piece for the ARM7, carried by arm9/.
ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif
CROSS	:=	$(DEVKITARM)/bin/arm-none-eabi-
CFLAGS	:=	-Wall -Os -mthumb -mthumb-interwork -mcpu=arm7tdmi -fomit-frame-pointer -ffreestanding -fno-tree-loop-distribute-patterns -fno-jump-tables -std=gnu99

all: voice.bin

voice.elf: voice.c voice.h beadsound.c beadsound.h voice.ld V1.snd
	@echo voice
	@$(CROSS)gcc $(CFLAGS) -nostartfiles -nostdlib -Wl,-T,voice.ld,-Map,voice.map -o $@ voice.c beadsound.c -lgcc

voice.bin: voice.elf
	@$(CROSS)objcopy -O binary -j .voice $< $@

clean:
	@rm -f voice.elf voice.bin voice.map

.PHONY: all clean
