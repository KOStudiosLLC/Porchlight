# Home guest harness: a bare-metal test double of the Home supervisor.
#   make -C tools/home-guest/harness GUEST=<path.hgi> OUT=<build dir> [NO_SERVICE=1]
# produces OUT/harness.nds (devkitARM + ndstool only; no libnds, no Calico).
HERE    := $(patsubst %/,%,$(dir $(abspath $(lastword $(MAKEFILE_LIST)))))
DKA     ?= /opt/devkitpro/devkitARM/bin
NDSTOOL ?= /opt/devkitpro/tools/bin/ndstool
# The ABI copy the guest images are built against (2.0; never edited here).
ABI_DIR ?= $(abspath $(HERE)/../../../universal/home_guest/include)
CC      := $(DKA)/arm-none-eabi-gcc

ifeq ($(strip $(GUEST)),)
$(error GUEST=<path.hgi> is required)
endif
ifeq ($(strip $(OUT)),)
$(error OUT=<build dir> is required)
endif
OUT := $(abspath $(OUT))

CFLAGS_COMMON := -O2 -Wall -Wextra -ffreestanding -fno-builtin -nostdlib -fno-delete-null-pointer-checks \
                 -std=gnu11 -Wl,--no-warn-rwx-segments -I$(ABI_DIR) -I$(HERE)/arm9
ARM9FLAGS := -marm -mcpu=arm946e-s -mthumb-interwork
ARM7FLAGS := -marm -mcpu=arm7tdmi -mthumb-interwork
ifeq ($(NO_SERVICE),1)
ARM7DEFS := -DNO_SERVICE
endif

ARM9_SRC := $(HERE)/arm9/crt0.S $(HERE)/arm9/sv.S $(HERE)/arm9/guest.S $(HERE)/arm9/harness.c $(HERE)/arm9/hio.c
ARM7_SRC := $(HERE)/arm7/crt0.s $(HERE)/arm7/keys7.c
HDRS     := $(HERE)/arm9/svctx.h $(HERE)/arm9/svpresent.h $(HERE)/arm9/hio.h $(HERE)/mailbox.h $(ABI_DIR)/homeGuestAbi.h

.PHONY: all clean FORCE
all: $(OUT)/harness.nds

# the guest is copied every time (the .hgi may change under the same name)
$(OUT)/guest.hgi: FORCE
	@mkdir -p $(OUT)
	@cmp -s $(GUEST) $@ 2>/dev/null || cp $(GUEST) $@

$(OUT)/service.flag: FORCE
	@mkdir -p $(OUT)
	@echo "NO_SERVICE=$(NO_SERVICE)" | cmp -s - $@ || echo "NO_SERVICE=$(NO_SERVICE)" > $@

# present() runs from the supervisor reserve (arm9.ld maps svpresent.o there):
# its own object, no jump tables (they would land in .rodata).
$(OUT)/svpresent.o: $(HERE)/arm9/svpresent.c $(HDRS)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS_COMMON) $(ARM9FLAGS) -fno-jump-tables -c -o $@ $<

$(OUT)/arm9.elf: $(ARM9_SRC) $(HDRS) $(HERE)/arm9.ld $(OUT)/guest.hgi $(OUT)/svpresent.o
	$(CC) $(CFLAGS_COMMON) $(ARM9FLAGS) -Wa,-I,$(OUT) -T $(HERE)/arm9.ld -Wl,-Map,$(OUT)/arm9.map \
	    -o $@ $(ARM9_SRC) $(OUT)/svpresent.o -lgcc

$(OUT)/arm7.elf: $(ARM7_SRC) $(HERE)/mailbox.h $(HERE)/arm7.ld $(OUT)/service.flag
	$(CC) $(CFLAGS_COMMON) $(ARM7FLAGS) $(ARM7DEFS) -T $(HERE)/arm7.ld -Wl,-Map,$(OUT)/arm7.map \
	    -o $@ $(ARM7_SRC) -lgcc

# From the ELFs: the ARM9's TWL segment (arm9.ld) makes ndstool write unit
# code 0x02, the header melonDS boots in DSi mode with 16 MiB.
$(OUT)/harness.nds: $(OUT)/arm9.elf $(OUT)/arm7.elf
	$(NDSTOOL) -c $@ -9 $(OUT)/arm9.elf -7 $(OUT)/arm7.elf -g HGHN 01 "HGHARNESS" > $(OUT)/ndstool.log
	@$(NDSTOOL) -i $@ | grep -q "Unit code.*0x02" || { echo "harness.nds: unit code is not 0x02"; rm -f $@; exit 1; }

clean:
	rm -rf $(OUT)
FORCE:
