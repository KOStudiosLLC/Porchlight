export ARM7_MAJOR	:= 0
export ARM7_MINOR	:= 6
export ARM7_PATCH	:= 0

VERSTRING	:=	$(ARM7_MAJOR).$(ARM7_MINOR).$(ARM7_PATCH)
#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------
ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM)
endif

include $(DEVKITARM)/ds_rules
#---------------------------------------------------------------------------------
# TARGET is the name of the output
# BUILD is the directory where object files & intermediate files will be placed
# SOURCES is a list of directories containing source code
# INCLUDES is a list of directories containing extra header files
#---------------------------------------------------------------------------------
UNIVERSAL	:=	../../universal
TARGET		:=	romsel_dsimenutheme
BUILD		:=	build
include $(dir $(abspath $(firstword $(MAKEFILE_LIST))))../../universal/wlan_diag/sdk.mk
SOURCES		:=	source $(UNIVERSAL)/arm7/source $(UNIVERSAL)/sdmmc/arm7/source $(UNIVERSAL)/source/processorMessages $(UNIVERSAL)/cardIrq
SOURCES += $(UNIVERSAL)/lidSleep/arm7
INCLUDES	:=	include build $(UNIVERSAL)/include $(UNIVERSAL)/arm7/include $(UNIVERSAL)/sdmmc/arm7/include
# A part of one's own (common/navHooks.h): `make NAV_HOOKS=<folder, relative to this one>` takes its hooks7.mk, which may add
# to SOURCES, INCLUDES, HOOKS_CFLAGS and HOOKS_LIBS. Unset, and in Home always: nothing of it is compiled.
NAV_HOOKS ?=
HOOKS_CFLAGS :=
HOOKS_LIBS :=
ifneq ($(NAV_HOOKS),)
include $(dir $(abspath $(firstword $(MAKEFILE_LIST))))$(NAV_HOOKS)/hooks7.mk
HOOKS_CFLAGS += -DNAV_HOOKS=1
endif

#---------------------------------------------------------------------------------
# options for code generation
#---------------------------------------------------------------------------------
ARCH	:=	-march=armv4t -mthumb -mthumb-interwork

CFLAGS	:=	-g -Wall -O2 \
 		-mcpu=arm7tdmi -mtune=arm7tdmi -fomit-frame-pointer\
		-ffast-math \
		-flto \
		$(ARCH)

CFLAGS	+=	$(INCLUDE) -DARM7 $(HOOKS_CFLAGS)

# HUD spec step 7: `make MENU_POWER_TAP_REPLY=1` builds the POWER-tap reply
# (universal/include/common/powerTapReply.h).
# ON by default since v59e36 (the test DSi, 2026-09-23: the accepted reply was never in
# a card build because no cut passed the flag). MENU_POWER_TAP_REPLY=0 turns it off.
MENU_POWER_TAP_REPLY ?= 1
ifeq ($(MENU_POWER_TAP_REPLY),1)
CFLAGS += -DMENU_POWER_TAP_REPLY=1
endif

ASFLAGS	:=	-g $(ARCH) -flto
LDFLAGS	=	-specs=ds_arm7.specs -g $(ARCH) -Wl,--nmagic -Wl,-Map,$(notdir $*).map
# universal/cardIrq/tmioIrqAgain.twl.arm.c
LDFLAGS	+=	-Wl,--wrap=tmioIrqHandler


#---------------------------------------------------------------------------------
# any extra libraries we wish to link with the project
#---------------------------------------------------------------------------------
LIBS	:= $(HOOKS_LIBS) -lmm7 -lnds7


#---------------------------------------------------------------------------------
# list of directories containing libraries, this must be the top level containing
# include and lib
#---------------------------------------------------------------------------------
LIBDIRS	:=	$(LIBNDS)


#---------------------------------------------------------------------------------
# no real need to edit anything past this point unless you need to add additional
# rules for different file extensions
#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------

export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir))

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))

export OFILES	:=	$(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o)

export INCLUDE	:=	$(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
			$(foreach dir,$(LIBDIRS),-I$(dir)/include) \
			-I$(CURDIR)/$(BUILD)

export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib)

export DEPSDIR	:=	$(CURDIR)/$(BUILD)

export OUTPUT	:=	$(CURDIR)/$(TARGET)

#---------------------------------------------------------------------------------
# use CXX for linking C++ projects, CC for standard C
#---------------------------------------------------------------------------------
ifeq ($(strip $(CPPFILES)),)
#---------------------------------------------------------------------------------
	export LD	:=	$(CC)
#---------------------------------------------------------------------------------
else
#---------------------------------------------------------------------------------
	export LD	:=	$(CXX)
#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------

.PHONY: all $(BUILD) clean

all : $(BUILD)

#---------------------------------------------------------------------------------
$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) -C $(BUILD) -f $(CURDIR)/Makefile


#---------------------------------------------------------------------------------
dist: all
#---------------------------------------------------------------------------------
	@tar --exclude=*CVS* --exclude=.svn -cvjf default_arm7-src-$(VERSTRING).tar.bz2 source Makefile
	@tar -cvjf default_arm7-$(VERSTRING).tar.bz2 default.elf

#---------------------------------------------------------------------------------
install: all
#---------------------------------------------------------------------------------
	cp $(TARGET).elf $(LIBNDS)

#---------------------------------------------------------------------------------
clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).elf  $(TARGET).arm7


#---------------------------------------------------------------------------------
else

DEPENDS	:=	$(OFILES:.o=.d)

# Diagnostic SDK units retain SDK-style optimization/sections, not menu LTO/fast-math.
# .twl. basename is required by Calico's linker script for AR6K placement.
wlanManager7.o wlanSnapshot7.o: CFLAGS := -g -Wall -Oz -DNDEBUG -march=armv4t -mtune=arm7tdmi -mthumb -ffunction-sections -fdata-sections $(INCLUDE) -DARM7
wlanAr6k7.twl.arm.o tmioIrqAgain.twl.arm.o: CFLAGS := -g -Wall -Oz -DNDEBUG -march=armv4t -mtune=arm7tdmi -marm -ffunction-sections -fdata-sections $(INCLUDE) -DARM7

#---------------------------------------------------------------------------------
# main targets
#---------------------------------------------------------------------------------

$(OUTPUT).elf	:	$(OFILES) $(LIBNDS)/lib/libnds7.a

-include $(DEPENDS)

#---------------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------------
