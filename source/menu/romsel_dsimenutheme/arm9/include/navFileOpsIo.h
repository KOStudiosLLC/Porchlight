#pragma once
// What the file operations may ask of the card, and nothing more.
//
// Every card access of navFileOps.h goes through Io, so the host test can put a
// power cut in front of any one of them (tools/host-tests/nav_file_ops_test.cpp)
// and the menu can hand in the real card (PLAN.md, "the card's Io"). There is
// deliberately no copy: a game moves between folders of one card by rename,
// never by copying it (a 128 MB game would take a minute to copy; a rename is
// two directory sectors, whatever the size).
//
// The contract each method keeps on the DSi:
//   - A write returns Ok only once it is on the card. FatFs ends f_rename,
//     f_unlink, f_mkdir and f_chmod with sync_fs(), which flushes libdvm's
//     sector cache; a file write is fflush + fsync + fclose (fclose's result
//     checked - inifile.cpp closeWritten()).
//   - rename() never replaces what is at `to` (FatFs answers FR_EXIST).
//   - Nothing opens an existing file "wb": a truncation rewinds FatFs's
//     free-cluster hint and froze the menu for up to 1.9 s (v59e26,
//     inifile.cpp SaveIniFile). create() only makes NEW files; overwrite()
//     writes in place ("r+b") and never shortens a file.
//   - Paths are absolute and name their device ("sd:/..."), never relative:
//     nothing here depends on the working directory.
//
// Plain C++17, no libnds.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "navFileOpsNames.h"

namespace NavFileOps {

enum class Err : uint8_t {
	Ok,
	Exists,     // the target name is taken (rename, create, mkdir)
	Missing,    // the source is not there
	NotEmpty,   // removeDir on a folder with something in it
	Full,       // no room on the card
	Locked,     // the card refuses writes (write-protected, read-only)
	Failed,     // any other card error, or the card is gone
	Damaged,    // two names share one cluster chain: only a disk check on a computer can part them
};

struct Info {
	bool exists = false;
	bool dir = false;
	bool hidden = false;   // the FAT hidden attribute (ATTR_HIDDEN)
	uint64_t size = 0;
	// Which data this name points at: on the DSi, stat()'s st_ino, which
	// devkitPro's FAT driver fills with the file's first cluster (libdvm
	// fat_driver.c _FAT_set_stat, st_ino = fno->cl). Two names with the same
	// non-zero id share their data - the cross-link a rename cut short can
	// leave. 0 means "no data" (an empty file) or "unknown".
	uint32_t id = 0;
};

struct DirEntry {
	std::string name;   // exactly as the card spells it
	bool dir = false;
	bool hidden = false;
};

class Io {
public:
	virtual ~Io() {}

	// Reads. False only when the card could not be read; a path that is not
	// there is a true answer with info.exists == false.
	virtual bool info(const std::string &path, Info &out) = 0;
	virtual bool list(const std::string &folder, std::vector<DirEntry> &out) = 0;
	virtual bool read(const std::string &path, std::string &bytes) = 0;
	virtual bool freeBytes(uint64_t &out) = 0;

	// Writes, each on the card when it returns Ok.
	virtual Err makeDir(const std::string &path) = 0;
	virtual Err removeDir(const std::string &path) = 0;                       // empty folders only
	virtual Err rename(const std::string &from, const std::string &to) = 0;   // never replaces
	virtual Err remove(const std::string &path) = 0;                          // files only
	virtual Err setHidden(const std::string &path, bool hidden) = 0;
	virtual Err create(const std::string &path, const std::string &bytes) = 0;                     // a NEW file
	virtual Err overwrite(const std::string &path, uint32_t offset, const std::string &bytes) = 0;  // in place
};

// Some other file with the name of one of these lists - a film, a list of a million lines - would take all of the memory, and that
// ends the menu, at every start. Ours are not a tenth of this (the same bounds as inifile.cpp's). It is not read, and not written over.
constexpr uint64_t ListMostBytes = 512 * 1024;
constexpr size_t ListMostLines = 16384;
inline bool listLinesFit(const std::string &bytes) {
	return bytes.size() <= 0x8000 || (size_t)std::count_if(bytes.begin(), bytes.end(), [](char c) { return c == '\n' || c == '\r'; }) <= ListMostLines;
}
// Or a folder has that name.
inline bool notAList(const Info &info, uint64_t most = ListMostBytes) { return info.exists && (info.dir || info.size > most); }

// The whole of a small file, for every Io that has the card beneath it.
inline bool readWhole(const char *path, std::string &bytes) {
	bytes.clear();
	FILE *const f = fopen(path, "rb");
	if (!f) return false;
	const long size = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
	bool ok = size >= 0 && (uint64_t)size <= ListMostBytes && fseek(f, 0, SEEK_SET) == 0;
	if (ok && size > 0x8000) {   // no request of a string's may be refused: that would be the end of the menu
		void *volatile room = malloc(3 * (size_t)size + 8192);
		ok = room != nullptr;
		free(room);
	}
	char buf[512];
	size_t n;
	while (ok && bytes.size() <= ListMostBytes && (n = fread(buf, 1, sizeof buf, f)) > 0) bytes.append(buf, n);
	ok = ok && !ferror(f);
	return fclose(f) == 0 && ok;
}

// ---------------------------------------------------------------------------
// CRC-32 (IEEE), bitwise: a few KB at most, once per operation.
// ---------------------------------------------------------------------------
inline uint32_t crc32(const uint8_t *data, size_t size, uint32_t crc = 0) {
	crc = ~crc;
	for (size_t i = 0; i < size; ++i) {
		crc ^= data[i];
		for (int k = 0; k < 8; ++k) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
	}
	return ~crc;
}
inline uint32_t crc32(const std::string &s, uint32_t crc = 0) { return crc32((const uint8_t *)s.data(), s.size(), crc); }

// ---------------------------------------------------------------------------
// Bytes, little-endian, bounds-checked (no exceptions on the DSi)
// ---------------------------------------------------------------------------
struct ByteWriter {
	std::string out;
	void u8(uint8_t v) { out += (char)v; }
	void u16(uint16_t v) { u8((uint8_t)v); u8((uint8_t)(v >> 8)); }
	void u32(uint32_t v) { u16((uint16_t)v); u16((uint16_t)(v >> 16)); }
	void u64(uint64_t v) { u32((uint32_t)v); u32((uint32_t)(v >> 32)); }
	void str(const std::string &s) {
		const size_t n = s.size() > 0xFFFF ? 0xFFFF : s.size();
		u16((uint16_t)n);
		out.append(s, 0, n);
	}
	void strs(const std::vector<std::string> &v) {
		u16((uint16_t)(v.size() > 0xFFFF ? 0xFFFF : v.size()));
		for (size_t i = 0; i < v.size() && i < 0xFFFF; ++i) str(v[i]);
	}
};
struct ByteReader {
	const std::string &in;
	size_t pos = 0;
	bool ok = true;
	explicit ByteReader(const std::string &s, size_t start = 0) : in(s), pos(start) {}
	uint8_t u8() {
		if (!ok || pos >= in.size()) { ok = false; return 0; }
		return (uint8_t)in[pos++];
	}
	uint16_t u16() { const uint16_t lo = u8(); return (uint16_t)(lo | (uint16_t)(u8() << 8)); }
	uint32_t u32() { const uint32_t lo = u16(); return lo | ((uint32_t)u16() << 16); }
	uint64_t u64() { const uint64_t lo = u32(); return lo | ((uint64_t)u32() << 32); }
	std::string str() {
		const uint16_t n = u16();
		if (!ok || pos + n > in.size()) { ok = false; return std::string(); }
		std::string s = in.substr(pos, n);
		pos += n;
		return s;
	}
	std::vector<std::string> strs() {
		const uint16_t n = u16();
		std::vector<std::string> v;
		for (uint16_t i = 0; i < n && ok; ++i) v.push_back(str());
		return v;
	}
};

// ---------------------------------------------------------------------------
// The journal: an intent written before the first change, read on every boot
// ---------------------------------------------------------------------------
// One file per card, made once at its full size and from then on only ever
// rewritten in place: never truncated, never grown, never deleted - so writing
// the journal moves no cluster and cannot trip the cluster-hint freeze, and a
// power cut in a journal write can only spoil the slot being written.
//
// Two slots. Each record carries a sequence number and a CRC; the newest record
// whose CRC holds is the journal's state. A record goes into the slot the
// previous one did not use, so a record cut off by a power cut leaves the one
// before it readable:
//   intent (Active) -> the steps -> Done
// A cut intent: nothing was changed yet (steps start only after it is on the
// card), and the Done before it is what the next boot reads. A cut Done: the
// intent is what the next boot reads, and recovery finishes it again (every
// step and every note is safe to repeat).
constexpr uint32_t JournalSlotBytes = 16384;
constexpr uint32_t JournalBytes = 2 * JournalSlotBytes;
constexpr uint32_t JournalHeaderBytes = 20;
constexpr uint16_t JournalVersion = 1;

inline std::string journalPath(const std::string &device) { return device + "/_nds/TWiLightMenu/nav-fileops.jnl"; }

struct JournalRecord {
	uint32_t seq = 0;
	std::string payload;
};

// Pick the newest intact record out of the file's bytes. False when neither
// slot holds one (a new file, or both spoiled - which cannot happen from one
// power cut, since only one slot is ever being written).
inline bool journalNewest(const std::string &file, JournalRecord &out) {
	bool found = false;
	for (uint32_t slot = 0; slot < 2; ++slot) {
		const size_t base = (size_t)slot * JournalSlotBytes;
		if (file.size() < base + JournalHeaderBytes) continue;
		if (file.compare(base, 4, "NFOJ") != 0) continue;
		ByteReader r(file, base + 4);
		const uint16_t version = r.u16();
		r.u16();
		const uint32_t seq = r.u32();
		const uint32_t length = r.u32();
		const uint32_t crc = r.u32();
		if (!r.ok || version != JournalVersion || length > JournalSlotBytes - JournalHeaderBytes) continue;
		if (file.size() < base + JournalHeaderBytes + length) continue;
		const std::string covered = file.substr(base + 4, 12) + file.substr(base + JournalHeaderBytes, length);
		if (crc32(covered) != crc) continue;
		if (!found || seq > out.seq) {
			out.seq = seq;
			out.payload = file.substr(base + JournalHeaderBytes, length);
			found = true;
		}
	}
	return found;
}

inline std::string journalSlotBytes(uint32_t seq, const std::string &payload) {
	ByteWriter h;
	h.u16(JournalVersion);
	h.u16(0);
	h.u32(seq);
	h.u32((uint32_t)payload.size());
	const uint32_t crc = crc32(h.out + payload);
	return std::string("NFOJ") + h.out + [&] { ByteWriter c; c.u32(crc); return c.out; }() + payload;
}

// A file made once at its full size and from then on only written in place, so that no later write to it needs a new cluster.
// One cut short by a power cut while it was being made is completed in place, never remade.
inline Err ensureSized(Io &io, const std::string &path, uint32_t bytes) {
	Info info;
	if (!io.info(path, info)) return Err::Failed;
	if (info.exists && info.dir) return Err::Failed;
	if (!info.exists) {
		// A game card may not have _nds/TWiLightMenu yet: make what is missing.
		std::vector<std::string> missing;
		for (std::string dir = parentOf(path); !dir.empty() && !isRoot(dir); dir = parentOf(dir)) {
			Info d;
			if (!io.info(dir, d)) return Err::Failed;
			if (d.exists) {
				if (!d.dir) return Err::Failed;
				break;
			}
			missing.push_back(dir);
		}
		for (size_t i = missing.size(); i-- > 0;) {
			const Err e = io.makeDir(missing[i]);
			if (e != Err::Ok && e != Err::Exists) return e;
		}
		return io.create(path, std::string(bytes, '\0'));
	}
	if (info.size > bytes) return Err::Failed;   // not ours: nothing is written into it
	if (info.size < bytes) return io.overwrite(path, (uint32_t)info.size, std::string(bytes - (size_t)info.size, '\0'));
	return Err::Ok;
}

class Journal {
public:
	Journal(Io &io, const std::string &device) : io_(io), path_(journalPath(device)) {}

	const std::string &path() const { return path_; }

	Err ensure() { return ensureSized(io_, path_, JournalBytes); }

	// The same ahead of need, at the menu's start: a new one gets an empty record once all of it is on the card, which says that it
	// was made whole. Without it settle() took it away and the menu made it again, 31 KB at every start, until something was moved.
	Err prepare() {
		Info info;
		if (!io_.info(path_, info)) return Err::Failed;
		const Err e = ensure();
		return e == Err::Ok && !info.exists ? io_.overwrite(path_, 0, journalSlotBytes(0, "")) : e;
	}

	// At the menu's start, before anything new is made: a journal no record was ever written to may have been cut off while it was
	// made, and then its clusters can count as free - the next new file would lie on them. It is made again when it is needed.
	Err settle() {
		Info info;
		std::string bytes;
		if (!io_.info(path_, info)) return Err::Failed;
		if (!info.exists || notAList(info, JournalBytes)) return Err::Ok;
		// Reading may break off where its clusters do; what came before that is enough: the second record already is in the first half.
		if (!io_.read(path_, bytes) && bytes.empty()) return Err::Failed;
		for (size_t slot = 0; slot < 2; ++slot)
			if (bytes.size() >= slot * JournalSlotBytes + 4 && bytes.compare(slot * JournalSlotBytes, 4, "NFOJ") == 0) return Err::Ok;
		return io_.remove(path_);
	}

	// The newest intact record. False on a read error; `any` false when there
	// is no journal or no intact record in it.
	bool newest(JournalRecord &out, bool &any) {
		any = false;
		Info info;
		if (!io_.info(path_, info)) return false;
		if (!info.exists || notAList(info, JournalBytes)) return true;   // no record of ours, so nothing is open; nothing can be begun either (ensure())
		std::string bytes;
		if (!io_.read(path_, bytes)) return false;
		any = journalNewest(bytes, out);
		if (any) seq_ = out.seq;
		return true;
	}

	// Write the next record, into the slot the newest one is not in.
	Err write(const std::string &payload) {
		if (payload.size() > JournalSlotBytes - JournalHeaderBytes) return Err::Full;
		const uint32_t seq = seq_ + 1;
		const Err e = io_.overwrite(path_, (seq & 1) * JournalSlotBytes, journalSlotBytes(seq, payload));
		if (e == Err::Ok) seq_ = seq;
		return e;
	}

	// Start numbering after what is on the card (call newest() first).
	void follow(uint32_t seq) { seq_ = seq; }

private:
	Io &io_;
	std::string path_;
	uint32_t seq_ = 0;
};


// ---------------------------------------------------------------------------
// Replacing a small file so that no power cut can spoil it
// ---------------------------------------------------------------------------
// The order file (and every other file a note changes) is replaced, never
// rewritten in place: a rewrite cut off half way leaves half of the old file
// and half of the new, and every folder's order with it. Instead:
//   1. the new text goes into "<file>.tmp", a NEW file, ending in a trailer
//      line ";nfo <crc32>" that proves it complete, and is read back;
//   2. the old file becomes "<file>.bak";
//   3. "<file>.tmp" becomes the file;
//   4. "<file>.bak" goes.
// Each step is one rename, one new file or one removal. settleReplace() puts
// any cut-off replace right from what is on the card. The trailer is a CIniFile
// comment (';'), so every reader of these .ini files skips it, and the next
// CIniFile save of the file drops it. The names are the ones navLibrary.cpp
// already uses for nav-library.ini, whose own load falls back to ".bak".
//
// FatFs's own steps are not atomic on this card (SAFETY.md, "Inside one card
// call"): a rename cut off inside its final flush can leave the file under
// NEITHER name, or under BOTH names sharing one cluster chain. Neither is
// covered by the trailer: a complete .tmp with no file and no .bak around it is
// promoted. Both is never "fixed" by a removal - FatFs's f_unlink frees the
// chain, which the other name still uses - so any two of the three names that
// share their data make settleReplace() stop with Err::Damaged and remove
// nothing: the card needs a disk check on a computer, which gives each name its
// own copy.
inline std::string tmpOf(const std::string &path) { return path + ".tmp"; }
inline std::string bakOf(const std::string &path) { return path + ".bak"; }

inline std::string hex8(uint32_t v) {
	static const char digits[] = "0123456789abcdef";
	std::string s(8, '0');
	for (int i = 7; i >= 0; --i, v >>= 4) s[(size_t)i] = digits[v & 15];
	return s;
}
inline std::string withTrailer(const std::string &text) { return text + ";nfo " + hex8(crc32(text)) + "\r\n"; }
// True when `bytes` ends in a trailer that matches everything before it.
inline bool trailerHolds(const std::string &bytes) {
	const size_t trailerBytes = 5 + 8 + 2;
	if (bytes.size() < trailerBytes) return false;
	const size_t at = bytes.size() - trailerBytes;
	if (bytes.compare(at, 5, ";nfo ") != 0 || bytes.compare(bytes.size() - 2, 2, "\r\n") != 0) return false;
	if (at > 0 && bytes[at - 1] != '\n') return false;
	return bytes.compare(at + 5, 8, hex8(crc32(bytes.substr(0, at)))) == 0;
}

inline bool sharesData(const Info &a, const Info &b) { return a.exists && b.exists && a.id != 0 && a.id == b.id; }

inline Err settleReplace(Io &io, const std::string &path) {
	Info cur, tmp, bak;
	if (!io.info(path, cur) || !io.info(tmpOf(path), tmp) || !io.info(bakOf(path), bak)) return Err::Failed;
	if (sharesData(cur, tmp) || sharesData(cur, bak) || sharesData(tmp, bak)) return Err::Damaged;
	if (cur.dir || tmp.dir || bak.dir) return Err::Failed;   // somebody's folder: an empty one would be removed, or take the file's name
	if (tmp.exists) {
		if (cur.exists) {
			// Cut off before step 3: the file stands (old, or new if step 2
			// never ran), and the .tmp may be incomplete. The change is made
			// again by whoever wanted it - a journaled note always is.
			const Err e = io.remove(tmpOf(path));
			if (e != Err::Ok && e != Err::Missing) return e;
		} else if (bak.exists) {
			// Cut off between steps 2 and 3: the .tmp was complete before step 2.
			const Err e = io.rename(tmpOf(path), path);
			if (e != Err::Ok) return e;
		} else {
			// No file and no .bak: either there was none before (the .tmp may
			// be incomplete), or step 2's rename lost the old file inside its
			// flush (SAFETY.md) - then the .tmp is complete, and says so.
			std::string bytes;
			if (!notAList(tmp) && !io.read(tmpOf(path), bytes)) return Err::Failed;   // (one that is no list of ours says nothing)
			const Err e = trailerHolds(bytes) ? io.rename(tmpOf(path), path) : io.remove(tmpOf(path));
			if (e != Err::Ok && e != Err::Missing) return e;
		}
		if (!io.info(path, cur) || !io.info(bakOf(path), bak)) return Err::Failed;
	}
	if (bak.exists) {
		// With the file there, a .bak is step 4 left over (or navLibrary's own
		// previous copy, which its next save remakes). With no file, the .bak is
		// the file: step 3 lost the new one inside its flush, and the change is
		// made again.
		const Err e = cur.exists ? io.remove(bakOf(path)) : io.rename(bakOf(path), path);
		if (e != Err::Ok && e != Err::Missing) return e;
	}
	return Err::Ok;
}

// Replace `path` with `text` (a trailer is added). Ok only when the new text is
// on the card and was read back. On any failure the card holds the old file,
// or settleReplace() makes it so at the next boot.
inline Err replaceFile(Io &io, const std::string &path, const std::string &text) {
	Err e = settleReplace(io, path);
	if (e != Err::Ok) return e;
	Info cur;
	if (!io.info(path, cur)) return Err::Failed;
	const std::string bytes = withTrailer(text);
	e = io.create(tmpOf(path), bytes);
	if (e != Err::Ok) {
		io.remove(tmpOf(path));
		return e;
	}
	std::string back;
	if (!io.read(tmpOf(path), back) || back != bytes) {
		io.remove(tmpOf(path));
		return Err::Failed;
	}
	if (cur.exists) {
		e = io.rename(path, bakOf(path));
		if (e != Err::Ok) {
			io.remove(tmpOf(path));
			return e;
		}
	}
	e = io.rename(tmpOf(path), path);
	if (e != Err::Ok) return e;   // settleReplace() finishes it
	if (cur.exists) {
		e = io.remove(bakOf(path));
		if (e != Err::Ok && e != Err::Missing) return e;   // settleReplace() finishes it
	}
	return Err::Ok;
}

} // namespace NavFileOps
