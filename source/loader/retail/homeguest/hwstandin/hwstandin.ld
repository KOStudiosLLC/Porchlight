/* The hardware session's stand-in: a flat image at HGA_GUEST_BASE, header first.
 * No data and no zeroed memory of its own: its counts live in lent memory. */
OUTPUT_FORMAT("elf32-littlearm", "elf32-bigarm", "elf32-littlearm")
OUTPUT_ARCH(arm)
ENTRY(hgiHeader)
MEMORY { image : ORIGIN = 0x02800000, LENGTH = 0x200000 }
SECTIONS {
    .text : { KEEP(*(.hgiheader)) *(.text*) *(.rodata*) . = ALIGN(4); } > image
    .refuse : { *(.data*) *(.bss*) *(COMMON) } > image
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment) *(.note*) }
}
ASSERT(SIZEOF(.refuse) == 0, "hwstandin: no data or zeroed memory allowed (the image is read-only)")
