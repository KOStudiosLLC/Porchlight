/* What stays in memory with a homebrew program, before the resident part (common/include/home_brew.h). */
OUTPUT_FORMAT("elf32-littlearm", "elf32-bigarm", "elf32-littlearm")
OUTPUT_ARCH(arm)
ENTRY(brewHeader)
MEMORY { part : ORIGIN = 0x02F67000, LENGTH = 0x5000 }
SECTIONS {
    .text : { KEEP(*(.brewheader)) *(.text*) *(.glue_7) *(.glue_7t) *(.vfp11_veneer) *(.v4_bx) . = ALIGN(4); } > part
    .data : { *(.data*) . = ALIGN(4); } > part
    /* (behind what the first processor writes: the second one's begins in the last line of it) */
    .rodata : { *(.rodata*) . = ALIGN(4); } > part
    __brew_image_end = .;
    /* the second processor's, and then, in cache lines of their own, the first one's, those that want whole lines ahead: so little is lost between */
    .bss7 (NOLOAD) : { *r_brew7.o(.bss*) *r_i2c.o(.bss*) *r_spi.o(.bss*) } > part
    .bss (NOLOAD) : { . = ALIGN(32); *(SORT_BY_ALIGNMENT(.bss*)) *(COMMON) . = ALIGN(4); __brew_bss_end = .; } > part
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.eh_frame*) *(.comment) *(.note*) }
}
