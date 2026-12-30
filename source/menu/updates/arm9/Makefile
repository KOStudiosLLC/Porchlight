# The ARM9 of the updates program. Through updates/Makefile.
.SUFFIXES:
ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif
include $(DEVKITARM)/ds_rules
TARGET	:= updates
BUILD	:= build
U	:= ../../universal
PORCH	:= ../../romsel_dsimenutheme/arm9/source
SOURCES	:= source porch $(U)/source/nds_loader $(U)/source/tonccpy $(U)/source/tilepage
FILES	:= $(PORCH)/porchlight/monocypher.twl.c $(PORCH)/porchlight/monocypher-ed25519.twl.c $(U)/arm9/source/reset_compat.c $(U)/arm9/source/swiSoftReset.s $(U)/sdmmc/arm9/source/dldi_internal.c $(U)/source/common/my_dldi.s
INCLUDES := source porch $(U)/include $(U)/arm9/include $(PORCH) $(PORCH)/porchlight
DATA	:= ../data
ARCH	:= -mthumb -mthumb-interwork
# Give it: UPDATES_PAGE=<numbers>, PORCH_TEST_KEY=1 and UPDATES_LOG=1, UPDATES_STUCK=1 (a radio that never lets go), UPDATES_PORT=<number>, UPDATES_ALONE=1 (nobody at the console, alone.h) for trials only
OPTIONS	:= $(if $(UPDATES_PAGE),-DUPDATES_PAGE=\"$(UPDATES_PAGE)\") $(if $(PORCH_TEST_KEY),-DPORCH_TEST_KEY=1) $(if $(UPDATES_LOG),-DUPDATES_LOG=1) $(if $(UPDATES_STUCK),-DUPDATES_STUCK=1) $(if $(UPDATES_PORT),-DUPDATES_PORT=$(UPDATES_PORT)) $(if $(UPDATES_ALONE),-DUPDATES_ALONE=1)
CFLAGS	:= -g -Wall -O2 -ffunction-sections -fdata-sections -march=armv5te -mtune=arm946e-s -fomit-frame-pointer $(ARCH)
CFLAGS	+= $(INCLUDE) -DWIDE_TILES=1 -DPORCH_NDS -DPORCH_UPPER_ONLY -DTILE_FILLS=1 -DARM9 -DNO_PICO_LAUNCHER -DSTANDALONE -DCURRENT_SCREEN_MODE=5 $(OPTIONS)
CXXFLAGS := $(CFLAGS) -fno-rtti -fno-exceptions -std=gnu++17
ASFLAGS	:= -g $(ARCH) $(INCLUDE)
# The interrupt's stack: calico gives it 256 bytes, right above the main thread's. The pages (tilesBlank, tilePage.cpp) need 584 and more; it wrote over the
# main thread's words, and the program stood still as the second page came in. The same size as the menu's (romsel_dsimenutheme/arm9/Makefile says more).
IRQSTACK := '-Wl,--defsym=__sp_irq=ORIGIN(dtcm)+LENGTH(dtcm)+0x100,--defsym=__sp_usr=__sp_irq-0x8c0'
LDFLAGS	= -specs=ds_arm9.specs -g $(ARCH) -Wl,--gc-sections $(IRQSTACK) -Wl,-Map,$(notdir $*.map)
LIBS	:= -lfat -ldswifi9 -lnds9
LIBDIRS	:= $(LIBNDS)
ifneq ($(BUILD),$(notdir $(CURDIR)))
export OUTPUT	:= $(CURDIR)/$(TARGET)
export VPATH	:= $(foreach dir,$(SOURCES) $(DATA) $(sort $(dir $(FILES))),$(CURDIR)/$(dir))
export DEPSDIR	:= $(CURDIR)/$(BUILD)
NAMES	:= $(notdir $(foreach dir,$(SOURCES),$(wildcard $(dir)/*.c $(dir)/*.cpp $(dir)/*.s)) $(FILES))
NAMES	:= $(filter-out nds_bootstrap_loader.c,$(NAMES))
BINFILES := load.bin bootstub.bin
export LD	:= $(CXX)
export OFILES	:= $(addsuffix .o,$(BINFILES)) $(addsuffix .o,$(basename $(NAMES)))
export INCLUDE	:= $(foreach dir,$(INCLUDES),-iquote $(CURDIR)/$(dir)) $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) $(foreach dir,$(LIBDIRS),-I$(dir)/include) -I$(CURDIR)/$(BUILD)
export LIBPATHS	:= $(foreach dir,$(LIBDIRS),-L$(dir)/lib)
.PHONY: $(BUILD)
$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile
else
$(OUTPUT).elf	: $(OFILES)
$(OFILES)	: load.bin.o bootstub.bin.o
%.bin.o	: %.bin
	@$(bin2o)
-include $(DEPSDIR)/*.d
endif
