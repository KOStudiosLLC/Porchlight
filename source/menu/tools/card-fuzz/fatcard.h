#pragma once
// A real FAT card in memory (tools/host-tests/fat_cut.h, FatFs r0.14b) for the readers that also write: full, read-only, pulled out,
// a sector that cannot be read. The source under test is included between fat_cut_on.h and fat_cut_off.h; the target's header lines
// name tools/host-tests/fatfs-r0.14b/ff.c as a source, that folder and tools/host-tests as include.
#include "card.h"
#include <memory>
#define Card FatSectors
#define disk_read cardRead
#define disk_write cardWrite
#include "fat_cut.h"
#undef disk_read
#undef disk_write
#undef Card

namespace FatCard {
static long readsLeft = -1, writesLeft = -1;      // that many sectors more, then the card answers with an error; -1: always well
static bool comesBack = false;                    // after one error it is well again
static LBA_t badFrom = 0, badTo = 0;              // these sectors can never be read
}
extern "C" DRESULT disk_read(BYTE d, BYTE *b, LBA_t s, UINT n) {
	Card::Aside mine;
	using namespace FatCard;
	if (badTo && s < badTo && s + n > badFrom) return RES_ERROR;
	if (readsLeft == 0) { if (comesBack) readsLeft = -1; return RES_ERROR; }
	if (readsLeft > 0) --readsLeft;
	return cardRead(d, b, s, n);
}
extern "C" DRESULT disk_write(BYTE d, const BYTE *b, LBA_t s, UINT n) {
	Card::Aside mine;
	using namespace FatCard;
	if (writesLeft == 0) { if (comesBack) writesLeft = -1; return RES_ERROR; }
	if (writesLeft > 0) --writesLeft;
	const DRESULT r = cardWrite(d, b, s, n);
	events.clear();
	return r;
}

namespace FatCard {
inline void well() { readsLeft = writesLeft = -1; comesBack = false; badFrom = badTo = 0; refuse = noOpen = false; }
inline void folder(const std::string &path) {
	Card::Aside mine;
	for (size_t at = 0; at != std::string::npos;) { at = path.find('/', at + 1); f_mkdir(path.substr(0, at).c_str()); }
}
// Once: a formatted card with what `with` puts on it. Every file after that begins from it again.
template <class With> void fresh(With with) {
	static bool made;
	Card::Aside mine;
	well();
	if (!made) {
		static BYTE work[FF_MAX_SS * 64];
		const FF_MKFS_PARM opt = {FM_FAT32, 2, 0, 0, 4096};
		Card::must(f_mkfs("", &opt, work, sizeof work) == FR_OK, "the test's card cannot be made");
		mount(); with(); settle(); made = true;
	}
	Card::must(handles.empty(), "a file was left open");
	card.clear(); events.clear();
	mount();
}
inline void file(const std::string &path, const std::string &text) { Card::Aside mine; put(path, text); }
inline std::string read(const std::string &path) { Card::Aside mine; return slurp(path); }      // "(none)": it is not there
inline bool isFolder(const std::string &path) { Card::Aside mine; FF_FILINFO i; return f_stat(path.c_str(), &i) == FR_OK && (i.fattrib & AM_DIR); }
inline void readOnly(const std::string &path) { Card::Aside mine; f_chmod(path.c_str(), AM_RDO, AM_RDO); }
inline void again() { Card::Aside mine; well(); mount(); }                                        // the next program on the same card
inline void full() { Card::Aside mine; ::fill(); }
// The sectors of one file, never to be read again.
inline void spoil(const std::string &path) {
	Card::Aside mine;
	FF_FIL f;
	if (f_open(&f, path.c_str(), FA_READ) != FR_OK) return;
	if (f.obj.sclust) { badFrom = fs.database + (LBA_t)fs.csize * (f.obj.sclust - 2); badTo = badFrom + fs.csize; }
	f_close(&f);
}
} // namespace FatCard
