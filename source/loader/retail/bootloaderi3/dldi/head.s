@ The memory card for programs of the DS kind that ask for a driver ("DLDI"): a file of the usual form, put into the program
@ by ../source/cardDriver.c. Its code is linked at 0xBF800000, an address no instruction looks like; whoever puts it into a
@ program moves every pointer in the header, the glue and the offset table from there.
#include <nds/arm9/dldi_asm.h>
	.section ".crt0", "ax"
	.global _start
	.align 4
	.arm
	.word 0xBF8DA5ED
	.asciz " Chishm"
	.byte 0x01, DLDI_SIZE_8KB, FIX_GOT | FIX_GLUE | FIX_BSS, 0x00
	.align 4
	.asciz "DSi memory card"
	.align 6
	.word __text_start, __data_end, __glue_start, __glue_end, __got_start, __got_end, __bss_start, __bss_end
	.ascii "DSID"
	.word FEATURE_MEDIUM_CANREAD | FEATURE_MEDIUM_CANWRITE | FEATURE_SLOT_GBA
	.word startup, isInserted, readSectors, writeSectors, clearStatus, shutdown
_start:
	.global disk
disk:	.word 0, 0                      @ a disk in memory in the card's place: where, how many sectors (cardDriver.c)
	.global noted
noted:	.word 0                         @ not 0: what is read into an area is noted: BrewFiled, and
	.word readNoted                 @ the function that goes into the place of readSectors then
	.end
