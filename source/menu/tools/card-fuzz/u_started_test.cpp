// The loader's own file (nds-bootstrap.ini): the games Home started (startedByHome.h) and what the settings read from it and write back
// (bootstrapsettings.cpp).
// sources: universal/source/common/bootstrapsettings.cpp universal/source/common/inifile.cpp universal/source/common/stringtool.cpp
// include: universal/include
// flags: -Dvasiprintf=vasprintf -include tools/card-fuzz/shim/itoa.h
#include "card.h"
#include "common/bootstrapsettings.h"
#include "common/bootstrappaths.h"
#include "common/flashcard.h"
#include "common/startedByHome.h"
bool sdFound() { return true; }
bool flashcardFound() { return false; }
bool dsiFeatures() { return true; }
TWLSettings::TWLSettings() { macroMode = sleepMode = false; soundFreq = EFreq32KHz; }
const unsigned headerBytes = 8;
void seeds(const Add &add) {
	const std::string head = "[NDS-BOOTSTRAP]\r\nDEBUG = 0\r\nHOTKEY = 284\r\nNDS_PATH = sd:/roms/a.nds\r\nSTARTED_BY_HOME = 1\r\n";
	add(head + "STARTED_BEFORE_0 = 2 sd:/roms/b.nds\r\nSTARTED_BEFORE_1 = 1 sd:/roms/a.nds\r\n");
	add(head + "STARTED_BEFORE_0 = 2147483647 sd:/roms/a.nds\r\nSTARTED_BEFORE_1 = -5 x\r\nSTARTED_BEFORE_2 = 3\r\n");
	add("[NDS-BOOTSTRAP]\nHOTKEY = 7FFFFFFF\nSCREEN_SWAP_HOTKEY = FFFFFFFFFFFF\nSOUND_FREQ = 1000000\n");
	std::string many = head;
	for (int i = 0; i < 3000; ++i) many += "STARTED_BEFORE_" + std::to_string(i) + " = 1 sd:/" + std::to_string(i) + "\n";
	add(many);
}
void one(const uint8_t *data, size_t size) {
	Card::put(BOOTSTRAP_INI, data, size);
	CIniFile ini(BOOTSTRAP_INI);
	const auto games = HomeStarted::read(ini);
	for (const auto &g : games) Card::must(!g.path.empty() && g.times > 0, "a game that was started less than once");
	if (games.size() < 100) { HomeStarted::write(ini, games); HomeStarted::write(ini, {}); }
	bs().loadSettings();
	bs().saveSettings();
	bs().startedByHome = {};
}
