// The games' own options as Home keeps them (home-options.bin: homeSettingsStore.cpp), and Home's notes in its last places
// (homeNotes.cpp). The first byte: 1 = the rest are records at the front, 2 = the rest is a game's old .ini, 3 = the rest are records
// in the notes' places, 4 = the rest is the whole file.
// sources: universal/source/common/homeSettingsStore.cpp universal/source/common/inifile.cpp universal/source/common/stringtool.cpp
// include: universal/include universal/source
// flags: -Dvasiprintf=vasprintf
#include "card.h"
#include "common/homeNotes.cpp"
#include "common/homeSettingsStore.h"
#include "common/inifile.h"
static const char Game[] = "sd:/_nds/TWiLightMenu/gamesettings/Game.nds.ini";
static std::string pairOf(const char *key, uint32_t mask, std::vector<int32_t> v, uint32_t generation = 1) {
	uint8_t r[HGS_RECORD_SIZE]; v.resize(HGS_NUM_VALUES);
	Card::must(hgsRecordBuild(r, key, generation, mask, v.data()), "the test's own record is not good");
	return std::string((const char *)r, sizeof r) + std::string(HGS_RECORD_SIZE, '\0');
}
const unsigned headerBytes = 24;
void seeds(const Add &add) {
	add("\1" + pairOf("Game.nds", 3, {1, 2})); add("\1" + pairOf("Other.nds", 3, {1, 1}) + pairOf("Game.nds", 1u << 5, {0, 0, 0, 0, 0, 7}, 9));
	add("\1" + pairOf("Game.nds", 1, {1}, HGS_GEN_MAX));
	add("\2[GAMESETTINGS]\r\nLANGUAGE = 3\r\nSAVE_NUMBER = 2\r\n"); add("\2[GAMESETTINGS]\r\nLANGUAGE = 77\r\nSAVE_NUMBER = 99999999999\r\nBOOST_CPU = 1\r\n");
	add("\3" + pairOf("|folder0|sd?|roms", 1u | 0x1FE0000u, {}) + pairOf("|preferences", 0xE5u | 0x1FE0000u, {}) + pairOf("|gone|sd?|a.nds", 1u | 0x1FE0000u, {1}));
	add("\4"); add("\4short");
}
void one(const uint8_t *data, size_t size) {
	const int kind = size ? data[0] & 7 : 1;
	if (size) { ++data; --size; }
	std::string store(kind == 4 ? 0 : HGS_STORE_BYTES, '\0');
	if (kind == 4) store.assign((const char *)data, size);
	else if (kind == 1) store.replace(0, std::min<size_t>(size, 8192), (const char *)data, std::min<size_t>(size, 8192));
	else if (kind == 3) for (size_t at = 0, slot = HGS_STORE_SLOTS; at < size && at < 16384; at += 1024) store.replace(--slot * 1024, std::min<size_t>(size - at, 1024), (const char *)data + at, std::min<size_t>(size - at, 1024));
	{ Card::Aside own; Card::put(HGS_STORE_FILE, store); if (kind == 2) Card::put(Game, data, size); else remove(Game); }

	homeSettingsAnew();
	CIniFile ini(Game);
	const int was = ini.GetInt("GAMESETTINGS", "BOOST_CPU", -1);
	ini.SetInt("GAMESETTINGS", "SAVE_NUMBER", 3);
	const bool saved = ini.SaveIniFile(Game);
	if (kind == 2 && !ini.Unread()) {
		Card::must(saved, "one odd number, and this game's options can never be saved");
		CIniFile back(Game);
		Card::must(back.GetInt("GAMESETTINGS", "SAVE_NUMBER", -1) == 3 && back.GetInt("GAMESETTINGS", "BOOST_CPU", -1) == was, "options are lost by saving another");
	}

	known = false; highest = 0;
	std::string folder[2]; int a = 0, b = 0, c = 0; std::vector<std::string> gone;
	const uint32_t seen = HomeNotes::overSettings(0, folder, a, b);
	HomeNotes::overLibrary(0, a, b, c, gone);
	if (HomeNotes::waiting()) { HomeNotes::empty(seen, seen); known = false; HomeNotes::waiting(); }
	{ Card::Aside own; Card::must(kind == 4 || Card::slurp(HGS_STORE_FILE).size() == HGS_STORE_BYTES, "the store has another size than before"); }
	notes = {}; for (auto &f : folder) f = std::string();
}
