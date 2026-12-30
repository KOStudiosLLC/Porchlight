// The new save of a DSiWare title is as large as the title's header says (main.cpp, createDSiWareSave), and a header says anything.
// The file: the size, four bytes.
// include: universal/include
// cut: romsel_dsimenutheme/arm9/source/main.cpp fillFile createDSiWareSave
#include "card.h"
#include <algorithm>
#include <memory>
#include <nds.h>
#include "common/fatHeader.h"
#include "common/saveFile.h"
static bool showProgressBar; static int progressBarLength;
static bool launchCardOn() { return false; }
#define toncset(p, v, n) memset(p, v, n)
#define tonccpy(a, b, n) memcpy(a, b, n)
#include "cut/fillFile.inc"
const unsigned headerBytes = 4;
void seeds(const Add &add) { for (uint32_t n : {0u, 0x1FFu, 0x200u, 0x4000u, 0x8C000u, 0x300000u, 0x1E00001u, 0x1FFFE00u, 0x2000000u, 0x7FFFFFFFu, 0xFFFFFFFFu}) add(Card::Bytes().u32(n)); }
void one(const uint8_t *data, size_t size) {
	if (size < 4) return;
	int bytes; memcpy(&bytes, data, 4);
	if (bytes > 0x400000 && bytes <= 0x1E00000) bytes = 0x400000 + bytes % 0x1000;       // more than 4 MB only takes long
	Card::folder("sd:/title.pub"); unlink("sd:/title.pub");
	const bool made = createDSiWareSave("sd:/title.pub", bytes) == SaveFile::Made::Whole;
	struct stat st; const bool there = stat("sd:/title.pub", &st) == 0;
	Card::must(made == (bytes >= 0x200 && bytes <= 0x1E00000), "a save of a size that no title has, or none for one that has");
	Card::must(!made || (there && st.st_size == bytes), "a save of another size");
	unlink("sd:/title.pub");
}
