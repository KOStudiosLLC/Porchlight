/* arm7.ld - the harness ARM7 binary: code, data and stack in ARM7 WRAM. */
OUTPUT_FORMAT("elf32-littlearm")
OUTPUT_ARCH(arm)
ENTRY(_start7)

MEMORY {
    wram : ORIGIN = 0x037F8000, LENGTH = 0x00010000
}

SECTIONS {
    .text : { KEEP(*(.crt0)) *(.text .text.*) *(.rodata .rodata.*) . = ALIGN(4); } > wram
    .data : { *(.data .data.*) . = ALIGN(4); } > wram
    .bss (NOLOAD) : { __bss7_start = .; *(.bss .bss.* COMMON) . = ALIGN(4); __bss7_end = .; } > wram
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.attributes*) *(.comment) }
}

__stack7 = 0x0380FD00;
