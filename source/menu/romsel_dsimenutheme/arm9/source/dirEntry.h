// One entry of the listing Browse shows.
#pragma once
#include <string>
#include <nds/ndstypes.h>
#include "navBeside.h"
struct DirEntry {
	DirEntry(std::string name, bool isDirectory, int position, int customPos) : name(name), isDirectory(isDirectory), position(position), customPos(customPos), fileSize(0), fatTime(0) {}
	DirEntry() : isDirectory(false), position(0), customPos(false), fileSize(0), fatTime(0) {}

	std::string name;
	std::string fullPath; // Recent references the original file; Browse uses cwd.
	bool isDirectory;
	int position;
	bool customPos;
	// Taken straight out of the FAT directory entry during the readdir walk,
	// which already reaches into the same struct for the hidden attribute. A
	// stat() per entry would be a directory scan per entry - exactly the cost
	// the catalogue exists to remove - and these are what validate a catalogue
	// entry against what is really on the card.
	u32 fileSize;
	u8 beside = NavBeside::Ask;   // which files for the menu lie beside it (navBeside.h); a scan of the folder says exactly
	u32 fatTime;   // Modern-toolchain: st_mtime (Unix time), not the old raw (WrtDate<<16)|WrtTime - see fileBrowse.cpp's directory-scan loop for why this is a safe swap (opaque change-detection value only, never decoded as a date)
};
