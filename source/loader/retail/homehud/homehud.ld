/* The level pill over a running game (HOME_HUD). Read from the loader's own file at the game's start into the end of the
 * scratch area, code and data together (home_hud.h HSV_HUD_BASE, HSV_HUD_BYTES). */
OUTPUT_FORMAT("elf32-littlearm", "elf32-bigarm", "elf32-littlearm")
OUTPUT_ARCH(arm)
ENTRY(hudHeader)
MEMORY {
    hud : ORIGIN = 0x02AC4840, LENGTH = 0xB7C0   /* HSV_HUD_BASE .. HSV_BASE */
    itcm : ORIGIN = 0x01FF8000, LENGTH = 0x3400  /* sv_watch.c FAST, the painter while it paints (sv_watch.c hsvPaintIn): the game's bytes there are kept meanwhile */
    bss : ORIGIN = 0x02AFE000, LENGTH = 0x2000   /* HSV_HUD_BSS .. HGA_ARENA_END, the end of the supervisor's own */
}
NOCROSSREFS_TO(.fast .text)                      /* .fast is there only between paintBegin and paintEnd: nothing else may call into it */
SECTIONS {
    .text : { KEEP(*(.hudheader)) *(.text.svPaintNeeds) *(.text.windows) *(.text.slowText) *(.text.spriteOrder) *(EXCLUDE_FILE(*sv_paint*.o *hud.o) .text*) *(.glue_7) *(.glue_7t) *(.vfp11_veneer) *(.v4_bx) *hud.o(.text*) . = ALIGN(4); } > hud     /* hud.o last, here and in .bss: what others keep of the watch's places does not move with it */
    .rodata : { *(.rodata*) . = ALIGN(4); } > hud
    .data : { __data_start = .; *(.data*) __data_end = .; } > hud
    .fast : { *sv_paint*.o(.text*) . = ALIGN(32); } > itcm AT> hud
    __fast_at = ABSOLUTE(ADDR(.fast));
    __fast_end = ABSOLUTE(ADDR(.fast) + SIZEOF(.fast));
    __fast_from = LOADADDR(.fast);
    __hud_image_end = __fast_from + SIZEOF(.fast);
    .bss (NOLOAD) : { . = ALIGN(32); __hud_bss_start = .; *(EXCLUDE_FILE(*hud.o) .bss*) *(COMMON) *hud.o(.bss*) . = ALIGN(8); __hud_bss_end = .; } > bss
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.eh_frame*) *(.comment) *(.note*) }
}
ASSERT(hsvWatchState - hsvWatchStack == 208 + 72 && hsvWatchState - hsvWatchSave == 72, "sv_watch.h: the watch's stack is looked for right before its state")
ASSERT(__data_end == __data_start, "the pill's image must have no writable .data; use .bss")
