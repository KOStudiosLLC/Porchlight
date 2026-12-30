// The first program's decision to open the menu itself (start_direct.h, home_close.h): settings.ini as raw text, the mark, and the
// first bytes of the menu's file. Two bytes for how the file is split, then the mark, the menu's header and the settings.
// include: romsel_dsimenutheme/arm9/include
#include "card.h"
#include <memory>
#include "start_direct.h"
const unsigned headerBytes = 64;
void seeds(const Add &add) {
	const char *const names[] = {"THEME", "SHOW_MAIN_MENU", "AUTORUNSLOT1", "LIMITED_MODE", "LANGUAGE_SET", "REGION_SET", "AUTORUNGAME", "PREVIOUS_USED_DEVICE", "LAUNCH_TYPE", "DSIWARE_BOOTER", "SAVE_LOCATION",
		"INTERNET_BROWSER_LAUNCHED", "CONSOLE_MODEL", "SYS_REGION", "LAUNCHER_APP", "SLEEP_MODE", "DSI_SPLASH", "SECONDARY_ACCESS", "PORCHLIGHT_SPLASH"};
	std::string text = "[SRLOADER]\r\n";
	for (const char *n : names) text += std::string(n) + " = " + (strstr(n, "_SET") || !strcmp(n, "SLEEP_MODE") || !strcmp(n, "SYS_REGION") ? "1" : "0") + "\r\n";
	uint8_t mark[2 * START_MARK_BYTES] = {};
	const StartMark m = {START_ARRIVED, 0, 0, 3, 7, 9, {0x8001, 0x8002}};
	startMarkPut(mark, &m); startSeenPut(mark + START_MARK_BYTES, StartSeen{}); startScreensPut(mark + START_MARK_BYTES, StartScreens{});
	std::string head(HOME_CLOSE_HEADER_BYTES, '\0');
	memcpy(&head[0], "TWLMENUPP", 9); memcpy(&head[12], "SRLA", 4); head[0x12] = 3; head[0x1E] = 1;
	for (int at : {0x20, 0x30, 0x1C0, 0x1D0}) { head[at + 1] = 2; head[at + 12] = 1; }
	uint32_t crc = 0xFFFF;
	for (int i = 0; i < 0x15E; ++i) { crc ^= (uint8_t)head[i]; for (int b = 0; b < 8; ++b) crc = crc >> 1 ^ (crc & 1 ? 0xA001u : 0); }
	head[0x15E] = char(crc); head[0x15F] = char(crc >> 8);
	add(std::string((const char *)mark, sizeof mark) + head + text); add(std::string(sizeof mark + head.size(), 0)); add(std::string((const char *)mark, sizeof mark) + head + "THEME");
}
void one(const uint8_t *data, size_t size) {
	uint8_t mark[2 * START_MARK_BYTES] = {};
	size_t n = std::min(size, sizeof mark);
	memcpy(mark, data, n); data += n; size -= n;
	StartSeesMark m = {};
	m.markThere = startMarkRead(mark, &m.mark);
	const int byMark = startByMark(&m);
	startWhyText(byMark);
	n = std::min<size_t>(size, HOME_CLOSE_HEADER_BYTES);
	std::unique_ptr<uint8_t[]> head(new uint8_t[HOME_CLOSE_HEADER_BYTES]());
	memcpy(head.get(), data, n); startMenuCut(head.get(), n, 0x10000); data += n; size -= n;
	std::unique_ptr<char[]> text(new char[size]);
	if (size) memcpy(text.get(), data, size);
	StartSeesFiles f = {};
	f.settings = text.get(); f.settingsBytes = size; f.loaderIni = f.biosCopies = 1; f.cardIn = 1; f.menu = head.get(); f.menuBytes = 0x10000;
	const int why = startByFiles(&f);
	Card::must(why >= 0 && why < START_WHY_COUNT, "an answer that is none");
	const StartIntros i = startIntros(f.settings, f.settingsBytes);
	Card::must(i.porch == 0 || i.porch == 1, "a splash that is none");
	const StartMark after = startMarkAfter(m.mark, why);
	startMarkPut(mark, &after); startSeenPut(mark + START_MARK_BYTES, StartSeen{}); startScreensPut(mark + START_MARK_BYTES, StartScreens{});
	StartMark back; Card::must(startMarkRead(mark, &back) == (after.state >= START_FRESH && after.state <= START_SLOW), "a mark that cannot be read again");
}
