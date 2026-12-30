# The wait's scene (waitscene.h): one small program for the ARM9's ITCM, carried by arm9/ and put in place there.
ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif
CROSS	:=	$(DEVKITARM)/bin/arm-none-eabi-
CFLAGS	:=	-Wall -Os -mthumb -mthumb-interwork -march=armv5te -mtune=arm946e-s -fomit-frame-pointer -ffreestanding -fno-tree-loop-distribute-patterns -std=gnu99 \
			$(if $(filter 1,$(WAIT_SHOW)),-DWAIT_SHOW=1,)

all: waitscene.bin waitstill.bin

waitscene.elf: $(wildcard source/*.[ch] before/*.[ch]) paper.h waitscene.h waitscene.ld ../common/include/home_guard.h ../beadsound/voice.h ../beadsound/beadsound.h
	@echo waitscene
	@$(CROSS)gcc $(CFLAGS) -nostartfiles -nostdlib -Wl,-T,waitscene.ld,-Map,waitscene.map -o $@ source/wait.c -lgcc

# the other player: two finished pictures (WAIT_STILL). STILL_TEST=1 or 2: it draws them itself
waitstill.elf: waitscene.elf
	@$(CROSS)gcc $(CFLAGS) -DWAIT_STILL=1 $(if $(STILL_TEST),-DWAIT_TEST_STILL=$(STILL_TEST),) -Wno-unused-function -nostartfiles -nostdlib -Wl,-T,waitscene.ld,-Map,waitstill.map -o $@ source/wait.c -lgcc

%.bin: %.elf
	@$(CROSS)objcopy -O binary $< $@

clean:
	@rm -f waitscene.elf waitscene.bin waitscene.map waitstill.elf waitstill.bin waitstill.map

.PHONY: all clean
