#---------------------------------------------------------------------------------
# The sound route's test program (HOME_SOUND_TEST=1): a flat HGI1 image without
# its music. tools/soundtest_pack.py adds the music and seals it; the result goes
# on the card as _nds/nds-bootstrap/home/soundtest.hgi.
#---------------------------------------------------------------------------------
.SUFFIXES:
ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif
include $(DEVKITARM)/ds_rules

ARCH   := -marm -march=armv5te -mtune=arm946e-s
CFLAGS := -g -Wall -Wextra -Werror -O2 -std=gnu11 -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns \
          -fomit-frame-pointer $(ARCH) -I$(CURDIR)/../../common/include

all: soundtest.raw

build/soundtest_hdr.o: source/soundtest_hdr.s
	@mkdir -p build
	$(CC) -x assembler-with-cpp -g $(ARCH) -c $< -o $@

build/soundtest.o: source/soundtest.c ../../common/include/homeGuestAbi.h
	@mkdir -p build
	$(CC) $(CFLAGS) -c $< -o $@

soundtest.elf: build/soundtest_hdr.o build/soundtest.o soundtest.ld
	$(CC) -nostartfiles -nostdlib -T soundtest.ld -g $(ARCH) -Wl,--no-warn-rwx-segments build/soundtest_hdr.o build/soundtest.o -lgcc -o $@

soundtest.raw: soundtest.elf
	$(OBJCOPY) -O binary $< $@

clean:
	rm -rf build soundtest.elf soundtest.raw
