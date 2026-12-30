OUTPUT_ARCH(arm)
SECTIONS
{
	. = 0;
	.voice : { KEEP(*(.head)) . = ALIGN(4); KEEP(*(.step)) *(.text*) *(.rodata*) . = ALIGN(4); KEEP(*(.file)) . = ALIGN(32); voiceEnd = .; }
	.none : { *(.data*) *(.bss*) *(COMMON) }
	ASSERT(SIZEOF(.none) == 0, "the voice must have no variables of its own")
	ASSERT(SIZEOF(.voice) <= 0x8000, "the voice is longer than VOICE_ROOM")
	/DISCARD/ : { *(.comment) *(.ARM.attributes) *(.ARM.ex*) }
}
