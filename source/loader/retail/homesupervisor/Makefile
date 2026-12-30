#---------------------------------------------------------------------------------
# Supervisor v2 ("guest Home", HOME_GUEST=1). Built with the pinned SDK, linked
# at HSV_BASE, embedded into the bootloader (bootloaderi) which installs it
# into the Home arena at game boot. Not part of the .nds NitroFS.
#---------------------------------------------------------------------------------
.SUFFIXES:
ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif
include $(DEVKITARM)/ds_rules

BUILD    := build
SOURCES  := source
INCLUDES := ../common/include

ARCH    := -marm -mthumb-interwork -march=armv5te -mtune=arm946e-s
CFLAGS  := -g -Wall -Wextra -O2 -std=gnu11 -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns \
           -fomit-frame-pointer -ffunction-sections -fdata-sections -fno-common $(ARCH) -DARM9 -DHOME_GUEST
CFLAGS  += $(INCLUDE)
CFLAGS  += $(if $(filter 1,$(HOME_DSP_CLOCK)),-DHOME_DSP_CLOCK=1,)
CFLAGS += $(if $(filter 1,$(HOME_SOUND_TEST)),-DHOME_SOUND_TEST=1,)   # the sound route's test kit (homeguest/soundtest)
CFLAGS  += $(if $(filter 1,$(HOME_SWITCH)),-DHOME_SWITCH=1,)
CFLAGS  += $(if $(filter 1,$(HOME_HARDWARE)),-DHOME_HARDWARE=1,)   # the hardware session (interface 2.5, section 6c)
CFLAGS += $(if $(filter 1,$(HOME_PREPARE)),-DHOME_PREPARE=1,)   # the hidden visit at the game's start (homeGuestAbi.h section 6e)
CFLAGS  += $(if $(HOME_REFILL_FRAMES),-DHOME_REFILL_FRAMES=$(HOME_REFILL_FRAMES),)   # card-cache reads before the resume (default 0)
CFLAGS  += $(if $(filter 1,$(HOME_HOP)),-DHOME_HOP=1,)   # a trial: games that wait on the card (home_hop.h)
ifeq ($(HOME_AUDIO_PROBE)$(if $(filter 1,$(HOME_HOP)),-,),1)   # (the trial needs its room)
ifneq ($(HOME_GUEST),1)
$(error HOME_AUDIO_PROBE=1 requires HOME_GUEST=1)
endif
CFLAGS += -DHOME_AUDIO_PROBE=1
endif
CFLAGS  += -DHOME_TIMER_PHASE=$(if $(filter 0,$(HOME_TIMER_PHASE)),0,1)   # exact timer phase, one pause point (0 = the old stop/start)
ASFLAGS := -g $(ARCH) $(INCLUDE)
ASFLAGS += -DHOME_TIMER_PHASE=$(if $(filter 0,$(HOME_TIMER_PHASE)),0,1)
ASFLAGS += -DHOME_HARDWARE=$(if $(filter 1,$(HOME_HARDWARE)),1,0)
CFLAGS  += $(if $(filter 1,$(HOP_TEST_REFUSE)),-DHOP_TEST_REFUSE=1,)   # a test: no Switch ever takes place
CFLAGS  += $(if $(filter 1,$(HOP_TURN_TEST)),-DHOP_TURN_TEST=1,)   # a test: every Home that sees taps counts as left from its first page
ASFLAGS += -DHOME_HOP=$(if $(filter 1,$(HOME_HOP)),1,0)
ASFLAGS += $(if $(filter 1,$(HOME_HUD)),-DHOME_HUD=1,)   # the level pill over a running game (home_hud.h)
LDFLAGS  = -nostartfiles -nostdlib -T $(CURDIR)/../homesupervisor.ld -g $(ARCH) -Wl,--gc-sections \
           -Wl,--no-warn-rwx-segments -Wl,-Map,$(TARGET).map -Wl,--use-blx   # (sv_look7.s, the ARM7's, calls nobody: that processor has no blx)
LIBS    := -lgcc

ifneq ($(BUILD),$(notdir $(CURDIR)))
export TARGET := homesupervisor
export OUTPUT := $(CURDIR)/$(TARGET)
export DEPSDIR := $(CURDIR)/$(BUILD)
export VPATH := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
CFILES := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
SFILES := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
export LD := $(CC)
export OFILES := $(SFILES:.s=.o) $(CFILES:.c=.o)
export INCLUDE := $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) -I$(CURDIR)/$(BUILD)
.PHONY: $(BUILD) clean
$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile
clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).bin $(TARGET).elf
else
$(OUTPUT).bin : $(OUTPUT).elf
	@$(OBJCOPY) -O binary -j .text -j .rodata -j .data $< $@
	@echo built ... $(notdir $@)
$(OUTPUT).elf : $(OFILES)
	@echo linking $(notdir $@)
	@$(LD) $(LDFLAGS) $(OFILES) $(LIBS) -o $@
# A make-variable change alone cannot invalidate an existing object.
# Never carry the previous build's clock policy into a new supervisor.
.PHONY: force-clock-policy
sv_main.o sv_hop.o sv_hop7.o: force-clock-policy
# Leave room for the checked post-Close loan alongside quick swap.
# Keep the existing ARM/Thumb choices and the timing assembly unchanged.
ifeq ($(HOME_HOP),1)
sv_main.o: CFLAGS := $(subst -O2,-Os,$(CFLAGS))
endif
sv_hop.o: CFLAGS := $(subst -O2,-Os,$(subst -marm,-mthumb,$(CFLAGS)))
-include $(DEPSDIR)/*.d
endif
