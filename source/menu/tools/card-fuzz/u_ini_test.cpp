// The settings files (inifile.cpp): any bytes as an .ini or as the copy a cut-off save leaves, and a card that is full, read-only,
// has a folder there or stops answering. The first two bytes say which of these; the rest is the file.
// sources: tools/host-tests/fatfs-r0.14b/ff.c universal/source/common/stringtool.cpp
// include: tools/host-tests/fatfs-r0.14b tools/host-tests universal/include universal/source
// flags: -Dvasiprintf=vasprintf
#include "fatcard.h"
#include "memory.h"
#include "fat_cut_on.h"
#include "common/inifile.cpp"
#include "fat_cut_off.h"
#undef malloc
#undef free
using namespace std::string_literals;

const unsigned headerBytes = 2;
static const char Settings[] = "/_nds/TWiLightMenu/settings.ini", Copy[] = "/_nds/TWiLightMenu/ini-save.jnl", Other[] = "/_nds/other.ini";
static const std::string Sd = "sd:";
static const char Good[] = "[SRLOADER]\r\nROM_FOLDER = sd:/roms/nds\r\nTHEME = 0\r\nLANGUAGE = -1\r\n\r\n[NDS-BOOTSTRAP]\r\nBOOST_CPU = 1\r\n";
enum Kind { Plain, Repeated, Full, ReadOnly, Folder, FailRead, FailWrite, CopyAny, CopyWhole, CopyWholeReadOnly, CopyWholeFull, CopyWholeFolder,
	CopySpoilt, CopyFolder, CopyLocked, Kinds };

static std::string with(int kind, int n, const std::string &text) { return std::string(1, char(kind)) + char(n) + text; }
static std::string copyOf(const std::string &path, const std::string &text) {
	std::string s = path + text;
	IniCopyHead h; memcpy(h.magic, iniCopyMagic, 4); h.pathBytes = path.size(); h.textBytes = text.size(); h.crc = crcAdd(~0u, s.data(), s.size());
	return std::string((const char *)&h, sizeof h) + s;
}
void seeds(const Add &add) {
	const std::string g = Good;
	std::string lf, cr, wide = "\xFF\xFE";
	for (char c : g) { if (c != '\r') lf += c; if (c != '\n') cr += c; wide += c; wide += '\0'; }
	add(with(Plain, 0, g)); add(with(Plain, 0, "\xEF\xBB\xBF" + lf)); add(with(Plain, 0, cr)); add(with(Plain, 0, wide));
	add(with(Plain, 0, "; a note\r\n[SRLOADER]\r\nTHEME = 99999999999999999999\r\nTHEME=0x7FFFFFFFFFFF\r\n=\r\n[\r\n]\r\n[]\r\n[a]b=1\r\n"));
	add(with(Plain, 0, "[SRL\0OADER]\r\n\0\0\0\r\nTHEME = \0 4\r\n"s));
	for (int n : {0, 200}) {
		add(with(Repeated, n, "[SRLOADER]\r\n")); add(with(Repeated, n, "[a]=")); add(with(Repeated, n, "a")); add(with(Repeated, n, "a\n")); add(with(Repeated, n, "[]=1\n"));
		add(with(Repeated, n, "[SRLOADER]\nROM_FOLDER = /")); add(with(Repeated, n, "[a]=1\n[b]=2\n[c]=3\n[d]=4\nabcdefghi=\n"));
		add(with(Repeated, n, "[a#]=1\n")); add(with(Repeated, n, "[a]\n#=\n")); add(with(Repeated, n, "[" + std::string(4000, 'x') + "]\na#=\n"));
		add(with(Repeated, n, "[" + std::string(4000, 'x') + "]\na=\n"));
		add(with(Repeated, n, std::string("\0", 1)));
	}
	for (int kind = Full; kind < Kinds; ++kind) for (int n : {0, 1, 2, 5, 9, 14, 128, 129, 131, 135, 140}) if (n < 2 || kind == FailRead || kind == FailWrite)
		add(with(kind, n, kind == CopyAny ? copyOf(n ? Sd + Other : Sd + Settings, g) : g));
}

static bool g_unread;
// What a program does with its settings: reads, asks, sets one, saves. Gives whether it was saved.
static bool use(const char *path, int value) {
	CIniFile ini(Sd + path);
	g_unread = ini.Unread();
	ini.GetInt("SRLOADER", "LANGUAGE", 3);
	std::vector<std::string> parts;
	ini.GetStringVector("SRLOADER", "ROM_FOLDER", parts, '/');
	ini.SetInt("SRLOADER", "THEME", value);
	const std::string text = ini.Text();
	const bool saved = ini.SaveIniFileModified(Sd + path);
	Card::must(!(saved && ini.Unread()), "what could not be read was written over");
	if (saved) {
		CIniFile back(Sd + path);
		if (!back.Unread()) {
			Card::must(back.GetInt("SRLOADER", "THEME", -77) == value, "the new value is not in the file");
			Card::must(back.Text() == text, "the file is not what was saved");
		}
	}
	return saved;
}
static void newProgram() { iniCopySeen[0] = iniCopySeen[1] = false; }

void one(const uint8_t *data, size_t size) {
	const int kind = size > 0 ? data[0] % Kinds : 0, n = size > 1 ? data[1] : 0;
	std::string text = size > 2 ? std::string((const char *)data + 2, size - 2) : "";
	FatCard::fresh([] { FatCard::folder("/_nds/TWiLightMenu"); FatCard::file("/_nds/a.sav", "progress"); });
	newProgram();
	const std::string old = kind >= CopyAny ? "[SRLOADER]\r\nTHEME = 1" : text;
	if (kind == Repeated && !text.empty()) {
		Card::Aside mine;
		const size_t whole = (n + 1) * 2200, line = text.size() < 2 ? text.npos : text.rfind('\n', text.size() - 2);     // up to 560 KB: the last line again and again
		std::string all = line == text.npos ? "" : text.substr(0, line + 1);
		const std::string last = text.substr(all.size());
		const size_t mark = last.find('#');                                                              // # is the line's number
		for (int i = 0; all.size() < whole; ++i) if (mark == last.npos) all += last; else all.append(last, 0, mark).append(std::to_string(i)).append(last, mark + 1);
		text.swap(all);
	}
	if (kind == Folder) FatCard::folder(Settings);
	else FatCard::file(Settings, kind == Repeated ? text : old);
	FatCard::file(Other, "[A]\r\nB = 6\r\n");
	switch (kind) {
	case Full: FatCard::full(); break;
	case ReadOnly: FatCard::readOnly(Settings); break;
	case FailRead: FatCard::readsLeft = n & 127; FatCard::comesBack = n & 128; break;
	case FailWrite: FatCard::writesLeft = n & 127; FatCard::comesBack = n & 128; break;
	case CopyAny: FatCard::file(Copy, text); break;
	case CopyWhole: case CopyWholeReadOnly: case CopyWholeFull: case CopyWholeFolder: case CopySpoilt:
		FatCard::file(Copy, copyOf(Sd + (kind == CopyWholeFolder ? "/_nds/TWiLightMenu" : Settings), text)); break;
	case CopyFolder: FatCard::folder(std::string(Copy) + "/inside"); break;
	case CopyLocked: FatCard::file(Copy, std::string(512, 0)); FatCard::readOnly(Copy); break;
	}
	if (kind == CopyWholeReadOnly) FatCard::readOnly(Settings);
	if (kind == CopyWholeFull) FatCard::full();
	if (kind == CopySpoilt) FatCard::spoil(Copy);

	bool saved = false;
	for (int program = 0; program < (kind == Repeated ? 1 : 3); ++program) {   // the title, the menu, and the title again
		saved = use(Settings, 4 + program);
		if (kind != FailRead && kind != FailWrite) {
			Card::must(kind == Folder ? FatCard::isFolder(Settings) : FatCard::read(Settings) != "(none)", "the settings are gone");
			if (kind == ReadOnly) Card::must(FatCard::read(Settings) == old, "a read-only file was changed");
		}
		newProgram();
		if (!(kind == FailRead || kind == FailWrite) || program == 1) { const LBA_t from = FatCard::badFrom, to = FatCard::badTo; FatCard::again(); FatCard::badFrom = from; FatCard::badTo = to; }
	}
	// The card is well by now (or never was at fault): from here on a change has to be kept.
	const bool mayNot = kind == Folder || kind == ReadOnly || kind == CopyWholeReadOnly || g_unread;
	if (!mayNot && kind != Full && kind != CopyWholeFull) Card::must(saved, "the settings can never be saved again on this card");
	if (g_unread) Card::must(kind == Folder || kind == Repeated, "the settings can never be read again on this card");
	if (kind != Full && kind != CopyWholeFull) {
		CIniFile other(Sd + Other);
		other.SetInt("A", "B", 7);
		Card::must(other.SaveIniFileModified(Sd + Other), "no other settings file can be saved on this card any more");
	}
	Card::must(FatCard::read("/_nds/a.sav") == "progress", "another file was changed");
}
