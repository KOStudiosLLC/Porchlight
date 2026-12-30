#pragma once
// Names and paths on the card, judged the way FatFs judges them.
//
// The card is FAT32 and the driver is FatFs (devkitPro's libfat = FatFs + the
// libdvm sector cache). Three of its rules shape every file operation:
//   - Names are compared WITHOUT case. "Mario.nds" and "MARIO.NDS" are one
//     name: a folder cannot hold both, and a move that would put the second
//     next to the first is a clash (owner decision 11: refused, with the reason).
//   - rename() never replaces. f_rename answers FR_EXIST when the new name is
//     taken, so the card itself refuses a clash this code missed - it can
//     never be overwritten by one.
//   - Trailing dots and spaces are dropped from a name before it is looked up
//     or stored. "Game." IS "Game". A new name that ends that way would be
//     silently renamed, so it is refused instead.
//
// Plain C++17, no libnds: tools/host-tests/nav_file_ops_test.py compiles this
// on the Mac. navFileOps.h builds the operations on top.
#include <cstdint>
#include <string>
#include <vector>

namespace NavFileOps {

// The longest name FatFs stores (FF_MAX_LFN), in UTF-16 units.
constexpr int MaxNameUnits = 255;

// The longest full path, in bytes, that the menu can still launch and keep a
// save for. The launch code builds "folder/file" into char ROMpath[256]
// (romsel_dsimenutheme/arm9/source/main.cpp:2440) and the folder alone into
// char path[256] (main.cpp:1484); both are snprintf'd, so a longer path is
// silently cut and the game can no longer be found. Nothing here ever makes a
// path longer than this.
constexpr size_t MaxPathBytes = 255;

// ---------------------------------------------------------------------------
// UTF-8
// ---------------------------------------------------------------------------

// Decode UTF-8 into code points. False on a malformed sequence (FatFs refuses
// those too: tchar2uni() returns 0xFFFFFFFF and the name is invalid).
inline bool decodeUtf8(const std::string &s, std::vector<uint32_t> &out) {
	out.clear();
	size_t i = 0;
	while (i < s.size()) {
		const uint8_t c = (uint8_t)s[i];
		uint32_t cp;
		int extra;
		if (c < 0x80) { cp = c; extra = 0; }
		else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; extra = 1; }
		else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; extra = 2; }
		else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; extra = 3; }
		else return false;
		for (int k = 1; k <= extra; ++k) {
			if (i + k >= s.size()) return false;
			const uint8_t d = (uint8_t)s[i + k];
			if ((d & 0xC0) != 0x80) return false;
			cp = (cp << 6) | (d & 0x3F);
		}
		// Overlong forms, surrogates and out-of-range values are malformed.
		if ((extra == 1 && cp < 0x80) || (extra == 2 && cp < 0x800) || (extra == 3 && cp < 0x10000)) return false;
		if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return false;
		out.push_back(cp);
		i += (size_t)extra + 1;
	}
	return true;
}

inline void appendUtf8(std::string &out, uint32_t cp) {
	if (cp < 0x80) {
		out += (char)cp;
	} else if (cp < 0x800) {
		out += (char)(0xC0 | (cp >> 6));
		out += (char)(0x80 | (cp & 0x3F));
	} else if (cp < 0x10000) {
		out += (char)(0xE0 | (cp >> 12));
		out += (char)(0x80 | ((cp >> 6) & 0x3F));
		out += (char)(0x80 | (cp & 0x3F));
	} else {
		out += (char)(0xF0 | (cp >> 18));
		out += (char)(0x80 | ((cp >> 12) & 0x3F));
		out += (char)(0x80 | ((cp >> 6) & 0x3F));
		out += (char)(0x80 | (cp & 0x3F));
	}
}

// ---------------------------------------------------------------------------
// Case
// ---------------------------------------------------------------------------

// FatFs compares long names through ff_wtoupper(). This folds at least what
// that table folds for Latin, Greek, Cyrillic and full-width Latin - the
// scripts game file names on this card are written in. It may fold a little
// MORE than FatFs, never less for those scripts: a pair folded here that FatFs
// keeps apart only costs an unneeded refusal, and a pair FatFs folds that this
// misses is still refused by the card itself, at the rename (never replaced).
inline uint32_t foldChar(uint32_t c) {
	if (c >= 'a' && c <= 'z') return c - 0x20;
	if (c < 0x80) return c;
	if (c == 0xB5) return 0x39C;                                     // micro sign
	if (c >= 0xE0 && c <= 0xFE && c != 0xF7) return c - 0x20;      // Latin-1
	if (c == 0xFF) return 0x178;
	if (c >= 0x100 && c <= 0x137) return (c & 1) ? c - 1 : c;      // Latin Extended-A pairs
	if (c == 0x131) return 'I';
	if (c >= 0x139 && c <= 0x148) return (c & 1) ? c : c - 1;
	if (c >= 0x14A && c <= 0x177) return (c & 1) ? c - 1 : c;
	if (c >= 0x179 && c <= 0x17E) return (c & 1) ? c : c - 1;
	if (c == 0x17F) return 'S';
	if (c >= 0x3B1 && c <= 0x3CB && c != 0x3C2) return c - 0x20;   // Greek
	if (c == 0x3C2) return 0x3A3;
	if (c == 0x3AC) return 0x386;
	if (c >= 0x3AD && c <= 0x3AF) return c - 0x25;
	if (c == 0x3CC) return 0x38C;
	if (c == 0x3CD || c == 0x3CE) return c - 0x3F;
	if (c >= 0x430 && c <= 0x44F) return c - 0x20;                 // Cyrillic
	if (c >= 0x450 && c <= 0x45F) return c - 0x50;
	if (c >= 0x460 && c <= 0x4BF) return (c & 1) ? c - 1 : c;
	if (c >= 0xFF41 && c <= 0xFF5A) return c - 0x20;               // full-width Latin
	return c;
}

// The form two names are compared in. A name that is not valid UTF-8 is
// compared byte for byte (ASCII folded), which is what FatFs would do with the
// bytes it could read - and such a name cannot be created here anyway.
inline std::string foldName(const std::string &name) {
	// Nearly every name on the card is plain ASCII: fold it without decoding.
	bool ascii = true;
	for (char ch : name)
		if ((unsigned char)ch >= 0x80) {
			ascii = false;
			break;
		}
	if (ascii) {
		std::string up = name;
		for (char &ch : up)
			if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 0x20);
		return up;
	}
	std::vector<uint32_t> cps;
	std::string out;
	if (!decodeUtf8(name, cps)) {
		out = name;
		for (char &ch : out)
			if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 0x20);
		return out;
	}
	out.reserve(name.size());
	for (uint32_t c : cps) appendUtf8(out, foldChar(c));
	return out;
}

// One name on FAT: the same letters, whatever their case.
inline bool sameName(const std::string &a, const std::string &b) { return foldName(a) == foldName(b); }

// ---------------------------------------------------------------------------
// Paths
// ---------------------------------------------------------------------------
// Every path here is absolute and names its device: "sd:/roms/nds/Mario.nds".
// A folder is spelled the way getcwd() spells it - no trailing slash, except
// the device root "sd:/" (navListingInputs.h). The order, Recent and play-count
// files key folders by exactly that string.

// "sd:" for "sd:/roms/x"; empty when the path names no device.
inline std::string deviceOf(const std::string &path) {
	const size_t colon = path.find(':');
	if (colon == std::string::npos || colon == 0) return std::string();
	if (colon + 1 >= path.size() || path[colon + 1] != '/') return std::string();
	for (size_t i = 0; i < colon; ++i)
		if (path[i] == '/') return std::string();
	return path.substr(0, colon + 1);
}

inline bool isRoot(const std::string &path) {
	const std::string dev = deviceOf(path);
	return !dev.empty() && path.size() == dev.size() + 1;
}

// A folder's path in getcwd() form: no trailing slash except on the root.
inline std::string folderForm(std::string path) {
	while (path.size() > 1 && path.back() == '/' && !isRoot(path)) path.pop_back();
	return path;
}

inline std::string join(const std::string &folder, const std::string &name) {
	if (!folder.empty() && folder.back() == '/') return folder + name;
	return folder + "/" + name;
}

// The folder a path is in ("sd:/" for "sd:/x"), and its last component.
inline std::string parentOf(const std::string &path) {
	const std::string p = folderForm(path);
	if (isRoot(p)) return p;
	const size_t slash = p.find_last_of('/');
	if (slash == std::string::npos) return std::string();
	const std::string dev = deviceOf(p);
	if (!dev.empty() && slash == dev.size()) return p.substr(0, slash + 1);
	return p.substr(0, slash);
}

inline std::string nameOf(const std::string &path) {
	const std::string p = folderForm(path);
	if (isRoot(p)) return std::string();
	const size_t slash = p.find_last_of('/');
	return slash == std::string::npos ? p : p.substr(slash + 1);
}

// `inner` is `outer` or somewhere inside it, names compared without case.
inline bool within(const std::string &inner, const std::string &outer) {
	const std::string a = foldName(folderForm(inner)), b = foldName(folderForm(outer));
	if (a == b) return true;
	if (a.size() <= b.size() || a.compare(0, b.size(), b) != 0) return false;
	return b.back() == '/' || a[b.size()] == '/';
}

// ---------------------------------------------------------------------------
// The parts of a file name the save rules use
// ---------------------------------------------------------------------------

// Everything before the last '.', and the last '.' onwards. A name with no
// '.' is all base.
inline std::string baseOf(const std::string &file) {
	const size_t dot = file.rfind('.');
	return (dot == std::string::npos || dot == 0) ? file : file.substr(0, dot);
}
inline std::string extOf(const std::string &file) {
	const size_t dot = file.rfind('.');
	return (dot == std::string::npos || dot == 0) ? std::string() : file.substr(dot);
}

// The menu's own save-name rule, exactly: the file name with EVERY occurrence
// of its extension replaced (stringtool.cpp replaceAll(), called as
// replaceAll(filename, filename.substr(filename.rfind('.')), ".sav") at
// fileBrowse.cpp:1786-1791, main.cpp:605-607 and perGameSettings.cpp). So
// "a.nds.b.nds" saves as "a.sav.b.sav", which a plain base-name rule misses.
inline std::string replaceAllOf(std::string str, const std::string &from, const std::string &to) {
	if (from.empty()) return str;
	size_t pos = 0;
	while ((pos = str.find(from, pos)) != std::string::npos) {
		str.replace(pos, from.length(), to);
		pos += to.length();
	}
	return str;
}
inline std::string menuSaveName(const std::string &file, const std::string &newExt) {
	const std::string ext = extOf(file);
	if (ext.empty()) return std::string();
	return replaceAllOf(file, ext, newExt);
}

// ---------------------------------------------------------------------------
// New names
// ---------------------------------------------------------------------------

enum class NameProblem {
	None,
	Empty,
	TooLong,          // more than MaxNameUnits UTF-16 units
	BadCharacter,     // \ / : * ? " < > | or a control character
	BadEnd,           // ends with '.' or ' ' (FatFs would drop them)
	LeadingSpace,     // legal on FAT, but invisible and confusing: refused
	Reserved,         // CON, PRN, AUX, NUL, COM1-9, LPT1-9: Windows cannot open it
	MenuName,         // "saves", "ramdisks", "_...", ".", "System Volume Information"
	NotText,          // not valid UTF-8
};

inline int utf16Units(const std::vector<uint32_t> &cps) {
	int n = 0;
	for (uint32_t c : cps) n += c >= 0x10000 ? 2 : 1;
	return n;
}

// Names the menu itself gives a meaning to. A folder called "saves" (in any
// case - FatFs finds "Saves" for "saves") is where the games next to it keep
// their saves; "ramdisks" likewise; names starting with '_' or '.' are never
// listed (NavListing::listedInRow / hiddenFromRow).
inline bool menuName(const std::string &name) {
	if (name.empty()) return false;
	if (name[0] == '_' || name[0] == '.') return true;
	return sameName(name, "saves") || sameName(name, "ramdisks") || sameName(name, "System Volume Information");
}

inline bool reservedOnWindows(const std::string &name) {
	std::string stem = foldName(name);
	const size_t dot = stem.find('.');
	if (dot != std::string::npos) stem = stem.substr(0, dot);
	while (!stem.empty() && stem.back() == ' ') stem.pop_back();
	if (stem == "CON" || stem == "PRN" || stem == "AUX" || stem == "NUL") return true;
	if (stem.size() == 4 && (stem.compare(0, 3, "COM") == 0 || stem.compare(0, 3, "LPT") == 0) && stem[3] >= '1' && stem[3] <= '9') return true;
	return false;
}

// Whether `name` may be given to a new file or folder. Existing names are never
// judged by this: a game already on the card keeps whatever name it has.
inline NameProblem checkNewName(const std::string &name) {
	if (name.empty()) return NameProblem::Empty;
	std::vector<uint32_t> cps;
	if (!decodeUtf8(name, cps)) return NameProblem::NotText;
	for (uint32_t c : cps) {
		if (c < 0x20 || c == 0x7F) return NameProblem::BadCharacter;
		if (c == '\\' || c == '/' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|')
			return NameProblem::BadCharacter;
	}
	if (utf16Units(cps) > MaxNameUnits) return NameProblem::TooLong;
	if (cps.back() == '.' || cps.back() == ' ') return NameProblem::BadEnd;
	if (cps.front() == ' ') return NameProblem::LeadingSpace;
	if (menuName(name)) return NameProblem::MenuName;
	if (reservedOnWindows(name)) return NameProblem::Reserved;
	return NameProblem::None;
}

// ---------------------------------------------------------------------------
// Automatic folder names (owner decision 8)
// ---------------------------------------------------------------------------

#ifdef ARM9
// Read at use time: langInit may replace the default string after boot.
extern std::string navFileOpsDefaultFolderName();
#else
constexpr const char *DefaultFolderName = "New folder";
#endif

// What two games have in common, for a folder made by dropping one on the
// other: the words their titles start with, if that makes a real name
// ("Pokemon" from "Pokemon Black Version" and "Pokemon White Version").
// Empty when they share nothing useful. `a` and `b` are the first lines of the
// games' titles. The caller still checks the result with checkNewName().
inline std::string sharedTitleWords(const std::string &a, const std::string &b) {
	auto words = [](const std::string &s) {
		std::vector<std::string> w;
		size_t i = 0;
		while (i < s.size()) {
			while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
			size_t j = i;
			while (j < s.size() && s[j] != ' ' && s[j] != '\t') ++j;
			if (j > i) w.push_back(s.substr(i, j - i));
			i = j;
		}
		return w;
	};
	const std::vector<std::string> wa = words(a), wb = words(b);
	std::string common;
	for (size_t i = 0; i < wa.size() && i < wb.size(); ++i) {
		if (!sameName(wa[i], wb[i])) break;
		if (!common.empty()) common += ' ';
		common += wa[i];
	}
	// Characters a FAT name cannot hold go; punctuation left dangling at the
	// end ("Zelda:" from "Zelda: Spirit Tracks") goes too.
	std::string clean;
	for (char ch : common) {
		const unsigned char u = (unsigned char)ch;
		if (u < 0x20 || u == 0x7F || ch == '\\' || ch == '/' || ch == ':' || ch == '*' || ch == '?' || ch == '"' || ch == '<' ||
		    ch == '>' || ch == '|')
			continue;
		clean += ch;
	}
	while (!clean.empty()) {
		const char last = clean.back();
		if (last == ' ' || last == '.' || last == ',' || last == '-' || last == '!' || last == '&' || last == '+' || last == ';')
			clean.pop_back();
		else
			break;
	}
	size_t letters = 0;
	for (char ch : clean)
		if (!(ch >= '0' && ch <= '9') && ch != ' ' && ch != '-' && ch != '.') ++letters;
	if (letters < 3) return std::string();
	if (clean.size() > 40) {
		clean.resize(40);
		while (!clean.empty() && (((unsigned char)clean.back() & 0xC0) == 0x80)) clean.pop_back();   // no cut character
		if (!clean.empty() && ((unsigned char)clean.back() & 0x80)) clean.pop_back();
		while (!clean.empty() && (clean.back() == ' ' || clean.back() == '.')) clean.pop_back();
	}
	return clean;
}

// A free name for a new folder among `taken` (every name already in the
// folder, files and folders alike): `wanted` if it is usable and free, else
// "wanted 2", "wanted 3", ... The default is "New folder". Never a name the
// menu gives a meaning to, never one that clashes without case.
inline std::string autoFolderName(const std::vector<std::string> &taken, const std::string &wanted = std::string()) {
	std::string stem = wanted;
	if (stem.empty() || checkNewName(stem) != NameProblem::None) {
#ifdef ARM9
		stem = navFileOpsDefaultFolderName();
#else
		stem = DefaultFolderName;
#endif
	}
	auto free = [&taken](const std::string &n) {
		for (const std::string &t : taken)
			if (sameName(t, n)) return false;
		return true;
	};
	if (free(stem)) return stem;
	for (int n = 2; n < 100000; ++n) {
		const std::string candidate = stem + " " + std::to_string(n);
		if (free(candidate)) return candidate;
	}
	return std::string();
}

} // namespace NavFileOps
