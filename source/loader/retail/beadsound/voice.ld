OUTPUT_ARCH(arm)
SECTIONS
{
	. = 0x02478000;		/* VOICE_AT: the pill's code for the ARM9 runs only there */
	.voice : { KEEP(*(.head)) KEEP(*(.mark)) KEEP(*(.pill)) . = ALIGN(4); KEEP(*(.step)) *(.text*) *(.rodata*) . = ALIGN(4); KEEP(*(.file)) . = ALIGN(32); voiceEnd = .; }
	.none : { *(.data*) *(.bss*) *(COMMON) }
	ASSERT(pill9 == 0x02478064 + 1 || pill9 == 0x02478064, "the pill is not at VOICE_FIXED + 4")
	ASSERT(SIZEOF(.none) == 0, "the voice must have no variables of its own")
	ASSERT(SIZEOF(.voice) <= 0x8000 - 32, "the voice reaches the last line of VOICE_ROOM")
	/DISCARD/ : { *(.comment) *(.ARM.attributes) *(.ARM.ex*) }
}
