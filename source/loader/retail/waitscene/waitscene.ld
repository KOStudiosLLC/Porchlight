OUTPUT_ARCH(arm)
MEMORY { itcm : ORIGIN = 0x01002000, LENGTH = 24K }
SECTIONS
{
	.text : { KEEP(*(.head)) *(.text*) *(.rodata*) *(.data*) . = ALIGN(4); } >itcm
	.once : { *(.once*) } >itcm
	/* start() has read .once before it clears this; the supervisor's clock stub is at 0x7FC0 (homesupervisor) */
	.bss ADDR(.once) (NOLOAD) : { *(.bss*) *(COMMON) . = ALIGN(4); } >itcm
	ASSERT(. <= 0x01007FC0, "the scene reaches the supervisor's clock stub")
	/DISCARD/ : { *(.comment) *(.ARM.attributes) *(.ARM.ex*) }
}
