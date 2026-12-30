/* Cold pages for the normal menu (source/coldPages.h).

   Passed with -T next to the specs' own script (Calico's ds9.ld), which it
   augments through INSERT; Calico's script is not copied or changed. It names
   no memory region (a -T script is read before the default script declares
   them).

   .cold.pages  every page, one after another; each is the range between its
                __coldpage_<name>_start and _end symbols (absolute copies of
                the _cp_<name>_lo/_hi marks inside the section). INFO: not allocated,
                so it is in no program segment and ndstool never packs it into
                the ARM9 binary; tools/cold-pages/pack-cold-pages.py writes
                each page to nitro:/cold/<name>.bin. It is linked right after
                the zero-filled data, and the location counter moves past it,
                so the heap (DS and DSi mode) starts after it and Calico's
                DS-mode 3.5 MB check includes it. One output section on
                purpose: this binutils (2.46) aborts on a second INFO section
                in the same INSERT.
   .cold.gate   resident gates (functions marked COLD_GATE). ds9_menu.ld (made
                by tools/cold-pages/make-menu-ld.py out of Calico's script)
                names it after .main; the pack tool checks that it is there.

   A new page: add its lines (the _lo mark, its input sections, ALIGN, the _hi
   mark, and the two absolute symbols) here and in cold_pages_guest.ld, and a
   line in coldPages.cpp's table. */

SECTIONS {
	.cold.pages ALIGN(ADDR(.main.bss) + SIZEOF(.main.bss), 32) (INFO) : {
		_cp_pgs_lo = .;
		*(.text.cold.pgs .text.cold.pgs.* .rodata.cold.pgs)
		. = ALIGN(32);
		_cp_pgs_hi = .;
		_cp_overview_lo = .;
		*gameOverview.o(.text .text.* .rodata .rodata.*)
		. = ALIGN(32);
		_cp_overview_hi = .;
		_cp_ownbox_lo = .;
		*ownBox.o(.text .text.* .rodata .rodata.*)
		. = ALIGN(32);
		_cp_ownbox_hi = .;
	}
	/* Absolute, so the resident loader may use them without being a cross
	   reference into .cold.pages. */
	__coldpage_pgs_start = ABSOLUTE(_cp_pgs_lo);
	__coldpage_pgs_end   = ABSOLUTE(_cp_pgs_hi);
	__coldpage_overview_start = ABSOLUTE(_cp_overview_lo);
	__coldpage_overview_end   = ABSOLUTE(_cp_overview_hi);
	__coldpage_ownbox_start = ABSOLUTE(_cp_ownbox_lo);
	__coldpage_ownbox_end   = ABSOLUTE(_cp_ownbox_hi);
	. = ADDR(.cold.start) + SIZEOF(.cold.start);   /* start_page_ds9.ld puts that one behind these pages; the heap begins behind it */

	__cold_space_start = ABSOLUTE(ADDR(.cold.pages));
	/* __cold_space_end: start_page_ds9.ld */
	/* A page file from another build is refused: its header must carry this. */
	__cold_fingerprint = ABSOLUTE((SIZEOF(.main) * 7 + SIZEOF(.main.rw) * 13
	                              + SIZEOF(.main.bss) * 17 + ADDR(.cold.pages) * 3
	                              + SIZEOF(.cold.pages) * 11 + SIZEOF(.cold.start) * 5) & 0xFFFFFFFF);
}
INSERT AFTER .main.bss;

/* Resident code and data may reach a page only through a COLD_GATE function:
   anything else is a link error ("prohibited cross reference"). Pages calling
   each other is checked by home-fit-guard.py on the guest build. */
NOCROSSREFS_TO(.cold.pages .main .main.rw .itcm .dtcm .init_array .fini_array)
