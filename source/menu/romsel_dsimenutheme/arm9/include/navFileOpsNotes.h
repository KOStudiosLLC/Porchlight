#pragma once
// The notes that follow a game or a folder when it moves or goes: its place in
// a hand-made order, its line in Recent, the last-played path, its play count.
//
// Every one of these files is a CIniFile .ini that other code reads and writes
// (the order store, navLibrary, TWLSettings, the stock play-count writers), so
// IniText below reads and writes them EXACTLY as universal/source/common/
// inifile.cpp does - the same line model, the same first-section-wins lookup,
// the same "Item = Value" lines and CRLFs - and the host test proves the bytes
// equal a real CIniFile save of the same change.
//
// Every note is safe to apply again: recovery re-applies a whole operation's
// notes after a power cut without knowing how far they got. They change a file
// only through replaceFile() (navFileOpsIo.h), never by rewriting it in place,
// so a power cut can never leave a file half old and half new.
//
// Plain C++17, no libnds.
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "navDeletedFolder.h"
#include "navFileOpsIo.h"
#include "navGenreKey.h"

namespace NavFileOps {

// ---------------------------------------------------------------------------
// A CIniFile, byte for byte
// ---------------------------------------------------------------------------
class IniText {
public:
	// CIniFile::LoadIniFile(): lines split at CR or LF, trimmed of spaces and
	// tabs, empty lines and lines starting ';' '/' '!' dropped. A UTF-8 BOM is
	// skipped (the DSi's unsigned char makes inifile.cpp's BOM test work there).
	void parse(const std::string &bytes) {
		lines_.clear();
		size_t i = 0;
		if (bytes.size() >= 3 && (uint8_t)bytes[0] == 0xEF && (uint8_t)bytes[1] == 0xBB && (uint8_t)bytes[2] == 0xBF) i = 3;
		std::string line;
		auto flush = [&]() {
			const size_t first = line.find_first_not_of(" \t");
			if (first != std::string::npos) {
				const size_t last = line.find_last_not_of(" \t");
				const std::string t = line.substr(first, last - first + 1);
				if (t[0] != ';' && t[0] != '/' && t[0] != '!') lines_.push_back(t);
			}
			line.clear();
		};
		for (; i < bytes.size(); ++i) {
			const char c = bytes[i];
			if (c == '\n' || c == '\r') flush();
			else line += c;
		}
		flush();
	}

	// writeIniLines(): each line with CRLF, and an empty line before every
	// section header but the first line.
	std::string write() const {
		std::string out;
		for (size_t i = 0; i < lines_.size(); ++i) {
			const std::string &l = lines_[i];
			const size_t notSpace = l.find_first_not_of(' ');
			if (notSpace == std::string::npos) continue;
			const std::string s = l.substr(notSpace);
			if (s[0] == '[' && i > 0 && !lines_[i - 1].empty()) out += "\r\n";
			out += s;
			out += "\r\n";
		}
		return out;
	}

	const std::vector<std::string> &lines() const { return lines_; }

	static bool isHeader(const std::string &line, std::string *name = nullptr) {
		if (line.empty() || line[0] != '[') return false;
		const size_t close = line.find(']');
		if (close == std::string::npos || close == 0) return false;
		if (name) *name = line.substr(1, close - 1);
		return true;
	}
	// The item and value of an "item = value" line, as GetFileString() cuts them.
	static bool itemOf(const std::string &line, std::string &item, std::string *value = nullptr) {
		const size_t eq = line.find('=');
		if (eq == std::string::npos) return false;
		const size_t last = eq ? line.find_last_not_of(" \t", eq - 1) : std::string::npos;
		item = last == std::string::npos ? std::string() : line.substr(0, last + 1);
		if (value) {
			const size_t first = line.find_first_not_of(" \t", eq + 1);
			*value = first == std::string::npos ? std::string() : line.substr(first);
		}
		return true;
	}

	// The first section of that name, as every CIniFile lookup finds it: the
	// header's line index. False when there is none.
	bool find(const std::string &section, size_t &header) const {
		std::string name;
		for (size_t i = 0; i < lines_.size(); ++i)
			if (isHeader(lines_[i], &name) && name == section) {
				header = i;
				return true;
			}
		return false;
	}
	// Where that section's body ends: the next line without '=' that starts
	// with '[' (GetFileString's own stop), or the end.
	size_t bodyEnd(size_t header) const {
		size_t i = header + 1;
		for (; i < lines_.size(); ++i) {
			const std::string &l = lines_[i];
			if (l.find('=') == std::string::npos && !l.empty() && l[0] == '[') break;
		}
		return i;
	}

	bool get(const std::string &section, const std::string &item, std::string &value) const {
		size_t h;
		if (!find(section, h)) return false;
		const size_t end = bodyEnd(h);
		std::string it;
		for (size_t i = h + 1; i < end; ++i)
			if (itemOf(lines_[i], it, &value) && it == item) return true;
		value.clear();
		return false;
	}

	// CIniFile::SetString(): nothing when the value is already that;
	// otherwise SetFileString()'s replace or insert.
	bool set(const std::string &section, const std::string &item, const std::string &value) {
		std::string old;
		if (get(section, item, old) && old == value) return false;
		const std::string line = item + " = " + value;
		size_t h;
		if (!find(section, h)) {
			lines_.push_back("[" + section + "]");
			lines_.push_back(line);
			return true;
		}
		std::string it;
		for (size_t i = h + 1; i < lines_.size(); ++i) {
			const std::string &l = lines_[i];
			if (itemOf(l, it)) {
				if (it == item) {
					lines_[i] = line;
					return true;
				}
			} else if (!l.empty() && l[0] == '[') {
				lines_.insert(lines_.begin() + (long)i, line);
				return true;
			}
		}
		lines_.push_back(line);
		return true;
	}

	// NavFolderOrder::OrderIni::erase(): every line of that item in the first
	// section of that name.
	bool erase(const std::string &section, const std::string &item) {
		size_t h;
		if (!find(section, h)) return false;
		bool erased = false;
		std::string it;
		for (size_t i = h + 1; i < lines_.size();) {
			const std::string &l = lines_[i];
			if (!itemOf(l, it)) {
				if (!l.empty() && l[0] == '[') break;
				++i;
				continue;
			}
			if (it == item) {
				lines_.erase(lines_.begin() + (long)i);
				erased = true;
			} else {
				++i;
			}
		}
		return erased;
	}

	// The items of the first section of that name, in order, first of each.
	std::vector<std::string> items(const std::string &section) const {
		std::vector<std::string> out;
		size_t h;
		if (!find(section, h)) return out;
		const size_t end = bodyEnd(h);
		std::string it;
		for (size_t i = h + 1; i < end; ++i)
			if (itemOf(lines_[i], it) && std::find(out.begin(), out.end(), it) == out.end()) out.push_back(it);
		return out;
	}

	std::vector<std::string> sections() const {
		std::vector<std::string> out;
		std::string name;
		for (const std::string &l : lines_)
			if (isHeader(l, &name) && std::find(out.begin(), out.end(), name) == out.end()) out.push_back(name);
		return out;
	}

	// Drop the first section of that name: its header and its body.
	bool eraseSection(const std::string &section) {
		size_t h;
		if (!find(section, h)) return false;
		lines_.erase(lines_.begin() + (long)h, lines_.begin() + (long)bodyEnd(h));
		return true;
	}

	// Give the first section of that name another name. A section already
	// called `to` goes first: the renamed one takes its place.
	bool renameSection(const std::string &from, const std::string &to) {
		if (from == to) return false;
		size_t h;
		if (!find(from, h)) return false;
		eraseSection(to);
		find(from, h);
		lines_[h] = "[" + to + "]";
		return true;
	}

private:
	std::vector<std::string> lines_;
};

// GetStringVector() / SetStringVector() with ':' (a character no FAT name has).
inline std::vector<std::string> splitNames(const std::string &value) {
	std::vector<std::string> out;
	size_t start = 0;
	while (start <= value.size()) {
		const size_t colon = value.find(':', start);
		const std::string part = value.substr(start, colon == std::string::npos ? std::string::npos : colon - start);
		if (!part.empty()) out.push_back(part);
		if (colon == std::string::npos) break;
		start = colon + 1;
	}
	return out;
}
inline std::string joinNames(const std::vector<std::string> &names) {
	std::string out;
	for (size_t i = 0; i < names.size(); ++i) {
		if (i) out += ':';
		out += names[i];
	}
	return out;
}

// ---------------------------------------------------------------------------
// The notes
// ---------------------------------------------------------------------------
// Folders are named in getcwd() form, which is exactly how these files key
// them (navListingInputs.h). Games are named by their file name within a
// folder, or by their full path.
enum class NoteKind : uint8_t {
	OrderRemove = 1,   // a: folder, b: name - out of the folder's hand-made order
	OrderInsert,       // a: folder, b: name, pos - into it, if the folder has one (end when pos < 0)
	OrderSet,          // a: folder, list - the folder's whole hand-made order
	OrderReplace,      // a: folder, b: name, list - the names take the name's place, if it has one
	OrderRekey,        // a: from folder, b: to folder, pos 1 = the folder's own line too
	OrderDrop,         // a: folder - its line and every line below it
	RecentRename,      // a: from path, b: to path - Recent and the last-played path
	RecentRekey,       // a: from folder, b: to folder - every path below it (and the folder keys)
	RecentDrop,        // a: path - out of Recent
	PlayedMove,        // a: from folder, b: to folder, list[0]: name - play history follows the game
	PlayedRekey,       // a: from folder, b: to folder, pos 1 = the folder's own line too
	PlayedMerge,       // a: from folder, b: to folder - a folder's play history into its parent's
	PlayedDrop,        // a: folder - its play history and every folder's below it
	OrderRename,       // a: folder, b: old name, list[0]: new name - same place, new name
	PlayedRename,      // a: folder, b: old name, list[0]: new name - its play history too
	DeletedAdd,        // a: where a game lay, pos: the number behind its name in Deleted (0: none), list[0]: its size
	DeletedDrop,       // a: a path in Deleted - its game is no longer there
};

struct Note {
	NoteKind kind = NoteKind::OrderRemove;
	std::string a, b;
	std::vector<std::string> list;
	int32_t pos = -1;
};

inline void writeNote(ByteWriter &w, const Note &n) {
	w.u8((uint8_t)n.kind);
	w.str(n.a);
	w.str(n.b);
	w.strs(n.list);
	w.u32((uint32_t)n.pos);
}
inline Note readNote(ByteReader &r) {
	Note n;
	n.kind = (NoteKind)r.u8();
	n.a = r.str();
	n.b = r.str();
	n.list = r.strs();
	n.pos = (int32_t)r.u32();
	return n;
}

// Whoever keeps these files. apply() gets all of one operation's notes; Ok
// means every change is on the card. It must be safe to call again with the
// same notes, any number of times, from any state a power cut left.
class Notes {
public:
	virtual ~Notes() {}
	virtual Err apply(const std::vector<Note> &notes) = 0;
	// Put right any of its files a power cut left mid-replace, WITHOUT making
	// any new file. Recovery calls this before anything else: a removal cut
	// off inside its flush leaves an entry whose clusters are already free,
	// and the first new file made anywhere could take them (SAFETY.md).
	virtual Err settle() { return Err::Ok; }
	// A power cut left one file under two names (State::CrossLinked): remember its data, removing either name would destroy both.
	virtual Err twoNames(const std::string & /*path*/, uint32_t /*id*/) { return Err::Ok; }
};

// Where the files are, on the card the menu runs from. An empty path is left
// alone.
//
// settings.ini is empty here ON PURPOSE: the title app reads it (and may save
// it) at power-on, before the menu - and so before recover() - runs. Were a
// replace of settings.ini cut between its renames, the title app would load
// defaults with the real file sitting in settings.ini.bak, and could save them
// over it; the menu applies the same notes to its own copy of the settings
// instead (followSetting() below) and lets TWLSettings::saveSettings() write
// them as it always has (PLAN.md). A separate before/after record now survives
// a cut between journal Done and that deferred save. The title app never reads
// this record, and boot settles it before any menu writer. The host also tests
// the direct settings rewrite by supplying settings explicitly.
struct NoteFiles {
	std::string order;            // extras/gameorder.ini       [ORDER] folder = a:b:c
	std::string library;          // nav-library.ini            [RECENT] 0..19 = path, [BROWSE] FOLDER_SD/FOLDER_FAT = folder
	std::string settingsSource;   // read only: title app owns settings.ini
	std::string settingsFollow;   // durable before/after values until settings save
	std::string settings;         // settings.ini               [SRLOADER] ROM_PATH, *_ROM_FOLDER - see above
	std::string recentlyPlayed;   // extras/recentlyplayed.ini  [RECENT] folder = a:b:c (newest first)
	std::string timesPlayed;      // extras/timesplayed.ini     [folder] name = count
	std::string icons;            // the folder icons/: <name>.png or .bin, a game's or a folder's own picture
	static NoteFiles on(const std::string &device) {
		NoteFiles f;
		const std::string base = device + "/_nds/TWiLightMenu/";
		f.order = base + "extras/gameorder.ini";
		f.library = base + "nav-library.ini";
		f.settingsSource = base + "settings.ini";
		f.settingsFollow = base + "nav-settings-follow.ini";
		f.recentlyPlayed = base + "extras/recentlyplayed.ini";
		f.timesPlayed = base + "extras/timesplayed.ini";
		f.icons = base + "icons";
		return f;
	}
};

// Path rewriting. Paths in these files are compared the way FAT compares
// names (without case); a folder may be spelled with a trailing slash.
inline bool samePath(const std::string &a, const std::string &b) { return foldName(folderForm(a)) == foldName(folderForm(b)); }
// `path` is `from` or below it: its new spelling under `to`. `self` allows `path == from`.
// The path's components after its device ("sd:/a/b" -> a, b).
inline std::vector<std::string> componentsOf(const std::string &path) {
	std::vector<std::string> out;
	const std::string dev = deviceOf(path);
	size_t i = dev.size();
	while (i < path.size()) {
		while (i < path.size() && path[i] == '/') ++i;
		size_t j = i;
		while (j < path.size() && path[j] != '/') ++j;
		if (j > i) out.push_back(path.substr(i, j - i));
		i = j;
	}
	return out;
}
inline bool rekeyed(const std::string &path, const std::string &from, const std::string &to, bool self, std::string &out) {
	const std::string p = folderForm(path), f = folderForm(from);
	const bool trailing = path.size() > p.size() && !isRoot(p);
	if (samePath(p, f)) {
		if (!self) return false;
		out = folderForm(to) + (trailing ? "/" : "");
		return true;
	}
	if (!within(p, f)) return false;
	// Cut by components, not bytes: folding can change a name's length in
	// bytes (U+0131 folds to 'I'), so a byte offset taken from `from` could
	// land inside a component of `path`.
	const std::vector<std::string> pc = componentsOf(p), fc = componentsOf(f);
	std::string rest;
	for (size_t i = fc.size(); i < pc.size(); ++i) {
		if (!rest.empty()) rest += '/';
		rest += pc[i];
	}
	out = join(folderForm(to), rest) + (trailing ? "/" : "");
	return true;
}

// The pure transformations, one per file. Each returns whether it changed the text.
namespace Edit {

constexpr const char *OrderSection = "ORDER", *AsideSection = "ASIDE";   // ASIDE: whose order is kept and not in force (navFolderOrderStore.h)
constexpr const char *RecentSection = "RECENT";
constexpr int RecentLimit = 20;   // NavRecent::Limit

inline bool order(IniText &ini, const Note &n) {
	bool changed = false;
	switch (n.kind) {
	case NoteKind::OrderRemove: {
		std::string v;
		if (!ini.get(OrderSection, n.a, v)) return false;
		std::vector<std::string> names = splitNames(v);
		const size_t before = names.size();
		names.erase(std::remove(names.begin(), names.end(), n.b), names.end());
		if (names.size() == before) return false;
		if (names.empty()) { ini.erase(AsideSection, n.a); return ini.erase(OrderSection, n.a); }   // no order, nothing that lies aside
		return ini.set(OrderSection, n.a, joinNames(names));
	}
	case NoteKind::OrderInsert: {
		std::string v;
		if (!ini.get(OrderSection, n.a, v)) return false;
		std::vector<std::string> names = splitNames(v);
		names.erase(std::remove(names.begin(), names.end(), n.b), names.end());
		const size_t at = (n.pos < 0 || (size_t)n.pos > names.size()) ? names.size() : (size_t)n.pos;
		names.insert(names.begin() + (long)at, n.b);
		return ini.set(OrderSection, n.a, joinNames(names));
	}
	case NoteKind::OrderSet: {
		std::vector<std::string> names;
		for (const std::string &s : n.list)
			if (!s.empty() && s != ".." && std::find(names.begin(), names.end(), s) == names.end()) names.push_back(s);
		const bool aside = ini.erase(AsideSection, n.a);   // laid anew: it is the one in force
		if (names.empty()) return ini.erase(OrderSection, n.a) || aside;
		return ini.set(OrderSection, n.a, joinNames(names)) || aside;
	}
	case NoteKind::OrderReplace: {
		std::string v;
		if (!ini.get(OrderSection, n.a, v)) return false;
		// The list takes the name's place; a listed name that stood elsewhere in
		// the order moves there with it. Once applied the name is gone, so a
		// second application finds nothing to replace (or, when the list holds
		// the name itself, lays the same list in the same place again).
		const std::vector<std::string> names = splitNames(v);
		if (std::find(names.begin(), names.end(), n.b) == names.end()) return false;
		auto listed = [&n](const std::string &s) { return std::find(n.list.begin(), n.list.end(), s) != n.list.end(); };
		std::vector<std::string> out;
		bool placed = false;
		for (const std::string &s : names) {
			if (s == n.b) {
				if (!placed)
					for (const std::string &r : n.list)
						if (!r.empty() && std::find(out.begin(), out.end(), r) == out.end()) out.push_back(r);
				placed = true;
				continue;
			}
			if (listed(s)) continue;
			if (std::find(out.begin(), out.end(), s) == out.end()) out.push_back(s);
		}
		if (out.empty()) { ini.erase(AsideSection, n.a); return ini.erase(OrderSection, n.a); }
		return ini.set(OrderSection, n.a, joinNames(out));
	}
	case NoteKind::OrderRekey: {
		for (const std::string &key : ini.items(OrderSection)) {
			std::string to;
			if (!rekeyed(key, n.a, n.b, n.pos == 1, to)) continue;
			if (key == to) continue;
			std::string v;
			ini.get(OrderSection, key, v);
			ini.erase(OrderSection, key);
			ini.erase(OrderSection, to);
			ini.set(OrderSection, to, v);
			ini.erase(AsideSection, to);
			if (ini.get(AsideSection, key, v)) { ini.erase(AsideSection, key); ini.set(AsideSection, to, v); }
			changed = true;
		}
		return changed;
	}
	case NoteKind::OrderRename: {
		if (n.list.empty()) return false;
		std::string v;
		if (!ini.get(OrderSection, n.a, v)) return false;
		std::vector<std::string> names = splitNames(v);
		bool hit = false;
		for (std::string &s : names)
			if (s == n.b) {
				s = n.list[0];
				hit = true;
			}
		if (!hit) return false;
		std::vector<std::string> out;
		for (const std::string &s : names)
			if (std::find(out.begin(), out.end(), s) == out.end()) out.push_back(s);
		return ini.set(OrderSection, n.a, joinNames(out));
	}
	case NoteKind::OrderDrop: {
		for (const std::string &key : ini.items(OrderSection)) {
			std::string ignored;
			if (samePath(key, n.a) || rekeyed(key, n.a, n.a, false, ignored)) { changed |= ini.erase(OrderSection, key); ini.erase(AsideSection, key); }
		}
		return changed;
	}
	default:
		return false;
	}
}

// Only a game or its parent moved. Keep the encoded suffix so nested
// folders, copies and non-ASCII names round-trip byte for byte. A second
// pass after recovery finds no old key and leaves the new choice alone.
inline bool moveGenres(IniText &ini, const Note &n, bool folder) {
    const std::string from = navGenreKey(folder ? folderForm(n.a) + "/" : n.a);
    const std::string to = navGenreKey(folder ? folderForm(n.b) + "/" : n.b);
    if (from == to || from.empty()) return false;
    bool changed = false;
    for (const std::string &key : ini.items("GENRE")) {
        if (folder ? key.size() <= from.size() || key.compare(0, from.size(), from) : key != from) continue;
        std::string value;
        if (!ini.get("GENRE", key, value)) continue;
        ini.set("GENRE", to + key.substr(from.size()), value);
        changed |= ini.erase("GENRE", key);
    }
    return changed;
}

// nav-library.ini: [RECENT] "0".."19", written in full the way navLibrary does
// (every slot, empty ones as ""), and [BROWSE] FOLDER_SD / FOLDER_FAT.
inline bool library(IniText &ini, const Note &n) {
	std::vector<std::string> paths;
	for (int i = 0; i < RecentLimit; ++i) {
		std::string v;
		ini.get(RecentSection, std::to_string(i), v);
		paths.push_back(v);
	}
	bool changed = false;
	std::vector<std::string> next = paths;
	switch (n.kind) {
	case NoteKind::RecentRename:
		changed |= moveGenres(ini, n, false);
		for (std::string &p : next)
			if (!p.empty() && samePath(p, n.a)) p = n.b;
		break;
	case NoteKind::RecentRekey:
		changed |= moveGenres(ini, n, true);
		for (std::string &p : next) {
			std::string to;
			if (!p.empty() && rekeyed(p, n.a, n.b, false, to)) p = to;
		}
		for (const char *key : {"FOLDER_SD", "FOLDER_FAT"}) {
			std::string v, to;
			if (ini.get("BROWSE", key, v) && rekeyed(v, n.a, n.b, true, to)) changed |= ini.set("BROWSE", key, to);
		}
		break;
	case NoteKind::RecentDrop: {
		std::vector<std::string> kept;
		for (const std::string &p : paths)
			if (!p.empty() && !samePath(p, n.a)) kept.push_back(p);
		if (kept.size() == (size_t)std::count_if(paths.begin(), paths.end(), [](const std::string &p) { return !p.empty(); })) break;
		for (int i = 0; i < RecentLimit; ++i) next[i] = i < (int)kept.size() ? kept[i] : std::string();
		break;
	}
	default:
		return false;
	}
	if (next != paths)
		for (int i = 0; i < RecentLimit; ++i) changed |= ini.set(RecentSection, std::to_string(i), next[i]);
	return changed;
}

} // namespace Edit

// One remembered path or folder, following a note: the last game played
// (TWLSettings romPath[]) or a folder the menu opens in (romfolder[],
// defaultRomfolder[]). The menu runs this over its own copy of the settings
// (see NoteFiles); Edit::settings() runs it over settings.ini's text.
inline bool followSetting(std::string &value, const Note &n, bool folder) {
	if (value.empty() || value == "null") return false;
	std::string to;
	if (n.kind == NoteKind::RecentRename && !folder && samePath(value, n.a)) {
		value = n.b;
		return true;
	}
	if (n.kind == NoteKind::RecentRekey && rekeyed(value, n.a, n.b, folder, to) && to != value) {
		value = to;
		return true;
	}
	return false;
}

namespace Edit {

// settings.ini [SRLOADER]: the last game played on each card, and the folders
// the menu opens in.
inline bool settings(IniText &ini, const Note &n) {
	bool changed = false;
	static const char *const paths[] = {"ROM_PATH", "SECONDARY_ROM_PATH"};
	static const char *const folders[] = {"ROM_FOLDER", "SECONDARY_ROM_FOLDER", "INITIAL_ROM_FOLDER", "INITIAL_SECONDARY_ROM_FOLDER"};
	for (const char *key : paths) {
		std::string v;
		if (ini.get("SRLOADER", key, v) && followSetting(v, n, false)) changed |= ini.set("SRLOADER", key, v);
	}
	for (const char *key : folders) {
		std::string v;
		if (ini.get("SRLOADER", key, v) && followSetting(v, n, true)) changed |= ini.set("SRLOADER", key, v);
	}
	return changed;
}

inline bool recentlyPlayed(IniText &ini, const Note &n) {
	bool changed = false;
	switch (n.kind) {
	case NoteKind::PlayedMove: {
		if (n.list.empty()) return false;
		const std::string &name = n.list[0];
		std::string v;
		if (!ini.get(RecentSection, n.a, v)) return false;
		std::vector<std::string> from = splitNames(v);
		if (std::find(from.begin(), from.end(), name) == from.end()) return false;
		from.erase(std::remove(from.begin(), from.end(), name), from.end());
		if (from.empty()) changed |= ini.erase(RecentSection, n.a);
		else changed |= ini.set(RecentSection, n.a, joinNames(from));
		std::string w;
		ini.get(RecentSection, n.b, w);
		std::vector<std::string> to = splitNames(w);
		if (std::find(to.begin(), to.end(), name) == to.end()) to.push_back(name);
		changed |= ini.set(RecentSection, n.b, joinNames(to));
		return changed;
	}
	case NoteKind::PlayedRekey:
	case NoteKind::PlayedDrop: {
		for (const std::string &key : ini.items(RecentSection)) {
			std::string to;
			const bool self = n.kind == NoteKind::PlayedDrop || n.pos == 1;
			if (!rekeyed(key, n.a, n.kind == NoteKind::PlayedDrop ? n.a : n.b, self, to)) continue;
			if (n.kind == NoteKind::PlayedRekey && key == to) continue;
			std::string v;
			ini.get(RecentSection, key, v);
			changed |= ini.erase(RecentSection, key);
			if (n.kind == NoteKind::PlayedRekey) {
				ini.erase(RecentSection, to);
				changed |= ini.set(RecentSection, to, v);
			}
		}
		return changed;
	}
	case NoteKind::PlayedMerge: {
		std::string v;
		if (!ini.get(RecentSection, n.a, v)) return false;
		std::string w;
		ini.get(RecentSection, n.b, w);
		std::vector<std::string> to = splitNames(w);
		for (const std::string &s : splitNames(v))
			if (std::find(to.begin(), to.end(), s) == to.end()) to.push_back(s);
		ini.erase(RecentSection, n.a);
		if (to.empty()) ini.erase(RecentSection, n.b);
		else ini.set(RecentSection, n.b, joinNames(to));
		return true;
	}
	case NoteKind::PlayedRename: {
		if (n.list.empty()) return false;
		std::string v;
		if (!ini.get(RecentSection, n.a, v)) return false;
		std::vector<std::string> names = splitNames(v);
		bool hit = false;
		for (std::string &s : names)
			if (s == n.b) {
				s = n.list[0];
				hit = true;
			}
		if (!hit) return false;
		std::vector<std::string> out;
		for (const std::string &s : names)
			if (std::find(out.begin(), out.end(), s) == out.end()) out.push_back(s);
		return ini.set(RecentSection, n.a, joinNames(out));
	}
	default:
		return false;
	}
}

inline bool timesPlayed(IniText &ini, const Note &n) {
	bool changed = false;
	switch (n.kind) {
	case NoteKind::PlayedMove: {
		if (n.list.empty()) return false;
		const std::string &name = n.list[0];
		std::string count;
		if (ini.get(n.a, name, count)) {
			changed |= ini.erase(n.a, name);
			changed |= ini.set(n.b, name, count);
		}
		return changed;
	}
	case NoteKind::PlayedRekey:
	case NoteKind::PlayedDrop: {
		for (const std::string &section : ini.sections()) {
			std::string to;
			const bool self = n.kind == NoteKind::PlayedDrop || n.pos == 1;
			if (!rekeyed(section, n.a, n.kind == NoteKind::PlayedDrop ? n.a : n.b, self, to)) continue;
			if (n.kind == NoteKind::PlayedDrop) changed |= ini.eraseSection(section);
			else if (section != to) changed |= ini.renameSection(section, to);
		}
		return changed;
	}
	case NoteKind::PlayedRename: {
		if (n.list.empty()) return false;
		std::string count;
		if (!ini.get(n.a, n.b, count)) return false;
		changed |= ini.erase(n.a, n.b);
		changed |= ini.set(n.a, n.list[0], count);
		return changed;
	}
	case NoteKind::PlayedMerge: {
		size_t h;
		if (!ini.find(n.a, h)) return false;
		for (const std::string &item : ini.items(n.a)) {
			std::string count;
			ini.get(n.a, item, count);
			ini.set(n.b, item, count);
		}
		ini.eraseSection(n.a);
		return true;
	}
	default:
		return false;
	}
}

} // namespace Edit

// ---------------------------------------------------------------------------
// Deleted games: where they came from
// ---------------------------------------------------------------------------
// A deleted game lies in "<card>/Deleted/" under its own name ("Zelda (2).nds" when that is taken). Where it came from stands in
// one file on the same card, one 512-byte sector for each game, made once at its full size and only written in place: a card gets
// full, and then games are deleted; a note that needed a free cluster would be lost just there. Nothing else is written: the game's
// line in its folder's order and in Recent stays, as a hidden game's does (nobody shows a line whose file is not there), so it is
// back in its place without anyone having to put it there, and its save never moves.
//
// A changed line goes into a free slot and the newest of a name counts, so a cut write spoils only a slot nobody reads.
constexpr uint32_t DeletedSlotBytes = 512, DeletedSlots = 64;
constexpr size_t DeletedMost = 60;   // games that stay: the free slots are for lines that change, and for the 61st while its deletion can be undone
inline std::string deletedFolder(const std::string &device) { return device + "/" + DeletedFolder; }
inline std::string deletedListPath(const std::string &device) { return device + "/_nds/TWiLightMenu/nav-deleted.jnl"; }

struct DeletedGame {
	uint32_t seq = 0;     // the newest line of a name counts
	uint32_t age = 0;     // the smallest was deleted first (the consoles' clocks are often wrong)
	uint16_t copy = 0;    // the number behind its name in Deleted, 0: none
	uint64_t size = 0;
	std::string home;     // where it came from, the full path
	uint32_t slot = 0;
	// Not a game, but a warning: the data that begins at cluster `size` has two names on this card. It may lie anywhere.
	static constexpr uint16_t Pair = 0xFFFF;
	bool pair() const { return copy == Pair; }
	static std::string nameWith(const std::string &file, int copy) { return copy ? baseOf(file) + " (" + std::to_string(copy) + ")" + extOf(file) : file; }
	std::string name() const { return pair() ? "two names:" + std::to_string(size) : nameWith(nameOf(home), copy); }
	std::string path() const { return join(deletedFolder(deviceOf(home)), name()); }
	std::string bytes() const {
		ByteWriter w;
		w.u32(seq);
		w.u32(age);
		w.u16(copy);
		w.u64(size);
		w.str(home);
		w.out.resize(DeletedSlotBytes - 4, '\0');
		ByteWriter c;
		c.u32(crc32(w.out));
		return c.out + w.out;
	}
	bool parse(const std::string &sector) {
		ByteReader r(sector);
		const uint32_t crc = r.u32();
		seq = r.u32();
		if (!seq || crc != crc32(sector.substr(4))) return false;
		age = r.u32();
		copy = r.u16();
		size = r.u64();
		home = r.str();
		return r.ok && !home.empty();
	}
};

class DeletedList {
public:
	DeletedList(Io &io, const std::string &device) : io_(io), device_(device), path_(deletedListPath(device)) {}

	// Both after read(). A list counts once a line stands in it, written after the file is on the card: its first is no game but says so.
	Err ensure() {
		const Err e = ensureSized(io_, path_, DeletedSlots * DeletedSlotBytes);
		if (e != Err::Ok || !all_.empty()) return e;
		DeletedGame made;
		made.seq = 1;
		made.copy = DeletedGame::Pair;
		made.home = path_;
		const Err w = io_.overwrite(path_, 0, made.bytes());
		if (w == Err::Ok) all_.push_back(made);
		return w;
	}
	// At a start that finds the journal open, before anything new is made: as Journal::settle().
	Err settle() {
		Info info;
		if (!io_.info(path_, info)) return Err::Failed;
		return info.exists && !notAList(info) && all_.empty() ? io_.remove(path_) : Err::Ok;
	}
	// False when the card could not be read; no file is an empty list.
	bool read() {
		all_.clear();
		Info info;
		std::string bytes;
		if (!io_.info(path_, info) || notAList(info, DeletedSlots * DeletedSlotBytes)) return false;
		if (info.exists && !io_.read(path_, bytes)) {
			// Its first line is there from the start (ensure()): without it this is a list that was cut off while it was made.
			DeletedGame made;
			return bytes.size() >= DeletedSlotBytes && !made.parse(bytes.substr(0, DeletedSlotBytes));
		}
		for (uint32_t i = 0; i < DeletedSlots && bytes.size() >= (i + 1) * DeletedSlotBytes; ++i) {
			DeletedGame g;
			g.slot = i;
			if (g.parse(bytes.substr(i * DeletedSlotBytes, DeletedSlotBytes))) all_.push_back(g);
		}
		return true;
	}
	// One line for each name, the oldest first.
	std::vector<DeletedGame> games() const {
		std::vector<DeletedGame> out;
		for (const DeletedGame &g : all_)
			if (counts(g) && !g.pair()) out.push_back(g);
		std::sort(out.begin(), out.end(), [](const DeletedGame &a, const DeletedGame &b) { return a.age < b.age; });
		return out;
	}
	bool hasTwoNames(uint32_t id) const {
		for (const DeletedGame &g : all_)
			if (id && g.pair() && g.size == id) return true;
		return false;
	}
	bool find(const std::string &name, DeletedGame &out) const {
		for (const DeletedGame &g : all_)
			if (counts(g) && sameName(g.name(), name)) {
				out = g;
				return true;
			}
		return false;
	}
	// `fresh`: just deleted, the youngest from now on. Nothing is written when the line is there already.
	Err put(DeletedGame g, bool fresh) {
		DeletedGame there;
		if (find(g.name(), there) && there.home == g.home && there.size == g.size) return Err::Ok;
		if (g.home.size() > MaxPathBytes) return Err::Failed;
		int slot = -1;
		for (int gone = 0; gone < 2 && slot < 0; ++gone)   // a free slot, else one whose game a computer took out of Deleted
			for (uint32_t i = 0; i < DeletedSlots && slot < 0; ++i) {
				bool free = true;
				for (const DeletedGame &x : all_) {
					if (x.slot != i || !counts(x)) continue;
					Info info;
					free = gone && !x.pair() && io_.info(x.path(), info) && !info.exists;
				}
				if (free) slot = (int)i;
			}
		if (slot < 0) return Err::Full;
		Err e = ensure();
		if (e != Err::Ok) return e;
		if (all_.back().slot == (uint32_t)slot) ++slot;   // the list was made just now
		uint32_t seq = 0, age = 0;
		for (const DeletedGame &x : all_) {
			seq = std::max(seq, x.seq);
			age = std::max(age, x.age);
		}
		g.seq = seq + 1;
		if (fresh) g.age = age + 1;
		g.slot = (uint32_t)slot;
		e = io_.overwrite(path_, g.slot * DeletedSlotBytes, g.bytes());
		if (e != Err::Ok) return e;
		all_.erase(std::remove_if(all_.begin(), all_.end(), [&g](const DeletedGame &x) { return x.slot == g.slot; }), all_.end());
		all_.push_back(g);
		return Err::Ok;
	}
	// Every line of that name, the one that counts last: a cut in between never brings an older one back.
	Err drop(const std::string &name) {
		std::sort(all_.begin(), all_.end(), [](const DeletedGame &a, const DeletedGame &b) { return a.seq < b.seq; });
		for (size_t i = 0; i < all_.size();) {
			if (!sameName(all_[i].name(), name)) {
				++i;
				continue;
			}
			const Err e = io_.overwrite(path_, all_[i].slot * DeletedSlotBytes, std::string(DeletedSlotBytes, '\0'));
			if (e != Err::Ok) return e;
			all_.erase(all_.begin() + (long)i);
		}
		return Err::Ok;
	}

private:
	bool counts(const DeletedGame &g) const {
		for (const DeletedGame &x : all_)
			if (x.seq > g.seq && sameName(x.name(), g.name())) return false;
		return true;
	}
	Io &io_;
	std::string device_, path_;
	std::vector<DeletedGame> all_;
};

// The notes kept in the files themselves, each file changed once per
// operation through replaceFile(). The menu's in-memory copies (the order
// store, navLibrary, TWLSettings) are reloaded afterwards (PLAN.md).
class FileNotes : public Notes {
public:
	FileNotes(Io &io, const NoteFiles &files) : io_(io), files_(files) {}

	Err settle() override {
		for (const std::string *path : {&files_.order, &files_.library, &files_.settings, &files_.settingsFollow, &files_.recentlyPlayed, &files_.timesPlayed}) {
			if (path->empty()) continue;
			const Err e = settleReplace(io_, *path);
			if (e == Err::Failed && strange(*path)) continue;
			if (e != Err::Ok) return e;
		}
		return Err::Ok;
	}
	// A folder, or a file that is no list, has the name of this file or of its copies: nobody reads it, so it is left as it is and its
	// notes are lost. Were it a failure, every start and every change on this card would wait for it for good.
	bool strange(const std::string &path) {
		Info info;
		for (const std::string &p : {path, tmpOf(path), bakOf(path)})
			if (io_.info(p, info) && (p == path ? notAList(info) : info.dir)) return true;
		return false;
	}

	Err apply(const std::vector<Note> &notes) override {
		// Every file settled before the first one is written (see settle()).
		Err e = settle();
		if (e != Err::Ok) return e;
		// Before all others: on a full card those end here, and this one still has its place.
		e = deleted(notes);
		if (e != Err::Ok) return e;
		// Record settings before Done even when the title app owns their file.
		// Values, not a replay log: old path names may be reused by later moves.
		if (files_.settings.empty()) {
			e = rememberSettings(notes);
			if (e != Err::Ok) return e;
		}
		e = file(files_.order, notes, [](IniText &ini, const Note &n) { return Edit::order(ini, n); });
		if (e != Err::Ok) return e;
		e = file(files_.library, notes, [](IniText &ini, const Note &n) { return Edit::library(ini, n); });
		if (e != Err::Ok) return e;
		e = file(files_.settings, notes, [](IniText &ini, const Note &n) { return Edit::settings(ini, n); });
		if (e != Err::Ok) return e;
		e = file(files_.recentlyPlayed, notes, [](IniText &ini, const Note &n) { return Edit::recentlyPlayed(ini, n); });
		if (e != Err::Ok) return e;
		return file(files_.timesPlayed, notes, [](IniText &ini, const Note &n) { return Edit::timesPlayed(ini, n); });
	}

	// The lines about deleted games, on the card they are on. A folder that moves takes the homes in it along; one that is emptied
	// into its parent leaves them there, where its saves went.
	Err deleted(const std::vector<Note> &notes) {
		for (const Note &n : notes) {
			if (n.kind != NoteKind::DeletedAdd && n.kind != NoteKind::DeletedDrop && n.kind != NoteKind::RecentRekey) continue;
			DeletedList list(io_, deviceOf(n.a));
			if (!list.read()) return Err::Failed;
			Err e = Err::Ok;
			if (n.kind == NoteKind::DeletedAdd) {
				DeletedGame g;
				g.home = n.a;
				g.copy = (uint16_t)(n.pos < 0 ? 0 : n.pos);
				g.size = n.list.empty() ? 0 : std::strtoull(n.list[0].c_str(), nullptr, 10);
				e = list.put(g, true);
			} else if (n.kind == NoteKind::DeletedDrop) {
				e = list.drop(nameOf(n.a));
			} else {
				for (DeletedGame g : list.games()) {
					if (e != Err::Ok || !rekeyed(g.home, n.a, n.b, false, g.home)) continue;
					e = list.put(g, false);
				}
			}
			if (e != Err::Ok) return e;
		}
		return Err::Ok;
	}
	Err twoNames(const std::string &path, uint32_t id) override {
		DeletedList list(io_, deviceOf(path));
		if (!list.read()) return Err::Failed;
		DeletedGame g;
		g.home = path;
		g.copy = DeletedGame::Pair;
		g.size = id;
		return list.put(g, false);
	}

// Read only after settle; the caller treats failure as unfinished recovery.
	Err readSettingsFollow(IniText &out) {
		return readIni(files_.settingsFollow,out);
	}
	Err settingsSaved() {
		if (files_.settingsFollow.empty()) return Err::Ok;
		const Err e=settle();
		if(e!=Err::Ok)return e;
		Info info;
		if(!io_.info(files_.settingsFollow,info))return Err::Failed;
		return info.exists && !strange(files_.settingsFollow)?replaceFile(io_,files_.settingsFollow,""):Err::Ok;
	}
	static const std::vector<std::string> &settingKeys() {
		static const std::vector<std::string> keys={"ROM_PATH","SECONDARY_ROM_PATH",
			"ROM_FOLDER","SECONDARY_ROM_FOLDER","INITIAL_ROM_FOLDER","INITIAL_SECONDARY_ROM_FOLDER"};
		return keys;
	}
	static bool followSavedSetting(const IniText &saved,const std::string &key,std::string &value) {
		std::string before,after;
		if(!saved.get("BEFORE",key,before) || !saved.get("AFTER",key,after) || value!=before || value==after)return false;
		value=after;return true;
	}
private:
	Err readIni(const std::string &path,IniText &ini) {
		if(path.empty())return Err::Ok;
		Info info;std::string text;
		if(!io_.info(path,info))return Err::Failed;
		if(notAList(info))return Err::Ok;
		if(info.exists && !io_.read(path,text))return Err::Failed;
		if(listLinesFit(text))ini.parse(text);
		return Err::Ok;
	}
	Err rememberSettings(const std::vector<Note> &notes) {
		if(files_.settingsSource.empty() || files_.settingsFollow.empty())return Err::Ok;
		IniText original,saved;
		Err e=readIni(files_.settingsSource,original);if(e!=Err::Ok)return e;
		e=readSettingsFollow(saved);if(e!=Err::Ok)return e;
		bool changed=false;
		const auto &keys=settingKeys();
		for(size_t i=0;i<keys.size();++i) {
			std::string value;
			if(!original.get("SRLOADER",keys[i],value))continue;
			const std::string before=value;
			followSavedSetting(saved,keys[i],value);
			for(const auto &note:notes)followSetting(value,note,i>=2);
			if(value!=before) {
				changed|=saved.set("BEFORE",keys[i],before);
				changed|=saved.set("AFTER",keys[i],value);
			} else {
				changed|=saved.erase("BEFORE",keys[i]);
				changed|=saved.erase("AFTER",keys[i]);
			}
		}
		return changed && !strange(files_.settingsFollow)?replaceFile(io_,files_.settingsFollow,saved.write()):Err::Ok;
	}
	template <class F>
	Err file(const std::string &path, const std::vector<Note> &notes, F edit) {
		if (path.empty()) return Err::Ok;
		std::string text;
		Info info;
		if (!io_.info(path, info)) return Err::Failed;
		if (notAList(info)) return Err::Ok;
		if (info.exists && !io_.read(path, text)) return Err::Failed;
		if (!listLinesFit(text)) return Err::Ok;
		IniText ini;
		ini.parse(text);
		bool changed = false;
		for (const Note &n : notes) changed |= edit(ini, n);
		if (!changed) return Err::Ok;
		// A file that did not exist and would come out empty is not made.
		const std::string out = ini.write();
		if ((!info.exists && out.empty()) || strange(path)) return Err::Ok;
		return replaceFile(io_, path, out);
	}

	Io &io_;
	NoteFiles files_;
};

// Owner decision 12: a hidden game is not shown in Recent (and is back in its
// place when it is shown again). `showHidden` is the menu's own setting: with
// hidden files shown in Browse, Recent shows them too.
inline bool recentShows(const Info &info, bool showHidden) { return info.exists && !info.dir && (showHidden || !info.hidden); }

} // namespace NavFileOps
