#---------------------------------------------------------------------------------
# Stage 1 stand-in guest (HOME_GUEST=1): a sealed HGI1 image the bootloader
# installs when no guest file is on the SD card.
#---------------------------------------------------------------------------------
.SUFFIXES:
ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif
include $(DEVKITARM)/ds_rules

ARCH   := -marm -march=armv5te -mtune=arm946e-s
CFLAGS := -g -Wall -Wextra -O2 -std=gnu11 -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns \
          -fomit-frame-pointer $(ARCH) -I$(CURDIR)/../../common/include
SEAL   := python3 $(CURDIR)/../../../tools/hgi_seal.py

all: standin.hgi

build/standin_hdr.o: source/standin_hdr.s
	@mkdir -p build
	$(CC) -x assembler-with-cpp -g $(ARCH) -c $< -o $@

build/standin.o: source/standin.c ../../common/include/homeGuestAbi.h
	@mkdir -p build
	$(CC) $(CFLAGS) -c $< -o $@

standin.elf: build/standin_hdr.o build/standin.o standin.ld
	$(CC) -nostartfiles -nostdlib -T standin.ld -g $(ARCH) -Wl,--no-warn-rwx-segments build/standin_hdr.o build/standin.o -lgcc -o $@

standin.hgi: standin.elf
	$(OBJCOPY) -O binary $< build/standin.raw
	$(SEAL) build/standin.raw $@ --check-abi $(CURDIR)/../../common/include/homeGuestAbi.h

clean:
	rm -rf build standin.elf standin.hgi
