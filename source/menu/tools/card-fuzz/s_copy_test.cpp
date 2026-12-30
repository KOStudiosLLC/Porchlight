// What Settings copies and changes on the card: the menu's programs from one card to the other (common/fileCopy.cpp) and the line in
// Luma's config.ini (main.cpp). The first two bytes say what is wrong with the card; the rest is the file.
// sources: tools/host-tests/fatfs-r0.14b/ff.c
// include: tools/host-tests/fatfs-r0.14b tools/host-tests universal/include settings/arm9/source
// cut: universal/include/common/lumaAutoboot.h lumaAutobootDsi
#include "fatcard.h"
#include "memory.h"
#include "fat_cut_on.h"
#include "common/fileCopy.cpp"
#include "cut/lumaAutobootDsi.inc"
#include "fat_cut_off.h"
#undef malloc
#undef free
const unsigned headerBytes = 2;
enum Kind { Plain, Full, NoSource, SourceFolder, TargetFolder, ReadOnly, FailRead, FailWrite, Luma, Kinds };
static const std::string Luma2 = "[boot]\nautoboot_emunand = 0\nautoboot_mode = off\n\n[autoboot]\nautoboot_dsi_titleid = 0000000000000000\nautoboot_3ds_app_mem = 0\n";
void seeds(const Add &add) {
	for (int kind = 0; kind < Luma; ++kind) for (int n : {0, 1, 3, 9, 20, 60}) if (!n || kind >= FailRead) add(std::string{char(kind), char(n)} + std::string(9000, 'n'));
	add(std::string{Luma, 0} + Luma2); add(std::string{Luma, 0} + "autoboot_mode = off"); add(std::string{Luma, 1} + Luma2);
	add(std::string{Plain, 0});
}
void one(const uint8_t *data, size_t size) {
	const int kind = size ? data[0] % Kinds : 0, n = size > 1 ? data[1] : 0;
	const std::string text = size > 2 ? std::string((const char *)data + 2, size - 2) : "", old(5000, 'o');
	FatCard::fresh([] { FatCard::folder("/a"); FatCard::folder("/b"); FatCard::folder("/luma"); });
	if (kind == Luma) {
		if (!n) FatCard::file("/luma/config.ini", text);
		lumaAutobootDsi("sd:/luma/config.ini");
		if (!n) Card::must(FatCard::read("/luma/config.ini").size() == text.size(), "Luma's file has another length");
		return;
	}
	if (kind == SourceFolder) FatCard::folder("/a/menu.srldr"); else if (kind != NoSource) FatCard::file("/a/menu.srldr", text);
	if (kind == TargetFolder) FatCard::folder("/b/menu.srldr/inside"); else FatCard::file("/b/menu.srldr", old);
	if (kind == ReadOnly) FatCard::readOnly("/b/menu.srldr");
	if (kind == Full) FatCard::full();
	if (kind == FailRead) FatCard::readsLeft = n;
	if (kind == FailWrite) FatCard::writesLeft = n;
	const bool copied = fcopy("sd:/a/menu.srldr", "sd:/b/menu.srldr") == 0;
	FatCard::again();
	if (kind == TargetFolder) { Card::must(FatCard::isFolder("/b/menu.srldr"), "a folder is gone"); return; }
	const std::string now = FatCard::read("/b/menu.srldr");
	if (copied) Card::must(now == text, "the copy is not the file");
	else if (kind != FailWrite && kind != FailRead) Card::must(now == old, "a copy that failed has cost the old program");
	else Card::must(now == old ||   // the card went away between the two last steps: the whole copy is there under its own name
		 (now == "(none)" && FatCard::read("/b/menu.srldr.new") == text), "a copy that failed has cost the old program");
}
