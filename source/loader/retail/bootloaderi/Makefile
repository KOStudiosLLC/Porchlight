#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------
ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

-include $(DEVKITARM)/ds_rules

ifeq ($(OS),Windows_NT)
LZSS			?=	../../../lzss.exe

else

LZSS			?=	lzss

endif
#---------------------------------------------------------------------------------
# BUILD is the directory where object files & intermediate files will be placed
# SOURCES is a list of directories containing source code
# INCLUDES is a list of directories containing extra header files
#---------------------------------------------------------------------------------
TARGET		:=	loadi0
BUILD		:=	build
SOURCES		:=	source source/arm7 source/arm7/libnds source/arm7/save_patches source/arm9 ../common/source ../common/source_general
INCLUDES	:=	include build ../common/include ../common/include_fat
DATA		:=	../data
SPECS		:=  specs
 
#---------------------------------------------------------------------------------
# options for code generation
#---------------------------------------------------------------------------------
ARCH	:=  -mthumb -march=armv4t

CFLAGS	:=	-g -Wall -O2\
			-mcpu=arm7tdmi -mtune=arm7tdmi -fomit-frame-pointer\
			-ffast-math \
			$(ARCH)

CFLAGS	+=	$(INCLUDE) -DARM7 -std=gnu99 -DTWOCARD -DBUILDFATTABLE -DLOADERTYPE0

ASFLAGS	:=	-g $(ARCH) $(INCLUDE)
CFLAGS += $(if $(filter 1,$(HOME_RESIDENT_PROOF)),-DHOME_RESIDENT_PROOF,)
CFLAGS += $(if $(filter 1,$(HOME_STORE_KEPT_PROOF)),-DHOME_STORE_KEPT_PROOF=1,)   # measurement builds only: the card store without the guest's write window
ASFLAGS += $(if $(filter 1,$(HOME_RESIDENT_PROOF)),-DHOME_RESIDENT_PROOF,)
CFLAGS += $(if $(filter 1,$(HOME_THEMED)),-DHOME_THEMED,)
CFLAGS += $(if $(filter 1,$(HOME_ADMIT_CLONEBOOT)),-DHOME_ADMIT_CLONEBOOT,)   # admit cloneboot titles to Home (see main.arm7.c)
CFLAGS += $(if $(filter 1,$(HOME_DIAG_PACK)),-DHOME_PACK_TRACE,)   # EMULATOR-ONLY pack-load trace
ASFLAGS += $(if $(filter 1,$(HOME_THEMED)),-DHOME_THEMED,)
CFLAGS += $(if $(filter 1,$(HOME_GUEST)),-DHOME_GUEST,)   # guest Home, supervisor v2 (home_supervisor.h)
CFLAGS += $(if $(filter 1,$(HOME_PREPARE)),-DHOME_PREPARE=1,)   # the hidden visit at the game's start (homeGuestAbi.h section 6e)
CFLAGS += $(if $(filter 1,$(HOME_HOP)),-DHOME_HOP=1,)   # a trial: games that wait on the card (home_hop.h)
CFLAGS += $(if $(filter 1,$(HOME_HUD)),-DHOME_HUD=1,)   # the level pill over a running game (home_hud.h)
CFLAGS += $(if $(filter 1,$(HOME_KEEPER)),-DHOME_KEEPER=1,)   # Home in a program that owns all of main memory (home_keeper.h)
ASFLAGS += $(if $(filter 1,$(HOME_KEEPER)),-DHOME_KEEPER=1,)
ASFLAGS += $(if $(filter 1,$(HOME_HUD)),-DHOME_HUD=1,)
ASFLAGS += $(if $(filter 1,$(HOME_GUEST)),-DHOME_GUEST,)
ifeq ($(HOME_AUDIO_PROBE),1)
ifneq ($(HOME_GUEST),1)
$(error HOME_AUDIO_PROBE=1 requires HOME_GUEST=1)
endif
CFLAGS += -DHOME_AUDIO_PROBE=1
ASFLAGS += -DHOME_AUDIO_PROBE=1
endif
LDFLAGS	=	-nostartfiles -T $(TOPDIR)/load.ld -g $(ARCH) -Wl,--nmagic -Wl,-Map,$(TARGET).map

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
 
export TOPDIR	:=	$(CURDIR)
export LOADBIN	:=	$(CURDIR)/../nitrofiles_dec/$(TARGET).bin
export LOADBIN_CMP	:=	$(CURDIR)/../nitrofiles/$(TARGET).lz77
export LOADELF	:=	$(CURDIR)/$(TARGET).elf
export DEPSDIR	:=	$(CURDIR)/$(BUILD)

export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
 
CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
#BINFILES	:=	$(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.bin)))
BINFILES	:=	
 
export OFILES	:=	$(addsuffix .o,$(BINFILES)) $(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o)
 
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
	@rm -fr $(BUILD) *.elf
ifeq ($(HOME_AUDIO_PROBE),1)
	@rm -f ../homesupervisor/homesupervisor.lz77 ../homesupervisor/homesupervisor.lz77.tmp
endif
 
 
#---------------------------------------------------------------------------------
else
 
DEPENDS	:=	$(OFILES:.o=.d)
 
#---------------------------------------------------------------------------------
# main targets
#---------------------------------------------------------------------------------
$(LOADBIN_CMP): $(LOADBIN)
	@cp $< $@
	@$(LZSS) -ewn $@

$(LOADBIN)	:	$(LOADELF)


$(LOADELF)	:	$(OFILES)
	@echo linking $(notdir $@)
	@$(LD)  $(LDFLAGS) $(OFILES) $(LIBPATHS) $(LIBS) -o $@
ifeq ($(HOME_AUDIO_PROBE),1)
../../homesupervisor/homesupervisor.lz77: ../../homesupervisor/homesupervisor.bin
	@cp $< $@.tmp
	@$(LZSS) -ewn $@.tmp
	@python3 ../../../tools/home-guest/check-supervisor-pack.py $< $@.tmp
	@mv $@.tmp $@
homeGuestPayload.o: $(TOPDIR)/source/arm7/homeGuestPayload.s ../../homesupervisor/homesupervisor.lz77 ../../homesupervisor/homesupervisor.bin ../../homeguest/standin/standin.hgi
	@echo homeGuestPayload.s
	@$(CC) -MMD -MP -MF $(DEPSDIR)/homeGuestPayload.d -x assembler-with-cpp $(ASFLAGS) -c $(TOPDIR)/source/arm7/homeGuestPayload.s -o $@
endif
	
	
#dldiengine.bin.o : $(CURDIR)/../../data/dldiengine.bin
#	@echo $(notdir $<)
#	$(bin2o)
	
#cardengine_arm9.bin.o : $(CURDIR)/../../data/cardengine_arm9.bin
#	@echo $(notdir $<)
#	$(bin2o)

#cardengine_arm9_reloc.bin.o : $(CURDIR)/../../data/cardengine_arm9_reloc.bin
#	@echo $(notdir $<)
#	$(bin2o)

-include $(DEPENDS)


#---------------------------------------------------------------------------------
%.bin: %.elf
#---------------------------------------------------------------------------------
	@$(OBJCOPY) -O binary $< $@
	@echo built ... $(notdir $@)

#---------------------------------------------------------------------------------
%.bin.o: %.bin
#---------------------------------------------------------------------------------
	@echo $(notdir $<)
	$(bin2o)

#---------------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------------
