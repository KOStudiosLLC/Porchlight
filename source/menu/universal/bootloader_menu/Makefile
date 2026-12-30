#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------
ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM)
endif

-include $(DEVKITARM)/ds_rules

#---------------------------------------------------------------------------------
# BUILD is the directory where object files & intermediate files will be placed
# SOURCES is a list of directories containing source code
# INCLUDES is a list of directories containing extra header files
#---------------------------------------------------------------------------------
UNIVERSAL	:=	../
TARGET		:=	load
BUILD		?=	build
SOURCES		:=	source source/patches $(UNIVERSAL)/source/tonccpy
INCLUDES	:=	build $(UNIVERSAL)/include
SPECS		:=  specs
 
#---------------------------------------------------------------------------------
# options for code generation
#---------------------------------------------------------------------------------
ARCH	:=	-mthumb -mthumb-interwork

CFLAGS	:=	-g -Wall -O2\
			-mcpu=arm7tdmi -mtune=arm7tdmi -fomit-frame-pointer\
			-ffast-math \
			-flto \
			$(ARCH)

# Corrected per lead review: -DARM9 alongside -DARM7 was the WRONG fix.
# It does not just widen preprocessor visibility inertly - libnds's own
# nds/bios.h, nds/system.h, and calico's arm7/sound.h + arm9/sound.h all
# genuinely #ifdef ARM7 / #ifdef ARM9 their content into mutually-exclusive
# sections (confirmed by reading each header directly), so defining BOTH
# at once pulled in both sections together and caused real conflicting-
# declaration/redefinition errors (swiSetHaltCR, powerOn/powerOff,
# soundChSetVolume/soundSetMixerConfig/soundPrepareCap, i2cReadRegister/
# i2cWriteRegister) that do not occur in a real single-core build.
#
# source/boot.c already has its own local fix for the one place it
# genuinely needs an ARM9-only header (nds/arm9/video.h / arm9/input.h):
# it brackets that #include with its own `#define ARM9` / `#undef ARM7`
# ... `#undef ARM9` / `#define ARM7` (pre-existing in this project, not
# added by this port). That local toggle is correct on its own - it only
# broke because THIS Makefile's own now-removed global -DARM9 collided
# with it (the file's `#undef ARM7`/`#define ARM7` was fighting a command-
# line -DARM7 that this same global -DARM9 addition left permanently
# shadowed by ARM9's own section), producing the exact
# conflicting-declaration/redefinition cascade above. -DARM7 alone,
# matching this build's real single-core nature, is correct and
# sufficient; boot.c's own local bracketing does the rest.
CFLAGS	+=	$(INCLUDE) $(EXTRA_CFLAGS) -DARM7

ASFLAGS	:=	-g $(ARCH) -flto $(EXTRA_CFLAGS) $(INCLUDE)
LDFLAGS	=	-nostartfiles -T $(TOPDIR)/load.ld -g $(ARCH) -Wl,-Map,$(TARGET).map

# Modern-toolchain note: -lnds7 alone now leaves real, defined symbols
# unresolved at link time (cdcReadReg/cdcWriteReg/svcWaitByLoop -
# confirmed via arm-none-eabi-nm that they exist, defined, in
# libcalico_ds7.a, not just declared) - modern libnds is a thin wrapper
# over Calico and no longer bundles these itself. devkitARM's own
# ds_rules normally adds -lcalico_ds7 automatically whenever -lnds7 is in
# LIBS (see its %.elf: _EXTRALIBS rule), but that auto-detection only
# fires through ds_rules' own generic %.elf recipe - this Makefile's own,
# older, hand-written $(LOADELF) link rule below predates Calico and
# never used it, so it is added explicitly here instead.
LIBS	:=	-lnds7 -lcalico_ds7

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
 
export TOPDIR	:=	$(CURDIR)
export LOADBIN	:=	$(CURDIR)/$(TARGET).bin
export LOADELF	:=	$(CURDIR)/$(TARGET).elf
export DEPSDIR	:=	$(CURDIR)/$(BUILD)

export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
 
export CC		:=	$(PREFIX)gcc
export CXX		:=	$(PREFIX)g++
export AR		:=	$(PREFIX)ar
export OBJCOPY	:=	$(PREFIX)objcopy
 
CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
 
export OFILES	:=	$(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o)
 
export INCLUDE	:=	$(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
					$(foreach dir,$(LIBDIRS),-I$(dir)/include) \
					-I$(CURDIR)/$(BUILD)
 
export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib)

#---------------------------------------------------------------------------------
# use CC for linking standard C
#---------------------------------------------------------------------------------
export LD	:=	$(CC)
#---------------------------------------------------------------------------------

.PHONY: $(BUILD) clean
 
#---------------------------------------------------------------------------------
$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) -C $(BUILD) -f $(CURDIR)/Makefile 
 
#---------------------------------------------------------------------------------
clean:
	@echo clean ...
	@rm -fr $(BUILD) *.elf *.bin
 
 
#---------------------------------------------------------------------------------
else
 
DEPENDS	:=	$(OFILES:.o=.d)
 
#---------------------------------------------------------------------------------
# main targets
#---------------------------------------------------------------------------------
$(LOADBIN)	:	$(LOADELF)
	@$(OBJCOPY) -O binary $< $@
	@echo built ... $(notdir $@)


$(LOADELF)	: $(OFILES)
	@echo linking $(notdir $@)
	@$(LD)  $(LDFLAGS) $(OFILES) $(LIBPATHS) $(LIBS) -o $@

arm9mpu_reset.o: mpu_reset.bin

mpu_reset.bin: mpu_reset.elf
	$(OBJCOPY) -O binary $< $@

mpu_reset.elf: $(TOPDIR)/arm9code/mpu_reset.s
	$(CC) $(ASFLAGS) -Ttext=0 -x assembler-with-cpp -nostartfiles -nostdlib $< -o $@

-include $(DEPENDS)
#---------------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------------