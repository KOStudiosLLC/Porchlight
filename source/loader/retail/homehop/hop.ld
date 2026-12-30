ENTRY(head)
SECTIONS {
	. = 0x02478000;                 /* home_hop.h HOP_CODE_AT */
	.text : { KEEP(*(.head)) . = ALIGN(4); stillFrom = .; *(.still) . = ALIGN(4); stillTo = .; *(.text*) *(.rodata*) . = ALIGN(4); hopCodeEnd = .; *(.data*) *(.bss*) *(COMMON) . = ALIGN(4); }
	ASSERT(. <= 0x02480000, "the hop's own file is too big")
	/DISCARD/ : { *(.ARM.*) *(.comment) }
}
