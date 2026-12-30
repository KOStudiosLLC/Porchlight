/*--------------------------------------------------------------------------------
	Guest Home linker script (Stage 1, 2026-09-22; Stage 0a dry run before it)

	Links the menu (or guest hello) as a Home guest image for homeGuestAbi.h
	(ABI 2.0, universal/home_guest/include/homeGuestAbi.h), with the guest
	runtime in universal/home_guest. Derived from Calico's ds9.ld (calico
	1.2.0-1; the pinned SDK copy is identical to /opt/devkitpro/calico/lib).

	  image    0x02800000-0x029FFFFF  2,048 KiB  HGA_GUEST_BASE .. + HGA_GUEST_MAX_BYTES:
	                                             the header, code, read-only data,
	                                             and the load copy of initialised data
	  lent_hi  0x02B00000-0x02FFBFFF  5,104 KiB  the card cache lent during Home: the
	                                             stacks, the kept caller frame, the data
	                                             run copy and BSS (lentHiBytes), then heap
	  (lent_lo ranges come from the boot block at run time: heap only)

	Rules this script enforces by construction:
	  - the image is one flat block from 0x02800000 with the 64-byte header first;
	    objcopy -O binary of the ELF is the .hgi file (pack_guest.py adds the CRC);
	  - nothing in the image is written at run time: the session MPU makes the
	    arena read-only. Initialised data (.data, .dtcm, .twl.rw) runs from lent
	    memory and is copied there from its load copy in the image at EVERY entry,
	    so the image stays pristine for every Home entry of a game session;
	  - ITCM code and DTCM data are linked as ordinary memory, so the paused
	    game's TCM contents are never swapped (study 4c); there are no exception
	    vectors, no bootstub, no crt0 copy and no DLDI area in a guest;
	  - no TLS (the guest runtime gives threads no TLS block);
	  - overflow of the image or of lent_hi is a LINK ERROR.
--------------------------------------------------------------------------------*/
OUTPUT_ARCH(arm)
ENTRY(__hg_entry)

MEMORY {
	image   : ORIGIN = 0x2800000, LENGTH = 0x200000   /* HGA_GUEST_BASE, HGA_GUEST_MAX_BYTES */
	lent_hi : ORIGIN = 0x2B00000, LENGTH = 0x4FC000   /* HGA_LENT_HI_BASE .. HGA_LENT_HI_END */
}

/* Stack sizes (lent_hi), from the menu's measured use (the IRQ-stack lane,
   2026-09-23). The main thread runs on the SYS stack; its deepest measured SP
   was 10,488 bytes (tools/host-tests/irq_stack_guard.py keeps the floor,
   13,312). The interrupt handlers run on the IRQ stack; their worst case is
   bounded from the linked image by guest_image_check.py check 5 (1,824 bytes
   in the normal menu). Calico gives SVC 64 bytes: the BIOS's SWI frames only. */
HG_STACK_SYS = 0x8000;   /* 32 KiB: three times the main thread's measured depth */
HG_STACK_SVC = 0x0200;   /* 512 bytes: eight times Calico's SVC stack */
HG_STACK_IRQ = 0x1000;   /* 4 KiB: twice the menu's interrupt worst case */

SECTIONS {

	/* ================= */
	/*   Image (arena)   */
	/* ================= */

	.hg_header : {
		KEEP( *(.hg_header) )
	} >image = 0

	ASSERT( ADDR(.hg_header) == 0x2800000 && SIZEOF(.hg_header) == 64,
		"Error: the guest header must be the first 64 bytes of the image" )

	/* The menu's whole folder (romsel_dsimenutheme/arm9/source/navFolderPopWhole.cpp),
	   all of the object with its variables, as a cold page: it runs in the memory
	   a Close leaves Home, at HGA_CLOSED_BASE + 44 KiB (homeGuest/homeClosed.h,
	   Page). INFO: not allocated, never in the .hgi; pack-cold-pages.py writes its
	   file. Before .text, so that it takes the object first (in the INSERT script
	   beside .cold.pages this binutils aborts). Its constructors are not in the
	   start's list: navFolderPopGate.cpp runs them once the page is read. */
	.closed.pages 0x0200C000 (INFO) : {
		__coldpage_whole_start = ABSOLUTE(.);
		*navFolderPopWhole.o(.text .text.* .rodata .rodata.*)
		. = ALIGN(4);
		__folderpage_init_start = ABSOLUTE(.);
		*navFolderPopWhole.o(.init_array .init_array.*)
		__folderpage_init_end = ABSOLUTE(.);
		*navFolderPopWhole.o(.data .data.*)
		. = ALIGN(32);
		*navFolderPopWhole.o(.sbss .sbss.* .bss .bss.*)
		. = ALIGN(32);
		__coldpage_whole_end = ABSOLUTE(.);
	}
	ASSERT( SIZEOF(.closed.pages) <= 0x24000, "Error: the folder's page has outgrown its place (homeClosed.h, Page)" )

	.text : {
		KEEP( *(SORT_NONE(.init)) )
		*(.text.unlikely .text.*_unlikely .text.unlikely.*)
		*(.text.exit .text.exit.*)
		*(.text.startup .text.startup.*)
		*(.text.hot .text.hot.*)
		*(.text .iplt .stub .text.* .gnu.linkonce.t.*)
		*(.itcm .itcm.*)
		*(.twl .twl.*)
		*(.glue_7t .glue_7 .vfp11_veneer .v4_bx)
		KEEP( *(SORT_NONE(.fini)) )
		. = ALIGN(4);
	} >image = 0xff

	/* Cold-page gates (romsel_dsimenutheme/arm9/source/coldPages.h): resident
	   code in its own output section, the only one the cold-page script lets
	   reference .cold.pages (arm9/cold_pages_guest.ld, NOCROSSREFS_TO). */
	.cold.gate : {
		*(.cold.gate)
		/* The tables of the work on files, whose functions lie in its page: only that page calls through them
		   (romsel_dsimenutheme/arm9/source/coldFiles.h). */
		*(.rodata._ZTVN10NavFileOps9FileNotesE .rodata._ZTVN10NavFileOps11FollowNotesE .data.rel.ro._ZTVN10NavFileOps9FileNotesE .data.rel.ro._ZTVN10NavFileOps11FollowNotesE)
	} >image = 0xff

	.rodata : {
		KEEP( *(.rodata.hgHelloFirstFrame) )   /* header.firstFrame: no code refers to it in a whole-menu guest */
		*(.rodata .rodata.* .gnu.linkonce.r.*)
		*(.rodata1)
		. = ALIGN(4);
	} >image = 0xff

	.ARM.extab : ALIGN_WITH_INPUT {
		*(.ARM.extab* .gnu.linkonce.armextab.*)
	} >image = 0xff

	.ARM.exidx : ALIGN_WITH_INPUT {
		*(.ARM.exidx* .gnu.linkonce.armexidx.*)
	} >image = 0xff

	PROVIDE_HIDDEN( __exidx_start = ADDR(.ARM.exidx)                      );
	PROVIDE_HIDDEN( __exidx_end   = ADDR(.ARM.exidx) + SIZEOF(.ARM.exidx) );

	.eh_frame_hdr : ALIGN_WITH_INPUT {
		*(.eh_frame_hdr)
		*(.eh_frame_entry .eh_frame_entry.*)
	} >image = 0xff

	.eh_frame : ALIGN_WITH_INPUT {
		KEEP( *(.eh_frame) )
		*(.eh_frame.*)
	} >image = 0xff

	.gcc_except_table : ALIGN_WITH_INPUT {
		*(.gcc_except_table .gcc_except_table.*)
	} >image = 0xff

	.gnu_extab : ALIGN_WITH_INPUT {
		*(.gnu_extab*)
	} >image = 0xff

	.preinit_array : ALIGN_WITH_INPUT {
		PROVIDE_HIDDEN( __preinit_array_start = . );
		KEEP( *(.preinit_array) )
		PROVIDE_HIDDEN( __preinit_array_end = . );
	} >image = 0xff

	.init_array : ALIGN_WITH_INPUT {
		PROVIDE_HIDDEN( __init_array_start = . );
		KEEP( *(SORT_BY_INIT_PRIORITY(.init_array.*) SORT_BY_INIT_PRIORITY(.ctors.*)) )
		KEEP( *(.init_array .ctors) )
		PROVIDE_HIDDEN( __init_array_end = . );
	} >image = 0xff

	/* What C++ would take down when a program ends (.fini_array). Nobody runs
	   that list in a guest: newlib's __libc_fini_array is not even linked, and
	   Home's memory goes back whole. Kept, the list held 6 KB of code. If a
	   program ever asks for its ends (__fini_array_start), the link says so. */
	/DISCARD/ : {
		*(.fini_array .fini_array.* .dtors .dtors.*)
	}

	/* Startup pieces a guest never has: must stay empty. */
	.hg_forbidden (NOLOAD) : {
		*(.bootstub .bootstub.*)
		*(.crt0 .crt0.*)
		*(.vectors)
		*(.dldi)
		*(.secure)
		*(.tdata .tdata.* .gnu.linkonce.td.*)
		*(.tbss .tbss.* .gnu.linkonce.tb.* .tcommon)
	} >image
	ASSERT( SIZEOF(.hg_forbidden) == 0,
		"Error: a guest image has no bootstub, crt0, exception vectors, DLDI area or TLS" )

	/* ================================================= */
	/*   Lent high range (0x02B00000; not in the .hgi)   */
	/* ================================================= */

	/* Stacks open lent_hi, the main thread's lowest: the SYS stack grows down
	   toward 0x02AFFFFF, the arena's last byte, which the session MPU makes
	   read-only, so a main-thread overflow aborts instead of writing lent
	   memory. SVC and IRQ sit above it; the runtime keeps a canary in the
	   lowest 32 bytes of each and leaves Home with HG_FAULT_STACK if either is
	   gone (hgStartup.c). guest_image_check.py check 5 holds these rules. */
	.hg_stacks (NOLOAD) : {
		__hg_stack_sys_lo = .;
		. += HG_STACK_SYS;
		__hg_sp_usr = .;
		__hg_stack_svc_lo = .;
		. += HG_STACK_SVC;
		__hg_sp_svc = .;
		__hg_stack_irq_lo = .;
		. += HG_STACK_IRQ;
		__hg_sp_irq = .;
	} >lent_hi

	ASSERT( ADDR(.hg_stacks) == 0x2B00000,
		"Error: the main thread's stack must open lent_hi, directly above the read-only arena" )

	/* The caller frame hgEntry.s keeps. Never cleared. */
	.hg_keep (NOLOAD) : ALIGN(32) {
		KEEP( *(.hg_keep) )
		. = ALIGN(32);
	} >lent_hi

	/* Initialised data: runs here, loaded from the end of the image. With cold
	   pages (romsel_dsimenutheme/arm9/cold_pages_guest.ld), after them. */
	.hg_data (DEFINED(__hg_cold_end) ? __hg_cold_end : ALIGN(32)) : ALIGN(32) {
		__hg_data_start = .;
		*(.data .data.* .gnu.linkonce.d.*)
		*(.data1)
		*(.dtcm .dtcm.*)
		*(.igot.plt)
		SORT(CONSTRUCTORS)
		. = ALIGN(32);
		__hg_data_end = .;
	} >lent_hi AT>image

	__hg_data_lma  = LOADADDR(.hg_data);
	__hg_image_end = LOADADDR(.hg_data) + SIZEOF(.hg_data);

	ASSERT( (__hg_image_end & 3) == 0, "Error: imageBytes must be a multiple of 4" )

	/* Zero-initialised data: cleared at every entry. */
	.hg_bss (NOLOAD) : ALIGN(32) {
		__hg_bss_start = .;
		*(.dynbss)
		*(.sbss .sbss.*)
		*(.bss .bss.* .gnu.linkonce.b.*)
		*(.twl_bss .twl_bss.*)
		*(COMMON)
		. = ALIGN(32);
		__hg_bss_end = .;
	} >lent_hi

	/* header.firstFrame (ABI 2.2): the guest's first transition frame, which the
	   supervisor shows itself when the game's picture is not captured. A guest
	   that has one defines hgGuestFirstFrame (256x192 BGR555, 32-byte aligned,
	   read-only data in the image); without it the field is 0. */
	__hg_first_frame = DEFINED(hgGuestFirstFrame) ? ABSOLUTE(hgGuestFirstFrame) : 0;
	__hg_first_frame_offset = ABSOLUTE(__hg_first_frame != 0 ? __hg_first_frame - 0x2800000 : 0);
	ASSERT( __hg_first_frame == 0 || ((__hg_first_frame & 31) == 0 &&
		__hg_first_frame >= ADDR(.text) && __hg_first_frame + 98304 <= __hg_image_end),
		"Error: hgGuestFirstFrame must be a 32-byte aligned 98,304-byte frame inside the image" )

	/* The end of the image's lent span (header.lentHiBytes); the heap starts here. */
	__hg_lent_end = .;

	/* Calico names for the same stacks (upstream thread code may refer to them). */
	PROVIDE_HIDDEN( __sp_usr = __hg_sp_usr );
	PROVIDE_HIDDEN( __sp_irq = __hg_sp_irq );
	PROVIDE_HIDDEN( __sp_svc = __hg_sp_svc );

	/* The end of static memory, which the menu's heap log prints (navTrace.cpp). */
	PROVIDE_HIDDEN( __end__ = __hg_lent_end );

	/* ====================== */
	/*   Debugging metadata   */
	/* ====================== */
	.stab          0 : { *(.stab) }
	.stabstr       0 : { *(.stabstr) }
	.stab.excl     0 : { *(.stab.excl) }
	.stab.exclstr  0 : { *(.stab.exclstr) }
	.stab.index    0 : { *(.stab.index) }
	.stab.indexstr 0 : { *(.stab.indexstr) }
	.comment       0 : { *(.comment) }
	.gnu.build.attributes : { *(.gnu.build.attributes .gnu.build.attributes.*) }
	.debug          0 : { *(.debug) }
	.line           0 : { *(.line) }
	.debug_srcinfo  0 : { *(.debug_srcinfo) }
	.debug_sfnames  0 : { *(.debug_sfnames) }
	.debug_aranges  0 : { *(.debug_aranges) }
	.debug_pubnames 0 : { *(.debug_pubnames) }
	.debug_info     0 : { *(.debug_info .gnu.linkonce.wi.*) }
	.debug_abbrev   0 : { *(.debug_abbrev) }
	.debug_line     0 : { *(.debug_line .debug_line.* .debug_line_end) }
	.debug_frame    0 : { *(.debug_frame) }
	.debug_str      0 : { *(.debug_str) }
	.debug_loc      0 : { *(.debug_loc) }
	.debug_macinfo  0 : { *(.debug_macinfo) }
	.debug_weaknames 0 : { *(.debug_weaknames) }
	.debug_funcnames 0 : { *(.debug_funcnames) }
	.debug_typenames 0 : { *(.debug_typenames) }
	.debug_varnames  0 : { *(.debug_varnames) }
	.debug_pubtypes 0 : { *(.debug_pubtypes) }
	.debug_ranges   0 : { *(.debug_ranges) }
	.debug_macro    0 : { *(.debug_macro) }
	.debug_addr     0 : { *(.debug_addr) }
	.debug_loclists 0 : { *(.debug_loclists) }
	.debug_rnglists 0 : { *(.debug_rnglists) }
	.debug_line_str 0 : { *(.debug_line_str) }
	.ARM.attributes 0 : { KEEP (*(.ARM.attributes)) KEEP (*(.gnu.attributes)) }
	.note.gnu.arm.ident 0 : { KEEP (*(.note.gnu.arm.ident)) }
	/DISCARD/ : { *(.note.GNU-stack) *(.gnu_debuglink) *(.gnu.lto_*) *(.stack) }
}
