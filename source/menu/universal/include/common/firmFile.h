// A new file, or one that got longer: its contents and its table go on the card before its size does. fclose() alone hands the
// card all three at once, to be written in any order: a power cut can then leave a file that is listed whole on clusters the table
// calls free, and the next new file is laid over it (tools/host-tests/new_file_power_cut_test).
#pragma once
#include <stdio.h>
#if defined(__NDS__) && (!defined(HOME_GUEST) || HOME_WRITES)
#include <fat.h>
#define FIRM_FILES
#elif defined(FAT_setAttr)      // the card of the power-cut tests
#define FIRM_FILES
#endif                          // A Home that writes no file, and a test on a computer's own files have nothing to do

// Its own attributes are set to what they are: with that the driver writes out all it holds, and the entry on the card has the
// old size until the file is closed or fsync()ed (FatFs f_chmod, sync_fs).
static inline void firmPath(const char *path) {
#ifdef FIRM_FILES
	const int attr = FAT_getAttr(path);
	if (attr >= 0) FAT_setAttr(path, attr);
#else
	(void)path;
#endif
}
// Right before fclose().
static inline void firmFile(FILE *f, const char *path) {
	if (fflush(f) == 0) firmPath(path);
}
