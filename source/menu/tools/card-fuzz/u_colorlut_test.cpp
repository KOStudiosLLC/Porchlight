// The table of colours chosen in Settings (universal common/colorTableRead.h: the start program, Settings, the manual).
// The first byte: 1 = the rest is currentSetting.txt, 2 = the rest is the table, 3 = the text file is a folder.
// include: universal/include
#include "card.h"
#include "memory.h"
#include "common/colorTableRead.h"
const unsigned headerBytes = 8;
void seeds(const Add &add) {
	add("\1Grey"); add("\1" + std::string(200, 'x')); add("\1../../x"); add("\1");
	add("\2" + std::string(0x10000, 'a')); add("\2" + std::string(0x10001, 'a')); add("\3");
}
void one(const uint8_t *data, size_t size) {
	const int kind = size ? data[0] : 1;
	if (size) { ++data; --size; }
	const char *const text = kind == 3 ? "fat:/_nds/colorLut/currentSetting.txt" : "sd:/_nds/colorLut/currentSetting.txt";
	if (kind == 3) { Card::folder(std::string(text) + "/"); }
	else if (kind == 2) { Card::put(text, "Grey"); Card::put("sd:/_nds/colorLut/Grey.lut", data, size); }
	else { Card::put(text, data, size); Card::put("sd:/_nds/colorLut/Grey.lut", std::string(0x10000, 'b')); }
	std::string name = "before";
	u16 *table = colorTableRead(kind == 3 ? "fat" : "sd", &name);
	if (kind == 2) Card::must((size == 0x10000) == (table != nullptr) && name == "Grey", "a table of the wrong size is used, or a good one is not");
	if (kind == 3) Card::must(!table && name == "before", "a folder is read as a name");
	if (table) Card::touch(table, 0x10000);
	delete[] table;
}
