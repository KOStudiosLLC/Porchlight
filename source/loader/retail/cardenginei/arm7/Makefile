#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------

ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

include $(DEVKITARM)/ds_rules

ifeq ($(OS),Windows_NT)
LZSS			?=	../../../../lzss.exe

else

LZSS			?=	lzss

endif
#---------------------------------------------------------------------------------
# BUILD is the directory where object files & intermediate files will be placed
# SOURCES is a list of directories containing source code
# INCLUDES is a list of directories containing extra header files
# DATA is a list of directories containing binary files
# all directories are relative to this makefile
#---------------------------------------------------------------------------------
BUILD			:=	build
SOURCES			:=	source source/patcher source/libnds ../../common/source ../../common/source_general
INCLUDES		:=	include include/patcher ../../common/include ../../common/include_fat
DATA			:=	data


#---------------------------------------------------------------------------------
# options for code generation
#---------------------------------------------------------------------------------
ARCH	:=	-mthumb -march=armv4t

CFLAGS	:=	-g -Wall -O2\
			-mcpu=arm7tdmi -mtune=arm7tdmi -fomit-frame-pointer\
			-ffast-math \
			$(ARCH)

# ADD -DDEBUG here for logging/debug
CFLAGS	+=	$(INCLUDE) -DARM7 -DTWOCARD
# GCC believes a Thumb callee leaves r0-r3 as they were when its body does not touch them, but the interworking
# return is "pop {r0}; bx r0": htpRestoreNow handed htpBurst5 a code address for its list, so a request that paused
# the game and was then refused or put off left the game's timers held and its sound off.
CFLAGS	+=	-fno-ipa-ra
CFLAGS += $(if $(filter 1,$(HOME_DIAG7)),-DHOME_DIAG_ARM7_GATE,)   # EMULATOR-ONLY entry-gate frame counts
CFLAGS += $(if $(filter 1,$(HOME_CATALOGUE_IO)),-DHOME_CATALOGUE_IO=1,)
CFLAGS += $(if $(filter 1,$(HOME_SWITCH)),-DHOME_SWITCH,)   # confirmed game switch (home_switch.h)
CFLAGS += $(if $(filter 1,$(HOME_GUEST)),-DHOME_GUEST,)   # guest Home, supervisor v2 (home_supervisor.h)
CFLAGS += $(if $(filter 1,$(HOME_LID_TEST_BUSY)),-DHOME_LID_TEST_BUSY=1,)   # proof builds only: the lid's sleep as if the power bus were in use
CFLAGS += $(if $(filter 1,$(HOME_LID_STOP)),-DHOME_LID_STOP=1,)   # the lid during a visit: the real sleep (homeGuestService.c lidSleep)
CFLAGS += $(if $(filter 1,$(HOME_HOP)),-DHOME_HOP=1,)   # a trial: games that wait on the card (home_hop.h)
CFLAGS += $(if $(filter 1,$(HOME_HUD)),-DHOME_HUD=1,)   # the level pill over a running game (home_hud.h)
CFLAGS += $(if $(filter 1,$(HOME_SOUND_TEST)),-DHOME_SOUND_TEST=1,)   # the sound route's test kit (homeguest/soundtest)
ifeq ($(HOME_AUDIO_PROBE),1)
ifneq ($(HOME_GUEST),1)
$(error HOME_AUDIO_PROBE=1 requires HOME_GUEST=1)
endif
CFLAGS += -DHOME_AUDIO_PROBE=1 # opt-in read-only capture probe
endif
CFLAGS += $(if $(HOME_TP_FORCE_NOTNOW),-DHOME_TP_FORCE_NOTNOW=$(HOME_TP_FORCE_NOTNOW),)   # proof builds: the first N asks of a press are answered "not now"
CFLAGS += -DHOME_TIMER_PHASE=$(if $(filter 0,$(HOME_TIMER_PHASE)),0,1)   # guest Home: exact ARM7 timer phase (0 = the old stop/start)
CXXFLAGS	:=	$(CFLAGS) -fno-rtti -fno-exceptions

ASFLAGS	:=	-g $(ARCH) $(INCLUDE)
ASFLAGS += $(if $(filter 1,$(HOME_CATALOGUE_IO)),-DHOME_CATALOGUE_IO=1,)
ASFLAGS += $(if $(filter 1,$(HOME_HOP)),-DHOME_HOP=1,)
ASFLAGS += $(if $(filter 1,$(HOME_GUEST)),-DHOME_GUEST,) -DHOME_TIMER_PHASE=$(if $(filter 0,$(HOME_TIMER_PHASE)),0,1)
LDFLAGS	=	-nostartfiles -T cardengine.ld -g $(ARCH) -Wl,--nmagic -Wl,-Map,$(notdir $*).map

#---------------------------------------------------------------------------------
# any extra libraries we wish to link with the project
#---------------------------------------------------------------------------------
LIBS	:=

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

export TARGET	:=	cardenginei_arm7
export OUTPUT	:=	$(CURDIR)/../../nitrofiles_dec/$(TARGET)
export OUTPUT_CMP	:=	$(CURDIR)/../../nitrofiles/$(TARGET)
export DEPSDIR	:=	$(CURDIR)/$(BUILD)

export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir)) \
					$(foreach dir,$(DATA),$(CURDIR)/$(dir))

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
BINFILES	:=	$(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.*)))

export OFILES	:=	$(addsuffix .o,$(BINFILES)) \
					$(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o)

export INCLUDE	:=	$(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
					$(foreach dir,$(LIBDIRS),-I$(dir)/include) \
					-I$(CURDIR)/$(BUILD)

export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib)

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

.PHONY: $(BUILD) clean
 
#---------------------------------------------------------------------------------
$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) -C $(BUILD) -f $(CURDIR)/Makefile

#---------------------------------------------------------------------------------
clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).elf $(TARGET).arm7
 
 
#---------------------------------------------------------------------------------
else
 
DEPENDS	:=	$(OFILES:.o=.d)
 
#---------------------------------------------------------------------------------
# main targets
#---------------------------------------------------------------------------------
$(OUTPUT_CMP).lz77: $(OUTPUT).bin
	@cp $< $@
	@$(LZSS) -ewf $@

$(OUTPUT).bin:	$(DEPSDIR)/$(TARGET).elf
# What only changes the game's program once, as it is started again, is built small: this part is full to the last hundred bytes.
patch_arm9.o patch_arm7.o save_patch_universal.o save_patch_v1.o save_patch_v2.o save_patch_v5.o hook_arm9.o hook_arm7.o find_arm7.o find_arm9.o decompress.o inGameMenu.o find_common.o homeCatalogueIo.o clock.o: CFLAGS += -Os

$(DEPSDIR)/$(TARGET).elf:	cardengine.ld $(OFILES)
#	@echo linking $(notdir $@)
#	@$(LD)  $(LDFLAGS) $(OFILES) $(LIBPATHS) $(LIBS) -o $@

ifeq ($(HOME_HOP),1)
cardengine.o: CFLAGS := $(subst -O2,-Os,$(CFLAGS))   # room for the trial only
endif

cardengine.ld:	$(CURDIR)/../cardengine.ld.in
	$(CPP) -P $(INCLUDE) $< $@


#---------------------------------------------------------------------------------
%.bin	:	%.elf
#---------------------------------------------------------------------------------
	@$(OBJCOPY) -O binary $< $@
	@echo built ... $(notdir $@)

-include $(DEPENDS)
 
#---------------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------------
