/* armsim's image: everything in main RAM from 0x02000000, except .itcm, which
   goes to 0x02700000 so armsim_mem.py can treat it as ITCM (1 cycle, no
   cache), as the ROM's link does. The stack (render_cost.py: 0x02600000, down)
   stands in for DTCM. */
ENTRY(_start)
SECTIONS {
    . = 0x02000000;
    .text : { *(.text .text.* .glue_7 .glue_7t) }
    .rodata : { *(.rodata .rodata.*) }
    .init_array : { *(.init_array .init_array.*) }
    .data : { *(.data .data.*) }
    .bss : { *(.bss .bss.* COMMON) }
    __bss_end = .;
    . = 0x02700000;
    .itcm : { *(.itcm .itcm.*) }
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) }
}
