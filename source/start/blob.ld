ENTRY(head)
SECTIONS {
	. = 0x02F00000;
	.all : { KEEP(*(.head)) *(.text .text.* .rodata .rodata.* .data .data.*) . = ALIGN(4); }
	.bss : { __bss_start = .; *(.bss .bss.* COMMON) . = ALIGN(4); __bss_end = .; }
	ASSERT(__bss_end <= 0x02F00000 + 0x40000 - 0x800, "larger than its place")
	/DISCARD/ : { *(.comment) *(.ARM.attributes) *(.note*) }
}
