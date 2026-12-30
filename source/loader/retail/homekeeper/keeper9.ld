/* The keeper's first-processor part, at KPR_A9_BASE (common/include/home_keeper.h). */
OUTPUT_FORMAT("elf32-littlearm", "elf32-bigarm", "elf32-littlearm")
OUTPUT_ARCH(arm)
ENTRY(kprHeader)
MEMORY { part : ORIGIN = 0x02F71000, LENGTH = 0x7800 }
SECTIONS {
    .text : { KEEP(*(.kprheader)) *(.text*) *(.glue_7) *(.glue_7t) *(.vfp11_veneer) *(.v4_bx) . = ALIGN(4); } > part
    .rodata : { *(.rodata*) . = ALIGN(4); } > part
    .data : { *(.data*) . = ALIGN(4); } > part
    __kpr_image_end = .;
    .bss (NOLOAD) : { . = ALIGN(32); __kpr_bss_start = .; *(.bss*) *(COMMON) . = ALIGN(8); . += 0x500; __kpr_stack_top = .; __kpr_bss_end = .; } > part
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.eh_frame*) *(.comment) *(.note*) }
}
