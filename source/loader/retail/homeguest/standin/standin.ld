/* Stage 1 stand-in guest: a flat image at HGA_GUEST_BASE, header first. */
OUTPUT_FORMAT("elf32-littlearm", "elf32-bigarm", "elf32-littlearm")
OUTPUT_ARCH(arm)
ENTRY(hgiHeader)
MEMORY { image : ORIGIN = 0x02800000, LENGTH = 0x200000 }
SECTIONS {
    .text : { KEEP(*(.hgiheader)) *(.text*) *(.rodata*) . = ALIGN(4); } > image
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment) *(.note*) *(.data*) *(.bss*) }
}
