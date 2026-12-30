#---------------------------------------------------------------------------------
# Resident themed-library payload (HOME_THEMED). Built with the pinned SDK,
# linked at the fixed arena address, packed into the HPK1 file by the host
# generator. Not part of the .nds NitroFS.
#---------------------------------------------------------------------------------
.SUFFIXES:
ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif
include $(DEVKITARM)/ds_rules

BUILD    := build
SOURCES  := source
INCLUDES := include ../common/include

ARCH   := -mthumb -mthumb-interwork -march=armv5te -mtune=arm946e-s
CFLAGS := -g -Wall -Wextra -Os -std=gnu11 -fomit-frame-pointer -ffunction-sections -fdata-sections \
          -fno-common -fstack-usage $(ARCH) -DARM9 -DHOME_THEMED
HOME_CARD ?= 1
CFLAGS += -DHOME_CARD=$(HOME_CARD)
HOME_CARD_RASTER_BENCH ?= 0
CFLAGS += -DHOME_CARD_RASTER_BENCH=$(HOME_CARD_RASTER_BENCH)
CFLAGS += $(INCLUDE)
CFLAGS += $(if $(filter 1,$(HOME_SWITCH)),-DHOME_SWITCH,)   # confirmed game switch (home_switch.h)
CFLAGS += $(if $(filter 1,$(HOME_SERVED_READ)),-DHOME_SERVED_READ,)   # served SD reads while suspended (home_served_read.h)
CFLAGS += $(if $(filter 1,$(HOME_DIAG)),-DHOME_DIAG_ENTRY_TIMING,)   # EMULATOR-ONLY timing diagnostic
CFLAGS += $(if $(filter 0,$(HOME_THPK_ONE_PASS)),-DTHPK_ONE_PASS=0,)   # 0: theme package checked in two walks, as before (theme_pack.c)
LDFLAGS = -nostartfiles -T $(CURDIR)/../homeresident.ld -g $(ARCH) -Wl,--gc-sections -Wl,-Map,$(notdir $*.map)
LIBS   :=
LIBDIRS := $(LIBNDS)

ifneq ($(BUILD),$(notdir $(CURDIR)))
export TARGET := homeresident
export OUTPUT := $(CURDIR)/$(TARGET)
export DEPSDIR := $(CURDIR)/$(BUILD)
export VPATH := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
CFILES := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
export LD := $(CC)
export OFILES := $(CFILES:.c=.o)
export INCLUDE := $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) $(foreach dir,$(LIBDIRS),-I$(dir)/include) -I$(CURDIR)/$(BUILD)
export LIBPATHS := $(foreach dir,$(LIBDIRS),-L$(dir)/lib)
.PHONY: $(BUILD) clean
$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile
clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).bin $(TARGET).elf
else
$(OUTPUT).bin : $(OUTPUT).elf
	@$(OBJCOPY) -O binary $< $@
	@echo built ... $(notdir $@)
$(OUTPUT).elf : $(OFILES)
# The CRC kernel is the hot loop of every Home entry. This one file is built as ARM
# code at -O2 (a table round is three ARM instructions); everything else stays Thumb -Os.
home_crc32.o : CFLAGS := $(filter-out -mthumb -Os,$(CFLAGS)) -marm -O2
-include $(DEPSDIR)/*.d
endif
