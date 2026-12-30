// The copies the menu makes before a start (fileCopy.cpp): all of the file, or a "no". A file under 192 bytes once divided by zero.
// include: universal/include
// cut: romsel_dsimenutheme/arm9/source/fileCopy.cpp getFileSize fcopy
#include "card.h"
#include <memory>
#include "common/firmFile.h"
static bool showProgressBar; static int progressBarLength;
constexpr size_t kCopyBufBytes = 0x8000;
#include "cut/getFileSize.inc"
const unsigned headerBytes = 1;
void seeds(const Add &add) { for (size_t n : {1, 191, 192, 0x7FFF, 0x8000, 0x8001, 0x18000}) add(Card::Bytes().pattern(n)); }
void one(const uint8_t *data, size_t size) {
	Card::put("sd:/from", data, size); unlink("sd:/to");
	Card::must(getFileSize("sd:/from") == (off_t)size && getFileSize("sd:/none") == 0, "another size");
	Card::must(fcopy("sd:/none", "sd:/to") != 0, "a copy of nothing");
	Card::must(fcopy("sd:/from", "sd:/to") == 0 && Card::slurp("sd:/to") == std::string((const char *)data, size) && !showProgressBar, "another copy");
	FILE *full = Card::open("/dev/full", "wb");                 // a card without room
	if (full) { fclose(full); Card::must(size == 0 || fcopy("sd:/from", "/dev/full") != 0, "a full card, and the copy is said to be there"); }
}
