/* Home's supervisor for a visit inside the hold (home_keeper.h): homesupervisor/homesupervisor.ld, and with it the painter of the top screen's
 * picture, which in a DS-mode game lies in the pill's file (homehud/homehud.ld). */
OUTPUT_FORMAT("elf32-littlearm", "elf32-bigarm", "elf32-littlearm")
OUTPUT_ARCH(arm)
ENTRY(hsvImageHeader)

MEMORY {
    image : ORIGIN = 0x02AD0000, LENGTH = 0x18000   /* HSV_BASE .. HSV_LINK_BASE */
    bss   : ORIGIN = 0x02AE9000, LENGTH = 0x15000   /* HSV_BSS_BASE .. */
    itcm  : ORIGIN = 0x01FF8000, LENGTH = 0x3400    /* sv_watch.c FAST, the painter while it paints: the program's bytes there are kept meanwhile */
}

NOCROSSREFS_TO(.fast .text)      /* .fast is there only between paintBegin and paintEnd: nothing else may call into it */
SECTIONS {
    .text : {
        KEEP(*(.svheader))
        __sv_seal = .;
        KEEP(*(.text.hsvSealCore))   /* copied to ITCM before it runs (sv_start.s hsvSeal) */
        __sv_seal_end = .;
        *(.text.svPaintNeeds) *(.text.windows) *(.text.slowText)
        *(EXCLUDE_FILE(*kv_paint*.o) .text*)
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
    .fast : { *kv_paint*.o(.text*) . = ALIGN(32); } > itcm AT> image
    __fast_at = ABSOLUTE(ADDR(.fast));
    __fast_end = ABSOLUTE(ADDR(.fast) + SIZEOF(.fast));
    __fast_from = LOADADDR(.fast);
    __sv_image_end = __fast_from + SIZEOF(.fast);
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
