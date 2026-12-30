#---------------------------------------------------------------------------------
# The hardware session's stand-in (HOME_HW_STANDIN=1): a sealed HGI1 image that
# goes on the card as _nds/nds-bootstrap/home/hwstandin.hgi in Home's place.
#---------------------------------------------------------------------------------
.SUFFIXES:
ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif
include $(DEVKITARM)/ds_rules

ARCH   := -marm -march=armv5te -mtune=arm946e-s
CFLAGS := -g -Wall -Wextra -Werror -O2 -std=gnu11 -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns \
          -fomit-frame-pointer $(ARCH) -I$(CURDIR)/../../common/include
SEAL   := python3 $(CURDIR)/../../../tools/hgi_seal.py

# HWSTANDIN_DEAF=1 or 2: the variants that never return (source/hwstandin.c), for the proof of the forced
# return only. They get their own file names, so that neither is taken for the stand-in by mistake; a test
# puts one on its card image as hwstandin.hgi.
HWSTANDIN_DEAF ?= 0
# HWSTANDIN_SLEEP=1: the stand-in that sleeps on the lid (hwstandin-sleep.hgi), for the lid's proof.
HWSTANDIN_SLEEP ?= 0
# HWSTANDIN_KEEP=1: the stand-in that stays in memory between visits (hwstandin-keep.hgi; interface 2.6,
# section 6d); 2: it also gives a megabyte of its memory back to the game's card store while the game plays
# (hwstandin-keep-give.hgi).
HWSTANDIN_KEEP ?= 0
ifeq ($(HWSTANDIN_KEEP),1)
NAME := hwstandin-keep
B    := build-keep
else ifeq ($(HWSTANDIN_KEEP),2)
NAME := hwstandin-keep-give
B    := build-keep-give
else ifeq ($(HWSTANDIN_SLEEP),1)
NAME := hwstandin-sleep
B    := build-sleep
else ifeq ($(HWSTANDIN_DEAF),0)
NAME := hwstandin
B    := build
else
NAME := hwstandin-deaf$(HWSTANDIN_DEAF)
B    := build-deaf$(HWSTANDIN_DEAF)
endif
CFLAGS += -DHWSTANDIN_DEAF=$(HWSTANDIN_DEAF) -DHWSTANDIN_SLEEP=$(HWSTANDIN_SLEEP) -DHWSTANDIN_KEEP=$(HWSTANDIN_KEEP)

all: $(NAME).hgi

$(B)/hwstandin_hdr.o: source/hwstandin_hdr.s
	@mkdir -p $(B)
	$(CC) -x assembler-with-cpp -g $(ARCH) -DHWSTANDIN_SLEEP=$(HWSTANDIN_SLEEP) -DHWSTANDIN_KEEP=$(HWSTANDIN_KEEP) -c $< -o $@

$(B)/hwstandin.o: source/hwstandin.c source/hwstandin_measure.h ../../common/include/homeGuestAbi.h ../../common/include/home_marks.h ../../common/include/home_hw.h
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -c $< -o $@

$(NAME).elf: $(B)/hwstandin_hdr.o $(B)/hwstandin.o hwstandin.ld
	$(CC) -nostartfiles -nostdlib -T hwstandin.ld -g $(ARCH) -Wl,--no-warn-rwx-segments $(B)/hwstandin_hdr.o $(B)/hwstandin.o -lgcc -o $@

$(NAME).hgi: $(NAME).elf
	$(OBJCOPY) -O binary $< $(B)/hwstandin.raw
	$(SEAL) $(B)/hwstandin.raw $@

clean:
	rm -rf build build-deaf1 build-deaf2 build-sleep build-keep build-keep-give hwstandin-keep.elf hwstandin-keep.hgi hwstandin-keep-give.elf hwstandin-keep-give.hgi hwstandin-sleep.elf hwstandin-sleep.hgi hwstandin.elf hwstandin.hgi hwstandin-deaf1.elf hwstandin-deaf1.hgi hwstandin-deaf2.elf hwstandin-deaf2.hgi
