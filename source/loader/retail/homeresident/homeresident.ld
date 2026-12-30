/* Resident themed-library payload: code and read-only data are loaded from the
 * HPK1 pack at a fixed arena address and hashed on every entry, so nothing in
 * the image may be written at run time. All mutable state lives in the
 * separately reserved BSS region, zeroed by the supervisor before each entry. */
OUTPUT_FORMAT("elf32-littlearm", "elf32-bigarm", "elf32-littlearm")
OUTPUT_ARCH(arm)
ENTRY(homePayloadHeader)

MEMORY {
    code : ORIGIN = 0x02811000, LENGTH = 0x10000
    bss  : ORIGIN = 0x02A40100, LENGTH = 0x3FF00
}

SECTIONS {
    .text : {
        KEEP(*(.payloadhdr))
        *(.text*)
        *(.glue_7) *(.glue_7t)
        . = ALIGN(4);
    } > code
    .rodata : {
        *(.rodata*)
        . = ALIGN(4);
    } > code
    .data : {
        __data_start = .;
        *(.data*)
        __data_end = .;
    } > code
    __payload_end = .;
    .bss (NOLOAD) : {
        __bss_start = .;
        *(.bss*) *(COMMON)
        . = ALIGN(4);
        __bss_end = .;
    } > bss
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.eh_frame*) *(.comment) }
}
ASSERT(__data_end == __data_start, "resident payload must have no writable .data; use .bss")
ASSERT(__payload_end - 0x02811000 <= 0x10000, "resident payload exceeds 64 KiB")
