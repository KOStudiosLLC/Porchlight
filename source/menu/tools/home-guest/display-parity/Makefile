# Home display parity ROM (source/parity.c says what it proves).
#
#   make CALICO=<pinned calico>                  -> display-parity.nds
#   make CALICO=<pinned calico> MUTATION=<name>  -> display-parity-<name>.nds, a negative control:
#                                                   the renderer with one deliberate mistake (mutate.py)
#
# The software gl2d and compositor are compiled from the guest's own files
# (universal/home_guest/runtime/hgGl2d.c, hgCompose.c) with the guest's flags.
# The same toolchain and libnds as the menu: devkitARM, libnds 2.0, the pinned
# Calico the menu's build uses (CALICO=, as in romsel_dsimenutheme).
ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif
DEVKITPRO ?= /opt/devkitpro
CALICO    ?= $(DEVKITPRO)/calico
LIBNDS    := $(DEVKITPRO)/libnds
PREFIX    := $(DEVKITARM)/bin/arm-none-eabi-
CC        := $(PREFIX)gcc

ROOT      := $(abspath ../../..)
RUNTIME   := $(ROOT)/universal/home_guest/runtime
HGINC     := $(ROOT)/universal/home_guest/include

MUTATION  ?=
ifeq ($(strip $(MUTATION)),)
NAME      := display-parity
BUILD     := build
HGSRC     := $(RUNTIME)
else
NAME      := display-parity-$(MUTATION)
BUILD     := build-$(MUTATION)
HGSRC     := $(BUILD)/mutated
endif

# the guest's code-generation flags (romsel_dsimenutheme/arm9/Makefile)
CFLAGS    := -g -Wall -O2 -march=armv5te -mtune=arm946e-s -fomit-frame-pointer -ffast-math -mthumb -mthumb-interwork \
             -std=gnu11 -DARM9 -D__NDS__ -iquote $(HGINC) -iquote source -I$(LIBNDS)/include -I$(CALICO)/include \
             $(if $(TRACE),-DPARITY_TRACE=1) -DPARITY_MUTATION='"$(if $(MUTATION),$(MUTATION),none)"'
LDFLAGS   := -specs=$(CALICO)/share/ds9.specs -g -mthumb -mthumb-interwork -Wl,-Map,$(BUILD)/$(NAME).map \
             -L$(LIBNDS)/lib -L$(CALICO)/lib
LIBS      := -lnds9 -lcalico_ds9

OBJS      := $(BUILD)/parity.o $(BUILD)/scenes.o $(BUILD)/hgGl2d.o $(BUILD)/hgCompose.o

.PHONY: all clean
all: $(NAME).nds

$(NAME).nds: $(BUILD)/$(NAME).elf
	ndstool -c $@ -9 $< -7 $(CALICO)/bin/ds7_maine.elf -b $(CALICO)/share/nds-icon.bmp "Home display parity;$(if $(MUTATION),negative control $(MUTATION),software gl2d vs hardware);TWiLight Menu++ Home"

$(BUILD)/$(NAME).elf: $(OBJS)
	$(CC) $(LDFLAGS) $(OBJS) $(LIBS) -o $@

$(BUILD)/%.o: source/%.c source/scenes.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/hgGl2d.o: $(HGSRC)/hgGl2d.c $(HGINC)/hgGl2d.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/hgCompose.o: $(HGSRC)/hgCompose.c $(HGINC)/hgCompose.h $(HGINC)/hgGl2d.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

ifneq ($(strip $(MUTATION)),)
$(HGSRC)/hgGl2d.c $(HGSRC)/hgCompose.c: $(RUNTIME)/hgGl2d.c $(RUNTIME)/hgCompose.c mutate.py | $(BUILD)
	python3 mutate.py $(MUTATION) $(RUNTIME) $(HGSRC)
endif

$(BUILD):
	mkdir -p $@

clean:
	rm -rf build build-* display-parity*.nds
