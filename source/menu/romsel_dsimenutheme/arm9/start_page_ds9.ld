/* The start page of the normal menu (source/coldPages.h, ColdPageStart).

   Whole objects of the menu that nothing runs or reads before the card and
   nitro: are open. They are not in the program file: main() reads them from
   nitro:/cold/start.bin in one go, before anything of the menu itself begins
   (universal/arm9/source/mainAll.cpp). The program file must end below
   0x02280000, the border of what Unlaunch opens; memory stays the same.

   A script of its own, after cold_pages_ds9.ld: this binutils (2.46) aborts
   on a second INFO section in one INSERT.

   What may be named here: an object without constructors that no constructor
   and nothing in main() up to coldPageStart() reaches. That is not left to
   care: tools/cold-pages/start-page-check.py reads the finished program and
   fails the build when an early way leads into the page. */

SECTIONS {
	.cold.start ALIGN(ADDR(.cold.pages) + SIZEOF(.cold.pages), 32) (INFO) : {
		_cp_start_lo = .;
		*tileLook.o(.text .text.* .rodata .rodata.*)
		*lodepng.o(.text .text.* .rodata .rodata.*)
		*gameCaseDrawn.o(.text .text.* .rodata .rodata.*)
		*navStatusArt.o(.text .text.* .rodata .rodata.*)
		*pageCheats.o(.text .text.* .rodata .rodata.*)
		*load.bin.o(.rodata .rodata.*)
		*navBurst.o(.text .text.* .rodata .rodata.*)
		*Texture.o(.text .text.* .rodata .rodata.*)
		*writeName.o(.text .text.* .rodata .rodata.*)
		*navFx.o(.text .text.* .rodata .rodata.*)
		*pageYourDsi.o(.text .text.* .rodata .rodata.*)
		*encryption.o(.text .text.* .rodata .rodata.*)
		*writePage.o(.text .text.* .rodata .rodata.*)
		*pageOptions.o(.text .text.* .rodata .rodata.*)
		*pageAsk.o(.text .text.* .rodata .rodata.*)
		*pageThemes.o(.text .text.* .rodata .rodata.*)
		*pageMore.o(.text._Z* .rodata .rodata.*)               /* the constructors of these two (.text.startup, .text.exit) stay in the program file */
		*quickSwapPage.o(.text._Z* .rodata .rodata.*)
		*tileText.o(.text .text.* .rodata .rodata.*)
		*tileTextPage.o(.text .text.* .rodata .rodata.*)
		*navBackArrowArt.o(.rodata .rodata.*)
		. = ALIGN(32);
		_cp_start_hi = .;
	}
	__coldpage_start_start = ABSOLUTE(_cp_start_lo);
	__coldpage_start_end   = ABSOLUTE(_cp_start_hi);
	/* The heap begins behind it: cold_pages_ds9.ld, whose lines after .cold.pages come after this script's. */
	__cold_space_end = ABSOLUTE(ADDR(.cold.start) + SIZEOF(.cold.start));
}
INSERT AFTER .cold.pages;

NOCROSSREFS_TO(.cold.pages .cold.start)
