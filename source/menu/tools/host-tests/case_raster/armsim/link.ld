ENTRY(_start)
SECTIONS {
    . = 0x02000000;
    .text : { *(.text .text.* .itcm .itcm.* .glue_7 .glue_7t) }
    .rodata : { *(.rodata .rodata.*) }
    .data : { *(.data .data.*) }
    .bss : { *(.bss .bss.* COMMON) }
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) }
}
