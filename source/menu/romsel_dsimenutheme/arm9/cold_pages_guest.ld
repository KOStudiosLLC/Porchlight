/* Cold pages for the Home guest (source/coldPages.h). Augments
   universal/arm9/ds9_guest.ld through INSERT, like cold_pages_ds9.ld (same
   pages; keep the two in step). One difference: a game's options (pgs) are
   ordinary code in Home. Since they work after a Close they are 13 KB larger,
   more than the span has left with the heap (pack_guest.py), and the image has
   room. The page is empty here: the loader counts it as ready.

   Where the pages run in Home: inside the guest's own span in the high lent
   range, right after its stacks (.hg_stacks, .hg_keep) and before its
   initialised and zero-filled data. So:
     - they are lent memory the guest owns for the whole session (its span,
       header.lentHiBytes): the supervisor's write window covers them and
       empties their card-cache slots like the rest of the span, with no
       carve-out from the heap and nothing extra to report;
     - they stay within a Thumb BL's +-4 MB of every resident function in the
       arena (0x02800000 up; the span opens at 0x02B00000), so no long-branch
       veneer is needed. (After the zero-filled data they would not be.)
   .cold.pages is INFO: not allocated, so objcopy never puts it in the .hgi;
   tools/cold-pages/pack-cold-pages.py writes each page to its own file. The
   guest script starts its initialised data at __hg_cold_end, so the data and
   BSS that follow start after the pages.
   Files: nitro:/guest/cold/<name>.bin (coldPages.cpp, HOME_GUEST). */

SECTIONS {
	.cold.pages ALIGN(ADDR(.hg_keep) + SIZEOF(.hg_keep), 32) (INFO) : {
		/* The second place, for what is large and is seen only after a key: one of the sections .cold.cover, .cold.large, .cold.scene, .cold.settings and .cold.choice at the end of
		   this file. In front of the pages, so that a manual, whose own code runs here, can borrow the place of those (ColdTilesLoan). */
		_cp_big_lo = ABSOLUTE(.);
		. += MAX(MAX(SIZEOF(.cold.cover), SIZEOF(.cold.look)), MAX(MAX(SIZEOF(.cold.scene), SIZEOF(.cold.large)), MAX(SIZEOF(.cold.settings), SIZEOF(.cold.choice))) + MAX(SIZEOF(.cold.dsi), SIZEOF(.cold.lid)));
		. = ALIGN(32);
		_cp_dsi_lo = ABSOLUTE(.) - MAX(SIZEOF(.cold.dsi), SIZEOF(.cold.lid));   /* "Your DSi" at its end, behind the scene: both are there while the row rests. A manual, which needs all of it, takes the place of both */
		_cp_pgs_lo = .;
		_cp_pgs_hi = .;
		_cp_overview_lo = .;
		*gameOverview.o(.text .text.* .rodata .rodata.*)
		. = ALIGN(32);
		_cp_overview_hi = .;
		_cp_ownbox_lo = .;
		*ownBox.o(.text .text.* .rodata .rodata.*)
		. = ALIGN(32);
		_cp_ownbox_hi = .;
		/* "shelf" (source/navInFolder.h): the folder the row stands in. Before "tiles": it stays while a manual has their room. */
		_cp_shelf_lo = .;
		*navInFolder.o(.text .text._* .rodata .rodata.*)
		. = ALIGN(32);
		_cp_shelf_hi = .;
		/* "tiles" (source/coldTiles.h): the pages of wide tiles, all that every one of them needs. */
		_cp_tiles_lo = .;
		*tilePage.o(.text .text._* .rodata .rodata.*)
		*tilePages.o(.text .text._* .rodata .rodata.*)
		*tileLook.o(.text .text._* .rodata .rodata.*)
		*tileAsk.o(.text .text._* .rodata .rodata.*)
		*tileText.o(.text .text._* .rodata .rodata.*)
		*tileTextPage.o(.text .text._* .rodata .rodata.*)
		*tilePageMenu.o(.text .text._* .rodata .rodata.*)
		*themeLook.o(.text .text._* .rodata .rodata.*)
		*pageAsk.o(.text .text._* .rodata .rodata.*)
		*pageButtons.o(.text._ZNSt7__cxx1112basic_string* .text._ZNKSt7__cxx1112basic_string* .text._ZStpl* .rodata.str1.* .rodata.*.str1.*)
		*pageWords.o(.text .text._* .rodata .rodata.*)
		*pageGame.o(.text .text._* .rodata .rodata.*)
		*pageGameMenu.o(.text .text._* .rodata .rodata.*)
		*pageOptions.o(.text._ZNSt7__cxx1112basic_string* .text._ZNKSt7__cxx1112basic_string* .text._ZStpl* .rodata.str1.* .rodata.*.str1.*)
		*pageOptionsMenu.o(.text._ZNSt7__cxx1112basic_string* .text._ZNKSt7__cxx1112basic_string* .text._ZStpl* .rodata.str1.* .rodata.*.str1.*)
		*pageNews.o(.text .text._* .rodata .rodata.*)
		*pageUpdate.o(.text .text._* .rodata .rodata.*)
		/* What two of the pages behind may both use of the library's strings: the linker keeps one copy, and it must not lie in one of them. */
		*pageYourDsi.o(.text._ZNSt7__cxx1112basic_string* .text._ZNKSt7__cxx1112basic_string* .text._ZStpl* .rodata.str1.* .rodata.*.str1.*)
		*pageYourDsiMenu.o(.text._ZNSt7__cxx1112basic_string* .text._ZNKSt7__cxx1112basic_string* .text._ZStpl* .rodata.str1.* .rodata.*.str1.*)
		*pageThemes.o(.text._ZNSt7__cxx1112basic_string* .text._ZNKSt7__cxx1112basic_string* .text._ZStpl* .rodata.str1.* .rodata.*.str1.*)
		*pageLanguages.o(.text._ZNSt7__cxx1112basic_string* .text._ZNKSt7__cxx1112basic_string* .text._ZStpl* .rodata.str1.* .rodata.*.str1.*)
		*pageCheats.o(.text._ZNSt7__cxx1112basic_string* .text._ZNKSt7__cxx1112basic_string* .text._ZStpl* .rodata.str1.* .rodata.*.str1.*)
		*plainCheats.o(.text._ZNSt7__cxx1112basic_string* .text._ZNKSt7__cxx1112basic_string* .text._ZStpl* .rodata.str1.* .rodata.*.str1.*)
		*pageBox.o(.text._ZNSt7__cxx1112basic_string* .text._ZNKSt7__cxx1112basic_string* .text._ZStpl* .rodata.str1.* .rodata.*.str1.*)
		*pageBoxMenu.o(.text._ZNSt7__cxx1112basic_string* .text._ZNKSt7__cxx1112basic_string* .text._ZStpl* .rodata.str1.* .rodata.*.str1.*)
		*pageFolder.o(.text._ZNSt7__cxx1112basic_string* .text._ZNKSt7__cxx1112basic_string* .text._ZStpl* .rodata.str1.* .rodata.*.str1.*)
		*pageFolderMenu.o(.text._ZNSt7__cxx1112basic_string* .text._ZNKSt7__cxx1112basic_string* .text._ZStpl* .rodata.str1.* .rodata.*.str1.*)
		*writePage.o(.text._ZNSt7__cxx1112basic_string* .text._ZNKSt7__cxx1112basic_string* .text._ZStpl* .rodata.str1.* .rodata.*.str1.*)
		*writePageMenu.o(.text._ZNSt7__cxx1112basic_string* .text._ZNKSt7__cxx1112basic_string* .text._ZStpl* .rodata.str1.* .rodata.*.str1.*)
		*writeName.o(.text._ZNSt7__cxx1112basic_string* .text._ZNKSt7__cxx1112basic_string* .text._ZStpl* .rodata.str1.* .rodata.*.str1.*)
		. = ALIGN(32);
		_cp_tiles_hi = .;
		/* "files" (source/coldFiles.h): the work on files, which lies where the case and the folder are drawn and is read again
		   each time. What stays there is named here and not by its object file: the menu's rows use the small things of that
		   work (samePath, join, nameOf ...) in every refresh, and the
		   order's store its safe way of replacing a file. Words stay outside: the linker keeps equal ones of all files once. HOME_WRITES=0: nothing is in it, and nothing asks for the room. */
		_cp_sub_lo = ABSOLUTE(.);   /* one of the pages that only one of them needs (the sections below), all at this address */
		. += MAX(SIZEOF(.cold.cheats), MAX(SIZEOF(.cold.folder), MAX(SIZEOF(.cold.today), SIZEOF(.cold.list))));
		_cp_files_lo = .;
		*(.text.cold.files .text.cold.files.* .rodata.cold.files)
		*navBurst.o(.text._ZN8NavBurst5burst*)   /* what is deleted goes to pieces: no case is drawn meanwhile */
		*(.text._ZN10NavFileOps7Planner* .text._ZNK10NavFileOps7Planner* .text._ZZN10NavFileOps7Planner* .text._ZZNK10NavFileOps7Planner*)
		*(.text._ZN10NavFileOps6Claims* .text._ZNK10NavFileOps6Claims* .text._ZZN10NavFileOps6Claims* .text._ZZNK10NavFileOps6Claims*)
		*(.text._ZN10NavFileOps4Edit* .text._ZNK10NavFileOps4Edit* .text._ZZN10NavFileOps4Edit* .text._ZZNK10NavFileOps4Edit*)
		*(.text._ZN10NavFileOps7IniText3get* .text._ZNK10NavFileOps7IniText3get* .text._ZZN10NavFileOps7IniText3get* .text._ZZNK10NavFileOps7IniText3get*)
		*(.text._ZN10NavFileOps7IniText3set* .text._ZNK10NavFileOps7IniText3set* .text._ZZN10NavFileOps7IniText3set* .text._ZZNK10NavFileOps7IniText3set*)
		*(.text._ZN10NavFileOps7IniText5erase* .text._ZNK10NavFileOps7IniText5erase* .text._ZZN10NavFileOps7IniText5erase* .text._ZZNK10NavFileOps7IniText5erase*)
		*(.text._ZN10NavFileOps7IniText5items* .text._ZNK10NavFileOps7IniText5items* .text._ZZN10NavFileOps7IniText5items* .text._ZZNK10NavFileOps7IniText5items*)
		*(.text._ZN10NavFileOps7IniText4find* .text._ZNK10NavFileOps7IniText4find* .text._ZZN10NavFileOps7IniText4find* .text._ZZNK10NavFileOps7IniText4find*)
		*(.text._ZN10NavFileOps7IniText7section* .text._ZNK10NavFileOps7IniText7section* .text._ZZN10NavFileOps7IniText7section* .text._ZZNK10NavFileOps7IniText7section*)
		*(.text._ZN10NavFileOps9FileNotes5apply* .text._ZNK10NavFileOps9FileNotes5apply* .text._ZZN10NavFileOps9FileNotes5apply* .text._ZZNK10NavFileOps9FileNotes5apply*)
		*(.text._ZN10NavFileOps9FileNotes7deleted* .text._ZNK10NavFileOps9FileNotes7deleted* .text._ZZN10NavFileOps9FileNotes7deleted* .text._ZZNK10NavFileOps9FileNotes7deleted*)
		*(.text._ZN10NavFileOps9FileNotes16rememberSettings* .text._ZNK10NavFileOps9FileNotes16rememberSettings* .text._ZZN10NavFileOps9FileNotes16rememberSettings* .text._ZZNK10NavFileOps9FileNotes16rememberSettings*)
		*(.text._ZN10NavFileOps9FileNotes6settle* .text._ZNK10NavFileOps9FileNotes6settle* .text._ZZN10NavFileOps9FileNotes6settle* .text._ZZNK10NavFileOps9FileNotes6settle*)
		*(.text._ZN10NavFileOps9FileNotes18readSettingsFollow* .text._ZNK10NavFileOps9FileNotes18readSettingsFollow* .text._ZZN10NavFileOps9FileNotes18readSettingsFollow* .text._ZZNK10NavFileOps9FileNotes18readSettingsFollow*)
		*(.text._ZN10NavFileOps9FileNotes13settingsSaved* .text._ZNK10NavFileOps9FileNotes13settingsSaved* .text._ZZN10NavFileOps9FileNotes13settingsSaved* .text._ZZNK10NavFileOps9FileNotes13settingsSaved*)
		*(.text._ZN10NavFileOps9FileNotes11settingKeys* .text._ZNK10NavFileOps9FileNotes11settingKeys* .text._ZZN10NavFileOps9FileNotes11settingKeys* .text._ZZNK10NavFileOps9FileNotes11settingKeys*)
		*(.text._ZN10NavFileOps9FileNotes18followSavedSetting* .text._ZNK10NavFileOps9FileNotes18followSavedSetting* .text._ZZN10NavFileOps9FileNotes18followSavedSetting* .text._ZZNK10NavFileOps9FileNotes18followSavedSetting*)
		*(.text._ZN10NavFileOps9FileNotes8twoNames* .text._ZNK10NavFileOps9FileNotes8twoNames* .text._ZZN10NavFileOps9FileNotes8twoNames* .text._ZZNK10NavFileOps9FileNotes8twoNames*)
		*(.text._ZN10NavFileOps11FollowNotes5apply* .text._ZNK10NavFileOps11FollowNotes5apply* .text._ZZN10NavFileOps11FollowNotes5apply* .text._ZZNK10NavFileOps11FollowNotes5apply*)
		*(.text._ZN10NavFileOps11FollowNotes6settle* .text._ZNK10NavFileOps11FollowNotes6settle* .text._ZZN10NavFileOps11FollowNotes6settle* .text._ZZNK10NavFileOps11FollowNotes6settle*)
		*(.text._ZN10NavFileOps11FollowNotes12ensureFolder* .text._ZNK10NavFileOps11FollowNotes12ensureFolder* .text._ZZN10NavFileOps11FollowNotes12ensureFolder* .text._ZZNK10NavFileOps11FollowNotes12ensureFolder*)
		*(.text._ZN10NavFileOps11FollowNotes13settingsSaved* .text._ZNK10NavFileOps11FollowNotes13settingsSaved* .text._ZZN10NavFileOps11FollowNotes13settingsSaved* .text._ZZNK10NavFileOps11FollowNotes13settingsSaved*)
		*(.text._ZN10NavFileOps11FollowNotes8twoNames* .text._ZNK10NavFileOps11FollowNotes8twoNames* .text._ZZN10NavFileOps11FollowNotes8twoNames* .text._ZZNK10NavFileOps11FollowNotes8twoNames*)
		*(.text._ZN10NavFileOps11DeletedList* .text._ZNK10NavFileOps11DeletedList* .text._ZZN10NavFileOps11DeletedList* .text._ZZNK10NavFileOps11DeletedList*)
		*(.text._ZN10NavFileOps11DeletedGame* .text._ZNK10NavFileOps11DeletedGame* .text._ZZN10NavFileOps11DeletedGame* .text._ZZNK10NavFileOps11DeletedGame*)
		/* not the end of a Runner (D): a Session is let go of without this page */
		*(.text._ZN10NavFileOps6Runner[!D]* .text._ZNK10NavFileOps6Runner[!D]* .text._ZZN10NavFileOps6Runner[!D]* .text._ZZNK10NavFileOps6Runner[!D]*)
		*(.text._ZN10NavFileOps13continueBatch*)
		*(.text._ZN10NavFileOps7Journal* .text._ZNK10NavFileOps7Journal* .text._ZZN10NavFileOps7Journal* .text._ZZNK10NavFileOps7Journal*)
		*(.text._ZN10NavFileOps10ByteReader* .text._ZNK10NavFileOps10ByteReader* .text._ZZN10NavFileOps10ByteReader* .text._ZZNK10NavFileOps10ByteReader*)
		*(.text._ZN10NavFileOps10ByteWriter* .text._ZNK10NavFileOps10ByteWriter* .text._ZZN10NavFileOps10ByteWriter* .text._ZZNK10NavFileOps10ByteWriter*)
		*(.text._ZN10NavFileOps7Session7service* .text._ZNK10NavFileOps7Session7service* .text._ZZN10NavFileOps7Session7service* .text._ZZNK10NavFileOps7Session7service*)
		*(.text._ZN10NavFileOps7Session5queue* .text._ZNK10NavFileOps7Session5queue* .text._ZZN10NavFileOps7Session5queue* .text._ZZNK10NavFileOps7Session5queue*)
		*(.text._ZN10NavFileOps8readPlan* .text._ZNK10NavFileOps8readPlan* .text._ZZN10NavFileOps8readPlan* .text._ZZNK10NavFileOps8readPlan*)
		*(.text._ZN10NavFileOps9writePlan* .text._ZNK10NavFileOps9writePlan* .text._ZZN10NavFileOps9writePlan* .text._ZZNK10NavFileOps9writePlan*)
		*(.text._ZN10NavFileOps9planBytes* .text._ZNK10NavFileOps9planBytes* .text._ZZN10NavFileOps9planBytes* .text._ZZNK10NavFileOps9planBytes*)
		*(.text._ZN10NavFileOps8ownNames* .text._ZNK10NavFileOps8ownNames* .text._ZZN10NavFileOps8ownNames* .text._ZZNK10NavFileOps8ownNames*)
		*(.text._ZN10NavFileOps10readFolder* .text._ZNK10NavFileOps10readFolder* .text._ZZN10NavFileOps10readFolder* .text._ZZNK10NavFileOps10readFolder*)
		*(.text._ZN10NavFileOps8rekeyed* .text._ZNK10NavFileOps8rekeyed* .text._ZZN10NavFileOps8rekeyed* .text._ZZNK10NavFileOps8rekeyed*)
		*(.text._ZN10NavFileOps16setHiddenChecked* .text._ZNK10NavFileOps16setHiddenChecked* .text._ZZN10NavFileOps16setHiddenChecked* .text._ZZNK10NavFileOps16setHiddenChecked*)
		*(.text._ZN10NavFileOps13journalNewest* .text._ZNK10NavFileOps13journalNewest* .text._ZZN10NavFileOps13journalNewest* .text._ZZNK10NavFileOps13journalNewest*)
		*(.text._ZN10NavFileOps16journalSlotBytes* .text._ZNK10NavFileOps16journalSlotBytes* .text._ZZN10NavFileOps16journalSlotBytes* .text._ZZNK10NavFileOps16journalSlotBytes*)
		*(.text._ZN10NavFileOps13journalAllows* .text._ZNK10NavFileOps13journalAllows* .text._ZZN10NavFileOps13journalAllows* .text._ZZNK10NavFileOps13journalAllows*)
		*(.text._ZN10NavFileOps7stateOf* .text._ZNK10NavFileOps7stateOf* .text._ZZN10NavFileOps7stateOf* .text._ZZNK10NavFileOps7stateOf*)
		*(.text._ZN10NavFileOps7inPlace* .text._ZNK10NavFileOps7inPlace* .text._ZZN10NavFileOps7inPlace* .text._ZZNK10NavFileOps7inPlace*)
		*(.text._ZN10NavFileOps11quotedPlace* .text._ZNK10NavFileOps11quotedPlace* .text._ZZN10NavFileOps11quotedPlace* .text._ZZNK10NavFileOps11quotedPlace*)
		*(.text._ZN10NavFileOps11ensureSized* .text._ZNK10NavFileOps11ensureSized* .text._ZZN10NavFileOps11ensureSized* .text._ZZNK10NavFileOps11ensureSized*)
		*(.text._ZN10NavFileOps9placeName* .text._ZNK10NavFileOps9placeName* .text._ZZN10NavFileOps9placeName* .text._ZZNK10NavFileOps9placeName*)
		*(.text._ZN10NavFileOps10splitNames* .text._ZNK10NavFileOps10splitNames* .text._ZZN10NavFileOps10splitNames* .text._ZZNK10NavFileOps10splitNames*)
		*(.text._ZN10NavFileOps3say* .text._ZNK10NavFileOps3say* .text._ZZN10NavFileOps3say* .text._ZZNK10NavFileOps3say*)
		*(.text._ZN10NavFileOps14givesFirstOrder* .text._ZNK10NavFileOps14givesFirstOrder* .text._ZZN10NavFileOps14givesFirstOrder* .text._ZZNK10NavFileOps14givesFirstOrder*)
		*(.text._ZN10NavFileOps11recordBytes* .text._ZNK10NavFileOps11recordBytes* .text._ZZN10NavFileOps11recordBytes* .text._ZZNK10NavFileOps11recordBytes*)
		*(.text._ZN10NavFileOps6whyOf* .text._ZNK10NavFileOps6whyOf* .text._ZZN10NavFileOps6whyOf* .text._ZZNK10NavFileOps6whyOf*)
		*(.text._ZN10NavFileOps7IniText12eraseSection* .text._ZNK10NavFileOps7IniText12eraseSection* .text._ZZN10NavFileOps7IniText12eraseSection* .text._ZZNK10NavFileOps7IniText12eraseSection*)
		*(.text._ZN10NavFileOps7IniText13renameSection* .text._ZNK10NavFileOps7IniText13renameSection* .text._ZZN10NavFileOps7IniText13renameSection* .text._ZZNK10NavFileOps7IniText13renameSection*)
		*(.text._ZN10NavFileOps4Rows*9committed* .text._ZNK10NavFileOps4Rows*9committed* .text._ZZN10NavFileOps4Rows*9committed* .text._ZZNK10NavFileOps4Rows*9committed*)
		*(.text._ZN10NavFileOps4Rows*7changed* .text._ZNK10NavFileOps4Rows*7changed* .text._ZZN10NavFileOps4Rows*7changed* .text._ZZNK10NavFileOps4Rows*7changed*)
		*(.text._ZN10NavFileOps13followSetting* .text._ZNK10NavFileOps13followSetting* .text._ZZN10NavFileOps13followSetting* .text._ZZNK10NavFileOps13followSetting*)
		*(.text._ZN10NavFileOps7recover* .text._ZNK10NavFileOps7recover* .text._ZZN10NavFileOps7recover* .text._ZZNK10NavFileOps7recover*)
		*(.text._ZN10NavFileOps12onlyWhatWent* .text._ZNK10NavFileOps12onlyWhatWent* .text._ZZN10NavFileOps12onlyWhatWent* .text._ZZNK10NavFileOps12onlyWhatWent*)
		*(.text._ZN14NavFolderOrder5Store7commit_* .text._ZNK14NavFolderOrder5Store7commit_* .text._ZZN14NavFolderOrder5Store7commit_* .text._ZZNK14NavFolderOrder5Store7commit_*)
		*(.text._ZN14NavFolderOrder5Store7proved_* .text._ZNK14NavFolderOrder5Store7proved_* .text._ZZN14NavFolderOrder5Store7proved_* .text._ZZNK14NavFolderOrder5Store7proved_*)
		*(.text._ZN14NavFolderOrder5Store12writeProved_* .text._ZNK14NavFolderOrder5Store12writeProved_* .text._ZZN14NavFolderOrder5Store12writeProved_* .text._ZZNK14NavFolderOrder5Store12writeProved_*)
		*(.text._ZN14NavFolderOrder5Store8putBack_* .text._ZNK14NavFolderOrder5Store8putBack_* .text._ZZN14NavFolderOrder5Store8putBack_* .text._ZZNK14NavFolderOrder5Store8putBack_*)
		*(.text._ZN14NavFolderOrder5Store9sameLines* .text._ZNK14NavFolderOrder5Store9sameLines* .text._ZZN14NavFolderOrder5Store9sameLines* .text._ZZNK14NavFolderOrder5Store9sameLines*)
		*(.text._ZN14NavFolderOrder5Store4kept* .text._ZNK14NavFolderOrder5Store4kept* .text._ZZN14NavFolderOrder5Store4kept* .text._ZZNK14NavFolderOrder5Store4kept*)
		*(.text._ZN14NavFolderOrder5Store11makeParent_* .text._ZNK14NavFolderOrder5Store11makeParent_* .text._ZZN14NavFolderOrder5Store11makeParent_* .text._ZZNK14NavFolderOrder5Store11makeParent_*)
		*(.text._ZN14NavFolderOrder5Store4save* .text._ZNK14NavFolderOrder5Store4save* .text._ZZN14NavFolderOrder5Store4save* .text._ZZNK14NavFolderOrder5Store4save*)
		*(.text._ZN14NavFolderOrder5Store5reset* .text._ZNK14NavFolderOrder5Store5reset* .text._ZZN14NavFolderOrder5Store5reset* .text._ZZNK14NavFolderOrder5Store5reset*)
		*(.text._ZN14NavFolderOrder5Store9keepAside* .text._ZNK14NavFolderOrder5Store9keepAside* .text._ZZN14NavFolderOrder5Store9keepAside* .text._ZZNK14NavFolderOrder5Store9keepAside*)
		*(.text._ZN14NavFolderOrder5Store7accept_* .text._ZNK14NavFolderOrder5Store7accept_* .text._ZZN14NavFolderOrder5Store7accept_* .text._ZZNK14NavFolderOrder5Store7accept_*)
		*(.text._ZN14NavFolderOrder5Store6known_* .text._ZNK14NavFolderOrder5Store6known_* .text._ZZN14NavFolderOrder5Store6known_* .text._ZZNK14NavFolderOrder5Store6known_*)
		*(.text._ZSt*NavFileOps11DeletedGame* .text._ZNSt*NavFileOps11DeletedGame* .text._ZN9__gnu_cxx*NavFileOps11DeletedGame*)
		. = ALIGN(32);
		_cp_files_hi = .;
		. = _cp_files_lo == _cp_files_hi ? . : MAX(., _cp_files_lo + 68128);   /* gameCaseInteriorRaster.h, DrawingRoom */
		. = ALIGN(32);
	}
	/* Absolute, so the resident loader may use them without being a cross
	   reference into .cold.pages. */
	__coldpage_pgs_start = ABSOLUTE(_cp_pgs_lo);
	__coldpage_pgs_end   = ABSOLUTE(_cp_pgs_hi);
	__coldpage_overview_start = ABSOLUTE(_cp_overview_lo);
	__coldpage_overview_end   = ABSOLUTE(_cp_overview_hi);
	__coldpage_ownbox_start = ABSOLUTE(_cp_ownbox_lo);
	__coldpage_ownbox_end   = ABSOLUTE(_cp_ownbox_hi);
	__coldpage_files_start = ABSOLUTE(_cp_files_lo);
	__coldpage_files_end   = ABSOLUTE(_cp_files_hi);

	__coldpage_shelf_start = ABSOLUTE(_cp_shelf_lo);
	__coldpage_shelf_end   = ABSOLUTE(_cp_shelf_hi);
	__coldpage_tiles_start = ABSOLUTE(_cp_tiles_lo);
	__coldpage_tiles_end   = ABSOLUTE(_cp_tiles_hi);
	/* The pages' bytes in the span: universal/arm9/ds9_guest.ld places the
	   initialised data (and so the BSS after it) at __hg_cold_end. (A second
	   output section in this INSERT, such as a NOLOAD reservation, makes this
	   binutils (2.46) abort.) */
	__hg_cold_end = ALIGN(ADDR(.cold.pages) + SIZEOF(.cold.pages), 32);

	__cold_space_start = ABSOLUTE(ADDR(.cold.pages));
	__cold_space_end   = ABSOLUTE(ADDR(.cold.pages) + SIZEOF(.cold.pages));
	/* A page file from another build is refused: its header must carry this.
	   Bit 31 is always set, so the value (a number the loader reads through a
	   linked pointer) never falls in a window the guest image check forbids. */
	__cold_fingerprint = ABSOLUTE(((SIZEOF(.text) * 7 + SIZEOF(.rodata) * 13
	                              + SIZEOF(.init_array) * 17 + ADDR(.cold.pages) * 3
	                              + SIZEOF(.cold.pages) * 11 + SIZEOF(.cold.dsi) * 19 + SIZEOF(.cold.lid) * 71
	                              + SIZEOF(.cold.cheats) * 23 + SIZEOF(.cold.folder) * 29 + SIZEOF(.cold.today) * 31 + SIZEOF(.cold.cover) * 37 + SIZEOF(.cold.scene) * 41 + SIZEOF(.cold.choice) * 43 + SIZEOF(.cold.settings) * 47 + SIZEOF(.cold.list) * 53 + SIZEOF(.cold.large) * 61 + SIZEOF(.cold.look) * 59 + SIZEOF(.closed.pages) * 67) & 0x7FFFFFFF) | 0x80000000);
	ASSERT(__cold_space_end <= 0x02C00000,
		"cold pages: they must end within a Thumb BL of the arena's first byte")
}
INSERT AFTER .hg_keep;

/* The pages of which one is there at a time. Each with an INSERT of its own: several output sections in one make this binutils (2.46) abort. */
SECTIONS {
	.cold.dsi _cp_dsi_lo (INFO) : {
		__coldpage_dsi_start = ABSOLUTE(.);
		*pageYourDsi.o(.text .text._* .rodata .rodata.*)
		*pageYourDsiMenu.o(.text .text._* .rodata .rodata.*)
		*pageThemes.o(.text .text._* .rodata .rodata.*)
		*pageLanguages.o(.text .text._* .rodata .rodata.*)
		. = ALIGN(32);
		__coldpage_dsi_end = ABSOLUTE(.);
	}
}
INSERT AFTER .hg_keep;
/* "lid" (coldPages.h, ColdPageLid): the case's lid drawn ahead and laid down (source/caseAhead.h), of gameCase.o. The ways in are its LID_GATE functions. */
SECTIONS {
	.cold.lid _cp_dsi_lo (INFO) : {
		__coldpage_lid_start = ABSOLUTE(.);
		*gameCase.o(.text._ZN9CaseAhead* .text._ZNK9CaseAhead* .text._ZZN9CaseAhead* .text._ZZNK9CaseAhead* .text._ZN12_GLOBAL__N_18LidAhead3run* .text._ZN12_GLOBAL__N_18LidAhead5start*
			.text.unlikely._ZN9CaseAhead* .text.unlikely._ZNK9CaseAhead* .text.unlikely._ZZN9CaseAhead* .text.unlikely._ZN12_GLOBAL__N_18LidAhead5start*
			.text._ZNK8CaseBody8OpenKept7changes* .text._ZN8CaseMove4Body5standEv*)
		. = ALIGN(32);
		__coldpage_lid_end = ABSOLUTE(.);
	}
}
INSERT AFTER .hg_keep;
SECTIONS {
	.cold.cheats _cp_sub_lo (INFO) : {
		__coldpage_cheats_start = ABSOLUTE(.);
		*pageCheats.o(.text .text._* .rodata .rodata.*)
		*plainCheats.o(.text .text._* .rodata .rodata.*)
		/* a game's options and its box: they belong to its page as well, and only one of the three is ever asked for by a page that is there */
		*pageOptions.o(.text .text._* .rodata .rodata.*)
		*pageOptionsMenu.o(.text .text._* .rodata .rodata.*)
		*pageButtons.o(.text .text._* .rodata .rodata.*)
		*pageBox.o(.text .text._* .rodata .rodata.*)
		*pageBoxMenu.o(.text .text._* .rodata .rodata.*)
		*pageGameMenu.o(.text._ZN7BoxPage5coverEv*)
		*gameCase.o(.text._Z18gameCaseBehindClipb .text._Z18gameCaseBehindHeldv .text._Z21gameCaseAnyBehindHeldv .text._Z11gameCasePenbi .text._Z12gameCaseTurnib .text._Z12gameCaseBackv .text._Z14gameCaseChoosei .text._Z12gameCaseZoomi .text._Z19gameCaseChoicesWaitv .text._Z20gameCaseBookletRestsv .text._Z16gameCaseShuttingv)
		*fontHandler.o(.text._Z17printSelectButton* .text._Z18compactFontMarkGap* .text._Z15compactFontBarY* .text._Z16calcSmallFontInkSt17basic_string_viewIcS* .text._Z18calcCompactFontInk*)
		. = ALIGN(32);
		__coldpage_cheats_end = ABSOLUTE(.);
	}
}
INSERT AFTER .hg_keep;
SECTIONS {
	.cold.folder _cp_sub_lo (INFO) : {
		__coldpage_folder_start = ABSOLUTE(.);
		*pageFolder.o(.text .text._* .rodata .rodata.*)
		*pageFolderMenu.o(.text .text._* .rodata .rodata.*)
		*writePage.o(.text .text._* .rodata .rodata.*)
		*writePageMenu.o(.text .text._* .rodata .rodata.*)
		*writeName.o(.text .text._* .rodata .rodata.*)
		. = ALIGN(32);
		__coldpage_folder_end = ABSOLUTE(.);
	}
}
INSERT AFTER .hg_keep;
SECTIONS {
	.cold.today _cp_sub_lo (INFO) : {
		__coldpage_today_start = ABSOLUTE(.);
		*(.text.cold.today .text.cold.today.* .rodata.cold.today)
		. = ALIGN(32);
		__coldpage_today_end = ABSOLUTE(.);
	}
}
INSERT AFTER .hg_keep;

SECTIONS {
	.cold.list _cp_sub_lo (INFO) : {
		__coldpage_list_start = ABSOLUTE(.);
		*(.text.cold.list .text.cold.list.* .rodata.cold.list)
		/* what only the list asks of its sheet and its words; the linker says so if anything else ever does */
		*(.text._ZN14NavSelectSheet5Sheet4tickEv .text._ZN14NavSelectSheet5Sheet7setPage* .text._ZN14NavSelectSheet14highlightTiles* .text._ZN14NavSelectSheet5Input7observe* .text._ZN14NavSelectSheet9paintText*)
		*(.rodata._ZN14NavSelectSheet5Sheet4tickEv .rodata._ZN14NavSelectSheet5Sheet7setPage* .rodata._ZN14NavSelectSheet14highlightTiles* .rodata._ZN14NavSelectSheet5Input7observe* .rodata._ZN14NavSelectSheet9paintText*)
		*(.text._ZN15SelectMenuWords3set* .rodata._ZN15SelectMenuWords3set*E)
		*navSelectSheetView.o(.text._ZZ18navSelectViewAhead* .text._ZZ17navSelectViewText*)
		. = ALIGN(32);
		__coldpage_list_end = ABSOLUTE(.);
	}
}
INSERT AFTER .hg_keep;

/* The second place (coldPages.h, ColdPageCover). gameCover.o is linked last (arm9/Makefile), so of what it has in common with other files their
   copy counts; its words stay resident, the linker keeps equal ones of all files once. */
SECTIONS {
	.cold.cover _cp_big_lo (INFO) : {
		__coldpage_cover_start = ABSOLUTE(.);
		*gameCover.o(.text .text._* .text.unlikely .text.hot .text.startup.cover .rodata .rodata._* .rodata.cst*)
		. = ALIGN(32);
		__coldpage_cover_end = ABSOLUTE(.);
	}
}
INSERT AFTER .hg_keep;
/* The large cover's page and what stands above it (coldPages.h, ColdPageLarge). */
SECTIONS {
	.cold.large _cp_big_lo (INFO) : {
		__coldpage_large_start = ABSOLUTE(.);
		*coverPage.o(.text .text._* .text.unlikely .text.unlikely._* .text.hot .text.hot._* .rodata .rodata._* .rodata.cst*)
		*coverAbove.o(.text .text._* .text.unlikely .text.unlikely._* .text.hot .text.hot._* .rodata .rodata._* .rodata.cst*)
		. = ALIGN(32);
		__coldpage_large_end = ABSOLUTE(.);
	}
}
INSERT AFTER .hg_keep;
/* How a held game ends (coldPages.h, ColdPageScene): homeEnding.o comes last in the link as well, in front of gameCover.o. */
SECTIONS {
	.cold.scene _cp_big_lo (INFO) : {
		__coldpage_scene_start = ABSOLUTE(.);
		*homeEnding.o(.text .text._* .text.unlikely .text.unlikely._* .text.hot .text.hot._* .rodata .rodata._* .rodata.cst*)
		. = ALIGN(32);
		__coldpage_scene_end = ABSOLUTE(.);
	}
}
INSERT AFTER .hg_keep;

/* Quick swap's page (coldPages.h, ColdPageChoice): quickSwapPage.o, in front of homeEnding.o in the link. Only what is its own is named here; what the library or
   another file has as well stays in the program, and so does what the row, the pad and the refresh interrupt ask of it all the time (QS_STAYS). */
SECTIONS {
	.cold.choice _cp_big_lo (INFO) : {
		__coldpage_choice_start = ABSOLUTE(.);
		*quickSwapPage.o(.text._ZN12_GLOBAL__N_1* .text._ZNK12_GLOBAL__N_1* .text._ZZN12_GLOBAL__N_1* .text._ZZNK12_GLOBAL__N_1*
			.text._ZN9QuickSwap* .text._ZNK9QuickSwap* .text._ZZN9QuickSwap* .text._ZZNK9QuickSwap*
			.text._ZSt*ofIPN12_GLOBAL__N_13Big* .text._ZL5stopsv*
			.text._ZN13NavPullChoice* .text._ZNK13NavPullChoice* .text._ZZN13NavPullChoice* .text._ZZNK13NavPullChoice*
			.text._ZN15NavEndingChoice* .text._ZNK15NavEndingChoice* .text._ZZN15NavEndingChoice* .text._ZZNK15NavEndingChoice*
			.text._Z*12quickSwapRunv* .text._Z*14quickSwapToRowv* .text._Z*14quickSwapReadyv* .text._Z*14quickSwapAheadRK* .text._Z*13quickSwapGonev* .text._Z*14quickSwapStandv*
			.rodata._ZN12_GLOBAL__N_1* .rodata._ZZN12_GLOBAL__N_1* .rodata._ZN9QuickSwap* .rodata._ZNK9QuickSwap* .rodata._ZZN9QuickSwap* .rodata._ZZNK9QuickSwap*
			.rodata._ZN13NavPullChoice* .rodata._ZNK13NavPullChoice* .rodata._ZZN13NavPullChoice* .rodata._ZZNK13NavPullChoice* .rodata._ZN15NavEndingChoice* .rodata._ZZN15NavEndingChoice*
			.rodata._Z*12quickSwapRunv* .rodata._Z*14quickSwapAheadRK*)
		. = ALIGN(32);
		__coldpage_choice_end = ABSOLUTE(.);
	}
}
INSERT AFTER .hg_keep;

SECTIONS {
	.cold.settings _cp_big_lo (INFO) : {
		__coldpage_settings_start = ABSOLUTE(.);
		*homeSettings.o(.text .text.* .rodata .rodata.*)
		*homeManual.o(.text .text.* .rodata .rodata.*)
		*homePageSettings.o(.text._ZN16HomePageSettings4save* .text._ZN16HomePageSettings6extras*)
		*homePage.o(.text._ZN8HomePage6Screen* .text._ZN8HomePage5Fonts* .text._ZN8HomePageL8fontFile* .text._ZN8HomePageL9available*)      /* what only a page asks for */
		. = ALIGN(32);
		__coldpage_settings_end = ABSOLUTE(.);
	}
}
INSERT AFTER .hg_keep;

SECTIONS {
	.cold.look _cp_big_lo (INFO) : {
		__coldpage_look_start = ABSOLUTE(.);
		*themeLookHome.o(.text .text.* .rodata .rodata.*)
		. = ALIGN(32);
		__coldpage_look_end = ABSOLUTE(.);
	}
}
INSERT AFTER .hg_keep;

/* Resident code and data may reach a page only through a COLD_GATE function
   (its own output section, .cold.gate): anything else is a link error. */
NOCROSSREFS_TO(.cold.pages .text .rodata .hg_data .init_array .fini_array .cold.cover .cold.scene .cold.choice .cold.settings .cold.list .cold.look)

/* Nor may a piece of the second place call into one of those that take turns: nobody says that it is there then. */
NOCROSSREFS_TO(.cold.lid .cold.pages .text .rodata .hg_data .init_array .fini_array .cold.cheats .cold.folder .cold.today .cold.cover .cold.large .cold.scene .cold.choice .cold.settings .cold.list .cold.look .cold.dsi)
NOCROSSREFS_TO(.cold.dsi .cold.pages .text .rodata .hg_data .init_array .fini_array .cold.cheats .cold.folder .cold.today .cold.cover .cold.large .cold.scene .cold.choice .cold.settings .cold.list .cold.look .cold.lid)
NOCROSSREFS_TO(.cold.cheats .cold.pages .text .rodata .hg_data .init_array .fini_array .cold.dsi .cold.folder .cold.today .cold.cover .cold.large .cold.scene .cold.choice .cold.settings .cold.list .cold.look .cold.lid)
NOCROSSREFS_TO(.cold.folder .cold.pages .text .rodata .hg_data .init_array .fini_array .cold.dsi .cold.cheats .cold.today .cold.cover .cold.large .cold.scene .cold.choice .cold.settings .cold.list .cold.look .cold.lid)
NOCROSSREFS_TO(.cold.today .cold.pages .text .rodata .hg_data .init_array .fini_array .cold.dsi .cold.cheats .cold.folder .cold.cover .cold.large .cold.scene .cold.choice .cold.settings .cold.list .cold.look .cold.lid)
NOCROSSREFS_TO(.cold.cover .cold.pages .text .rodata .hg_data .init_array .fini_array .cold.dsi .cold.cheats .cold.folder .cold.today .cold.large .cold.scene .cold.choice .cold.settings .cold.list .cold.look .cold.lid)
NOCROSSREFS_TO(.cold.large .cold.pages .text .rodata .hg_data .init_array .fini_array .cold.dsi .cold.cheats .cold.folder .cold.today .cold.cover .cold.scene .cold.choice .cold.settings .cold.list .cold.look .cold.lid)
NOCROSSREFS_TO(.cold.scene .cold.pages .text .rodata .hg_data .init_array .fini_array .cold.dsi .cold.cheats .cold.folder .cold.today .cold.cover .cold.large .cold.choice .cold.settings .cold.list .cold.look .cold.lid)
NOCROSSREFS_TO(.cold.choice .cold.pages .text .rodata .hg_data .init_array .fini_array .cold.dsi .cold.cheats .cold.folder .cold.today .cold.cover .cold.large .cold.scene .cold.settings .cold.list .cold.look .cold.lid)
NOCROSSREFS_TO(.cold.settings .cold.pages .text .rodata .hg_data .init_array .fini_array .cold.dsi .cold.cheats .cold.folder .cold.today .cold.cover .cold.large .cold.scene .cold.choice .cold.list .cold.look .cold.lid)
NOCROSSREFS_TO(.cold.list .cold.pages .text .rodata .hg_data .init_array .fini_array .cold.dsi .cold.cheats .cold.folder .cold.today .cold.cover .cold.large .cold.scene .cold.choice .cold.settings .cold.look .cold.lid)
NOCROSSREFS_TO(.cold.look .cold.pages .text .rodata .hg_data .init_array .fini_array .cold.dsi .cold.cheats .cold.folder .cold.today .cold.cover .cold.large .cold.scene .cold.choice .cold.settings .cold.list .cold.lid)
