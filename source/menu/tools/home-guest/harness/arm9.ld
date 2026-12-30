/* arm9.ld - the harness ARM9 binary: loaded at 0x02004000 (the first 0x800
 * bytes are the secure-area pad), entry 0x02004800. The .svtext/.svdata
 * sections and all of svpresent.o run from the supervisor reserve
 * (0x02460000, the only harness code the session MPU leaves reachable) and
 * are copied there by crt0. Stacks sit just below the game's 1 MiB at 0x02100000. */
OUTPUT_FORMAT("elf32-littlearm")
OUTPUT_ARCH(arm)
ENTRY(_start)

MEMORY {
    ram : ORIGIN = 0x02004000, LENGTH = 0x000EC000   /* to 0x020F0000 */
    sv  : ORIGIN = 0x02460000, LENGTH = 0x00010000
    twl : ORIGIN = 0x02470000, LENGTH = 0x00000100
}

/* A one-word TWL segment (flag 0x100000, as Calico's ds9.ld marks its "twl"
 * segment) is what makes ndstool write a DSi header: unitcode 0x02 plus the
 * default MBK/WRAM settings. melonDS boots unitcode 0x02 in DSi mode with
 * 16 MiB of main RAM; unitcode 0x00 boots DS mode with 4 MiB. */
PHDRS {
    main PT_LOAD FLAGS(7);
    sv   PT_LOAD FLAGS(7);
    twl  PT_LOAD FLAGS(0x100007);
}

SECTIONS {
    .secure : { KEEP(*(.secure)) } > ram :main
    .text : {
        KEEP(*(.crt0))
        *(EXCLUDE_FILE(*svpresent.o) .text EXCLUDE_FILE(*svpresent.o) .text.*)
        *(EXCLUDE_FILE(*svpresent.o) .rodata EXCLUDE_FILE(*svpresent.o) .rodata.*)
        . = ALIGN(4);
    } > ram
    .data : { *(EXCLUDE_FILE(*svpresent.o) .data EXCLUDE_FILE(*svpresent.o) .data.*) . = ALIGN(4); } > ram
    .sv : {
        __sv_start = .;
        *(.svtext)
        *svpresent.o(.text .text.* .rodata .rodata.*)
        *(.svdata)
        *svpresent.o(.data .data.* .bss .bss.* COMMON)
        . = ALIGN(4);
        __sv_end = .;
    } > sv AT > ram :sv
    __sv_lma = LOADADDR(.sv);
    .twl : { LONG(0x314C5754) } > twl :twl
    .bss (NOLOAD) : {
        __bss_start = .;
        *(.bss .bss.* COMMON)
        . = ALIGN(4);
        __bss_end = .;
    } > ram :NONE
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.attributes*) *(.comment) }
}

__stack_sys = 0x02100000;   /* 16 KiB */
__stack_irq = 0x020FC000;   /* 4 KiB each below */
__stack_svc = 0x020FB000;
__stack_abt = 0x020FA000;
__stack_und = 0x020F9000;
