#pragma once
// The per-folder order file: extras/gameorder.ini next to the menu's settings.
// It keeps the stock format so the other themes still read it: one [ORDER]
// section, one line per folder, the folder's path as the key and the names in
// order joined by ':' (a character a FAT name cannot contain).
//
// Two promises the stock code did not keep (owner decision 7, never fail
// silently):
//   - A save is proved, not assumed. CIniFile::SaveIniFile() ignores what
//     fwrite() returns, so a full or failing card "saved" whatever part of the
//     file happened to fit. Every save here is read back and compared line for
//     line, and the folder's own order name for name.
//   - A failed save changes nothing. The file is put back the way it was, and
//     the store goes on answering with the order it had before.
//
// Putting the file back can fail too, on a card that keeps failing. Then the
// file on the card is not the one the menu shows, and the next save must not
// start from it - it would prove a file that has lost every other folder's
// order. The put-back is read back like a save, and when it does not match the
// store stops trusting the card's file: until a save gets through, every save
// starts from the copy in memory, which is the last one proved or read, so the
// first save that works writes every folder's order back.
//
// And a third promise, for a power cut: the file is REPLACED, never rewritten
// in place (NavFileOps::replaceFile(): the new text goes into a new
// gameorder.ini.tmp that ends in a check line, the old file becomes .bak, the
// .tmp becomes the file, the .bak goes). A rewrite cut half way left half of
// the old file and half of the new - or a file cut short, every folder's order
// with it. Now a cut at any moment leaves the old file or the new one, and
// settleReplace() puts right whatever the replace left half done: before every
// save, and before the first read after a boot (the file operations' boot
// recovery is not wired yet; when it is, it settles this file first and these
// find nothing to do). No step truncates or reopens an existing file "wb", so
// none rewinds FatFs's free-cluster hint (the 1.9 s freeze, inifile.cpp):
// tools/host-tests/nav_order_save_stall_test.py measures it on the real FatFs.
//
// And a file that could not be read is not one without orders: a row the menu
// made while it could not know the folder's own order is not saved over that
// order (blind_).
//
// Plain C++, the C library and CIniFile: tools/host-tests/nav_reorder_test.py
// runs this exact code against real files with card failures injected beneath
// it, and nav_order_save_test.py cuts the power before and half way through
// every card write of a save.
#include "common/firmFile.h"
#include "common/inifile.h"
#include "navFileOpsNotes.h"   // IniText (what CIniFile reads); navFileOpsIo.h: Io, replaceFile(), settleReplace()
#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace NavFolderOrder {

constexpr const char *Section = "ORDER";
constexpr const char *Aside = "ASIDE";   // one line per folder whose order is put aside; the other themes do not read it
constexpr char Delimiter = ':';

// CIniFile keeps its lines to itself. A save cannot be proved, nor one folder
// forgotten, without them.
class OrderIni : public CIniFile {
public:
	const std::vector<std::string> &lines() const { return m_FileContainer; }

	// LoadIniFile() of the file's bytes, read through the card's Io
	// (NavFileOps::IniText reads exactly as LoadIniFile() does).
	void parse(const std::string &bytes) {
		NavFileOps::IniText read;
		read.parse(bytes);
		m_FileContainer = read.lines();
		m_bLastResult = false;
		m_bModified = false;
		IndexChanged();   // CIniFile's lookup index follows the lines
	}

	// The bytes SaveIniFile() writes for these lines (inifile.cpp
	// writeIniLines(); the menu never sets gbar2Fix). The host tests compare
	// them with a real SaveIniFile().
	std::string text() const {
		std::string out;
		for (size_t i = 0; i < m_FileContainer.size(); ++i) {
			const std::string &line = m_FileContainer[i];
			const size_t notSpace = line.find_first_not_of(' ');
			if (notSpace == std::string::npos) continue;
			if (line[notSpace] == '[' && i > 0 && !m_FileContainer[i - 1].empty()) out += "\r\n";
			out.append(line, notSpace, std::string::npos);
			out += "\r\n";
		}
		return out;
	}

	bool isAside(const std::string &folder) { return GetFileString(Aside, folder) == "1"; }   // (GetString with a default would write the line)

	// Remove an item's line(s) from the first section of that name - the one
	// GetString() and SetString() read and write. False when it was not there.
	bool erase(const std::string &section, const std::string &item) {
		size_t i = 0;
		while (i < m_FileContainer.size() && !isSection(m_FileContainer[i], section)) ++i;
		if (i == m_FileContainer.size()) return false;
		bool erased = false;
		for (++i; i < m_FileContainer.size();) {
			const std::string &line = m_FileContainer[i];
			const size_t eq = line.find('=');
			if (eq == std::string::npos) {
				if (!line.empty() && line[0] == '[') break;
				++i;
				continue;
			}
			const size_t last = eq ? line.find_last_not_of(" \t", eq - 1) : std::string::npos;
			const std::string name = last == std::string::npos ? std::string() : line.substr(0, last + 1);
			if (name == item) {
				m_FileContainer.erase(m_FileContainer.begin() + i);
				IndexChanged();   // CIniFile's lookup index follows the lines
				m_bModified = erased = true;
			} else {
				++i;
			}
		}
		return erased;
	}

private:
	static bool isSection(const std::string &line, const std::string &section) {
		if (line.empty() || line[0] != '[') return false;
		const size_t close = line.find(']');
		return close != std::string::npos && close > 0 && line.compare(1, close - 1, section) == 0 && close - 1 == section.size();
	}
};

// The card, for the order file only: what replaceFile() and settleReplace()
// ask of it, through the C library - libdvm's FatFs on the DSi, the host's
// files in the tests. It keeps navFileOpsIo.h's contract: a write is on the
// card when it returns Ok (fsync, and every close checked), create() only ever
// makes a NEW file (O_EXCL, FatFs FA_CREATE_NEW: nothing is truncated, so the
// free-cluster hint never rewinds) and rename() never replaces. The file
// operations' full card Io (PLAN.md step 1) is its own work; the order file
// never lists, hides or rewrites in place, so those answer "failed".
class CardIo : public NavFileOps::Io {
public:
	typedef NavFileOps::Err Err;

	bool info(const std::string &path, NavFileOps::Info &out) override {
		out = NavFileOps::Info();
		struct stat st;
		if (stat(path.c_str(), &st) != 0) return errno == ENOENT || errno == ENOTDIR;
		out.exists = true;
		out.dir = S_ISDIR(st.st_mode);
		out.size = out.dir ? 0 : (uint64_t)st.st_size;
		// On the DSi st_ino is the first cluster (libdvm fat_driver.c), 0 for
		// an empty file; on the host an inode, folded to 32 bits.
		const uint64_t ino = (uint64_t)st.st_ino;
		out.id = (uint32_t)(ino ^ (ino >> 32));
		return true;
	}
	bool read(const std::string &path, std::string &bytes) override {
		return NavFileOps::readWhole(path.c_str(), bytes);
	}
	Err create(const std::string &path, const std::string &bytes) override {
		const int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0666);
		if (fd < 0) return errOf(errno);
		for (size_t done = 0; done < bytes.size();) {
			const ssize_t n = write(fd, bytes.data() + done, bytes.size() - done);
			if (n <= 0) {
				const Err e = n < 0 ? errOf(errno) : Err::Full;   // FatFs writes short when no cluster is free
				close(fd);
				return e;
			}
			done += (size_t)n;
		}
		firmPath(path.c_str());
		if (fsync(fd) != 0) {
			const Err e = errOf(errno);
			close(fd);
			return e;
		}
		return close(fd) == 0 ? Err::Ok : errOf(errno);
	}
	Err rename(const std::string &from, const std::string &to) override {
		struct stat st;
		if (stat(to.c_str(), &st) == 0) return Err::Exists;   // FatFs refuses; a host's rename() would replace
		return ::rename(from.c_str(), to.c_str()) == 0 ? Err::Ok : errOf(errno);
	}
	Err remove(const std::string &path) override { return unlink(path.c_str()) == 0 ? Err::Ok : errOf(errno); }
	Err makeDir(const std::string &path) override { return mkdir(path.c_str(), 0777) == 0 ? Err::Ok : errOf(errno); }

	bool list(const std::string &, std::vector<NavFileOps::DirEntry> &) override { return false; }
	bool freeBytes(uint64_t &) override { return false; }
	Err removeDir(const std::string &) override { return Err::Failed; }
	Err setHidden(const std::string &, bool) override { return Err::Failed; }
	Err overwrite(const std::string &, uint32_t, const std::string &) override { return Err::Failed; }

private:
	static Err errOf(int e) {
		switch (e) {
		case EEXIST: return Err::Exists;
		case ENOENT: return Err::Missing;
		case ENOSPC: return Err::Full;
		case EROFS: case EACCES: case EPERM: return Err::Locked;
		default: return Err::Failed;
		}
	}
};

class Store {
public:
	// Where the file lives. Changing it forgets what was read from the old one.
	void setPath(const std::string &path) {
		if (path != path_) {
			path_ = path;
			loaded_ = false;
			cardCutOff_ = false;
			++revision_;
		}
	}

	// What reads and writes the card: the card itself (CardIo) unless a test
	// hands in one that can fail or lose its power. Forgets what was read.
	void setIo(NavFileOps::Io *io) {
		io_ = io;
		loaded_ = false;
		cardCutOff_ = false;
		++revision_;
	}

	// The folder's hand-made order. False, with `names` empty, when it has none.
	// The file is read once, on first use; saves keep the copy current.
	bool get(const std::string &folder, std::vector<std::string> &names) {
		load_();
		if (!unread_) seen_(folder);
		else if (!isBlind_(folder)) blind_.push_back(folder);
		ini_.GetStringVector(Section, folder, names, Delimiter);
		return !names.empty();
	}
	bool has(const std::string &folder) {   // no row is made from this answer
		load_();
		std::vector<std::string> names;
		ini_.GetStringVector(Section, folder, names, Delimiter);
		return !names.empty();
	}

	// Make `names` the folder's order. True only when it is on the card and
	// reads back exactly. On false nothing has changed.
	bool save(const std::string &folder, const std::vector<std::string> &names) {   // an order laid anew is no longer put aside
		return commit_(folder, [&](OrderIni &to) {
			std::vector<std::string> order = names;
			to.SetStringVector(Section, folder, order, Delimiter); to.erase(Aside, folder);
			return true;
		}, [&](OrderIni &back) {
			std::vector<std::string> got;
			back.GetStringVector(Section, folder, got, Delimiter);
			return got == names && !back.HasItem(Aside, folder);
		}, true);
	}

	// Forget the folder's order, so it goes back to the global sort. True when
	// it is gone from the card, or was never there. On false nothing has changed.
	bool reset(const std::string &folder) {
		return commit_(folder, [&](OrderIni &to) { const bool order = to.erase(Section, folder), aside = to.erase(Aside, folder); return order || aside; },
		               [&](OrderIni &back) { return !back.HasItem(Section, folder) && !back.HasItem(Aside, folder); });
	}

	// The folder's order is kept, and another one is in force there (SELECT, "Sort"). putAside() while one is being chosen, in
	// memory only; keepAside() when it is: true when the card says so. On false it is as it was before.
	bool aside(const std::string &folder) { load_(); return ini_.isAside(folder) && ini_.HasItem(Section, folder); }   // (a mark without an order says nothing)
	void putAside(const std::string &folder, bool on) {
		if (on == aside(folder)) return;
		if (on) ini_.SetString(Aside, folder, "1"); else ini_.erase(Aside, folder);
		++revision_;
	}
	bool keepAside(const std::string &folder) {
		const bool on = aside(folder);
		return commit_(folder, [&](OrderIni &to) {
			if (to.isAside(folder) == on) return false;
			if (on) to.SetString(Aside, folder, "1"); else to.erase(Aside, folder);
			return true;
		}, [&](OrderIni &back) { return back.isAside(folder) == on; });
	}

	// Moves on whenever what get() answers may have changed: another file, a
	// save or a reset, and a failed one that put the old file back. Not the
	// first read: nothing was answered before it (get() reads first), so a
	// listing built in the scan that read the file is not thrown away for it.
	// A listing built from these orders is kept under this number
	// (fileBrowse.cpp, navListingSignature()), so no kept listing outlives a
	// change to them.
	uint32_t revision() const { return revision_; }

private:
	NavFileOps::Io &io() { return io_ ? *io_ : card_; }

	void load_() {
		if (loaded_) return;
		loaded_ = true;
		unread_ = false;
		OrderIni fresh;
		bool there = false;
		if (!path_.empty()) {
			// A save the power cut short is finished or undone before its first
			// answer: with no file and a complete .tmp beside the .bak, the
			// .tmp is the file. A card that will not settle is read as it is.
			NavFileOps::settleReplace(io(), path_);
			unread_ = !readCard_(fresh, there);
			if (unread_) fresh = OrderIni();
		}
		ini_ = fresh;
	}

	// What the card's file says. False when it could not be read; `there`
	// false, and `out` empty, when there is no file.
	bool readCard_(OrderIni &out, bool &there) {
		out = OrderIni();
		there = false;
		NavFileOps::Info info;
		if (!io().info(path_, info)) return false;
		if (!info.exists) return true;
		std::string bytes;
		if (info.dir || !io().read(path_, bytes) || !NavFileOps::listLinesFit(bytes)) return false;
		out.parse(bytes);
		there = true;
		return true;
	}

	// `change` puts into the file's text what is to be kept (false: it says so already); `holds` reads it back. ofRow: it is made
	// from the row on the screen.
	template <class Change, class Holds>
	bool commit_(const std::string &folder, const Change &change, const Holds &holds, bool ofRow = false) {
		if (path_.empty() || folder.empty()) return false;
		// A replace a power cut left half done is put right before anything is
		// read or written; a card where that fails is not written at all.
		if (NavFileOps::settleReplace(io(), path_) != NavFileOps::Err::Ok) return false;
		// Start from what is on the card now, not from the copy read at boot:
		// a read that failed then must never turn into a save that drops every
		// other folder's order. A file that is there but cannot be read is not
		// overwritten at all. The one exception is a card whose file is known
		// not to be what the menu shows (cardCutOff_): what it should say is
		// the copy in memory.
		OrderIni base;
		bool existed = true;
		if (cardCutOff_) {
			base = ini_;
		} else if (!readCard_(base, existed)) {
			return false;
		}
		if (ofRow && isBlind_(folder) && base.HasItem(Section, folder)) {
			known_(base);   // the row is made anew from this one the next time it is read
			return false;
		}
		OrderIni next = base;
		if (!change(next)) {
			known_(base);
			return true;   // nothing to write
		}
		makeParent_();
		if (writeProved_(next, holds)) return accept_(next, folder);
		// It did not go through. The card's file is only ever replaced whole,
		// so it still holds the old text - or the new one, when only the tidying
		// after the last rename failed. Settle what the replace left, and look.
		NavFileOps::settleReplace(io(), path_);
		if (proved_(next, holds)) return accept_(next, folder);
		// Put the card back the way it was, and prove that too. The menu goes
		// on showing the previous order either way; if the card would not take
		// it back, its file is not what the menu shows and the next save starts
		// from memory.
		cardCutOff_ = !putBack_(base, existed);
		known_(base);
		return false;
	}

	bool isBlind_(const std::string &folder) const { return std::find(blind_.begin(), blind_.end(), folder) != blind_.end(); }
	void seen_(const std::string &folder) { blind_.erase(std::remove(blind_.begin(), blind_.end(), folder), blind_.end()); }

	// What get() answers from now on.
	void known_(const OrderIni &ini) {
		ini_ = ini;
		loaded_ = true;
		unread_ = false;
		++revision_;
	}

	bool accept_(const OrderIni &next, const std::string &folder) {
		known_(next);
		seen_(folder);   // the order on the card is this very row's
		cardCutOff_ = false;   // every folder's order is on the card again
		return true;
	}

	// Back to `base`, or to no file at all when there was none. True only when
	// that is what the card holds now - usually already so, with nothing written.
	bool putBack_(const OrderIni &base, bool existed) {
		OrderIni now;
		bool there = false;
		if (readCard_(now, there) && there == existed && (!there || sameLines(now.lines(), base.lines()))) return true;
		if (!existed) {
			const NavFileOps::Err e = io().remove(path_);
			return (e == NavFileOps::Err::Ok || e == NavFileOps::Err::Missing) && readCard_(now, there) && !there;
		}
		if (NavFileOps::replaceFile(io(), path_, base.text()) != NavFileOps::Err::Ok) return false;
		return readCard_(now, there) && there && sameLines(now.lines(), base.lines());
	}

	template <class Holds> bool writeProved_(const OrderIni &next, const Holds &holds) {
		if (NavFileOps::replaceFile(io(), path_, next.text()) != NavFileOps::Err::Ok) return false;
		return proved_(next, holds);
	}

	// The card's file reads back as `next`, and answers the folder as asked.
	template <class Holds> bool proved_(const OrderIni &next, const Holds &holds) {
		OrderIni back;
		bool there = false;
		if (!readCard_(back, there) || !there) return false;
		if (!sameLines(back.lines(), next.lines())) return false;
		return holds(back);
	}

	// The lines as LoadIniFile() would keep them: trimmed, no blanks, no comments.
	static std::vector<std::string> kept(const std::vector<std::string> &lines) {
		std::vector<std::string> out;
		for (const std::string &line : lines) {
			const size_t first = line.find_first_not_of(" \t");
			if (first == std::string::npos) continue;
			const size_t last = line.find_last_not_of(" \t");
			const std::string t = line.substr(first, last - first + 1);
			if (t[0] == ';' || t[0] == '/' || t[0] == '!') continue;
			out.push_back(t);
		}
		return out;
	}
	static bool sameLines(const std::vector<std::string> &a, const std::vector<std::string> &b) { return kept(a) == kept(b); }

	void makeParent_() {
		const size_t slash = path_.find_last_of('/');
		if (slash == std::string::npos || slash == 0) return;
		io().makeDir(path_.substr(0, slash));   // already there is fine
	}

	std::string path_;
	NavFileOps::Io *io_ = nullptr;   // null: card_
	CardIo card_;
	OrderIni ini_;
	bool loaded_ = false;
	bool unread_ = false;              // the file is there and could not be read: ini_ is empty
	std::vector<std::string> blind_;   // the folders get() answered for then; until it answers for them again
	// A failed save could not be undone: the card's file is not what the menu
	// shows, and ini_ is what it should say. Cleared by the first save proved.
	bool cardCutOff_ = false;
	uint32_t revision_ = 0;   // see revision()
};

} // namespace NavFolderOrder
