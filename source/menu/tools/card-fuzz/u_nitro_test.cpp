// The files inside a program (common/nitrofs.c, "nitro:" and "boot:"): boot: is nds-bootstrap's on the card. The first byte: 1 = the
// rest is the program, 2 = the rest is a name asked for, 3 = as 1, and the program is gone when boot: is opened the second time.
// sources: universal/source/common/nitrofs.c
// include: universal/include universal/home_guest/include
// flags: -DHOME_GUEST
#include "card.h"
#include <nds.h>
#include "common/nitrofs.h"
extern "C" { extern devoptab_t bootFSdevoptab, nitroFSdevoptab; extern FILE *ndsFile[2]; }

static std::string program() {
	Card::Bytes names, places, files, all;
	// the root: two files and a folder; the folder: one file
	Card::Bytes root, inner;
	root.u8(8).text("load.bin").u8(5).text("a.txt").u8(0x80 | 3).text("sub").u16(0xF001).u8(0);
	inner.u8(127).fill(127, 'n').u8(0);
	names.u32(16).u16(0).u16(2).u32(16 + root.size()).u16(2).u16(0xF000);
	names += root; names += inner;
	const uint32_t at = 0x200 + names.size();
	const std::string one = "the loader", two = "text", three = "inside";
	uint32_t from = at + 24;
	for (const std::string *f : {&one, &two, &three}) { places.u32(from).u32(from + f->size()); from += f->size(); files += *f; }
	all.fill(0x40, 'h').u32(0x200).u32(names.size()).u32(at).u32(24).fill(0x200 - 0x50, 0);
	all += names; all += places; all += files;
	return all;
}
const unsigned headerBytes = 0x4C;
void seeds(const Add &add) {
	add("\1" + program()); add("\3" + program());
	for (const char *n : {"boot:/load.bin", "boot:/sub/../a.txt", "boot:a.txt", "boot:/sub/", "load.bin", "", ":", "/", "//a.txt"}) add(std::string("\2") + n);
	add("\2boot:/" + std::string(300, 'x')); add("\2boot:/" + std::string(300, 'x') + "/a"); add("\2" + std::string(255, 'x')); add("\2/" + std::string(254, '/'));
}
static std::string whole(const devoptab_t &d, const char *path) {
	struct _reent r = {0}; struct stat st;
	std::vector<char> fd(d.structSize);
	std::string out;
	if (d.open_r(&r, fd.data(), path, 0, 0) < 0) { Card::must(r._errno != 0, "a failed open says no reason"); return "-"; }
	d.fstat_r(&r, fd.data(), &st); d.stat_r(&r, path, &st);
	char part[512]; ssize_t n;
	for (int i = 0; i < 64 && (n = d.read_r(&r, fd.data(), part, sizeof part)) > 0; ++i) out.append(part, n);
	d.seek_r(&r, fd.data(), 0, SEEK_SET); d.seek_r(&r, fd.data(), 100, SEEK_CUR); d.seek_r(&r, fd.data(), -5, SEEK_END);
	d.close_r(&r, fd.data());
	return out;
}
static void list(const devoptab_t &d, const char *path) {
	struct _reent r = {0}; struct stat st;
	std::vector<char> inner(d.dirStateSize);
	DIR_ITER it = {0, inner.data()};
	if (!d.diropen_r(&r, &it, path)) return;
	d.dirreset_r(&r, &it);
	std::vector<char> name(NITRONAMELENMAX);
	int n = 0;
	while (n < 200000 && d.dirnext_r(&r, &it, name.data(), &st) == 0) ++n;
	Card::must(n < 200000, "a folder in a program has no end");
	d.chdir_r(&r, path);
	d.dirclose_r(&r, &it);
}
void one(const uint8_t *data, size_t size) {
	const int kind = size ? data[0] : 1;
	if (size) { ++data; --size; }
	const std::string is(reinterpret_cast<const char *>(data), size);
	Card::put("sd:/boot.nds", kind == 2 ? program() : is);
	Card::must(bootFSInit("sd:/boot.nds") == 1 && nitroFSInit("sd:/boot.nds") == 1, "a file that is there is not opened");
	if (kind == 3) { fclose(ndsFile[1]); bootFSInit("sd:/none.nds"); }
	if (kind != 3 && (kind == 2 || is == program())) Card::must(whole(bootFSdevoptab, "boot:/load.bin") == "the loader" && whole(nitroFSdevoptab, "nitro:/sub/" ) == "-", "a file in a good program is not read");
	for (const devoptab_t *d : {&bootFSdevoptab, &nitroFSdevoptab}) {
		if (kind == 2) { whole(*d, is.c_str()); list(*d, is.c_str()); }
		else { whole(*d, "boot:/load.bin"); whole(*d, "boot:/sub/none"); list(*d, "boot:/"); list(*d, "boot:/sub"); }
	}
	for (FILE *&f : ndsFile) if (f) { fclose(f); f = nullptr; }
}
