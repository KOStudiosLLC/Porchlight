/* Supervisor v2 ("guest Home") image. Loaded once at game boot by the
 * bootloader to HSV_BASE and never written again: every mutable byte lives in
 * the separately reserved BSS (zeroed at install, kept across sessions).
 * Layout: retail/common/include/home_supervisor.h. */
OUTPUT_FORMAT("elf32-littlearm", "elf32-bigarm", "elf32-littlearm")
OUTPUT_ARCH(arm)
ENTRY(hsvImageHeader)

MEMORY {
    image : ORIGIN = 0x02AD0000, LENGTH = 0x18000   /* HSV_BASE .. HSV_LINK_BASE */
    bss   : ORIGIN = 0x02AE9000, LENGTH = 0x15000   /* HSV_BSS_BASE .. HSV_HUD_BSS (homehud.ld) */
}

SECTIONS {
    .text : {
        KEEP(*(.svheader))
        __sv_seal = .;
        KEEP(*(.text.hsvSealCore))   /* copied to ITCM before it runs (sv_start.s hsvSeal) */
        __sv_seal_end = .;
        *(.text*)
        *(.glue_7) *(.glue_7t) *(.vfp11_veneer) *(.v4_bx)
        . = ALIGN(4);
    } > image
    .rodata : {
        *(.rodata*)
        . = ALIGN(4);
    } > image
    .data : {
        __data_start = .;
        *(.data*)
        __data_end = .;
    } > image
    __sv_image_end = .;
    .keep (NOLOAD) : { . = ALIGN(32); *(.keep*) } > image   /* what a visit puts aside there, never cleared */
    .bss (NOLOAD) : {
        __sv_bss_start = .;
        KEEP(*(.bss.state))
        *(.bss*) *(COMMON)
        . = ALIGN(8);
        . += 0x1800;                 /* supervisor stack, 6 KiB (used: half of one, measured) */
        __sv_stack_top = .;
        __sv_bss_end = .;
    } > bss
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.eh_frame*) *(.comment) *(.note*) }
}
ASSERT(__data_end == __data_start, "supervisor image must have no writable .data; use .bss")
ASSERT(__sv_bss_start == 0x02AE9000, "hsvState must sit at HSV_BSS_BASE")
