#---------------------------------------------------------------------------------
# The level pill over a running game (HOME_HUD=1; common/include/home_hud.h). Linked at HSV_HUD_BASE, a file of its own in the
# loader's NitroFS (nitrofiles/homehud.bin), read by bootloaderi when it installs Home. source/hud7.c runs on the ARM7.
#---------------------------------------------------------------------------------
.SUFFIXES:
ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif
include $(DEVKITARM)/ds_rules

BUILD    := build
ARCH    := -marm -mthumb-interwork -march=armv5te -mtune=arm946e-s
CFLAGS  := -g -Wall -Wextra -O2 -std=gnu11 -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns \
           -fomit-frame-pointer -ffunction-sections -fdata-sections -fno-common $(ARCH) -DARM9 -DHOME_GUEST -DHOME_HUD=1 $(INCLUDE)
CFLAGS  += $(if $(filter 1,$(HUD_CLOCK)),-DHUD_CLOCK,)   # test builds: how long each part takes
CFLAGS  += $(if $(filter 1,$(HOME_HOP)),-DHOME_HOP=1,)   # a trial: games that wait on the card (home_hop.h)
ASFLAGS := -g $(ARCH) $(INCLUDE)
LDFLAGS  = -nostartfiles -nostdlib -T $(CURDIR)/../homehud.ld -g $(ARCH) -Wl,--gc-sections \
           -Wl,--no-warn-rwx-segments -Wl,-Map,$(TARGET).map -Wl,--use-blx   # (hud7.o, the ARM7's, calls nobody: that processor has no blx)
LIBS    := -lgcc

ifneq ($(BUILD),$(notdir $(CURDIR)))
export TARGET := homehud
export OUTPUT := $(CURDIR)/$(TARGET)
export DEPSDIR := $(CURDIR)/$(BUILD)
export VPATH := $(CURDIR)/source
export LD := $(CC)
export OFILES := $(patsubst %.s,%.o,$(notdir $(wildcard source/*.s))) $(patsubst %.c,%.o,$(notdir $(wildcard source/*.c)))
export INCLUDE := -I$(CURDIR)/../common/include -I$(CURDIR)/$(BUILD)
export SEAL := $(CURDIR)/../../tools/home-hud/seal.py $(CURDIR)/$(TARGET).bin $(CURDIR)/../homesupervisor/homesupervisor.bin $(CURDIR)/../nitrofiles/$(TARGET).bin
.PHONY: $(BUILD) clean
$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile
	@python3 $(SEAL)
clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).bin $(TARGET).elf
else
$(OUTPUT).bin : $(OUTPUT).elf
	@$(OBJCOPY) -O binary -j .text -j .rodata -j .fast $< $@
	@echo built ... $(notdir $@)
$(OUTPUT).elf : $(OFILES)
	@echo linking $(notdir $@)
	@$(LD) $(LDFLAGS) $(OFILES) $(LIBS) -o $@
sv_paint.o: CFLAGS := $(subst -O2,-Os,$(CFLAGS))
hud.o: CFLAGS := $(CFLAGS) -fno-tree-pre -fno-ipa-cp
hud.o sv_watch.o: CFLAGS := $(CFLAGS) -fno-move-loop-invariants      # with that 1100 bytes, and there are not many left (home_hud.h HSV_HUD_BYTES)
# the one file here that the ARM7 runs
hud7.o: CFLAGS := $(subst -marm,-mthumb,$(subst -O2,-Os,$(subst -march=armv5te -mtune=arm946e-s,-march=armv4t -mtune=arm7tdmi,$(CFLAGS))))
-include $(DEPSDIR)/*.d
endif
