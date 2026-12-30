// A program before it gets the console (universal nds_loader_arm9.c): cut off, a folder, any other file with its name.
// cut: universal/source/nds_loader/nds_loader_arm9.c programWhole
#include "card.h"
#include <nds.h>
#include "memory.h"
#include "cut/programWhole.inc"
static std::string program(unsigned nine = 0x400, unsigned seven = 0x100) {
	Card::Bytes b;
	b.text("HOMEBREW").fill(0x18).u32(0x200).u32(0x02000000).u32(0x02000000).u32(nine).u32(0x200 + nine).u32(0x037F8000).u32(0x037F8000).u32(seven).fill(0x1C0).pattern(nine + seven);
	return b;
}
const unsigned headerBytes = 0x40;
void seeds(const Add &add) { add(program()); add(program(4, 4)); add("folder"); }
void one(const uint8_t *data, size_t size) {
	const std::string is(reinterpret_cast<const char *>(data), size);
	Card::put("sd:/game.nds", is);
	Card::folder("sd:/folder.nds/x");
	const bool whole = programWhole("sd:/game.nds");
	if (is == program()) Card::must(whole, "a good program is refused");
	if (size < 0x40 || is.compare(0, 6, "folder") == 0) Card::must(!whole, "a file that is no program would get the console");
	if (size == 0x200 && is == program().substr(0, 0x200)) Card::must(!whole, "a program that is cut off would get the console");
	Card::must(!programWhole("sd:/folder.nds") && !programWhole("sd:/none.nds"), "a folder is no program");
}
