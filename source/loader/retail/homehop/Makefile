# homehop.bin: games that wait on the card, a trial (home_hop.h). Its own file, read into memory lent to Home when a hop is asked for.
D  := $(DEVKITARM)/bin/arm-none-eabi-
I  := -I../common/include -Isource
F9 := -Os -Wall -Wextra -ffreestanding -ffunction-sections -fno-common -fno-tree-loop-im -march=armv5te -mtune=arm946e-s $(I) -DHOME_HOP=1 -DARM9
F7 := -Os -fno-ipa-ra -fno-jump-tables -fno-tree-loop-distribute-patterns -Wall -Wextra -ffreestanding -ffunction-sections -fno-common -fno-tree-loop-im -mcpu=arm7tdmi -mthumb $(I) -DHOME_HOP=1 -DARM7
B  := build
homehop.bin: $(B)/homehop.elf
	$(D)objcopy -O binary $< $@
	truncate -s 32768 $@
$(B)/homehop.elf: source/hop9.c source/hopgx.c source/hop9_cpu.s source/hop7.c source/hop7_cpu.s source/hopgx.h ../common/include/home_hop.h hop.ld Makefile
	mkdir -p $(B)
	$(D)gcc $(F9) -mthumb $(HOP_TEST) -c source/hop9.c -o $(B)/hop9.o
	$(D)gcc $(F9) -mthumb -fno-move-loop-invariants -fno-reorder-blocks -fno-tree-coalesce-vars -c source/hopgx.c -o $(B)/hopgx.o      # (216 bytes shorter: the file is full)
	$(D)gcc $(F9) -x assembler-with-cpp -c source/hop9_cpu.s -o $(B)/hop9_cpu.o
	$(D)gcc $(F7) $(HOP_TEST) -c source/hop7.c -o $(B)/hop7.o
	$(D)gcc -mcpu=arm7tdmi $(I) -x assembler-with-cpp -c source/hop7_cpu.s -o $(B)/hop7_cpu.o
	$(D)gcc -nostdlib -nostartfiles -T hop.ld -Wl,--no-warn-rwx-segments -Wl,-Map,$(B)/homehop.map $(B)/hop9.o $(B)/hopgx.o $(B)/hop9_cpu.o $(B)/hop7.o $(B)/hop7_cpu.o -lgcc -o $@
	$(D)size $@
	@! $(D)nm -u $(B)/hop7.o | grep -v 'hop7Take\|hop7Copy\|hop7Come\|hop7Same\|hop7Fill\|hopCodeEnd' | grep . || { echo 'hop7.c calls a library routine: they are the first processor'"'"'s'; exit 1; }
	@! $(D)objdump -d $(B)/hop7.o $(B)/hop7_cpu.o | grep -w 'blx\|clz' || { echo 'an instruction the second processor lacks'; exit 1; }
