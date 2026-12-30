// The start program's small files (title/arm9/source/wholeFile.h): on a card that is full, locked, or stops answering a file is there
// whole or not at all, and nothing is read from a file that is not open. The first two bytes: what is wrong with the card.
// sources: tools/host-tests/fatfs-r0.14b/ff.c
// include: tools/host-tests/fatfs-r0.14b tools/host-tests universal/include title/arm9/source
#include "fatcard.h"
#include "memory.h"
#include "fat_cut_on.h"
#include "wholeFile.h"
#include "fat_cut_off.h"
#undef malloc
#undef free
const unsigned headerBytes = 2;
enum Kind { Plain, Full, ReadOnly, Folder, NoFolder, FailRead, FailWrite, Kinds };
void seeds(const Add &add) {
	for (int kind = 0; kind < Kinds; ++kind) for (int n : {0, 1, 4, 12, 30}) if (!n || kind >= FailRead) add(std::string{char(kind), char(n)} + std::string(9000, 'b'));
}
void one(const uint8_t *data, size_t size) {
	const int kind = size ? data[0] % Kinds : 0, n = size > 1 ? data[1] : 0;
	const std::string text = size > 2 ? std::string((const char *)data + 2, size - 2) : "";
	FatCard::fresh([] { FatCard::folder("/_nds"); FatCard::file("/_nds/old.bin", std::string(300, 'o')); });
	const std::string file = kind == ReadOnly ? "/_nds/old.bin" : kind == NoFolder ? "/none/bios.bin" : "/_nds/bios.bin";
	if (kind == Full) FatCard::full();
	if (kind == ReadOnly) FatCard::readOnly(file);
	if (kind == Folder) FatCard::folder(file);
	if (kind == FailRead) FatCard::readsLeft = n;
	if (kind == FailWrite) FatCard::writesLeft = n;
	const size_t first = std::min<size_t>(4, text.size());
	const bool whole = fileWhole(("sd:" + file).c_str(), text.data(), first, text.data() + first, text.size() - first);
	const long bytes = fileBytes(("sd:" + file).c_str());
	char part[16] = {};
	const bool got = filePart(("sd:" + file).c_str(), 2, part, sizeof part);
	if (got) Card::must(bytes >= 18, "a part of a file that is shorter");
	if (kind >= FailRead) return;
	if (whole) Card::must(bytes == (long)text.size() && FatCard::read(file) == text && got == (text.size() >= 18), "the file is not what was written");
	else Card::must(kind != Plain && (kind == ReadOnly || bytes < 0), "a file that is not whole was left");
	if (kind == ReadOnly) Card::must(FatCard::read(file) == std::string(300, 'o'), "a locked file was changed");
}
