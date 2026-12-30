# The ARM7 of the updates program: the library's services and the order to restart (source/main.c).
.SUFFIXES:
ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif
include $(DEVKITARM)/ds_rules
TARGET	:= updates
BUILD	:= build
ARCH	:= -mthumb -mthumb-interwork
CFLAGS	:= -g -Wall -O2 -mcpu=arm7tdmi -mtune=arm7tdmi -fomit-frame-pointer -ffunction-sections -fdata-sections $(ARCH) $(INCLUDE) -DARM7
LDFLAGS	= -specs=ds_arm7.specs -g $(ARCH) -Wl,--gc-sections -Wl,-Map,$(notdir $*).map
LIBS	:= -lnds7
LIBDIRS	:= $(LIBNDS)
ifneq ($(BUILD),$(notdir $(CURDIR)))
export OUTPUT	:= $(CURDIR)/$(TARGET)
export VPATH	:= $(CURDIR)/source
export DEPSDIR	:= $(CURDIR)/$(BUILD)
export LD	:= $(CC)
export OFILES	:= main.o
export INCLUDE	:= $(foreach dir,$(LIBDIRS),-I$(dir)/include) -I$(CURDIR)/$(BUILD)
export LIBPATHS	:= $(foreach dir,$(LIBDIRS),-L$(dir)/lib)
.PHONY: $(BUILD)
$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile
else
$(OUTPUT).elf	: $(OFILES)
-include $(DEPSDIR)/*.d
endif
