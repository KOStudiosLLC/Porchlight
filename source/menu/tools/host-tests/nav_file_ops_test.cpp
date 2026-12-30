// Folder and file operations (owner decisions 7-13, 2026-09-22), proved on the
// Mac against the menu's own headers - navFileOps.h and its three companions,
// included, not modelled - over REAL files in a scratch directory, with the
// real CIniFile and the real order store reading back what the notes wrote.
//
// The card is a FAT simulator over that directory (FatSim below) that keeps
// the three FatFs rules the operations depend on: names are compared without
// case, a rename never replaces, and the hidden bit is part of the entry. What
// a plain host file system cannot show, it keeps in a small state file beside
// the card, so a "reboot" (a new FatSim) finds it: which entries a power cut
// left pointing at freed clusters, which folder was made without its cluster.
// Two names sharing one cluster chain - FAT's cross-link - are two hard links
// to one inode: they share an id (st_ino, as st_ino is the first cluster on
// the DSi), and removing one name "frees the chain" under the other.
//
//   Part 1  names: FAT's case rule, new-name rules, automatic folder names
//   Part 2  the .ini text: byte for byte what CIniFile writes, and the real
//           order store reads it back
//   Part 3  the journal: torn slots, CRCs, the newest intact record wins
//   Part 4  every operation, fault-free: what moves, what stays, what the
//           notes say afterwards (the order file through the real store)
//   Part 5  refusals: each found while planning, before any write, with the
//           words the owner reads
//   Part 6  power cuts: every card write of every operation cut before it
//           and half way through; boot recovery run; the card must be exactly
//           as it was or exactly as asked, saves with their games, the order
//           file consistent, no journal left open, recovery idempotent - and
//           recovery itself cut at every one of its own writes
//   Part 7  cuts inside one card call (SAFETY.md, "Inside one card call"):
//           a rename that loses both names or keeps both, a removal that frees
//           the chain but keeps the entry, a folder made without its cluster,
//           a new file whose entry landed before its data. Recovery must never
//           make one worse, and must say so when only a computer can fix it
//
// Driven by nav_file_ops_test.py. Prints PASS/FAIL per check and exits 1 on
// any FAIL.

#include "navFileOps.h"
#include "navFolderOrderStore.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

using namespace NavFileOps;

// ------------------------------------------------------------- reporting ----
static int failures = 0;
static bool quiet = false;
static int totalCuts = 0;
static std::string only;   // --only: run the scenarios and refusal cases whose name holds this
static bool selected(const std::string &name) { return only.empty() || name.find(only) != std::string::npos; }
static void check(bool ok, const std::string &what) {
	if (!ok || !quiet) std::printf("%s: %s\n", ok ? "PASS" : "FAIL", what.c_str());
	if (!ok) ++failures;
}

// ------------------------------------------------------------ host files ----
static bool hostIsDir(const std::string &p) {
	struct stat st;
	return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
static bool hostExists(const std::string &p) {
	struct stat st;
	return lstat(p.c_str(), &st) == 0;
}
static std::vector<std::string> hostList(const std::string &dir) {
	std::vector<std::string> out;
	DIR *d = opendir(dir.c_str());
	if (!d) return out;
	while (dirent *e = readdir(d)) {
		const std::string n = e->d_name;
		if (n != "." && n != "..") out.push_back(n);
	}
	closedir(d);
	std::sort(out.begin(), out.end());
	return out;
}
static void hostMkdirs(const std::string &p) {
	for (size_t i = 1; i <= p.size(); ++i)
		if (i == p.size() || p[i] == '/') mkdir(p.substr(0, i).c_str(), 0777);
}
static bool hostWrite(const std::string &p, const std::string &bytes) {
	hostMkdirs(p.substr(0, p.find_last_of('/')));
	FILE *f = std::fopen(p.c_str(), "wb");
	if (!f) return false;
	const bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
	return std::fclose(f) == 0 && ok;
}
static std::string hostRead(const std::string &p) {
	std::string out;
	FILE *f = std::fopen(p.c_str(), "rb");
	if (!f) return out;
	char buf[4096];
	size_t n;
	while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
	std::fclose(f);
	return out;
}
static void hostRemoveTree(const std::string &p) {
	struct stat st;
	if (lstat(p.c_str(), &st) != 0) return;
	if (S_ISDIR(st.st_mode)) {
		for (const std::string &n : hostList(p)) hostRemoveTree(p + "/" + n);
		rmdir(p.c_str());
	} else {
		unlink(p.c_str());
	}
}

// ------------------------------------------------------------ the card ------
// FatFs's case rule as the simulator applies it - its own copy, so a broken
// foldName() in the code under test cannot also bend the card. The test's card
// names are ASCII.
static std::string simFold(const std::string &name) {
	std::string up = name;
	for (char &ch : up)
		if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 0x20);
	return up;
}
// What FAT keeps that a host file system cannot show, in `<base>/sim.state`.
struct SimState {
	std::set<std::string> hidden;     // entries with the hidden bit ("sd:/a/b", real spelling)
	std::set<std::string> unsafe;     // folders f_mkdir registered before their cluster was linked
	std::set<std::string> dangling;   // files f_unlink freed but whose entry stayed
	uint64_t freeBytes = 1ull << 30;
	bool locked = false;
	int lostCount = 0;
};

static const char *const CorruptMark = "#FREED-AND-REUSED#";

class FatSim : public Io {
public:
	explicit FatSim(const std::string &base) : base_(base) { load(); }

	const std::string &base() const { return base_; }
	SimState &state() { return st_; }
	void persist() { save(); }

	struct Where {
		std::string host, key;   // host path; "sd:/a/b" in the card's own spelling
		bool exists = false, parentExists = true;
	};
	// FatFs looks each component up in its folder without case.
	bool resolve(const std::string &path, Where &w) {
		w = Where();
		const std::string dev = deviceOf(path);
		if (dev == "sd:") w.host = base_ + "/card-sd";
		else if (dev == "fat:") w.host = base_ + "/card-fat";
		else return false;
		w.key = dev;
		w.exists = hostIsDir(w.host);
		const std::vector<std::string> comps = componentsOf(path);
		for (size_t i = 0; i < comps.size(); ++i) {
			std::string found;
			if (w.exists) {
				auto it = folds_.find(w.host);
				if (it == folds_.end()) {
					std::map<std::string, std::string> m;
					for (const std::string &n : hostList(w.host)) m.emplace(simFold(n), n);
					it = folds_.emplace(w.host, m).first;
				}
				const auto hit = it->second.find(simFold(comps[i]));
				if (hit != it->second.end()) found = hit->second;
			}
			if (found.empty()) {
				if (i + 1 < comps.size()) w.parentExists = false;
				w.exists = false;
				found = comps[i];
			}
			w.host += "/" + found;
			w.key += "/" + found;
		}
		if (comps.empty()) w.key += "/";
		return true;
	}

	static uint32_t idOf(const struct stat &st) {
		if (!S_ISDIR(st.st_mode) && st.st_size == 0) return 0;   // no cluster
		uint32_t id = (uint32_t)(st.st_ino ^ (st.st_ino >> 32));
		return id ? id : 1;
	}

	bool info(const std::string &path, Info &out) override {
		out = Info();
		Where w;
		if (!resolve(path, w)) return false;
		if (!w.exists) return true;
		struct stat st;
		if (lstat(w.host.c_str(), &st) != 0) return false;
		out.exists = true;
		out.dir = S_ISDIR(st.st_mode);
		out.size = out.dir ? 0 : (uint64_t)st.st_size;
		out.id = idOf(st);
		out.hidden = st_.hidden.count(w.key) > 0;
		return true;
	}
	bool list(const std::string &folder, std::vector<DirEntry> &out) override {
		out.clear();
		Where w;
		if (!resolve(folder, w) || !w.exists || !hostIsDir(w.host)) return false;
		for (const std::string &n : hostList(w.host)) {
			DirEntry e;
			e.name = n;
			e.dir = hostIsDir(w.host + "/" + n);
			e.hidden = st_.hidden.count(w.key + (w.key.back() == '/' ? "" : "/") + n) > 0;
			out.push_back(e);
		}
		return true;
	}
	bool read(const std::string &path, std::string &bytes) override {
		Where w;
		if (!resolve(path, w) || !w.exists || hostIsDir(w.host)) return false;
		bytes = hostRead(w.host);
		return true;
	}
	bool freeBytes(uint64_t &out) override {
		out = st_.freeBytes;
		return true;
	}

	Err makeDir(const std::string &path) override { return makeDirAs(path, false); }
	Err makeDirAs(const std::string &path, bool torn) {
		if (st_.locked) return Err::Locked;
		Where w;
		if (!resolve(path, w)) return Err::Failed;
		if (w.exists) return Err::Exists;
		if (!w.parentExists) return Err::Missing;
		if (::mkdir(w.host.c_str(), 0777) != 0) return Err::Failed;
		if (torn) st_.unsafe.insert(w.key);
		save();
		return Err::Ok;
	}
	Err removeDir(const std::string &path) override {
		if (st_.locked) return Err::Locked;
		Where w;
		if (!resolve(path, w)) return Err::Failed;
		if (!w.exists) return Err::Missing;
		if (!hostIsDir(w.host)) return Err::Failed;
		if (!hostList(w.host).empty()) return Err::NotEmpty;
		if (::rmdir(w.host.c_str()) != 0) return Err::Failed;
		forget(w.key);
		save();
		return Err::Ok;
	}
	Err rename(const std::string &from, const std::string &to) override { return renameAs(from, to, 0); }
	// how: 0 whole, 1 torn into neither name, 2 torn into both names.
	Err renameAs(const std::string &from, const std::string &to, int how) {
		if (st_.locked) return Err::Locked;
		Where a, b;
		if (!resolve(from, a) || !resolve(to, b)) return Err::Failed;
		if (!a.exists) return Err::Missing;
		const bool sameEntry = b.exists && a.host == b.host;
		if (b.exists && !sameEntry) return Err::Exists;
		if (!b.parentExists) return Err::Missing;
		std::string target = b.host;
		std::string targetKey = b.key;
		if (sameEntry) {
			// A change of case only: the entry takes the new spelling.
			const std::string n = to.substr(to.find_last_of('/') + 1);
			target = a.host.substr(0, a.host.find_last_of('/') + 1) + n;
			targetKey = a.key.substr(0, a.key.find_last_of('/') + 1) + n;
		}
		if (how == 1) {
			// The old entry's removal reached the card, the new one did not:
			// the data is in a lost chain (a disk check finds it).
			hostMkdirs(base_ + "/lost");
			const std::string lost = base_ + "/lost/" + std::to_string(++st_.lostCount) + "-" + nameOf(from);
			if (::rename(a.host.c_str(), lost.c_str()) != 0) return Err::Failed;
			forget(a.key);
			save();
			return Err::Ok;
		}
		if (how == 2) {
			// Both entries on the card, one chain: a hard link.
			// One entry in two spellings cannot be split on a FAT card (nor on a Mac's disk; on Linux it could).
			if (sameEntry || hostIsDir(a.host) || ::link(a.host.c_str(), target.c_str()) != 0) return Err::Failed;
			if (st_.hidden.count(a.key)) st_.hidden.insert(targetKey);
			save();
			return Err::Ok;
		}
		if (sameEntry && a.host != target) {
			// Two steps so a case-insensitive host file system takes the new case.
			const std::string mid = target + ".case-tmp";
			if (::rename(a.host.c_str(), mid.c_str()) != 0 || ::rename(mid.c_str(), target.c_str()) != 0) return Err::Failed;
		} else if (::rename(a.host.c_str(), target.c_str()) != 0) {
			return Err::Failed;
		}
		carry(a.key, targetKey);
		save();
		return Err::Ok;
	}
	Err remove(const std::string &path) override { return removeAs(path, false); }
	Err removeAs(const std::string &path, bool torn) {
		if (st_.locked) return Err::Locked;
		Where w;
		if (!resolve(path, w)) return Err::Failed;
		if (!w.exists) return Err::Missing;
		if (hostIsDir(w.host)) return Err::Failed;
		struct stat st;
		if (lstat(w.host.c_str(), &st) != 0) return Err::Failed;
		if (torn) {
			// The FAT's free reached the card, the entry's removal did not.
			st_.dangling.insert(w.key);
			save();
			return Err::Ok;
		}
		if (st.st_nlink > 1 && st.st_size > 0) {
			// f_unlink frees the whole chain - which another name still uses.
			const std::string junk(std::string(CorruptMark) + std::string((size_t)st.st_size, '!'));
			FILE *f = std::fopen(w.host.c_str(), "r+b");
			if (f) {
				std::fwrite(junk.data(), 1, (size_t)st.st_size, f);
				std::fclose(f);
			}
		}
		if (::unlink(w.host.c_str()) != 0) return Err::Failed;
		forget(w.key);
		save();
		return Err::Ok;
	}
	Err setHidden(const std::string &path, bool hidden) override {
		if (st_.locked) return Err::Locked;
		Where w;
		if (!resolve(path, w)) return Err::Failed;
		if (!w.exists) return Err::Missing;
		if (hidden) st_.hidden.insert(w.key);
		else st_.hidden.erase(w.key);
		save();
		return Err::Ok;
	}
	Err create(const std::string &path, const std::string &bytes) override { return createAs(path, bytes, 0); }
	// how: 0 whole, 1 half the bytes, 2 entry on the card before its data (garbage).
	Err createAs(const std::string &path, const std::string &bytes, int how) {
		if (st_.locked) return Err::Locked;
		Where w;
		if (!resolve(path, w)) return Err::Failed;
		if (w.exists) return Err::Exists;
		if (!w.parentExists) return Err::Missing;
		if (st_.freeBytes < bytes.size()) return Err::Full;
		// A new file takes the first free clusters - including any a cut-off
		// removal freed while its entry stayed. That entry now points at this
		// file's data: link it to this inode.
		std::string reused;
		if (!st_.dangling.empty()) {
			reused = *st_.dangling.begin();
			st_.dangling.erase(st_.dangling.begin());
		}
		std::string data = bytes;
		if (how == 1) data = bytes.substr(0, bytes.size() / 2);
		if (how == 2) data = std::string(bytes.size(), '#');
		if (!reused.empty()) {
			Where r;
			if (resolve(reused, r) && r.exists) {
				if (::link(r.host.c_str(), w.host.c_str()) != 0) return Err::Failed;
				FILE *f = std::fopen(w.host.c_str(), "r+b");
				if (!f) return Err::Failed;
				std::fwrite(data.data(), 1, data.size(), f);
				std::fflush(f);
				ftruncate(fileno(f), (off_t)data.size());
				std::fclose(f);
				save();
				return Err::Ok;
			}
		}
		const int fd = ::open(w.host.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0666);
		if (fd < 0) return Err::Failed;
		const bool ok = ::write(fd, data.data(), data.size()) == (ssize_t)data.size();
		fsync(fd);
		::close(fd);
		save();
		return ok ? Err::Ok : Err::Failed;
	}
	Err overwrite(const std::string &path, uint32_t offset, const std::string &bytes) override { return overwriteAs(path, offset, bytes, false); }
	Err overwriteAs(const std::string &path, uint32_t offset, const std::string &bytes, bool half) {
		if (st_.locked) return Err::Locked;
		Where w;
		if (!resolve(path, w)) return Err::Failed;
		if (!w.exists) return Err::Missing;
		const int fd = ::open(w.host.c_str(), O_RDWR);
		if (fd < 0) return Err::Failed;
		const std::string data = half ? bytes.substr(0, bytes.size() / 2) : bytes;
		const bool ok = pwrite(fd, data.data(), data.size(), (off_t)offset) == (ssize_t)data.size();
		fsync(fd);
		::close(fd);
		return ok ? Err::Ok : Err::Failed;
	}

private:
	void forget(const std::string &key) {
		for (std::set<std::string> *s : {&st_.hidden, &st_.unsafe, &st_.dangling})
			for (auto it = s->begin(); it != s->end();) {
				if (*it == key || it->compare(0, key.size() + 1, key + "/") == 0) it = s->erase(it);
				else ++it;
			}
	}
	void carry(const std::string &from, const std::string &to) {
		for (std::set<std::string> *s : {&st_.hidden, &st_.unsafe, &st_.dangling}) {
			std::vector<std::string> moved;
			for (auto it = s->begin(); it != s->end();) {
				if (*it == from) {
					moved.push_back(to);
					it = s->erase(it);
				} else if (it->compare(0, from.size() + 1, from + "/") == 0) {
					moved.push_back(to + it->substr(from.size()));
					it = s->erase(it);
				} else {
					++it;
				}
			}
			s->insert(moved.begin(), moved.end());
		}
	}
	void load() {
		const std::string text = hostRead(base_ + "/sim.state");
		size_t i = 0;
		while (i < text.size()) {
			const size_t nl = text.find('\n', i);
			const std::string line = text.substr(i, nl == std::string::npos ? std::string::npos : nl - i);
			i = nl == std::string::npos ? text.size() : nl + 1;
			if (line.size() < 2) continue;
			const std::string v = line.substr(2);
			switch (line[0]) {
			case 'H': st_.hidden.insert(v); break;
			case 'U': st_.unsafe.insert(v); break;
			case 'D': st_.dangling.insert(v); break;
			case 'F': st_.freeBytes = std::strtoull(v.c_str(), nullptr, 10); break;
			case 'K': st_.locked = v == "1"; break;
			case 'L': st_.lostCount = std::atoi(v.c_str()); break;
			}
		}
	}
	void save() {
		folds_.clear();
		std::string text;
		for (const std::string &h : st_.hidden) text += "H " + h + "\n";
		for (const std::string &u : st_.unsafe) text += "U " + u + "\n";
		for (const std::string &d : st_.dangling) text += "D " + d + "\n";
		text += "F " + std::to_string(st_.freeBytes) + "\n";
		text += std::string("K ") + (st_.locked ? "1" : "0") + "\n";
		text += "L " + std::to_string(st_.lostCount) + "\n";
		hostWrite(base_ + "/sim.state", text);
	}

	std::string base_;
	SimState st_;
	std::map<std::string, std::map<std::string, std::string>> folds_;   // folder -> folded name -> name; any write forgets it
};

// ------------------------------------------------------------ the power -----
// Cuts the power at one card write. `at` counts every write the operation
// makes (makeDir, removeDir, rename, remove, setHidden, create, overwrite):
//   Before       - that write never happens
//   Half         - a file write: half of its bytes land
//   Neither/Both - a rename cut inside FatFs's final flush (Part 7)
//   Dangling     - a removal whose FAT free landed but not the entry's removal
//   Unlinked     - a new folder whose entry landed before its cluster
//   Garbage      - a new file whose entry landed before its data
// After the cut nothing reaches the card: every call fails, reads too. `failAt`
// instead makes one write fail with a full card and goes on (the undo path).
enum class Cut { None, Before, Half, Neither, Both, Dangling, Unlinked, Garbage };

struct Call {
	char kind;   // 'm' makeDir, 'd' removeDir, 'r' rename, 'x' remove, 'h' setHidden, 'c' create, 'o' overwrite
	std::string a, b;
};

class PowerIo : public Io {
public:
	PowerIo(FatSim &sim, int at = -1, Cut how = Cut::None) : sim_(sim), at_(at), how_(how) {}
	int failAt = -1;
	int failListAt = -1;   // this list() (counted from 0) fails: a card read error
	int lists = 0;
	std::vector<Call> calls;
	bool dead = false, fired = false;

	bool info(const std::string &p, Info &o) override { return !dead && sim_.info(p, o); }
	bool list(const std::string &p, std::vector<DirEntry> &o) override {
		if (dead || lists++ == failListAt) return false;
		return sim_.list(p, o);
	}
	bool read(const std::string &p, std::string &b) override { return !dead && sim_.read(p, b); }
	bool freeBytes(uint64_t &o) override { return !dead && sim_.freeBytes(o); }

	Err makeDir(const std::string &p) override {
		return write('m', p, "", [&](Cut c) { return c == Cut::Unlinked ? sim_.makeDirAs(p, true) : sim_.makeDir(p); });
	}
	Err removeDir(const std::string &p) override {
		return write('d', p, "", [&](Cut) { return sim_.removeDir(p); });
	}
	Err rename(const std::string &a, const std::string &b) override {
		return write('r', a, b, [&](Cut c) { return sim_.renameAs(a, b, c == Cut::Neither ? 1 : c == Cut::Both ? 2 : 0); });
	}
	Err remove(const std::string &p) override {
		return write('x', p, "", [&](Cut c) { return sim_.removeAs(p, c == Cut::Dangling); });
	}
	Err setHidden(const std::string &p, bool h) override {
		return write('h', p, "", [&](Cut) { return sim_.setHidden(p, h); });
	}
	Err create(const std::string &p, const std::string &bytes) override {
		return write('c', p, "", [&](Cut c) { return sim_.createAs(p, bytes, c == Cut::Half ? 1 : c == Cut::Garbage ? 2 : 0); });
	}
	Err overwrite(const std::string &p, uint32_t off, const std::string &bytes) override {
		return write('o', p, "", [&](Cut c) { return sim_.overwriteAs(p, off, bytes, c == Cut::Half); });
	}

private:
	template <class F>
	Err write(char kind, const std::string &a, const std::string &b, F f) {
		if (dead) return Err::Failed;
		const int k = (int)calls.size();
		calls.push_back({kind, a, b});
		if (k == failAt) return Err::Full;
		if (k != at_ || how_ == Cut::None) return f(Cut::None);
		fired = true;
		dead = true;
		if (how_ == Cut::Before) return Err::Failed;
		f(how_);   // the torn or half write lands, then the power is gone
		return Err::Failed;
	}
	FatSim &sim_;
	int at_;
	Cut how_;
};

// Which cuts a write can take.
static std::vector<Cut> cutsFor(char kind, bool level2) {
	if (!level2) {
		if (kind == 'c' || kind == 'o') return {Cut::Before, Cut::Half};
		return {Cut::Before};
	}
	switch (kind) {
	case 'r': return {Cut::Neither, Cut::Both};
	case 'x': return {Cut::Dangling};
	case 'm': return {Cut::Unlinked};
	case 'c': return {Cut::Garbage};
	default: return {};
	}
}
static const char *cutName(Cut c) {
	switch (c) {
	case Cut::None: return "none";
	case Cut::Before: return "before";
	case Cut::Half: return "half";
	case Cut::Neither: return "rename-neither";
	case Cut::Both: return "rename-both";
	case Cut::Dangling: return "remove-dangling";
	case Cut::Unlinked: return "mkdir-unlinked";
	case Cut::Garbage: return "create-garbage";
	}
	return "?";
}

// ------------------------------------------------------------ snapshots -----
struct Node {
	bool dir = false;
	bool hidden = false;
	std::string content;
	bool operator==(const Node &o) const { return dir == o.dir && hidden == o.hidden && content == o.content; }
};
typedef std::map<std::string, Node> Tree;

static const std::string JournalKey = "sd:/_nds/TWiLightMenu/nav-fileops.jnl";
static const std::string ListKey = "sd:/_nds/TWiLightMenu/nav-deleted.jnl";

static void walk(const std::string &host, const std::string &key, const SimState &st, Tree &t) {
	for (const std::string &n : hostList(host)) {
		const std::string h = host + "/" + n, k = key + "/" + n;
		Node node;
		node.dir = hostIsDir(h);
		node.hidden = st.hidden.count(k) > 0;
		if (!node.dir) node.content = hostRead(h);
		if (k != JournalKey && k != ListKey) t[k] = node;
		if (node.dir) walk(h, k, st, t);
	}
}
static Tree snapshot(const std::string &base) {
	FatSim sim(base);
	Tree t;
	walk(base + "/card-sd", "sd:", sim.state(), t);
	// The list of deleted games by what it says, not by its bytes.
	DeletedList list(sim, "sd:");
	Node said;
	if (list.read())
		for (const DeletedGame &g : list.games()) said.content += g.name() + " from " + g.home + " size " + std::to_string(g.size) + "\n";
	if (!said.content.empty()) t[ListKey] = said;
	return t;
}
static std::string firstDifference(const Tree &a, const Tree &b) {
	for (const auto &kv : a) {
		auto it = b.find(kv.first);
		if (it == b.end()) return "only in the first: " + kv.first;
		if (!(it->second == kv.second)) return "differs: " + kv.first;
	}
	for (const auto &kv : b)
		if (!a.count(kv.first)) return "only in the second: " + kv.first;
	return "";
}
// Every tagged file's content, counted: on the card, and in lost chains.
static std::map<std::string, int> census(const std::string &base, const Tree &t) {
	std::map<std::string, int> c;
	for (const auto &kv : t)
		if (!kv.second.dir && (kv.second.content.compare(0, 4, "ROM:") == 0 || kv.second.content.compare(0, 5, "SAVE:") == 0 ||
		                       kv.second.content.compare(0, 5, "FILE:") == 0))
			++c[kv.second.content];
	std::function<void(const std::string &)> lost = [&](const std::string &h) {
		for (const std::string &n : hostList(h)) {
			const std::string p = h + "/" + n;
			if (hostIsDir(p)) {
				lost(p);
				continue;
			}
			const std::string content = hostRead(p);
			if (!content.empty()) ++c[content];
		}
	};
	lost(base + "/lost");
	return c;
}
static bool anyCorrupt(const Tree &t) {
	for (const auto &kv : t)
		if (!kv.second.dir && kv.second.content.find(CorruptMark) != std::string::npos) return true;
	return false;
}
// "SAVE:<game>:<sub>:<name>" sits in <game's folder>/<sub>.
static bool savesWithGames(const Tree &t, std::string *why = nullptr) {
	std::map<std::string, std::string> gameFolder;
	for (const auto &kv : t)
		if (!kv.second.dir && kv.second.content.compare(0, 4, "ROM:") == 0 && !within(kv.first, "sd:/Deleted")) gameFolder[kv.second.content.substr(4)] = parentOf(kv.first);
	for (const auto &kv : t) {
		const std::string &c = kv.second.content;
		if (kv.second.dir || c.compare(0, 5, "SAVE:") != 0) continue;
		const size_t a = c.find(':', 5), b = c.find(':', a + 1);
		const std::string game = c.substr(5, a - 5), sub = c.substr(a + 1, b - a - 1);
		auto it = gameFolder.find(game);
		if (it == gameFolder.end()) continue;   // a kept save whose game is gone
		const std::string want = sub.empty() ? it->second : join(it->second, sub);
		if (!sameName(parentOf(kv.first), want)) {
			if (why) *why = kv.first + " is not beside its game in " + it->second;
			return false;
		}
	}
	return true;
}
static bool unsafeFoldersEmpty(const std::string &base) {
	FatSim sim(base);
	for (const std::string &u : sim.state().unsafe) {
		std::vector<DirEntry> list;
		if (sim.list(u, list) && !list.empty()) return false;
	}
	return true;
}
// The journal holds no open operation.
static bool journalClosed(const std::string &base) {
	FatSim sim(base);
	Journal j(sim, "sd:");
	JournalRecord rec;
	bool any = false;
	if (!j.newest(rec, any)) return false;
	return !any || rec.payload.empty() || (Phase)(uint8_t)rec.payload[0] == Phase::Done;
}

// ------------------------------------------------------------ .ini helpers --
static std::string host(const std::string &base, const std::string &cardPath) {
	FatSim sim(base);
	FatSim::Where w;
	sim.resolve(cardPath, w);
	return w.host;
}
static IniText iniOf(const std::string &base, const std::string &cardPath) {
	IniText ini;
	ini.parse(hostRead(host(base, cardPath)));
	return ini;
}
static std::string iniGet(const std::string &base, const std::string &cardPath, const std::string &section, const std::string &item) {
	std::string v;
	iniOf(base, cardPath).get(section, item, v);
	return v;
}
// What the REAL order store answers for a folder, reading the file the notes wrote.
static std::vector<std::string> storeOrder(const std::string &base, const std::string &folder) {
	NavFolderOrder::Store store;
	store.setPath(host(base, "sd:/_nds/TWiLightMenu/extras/gameorder.ini"));
	std::vector<std::string> names;
	store.get(folder, names);
	return names;
}
static std::vector<std::string> V(std::initializer_list<const char *> l) {
	std::vector<std::string> v;
	for (const char *s : l) v.push_back(s);
	return v;
}

// ------------------------------------------------------------ the cards -----
// The menu leaves settings.ini to TWLSettings (NoteFiles); the test gives it to
// FileNotes too, to prove the rewrite that followSetting() does in the menu.
static NoteFiles testFiles() {
	NoteFiles f = NoteFiles::on("sd:");
	f.settings = "sd:/_nds/TWiLightMenu/settings.ini";
	return f;
}
static NoteFiles Files = testFiles();

static Context menuContext() {
	Context ctx;
	ctx.gameExtensions = V({".nds", ".dsi", ".gba", ".gb", ".gbc", ".nes", ".sfc"});
	ctx.files = Files;
	return ctx;
}

static void put(const std::string &base, const std::string &cardPath, const std::string &content) {
	hostWrite(base + "/card-sd" + cardPath.substr(3), content);
}
static void dir(const std::string &base, const std::string &cardPath) { hostMkdirs(base + "/card-sd" + cardPath.substr(3)); }
static void hide(const std::string &base, const std::string &cardPath) {
	FatSim sim(base);
	sim.state().hidden.insert(cardPath);
	sim.persist();
}

static std::string recentIni(const std::vector<std::string> &paths, const std::string &browse) {
	std::string s = "[RECENT]\r\n";
	for (int i = 0; i < 20; ++i) s += std::to_string(i) + " = " + (i < (int)paths.size() ? paths[i] : "") + "\r\n";
	s += "\r\n[BROWSE]\r\nFOLDER_SD = " + browse + "\r\n";
	return s;
}

// The card every scenario starts from, with `extra` laid on top.
static void standardCard(const std::string &base) {
	hostRemoveTree(base);
	hostMkdirs(base + "/card-sd");
	hostMkdirs(base + "/card-fat");
	const std::string n = "sd:/roms/nds";
	put(base, n + "/Mario Kart DS.nds", "ROM:mk");
	put(base, n + "/Mario Kart DS.srm", "SAVE:mk::Mario Kart DS.srm");
	put(base, n + "/._Mario Kart DS.nds", "SAVE:mk::._Mario Kart DS.nds");
	put(base, n + "/saves/Mario Kart DS.sav", "SAVE:mk:saves:Mario Kart DS.sav");
	put(base, n + "/saves/Mario Kart DS.sav1", "SAVE:mk:saves:Mario Kart DS.sav1");
	put(base, n + "/ramdisks/Mario Kart DS.img", "SAVE:mk:ramdisks:Mario Kart DS.img");
	put(base, n + "/Zelda.nds", "ROM:zelda");
	put(base, n + "/saves/Zelda.sav", "SAVE:zelda:saves:Zelda.sav");
	put(base, n + "/Pokemon Black Version.nds", "ROM:pkb");
	put(base, n + "/saves/Pokemon Black Version.sav", "SAVE:pkb:saves:Pokemon Black Version.sav");
	put(base, n + "/Pokemon White Version.nds", "ROM:pkw");
	put(base, n + "/saves/Pokemon White Version.sav", "SAVE:pkw:saves:Pokemon White Version.sav");
	put(base, n + "/readme.txt", "FILE:readme");
	put(base, n + "/RPGs/Chrono Trigger.nds", "ROM:ct");
	put(base, n + "/RPGs/saves/Chrono Trigger.sav", "SAVE:ct:saves:Chrono Trigger.sav");
	put(base, n + "/RPGs/Secret.nds", "ROM:secret");
	put(base, n + "/RPGs/saves/Old Game.sav", "SAVE:gone:saves:Old Game.sav");
	put(base, n + "/RPGs/notes.txt", "FILE:notes");
	dir(base, n + "/Racing");
	dir(base, n + "/Old/saves");
	put(base, n + "/Old/._ghost.nds", "FILE:junk");
	hide(base, n + "/RPGs/Secret.nds");
	const std::string t = "sd:/_nds/TWiLightMenu";
	put(base, t + "/extras/gameorder.ini",
	    "[ORDER]\r\nsd:/roms/nds = RPGs:Mario Kart DS.nds:Zelda.nds:Pokemon Black Version.nds:Pokemon White Version.nds:Racing\r\n"
	    "sd:/roms/nds/RPGs = Secret.nds:Chrono Trigger.nds\r\nsd:/roms/nds/RPGs/Deep = x.nds\r\nsd:/roms/gba = z.gba\r\n");
	put(base, t + "/nav-library.ini",
	    recentIni(V({"sd:/roms/nds/Mario Kart DS.nds", "sd:/roms/nds/RPGs/Chrono Trigger.nds", "sd:/roms/nds/Zelda.nds"}), "sd:/roms/nds/RPGs"));
	put(base, t + "/settings.ini",
	    "[SRLOADER]\r\nROM_FOLDER = sd:/roms/nds/RPGs\r\nINITIAL_ROM_FOLDER = null\r\nROM_PATH = sd:/roms/nds/RPGs/Chrono Trigger.nds\r\n"
	    "SECONDARY_ROM_PATH = \r\nTHEME = 0\r\n");
	put(base, t + "/extras/recentlyplayed.ini", "[RECENT]\r\nsd:/roms/nds = Mario Kart DS.nds:Zelda.nds\r\nsd:/roms/nds/RPGs = Chrono Trigger.nds\r\n");
	put(base, t + "/extras/timesplayed.ini",
	    "[sd:/roms/nds]\r\nMario Kart DS.nds = 12\r\nZelda.nds = 3\r\n\r\n[sd:/roms/nds/RPGs]\r\nChrono Trigger.nds = 40\r\n");
}

// ------------------------------------------------------------ scenarios -----
struct Scenario {
	std::string name;
	std::function<void(const std::string &)> setup;
	std::function<Result(Io &, Notes &, const Context &)> op;
	std::function<void(const std::string &)> verify;   // checks on the finished card
	bool nested = true;                                // also cut recovery at each of its writes
	int nestedEvery = 1;                               // ... after every Nth write of the operation
	int failAt = -1;                                   // make this write fail (the undo path)
	Result::Kind want = Result::Done;
};

static std::function<Outcome(const Plan &)> planNext(Io &io, const Context &ctx) {
	return [&io, &ctx](const Plan &p) {
		Planner planner(io, ctx);
		return planner.moveAllOut(p.to, nameOf(p.from), p.insideOrder);
	};
}

static Result runPlan(Io &io, Notes &notes, const Outcome &o) {
	if (o.refusal) {
		Result r;
		r.kind = Result::Refused;
		r.refusal = o.refusal;
		return r;
	}
	Runner run(io, notes);
	return run.run(o.plan);
}

static std::vector<Scenario> scenarios() {
	std::vector<Scenario> s;
	const std::string n = "sd:/roms/nds";

	s.push_back({"move a game into a folder", standardCard,
	             [n](Io &io, Notes &notes, const Context &ctx) {
		             Planner p(io, ctx);
		             return runPlan(io, notes, p.move(n, "Mario Kart DS.nds", n + "/RPGs"));
	             },
	             [n](const std::string &base) {
		             const Tree t = snapshot(base);
		             check(t.count(n + "/RPGs/Mario Kart DS.nds") && t.count(n + "/RPGs/saves/Mario Kart DS.sav") &&
		                       t.count(n + "/RPGs/saves/Mario Kart DS.sav1") && t.count(n + "/RPGs/ramdisks/Mario Kart DS.img") &&
		                       t.count(n + "/RPGs/Mario Kart DS.srm") && t.count(n + "/RPGs/._Mario Kart DS.nds"),
		                   "move in: the game, both save slots, its RAM disk, its emulator save and its macOS sidecar are in RPGs");
		             check(!t.count(n + "/Mario Kart DS.nds") && !t.count(n + "/saves/Mario Kart DS.sav") && !t.count(n + "/Mario Kart DS.srm"),
		                   "move in: nothing of it is left behind");
		             check(storeOrder(base, n) == V({"RPGs", "Zelda.nds", "Pokemon Black Version.nds", "Pokemon White Version.nds", "Racing"}),
		                   "move in: the real order store no longer has it in the old folder's order");
		             check(storeOrder(base, n + "/RPGs") == V({"Secret.nds", "Chrono Trigger.nds", "Mario Kart DS.nds"}),
		                   "move in: the real order store has it at the end of RPGs' hand-made order");
		             check(iniGet(base, Files.library, "RECENT", "0") == n + "/RPGs/Mario Kart DS.nds", "move in: Recent follows it");
		             check(iniGet(base, Files.recentlyPlayed, "RECENT", n) == "Zelda.nds" &&
		                       iniGet(base, Files.recentlyPlayed, "RECENT", n + "/RPGs") == "Chrono Trigger.nds:Mario Kart DS.nds",
		                   "move in: its recently-played line follows it");
		             check(iniGet(base, Files.timesPlayed, n + "/RPGs", "Mario Kart DS.nds") == "12" &&
		                       iniGet(base, Files.timesPlayed, n, "Mario Kart DS.nds").empty(),
		                   "move in: its play count follows it");
	             }});

	s.push_back({"lift a game to the parent (UP) and drop it in place", standardCard,
	             [n](Io &io, Notes &notes, const Context &ctx) {
		             Planner p(io, ctx);
		             return runPlan(io, notes,
		                            p.move(n + "/RPGs", "Chrono Trigger.nds", n,
		                                   V({"RPGs", "Chrono Trigger.nds", "Mario Kart DS.nds", "Zelda.nds", "Pokemon Black Version.nds",
		                                      "Pokemon White Version.nds", "Racing"})));
	             },
	             [n](const std::string &base) {
		             const Tree t = snapshot(base);
		             check(t.count(n + "/Chrono Trigger.nds") && t.count(n + "/saves/Chrono Trigger.sav"), "move up: game and save are in the parent");
		             check(storeOrder(base, n) == V({"RPGs", "Chrono Trigger.nds", "Mario Kart DS.nds", "Zelda.nds", "Pokemon Black Version.nds",
		                                             "Pokemon White Version.nds", "Racing"}),
		                   "move up: the parent's hand-made order is the row as dropped (real order store)");
		             check(storeOrder(base, n + "/RPGs") == V({"Secret.nds"}), "move up: the folder's order keeps only what is still in it");
		             check(iniGet(base, Files.settings, "SRLOADER", "ROM_PATH") == n + "/Chrono Trigger.nds",
		                   "move up: the last-played path follows it (the title app's autoboot finds it)");
		             check(iniGet(base, Files.library, "RECENT", "1") == n + "/Chrono Trigger.nds", "move up: Recent follows it");
	             }});

	s.push_back({"move a folder into another folder", standardCard,
	             [n](Io &io, Notes &notes, const Context &ctx) {
		             Planner p(io, ctx);
		             return runPlan(io, notes, p.move(n, "RPGs", n + "/Racing"));
	             },
	             [n](const std::string &base) {
		             const Tree t = snapshot(base);
		             const std::string r = n + "/Racing/RPGs";
		             check(t.count(r + "/Chrono Trigger.nds") && t.count(r + "/saves/Chrono Trigger.sav") && t.count(r + "/Secret.nds") &&
		                       t.at(r + "/Secret.nds").hidden,
		                   "move folder: its games, their saves and its hidden game (still hidden) came with it");
		             check(storeOrder(base, r) == V({"Secret.nds", "Chrono Trigger.nds"}) && storeOrder(base, n + "/RPGs").empty(),
		                   "move folder: its hand-made order moved to its new path (real order store)");
		             check(storeOrder(base, r + "/Deep") == V({"x.nds"}), "move folder: orders of folders inside it moved too");
		             check(storeOrder(base, "sd:/roms/gba") == V({"z.gba"}), "move folder: other folders' orders untouched");
		             check(iniGet(base, Files.library, "RECENT", "1") == r + "/Chrono Trigger.nds" &&
		                       iniGet(base, Files.library, "BROWSE", "FOLDER_SD") == r,
		                   "move folder: Recent and the remembered Browse folder follow it");
		             check(iniGet(base, Files.settings, "SRLOADER", "ROM_FOLDER") == r &&
		                       iniGet(base, Files.settings, "SRLOADER", "ROM_PATH") == r + "/Chrono Trigger.nds",
		                   "move folder: the settings' folder and last-played path follow it");
		             check(iniGet(base, Files.timesPlayed, r, "Chrono Trigger.nds") == "40" &&
		                       iniGet(base, Files.recentlyPlayed, "RECENT", r) == "Chrono Trigger.nds",
		                   "move folder: its play history follows it");
	             }});

	s.push_back({"drop a game onto another game", standardCard,
	             [n](Io &io, Notes &notes, const Context &ctx) {
		             Planner p(io, ctx);
		             return runPlan(io, notes, p.dropCreate(n, "Pokemon White Version.nds", "Pokemon Black Version.nds", "Pokemon White Version",
		                                                    "Pokemon Black Version"));
	             },
	             [n](const std::string &base) {
		             const Tree t = snapshot(base);
		             const std::string f = n + "/Pokemon";
		             check(t.count(f + "/Pokemon Black Version.nds") && t.count(f + "/Pokemon White Version.nds") &&
		                       t.count(f + "/saves/Pokemon Black Version.sav") && t.count(f + "/saves/Pokemon White Version.sav"),
		                   "drop to create: a folder named after what the titles share (\"Pokemon\") holds both games and their saves");
		             check(storeOrder(base, n) == V({"RPGs", "Mario Kart DS.nds", "Zelda.nds", "Pokemon", "Racing"}),
		                   "drop to create: the new folder takes the target's place in the row's hand-made order");
		             check(storeOrder(base, f) == V({"Pokemon Black Version.nds", "Pokemon White Version.nds"}),
		                   "drop to create: inside, the target comes first and the dropped game second");
	             }});

	s.push_back({"make a folder from the menu",
	             [n](const std::string &base) {
		             standardCard(base);
		             dir(base, n + "/New folder");
		             dir(base, n + "/new folder 2");
	             },
	             [n](Io &io, Notes &notes, const Context &ctx) {
		             Planner p(io, ctx);
		             return runPlan(io, notes,
		                            p.createFolder(n, V({"RPGs", "Mario Kart DS.nds", "Zelda.nds", "Pokemon Black Version.nds",
		                                                 "Pokemon White Version.nds", "Racing"}), 1));
	             },
	             [n](const std::string &base) {
		             const Tree t = snapshot(base);
		             check(t.count(n + "/New folder 3") && t.at(n + "/New folder 3").dir,
		                   "new folder: named automatically past \"New folder\" and \"new folder 2\" (names clash without case)");
		             check(storeOrder(base, n)[1] == "New folder 3", "new folder: it sits where it was made in the hand-made order");
	             }});

	s.push_back({"delete a game", standardCard,
	             [n](Io &io, Notes &notes, const Context &ctx) {
		             Planner p(io, ctx);
		             return runPlan(io, notes, p.deleteGame(n, "Zelda.nds"));
	             },
	             [n](const std::string &base) {
		             const Tree t = snapshot(base);
		             check(!t.count(n + "/Zelda.nds") && t.count(n + "/saves/Zelda.sav") && t.at(n + "/saves/Zelda.sav").content == "SAVE:zelda:saves:Zelda.sav",
		                   "delete game (decision 9): the game is gone, its save stays");
		             check(iniGet(base, Files.library, "RECENT", "2").empty() && iniGet(base, Files.library, "RECENT", "1") == n + "/RPGs/Chrono Trigger.nds",
		                   "delete game: it is out of Recent, the rest keep their order");
		             check(storeOrder(base, n) == V({"RPGs", "Mario Kart DS.nds", "Pokemon Black Version.nds", "Pokemon White Version.nds", "Racing"}),
		                   "delete game: it is out of the hand-made order");
	             }});

	s.push_back({"delete an empty folder", standardCard,
	             [n](Io &io, Notes &notes, const Context &ctx) {
		             Planner p(io, ctx);
		             return runPlan(io, notes, p.deleteFolder(n, "Old"));
	             },
	             [n](const std::string &base) {
		             const Tree t = snapshot(base);
		             check(!t.count(n + "/Old"), "delete empty folder: gone, with its empty saves folder and the macOS leftover of a file no longer there");
	             }});

	s.push_back({"move everything out", standardCard,
	             [n](Io &io, Notes &notes, const Context &ctx) {
		             return moveAllOutAll(io, notes, ctx, n, "RPGs", V({"Secret.nds", "Chrono Trigger.nds"}));
	             },
	             [n](const std::string &base) {
		             const Tree t = snapshot(base);
		             check(!t.count(n + "/RPGs"), "move everything out: the folder is gone");
		             check(t.count(n + "/Chrono Trigger.nds") && t.count(n + "/saves/Chrono Trigger.sav") && t.count(n + "/Secret.nds") &&
		                       t.at(n + "/Secret.nds").hidden && t.count(n + "/notes.txt") && t.count(n + "/saves/Old Game.sav"),
		                   "move everything out: its games (the hidden one still hidden), their saves, a kept save and a loose file are in the parent");
		             check(storeOrder(base, n) == V({"Secret.nds", "Chrono Trigger.nds", "Mario Kart DS.nds", "Zelda.nds", "Pokemon Black Version.nds",
		                                             "Pokemon White Version.nds", "Racing"}),
		                   "move everything out: its games take the folder's place in the parent's hand-made order");
		             check(storeOrder(base, n + "/RPGs").empty() && storeOrder(base, n + "/Deep") == V({"x.nds"}),
		                   "move everything out: the folder's own order is gone; a folder inside it keeps its order at its new path");
		             check(iniGet(base, Files.settings, "SRLOADER", "ROM_FOLDER") == n && iniGet(base, Files.library, "BROWSE", "FOLDER_SD") == n,
		                   "move everything out: a menu folder that pointed at it now points at the parent");
		             check(iniGet(base, Files.recentlyPlayed, "RECENT", n) == "Mario Kart DS.nds:Zelda.nds:Chrono Trigger.nds" &&
		                       iniGet(base, Files.timesPlayed, n, "Chrono Trigger.nds") == "40",
		                   "move everything out: its play history joins the parent's");
	             }});

	// The big folder's row, newest game first: carried across the journal parts
	// and laid into the parent's hand-made order where the folder stood.
	static std::vector<std::string> bigRow;
	bigRow.clear();
	for (int i = 39; i >= 0; --i) bigRow.push_back("Game number " + std::to_string(i) + " with a longish title.nds");
	s.push_back({"move everything out of a big folder, in parts",
	             [n](const std::string &base) {
		             standardCard(base);
		             for (int i = 0; i < 40; ++i) {
			             const std::string g = "Game number " + std::to_string(i) + " with a longish title";
			             put(base, n + "/Big/" + g + ".nds", "ROM:big" + std::to_string(i));
			             put(base, n + "/Big/saves/" + g + ".sav", "SAVE:big" + std::to_string(i) + ":saves:" + g + ".sav");
		             }
		             put(base, "sd:/_nds/TWiLightMenu/extras/gameorder.ini", "[ORDER]\r\nsd:/roms/nds = Zelda.nds:Big:RPGs\r\n");
	             },
	             [n](Io &io, Notes &notes, const Context &ctx) { return moveAllOutAll(io, notes, ctx, n, "Big", bigRow); },
	             [n](const std::string &base) {
		             const Tree t = snapshot(base);
		             int games = 0;
		             for (const auto &kv : t)
			             if (kv.second.content.compare(0, 7, "ROM:big") == 0 && parentOf(kv.first) == n) ++games;
		             check(games == 40 && !t.count(n + "/Big"), "big folder: all 40 games came out and the folder is gone, over several journal parts");
		             std::vector<std::string> want = {"Zelda.nds"};
		             want.insert(want.end(), bigRow.begin(), bigRow.end());
		             want.push_back("RPGs");
		             check(storeOrder(base, n) == want, "big folder: its row, carried across the parts, takes its place in the parent's hand-made order");
	             },
	             true, 23});

	for(const std::string name:{"Adventure", "rpgs"})
	s.push_back({"rename a folder to "+name, standardCard,
	             [n,name](Io &io,Notes &notes,const Context &ctx) {
		             return runPlan(io,notes,Planner(io,ctx).rename(n,"RPGs",name));
	             },
	             [n,name](const std::string &base) {
		             const auto t=snapshot(base);
		             check(t.count(n+"/"+name+"/Chrono Trigger.nds") &&
		                   t.count(n+"/"+name+"/saves/Chrono Trigger.sav") &&
		                   t.at(n+"/"+name+"/saves/Chrono Trigger.sav").content=="SAVE:ct:saves:Chrono Trigger.sav",
		                   "folder rename: games, saves and nested contents stay byte-identical");
		             check(storeOrder(base,n)[0]==name && storeOrder(base,n+"/"+name)==V({"Secret.nds","Chrono Trigger.nds"}) &&
		                   iniGet(base,Files.library,"RECENT","1")==n+"/"+name+"/Chrono Trigger.nds" &&
		                   iniGet(base,Files.timesPlayed,n+"/"+name,"Chrono Trigger.nds")=="40",
		                   "folder rename: parent/nested order, Recent and play count follow");
		             std::string path=iniGet(base,Files.settingsSource,"SRLOADER","ROM_PATH");
		             std::string folder=iniGet(base,Files.settingsSource,"SRLOADER","ROM_FOLDER");
		             FatSim io(base);FileNotes notes(io,Files);IniText saved;
		             check(notes.settle()==Err::Ok && notes.readSettingsFollow(saved)==Err::Ok,"settings recovery record reads after reboot");
		             FileNotes::followSavedSetting(saved,"ROM_PATH",path);
		             FileNotes::followSavedSetting(saved,"ROM_FOLDER",folder);
		             check(path==n+"/"+name+"/Chrono Trigger.nds" && folder==n+"/"+name,
		                   "folder rename: settings follow even after Done before deferred save");
	             }});

	// A folder's own picture lies in icons/ under the folder's name.
	const std::string icons = Files.icons;
	auto pictures = [n, icons](const std::string &base) {
		standardCard(base);
		put(base, icons + "/RPGs.png", "FILE:the folder's picture");
		put(base, icons + "/RPGs.bin", "FILE:the folder's banner");
		put(base, icons + "/Zelda.nds.png", "FILE:a game's picture");
		put(base, icons + "/Racing.png", "FILE:another folder's picture");
	};
	auto newName = [n](const std::string &folder, const std::string &name, const std::string &to) {
		return [folder, name, to](Io &io, Notes &notes, const Context &ctx) { return runPlan(io, notes, Planner(io, ctx).rename(folder, name, to)); };
	};
	s.push_back({"rename a folder with its own picture", pictures, newName(n, "RPGs", "Adventure"),
	             [n, icons](const std::string &base) {
		             const Tree t = snapshot(base);
		             check(t.count(icons + "/Adventure.png") && t.at(icons + "/Adventure.png").content == "FILE:the folder's picture" &&
		                       t.count(icons + "/Adventure.bin") && t.at(icons + "/Adventure.bin").content == "FILE:the folder's banner" &&
		                       !t.count(icons + "/RPGs.png") && !t.count(icons + "/RPGs.bin") && t.count(n + "/Adventure/Chrono Trigger.nds"),
		                   "folder rename: its own picture goes along");
		             check(t.count(icons + "/Zelda.nds.png") && t.count(icons + "/Racing.png"), "folder rename: nobody else's picture is touched");
	             }});
	s.push_back({"rename a folder to a name that has a picture", [pictures, icons](const std::string &base) {
		             pictures(base);
		             put(base, icons + "/adventure.PNG", "FILE:the new name's picture");
	             }, newName(n, "RPGs", "Adventure"),
	             [n, icons](const std::string &base) {
		             const Tree t = snapshot(base);
		             check(t.count(n + "/Adventure") && t.count(icons + "/adventure.PNG") && t.at(icons + "/adventure.PNG").content == "FILE:the new name's picture" &&
		                       t.count(icons + "/RPGs.png") && t.count(icons + "/RPGs.bin"),
		                   "folder rename: a picture that the new name has already stays, and so does the old one");
	             }});
	for (const bool from : {true, false})
		s.push_back({std::string("rename a folder ") + (from ? "that is called" : "to be called") + " like a game", [n, icons, from](const std::string &base) {
			             standardCard(base);
			             put(base, n + "/Old/" + (from ? "Zelda.nds" : "Links") + "/notes.txt", "FILE:in it");
			             put(base, icons + "/" + (from ? "Zelda.nds" : "Links") + ".png", "FILE:its picture, or the game's");
		             }, newName(n + "/Old", from ? "Zelda.nds" : "Links", from ? "Links" : "Zelda.nds"),
		             [n, icons, from](const std::string &base) {
			             const Tree t = snapshot(base);
			             check(t.count(n + "/Old/" + (from ? "Links" : "Zelda.nds") + "/notes.txt") && t.count(icons + "/" + (from ? "Zelda.nds" : "Links") + ".png"),
			                   "folder rename: a picture that is every such game's stays with the games");
		             }});
	s.push_back({"rename a folder with its own picture, changing only its case", pictures, newName(n, "RPGs", "rpgs"),
	             [n, icons](const std::string &base) {
		             const Tree t = snapshot(base);
		             check(t.count(n + "/rpgs") && t.count(icons + "/RPGs.png") && t.count(icons + "/RPGs.bin"),
		                   "folder rename: another case finds the same picture");
	             }});
	Scenario noFolder{"a new name for a folder that fails after its picture went", pictures, newName(n, "RPGs", "Adventure"), nullptr};
	noFolder.failAt = 4;   // journal file, intent, banner, picture -> the folder's own rename
	noFolder.want = Result::Undone;
	s.push_back(noFolder);

	s.push_back({"rename a game, changing only its case",
	             [n](const std::string &base) {
		             standardCard(base);
		             put(base, n + "/tetris.nds", "ROM:tetris");
		             put(base, n + "/saves/tetris.sav", "SAVE:tetris:saves:tetris.sav");
	             },
	             [n](Io &io, Notes &notes, const Context &ctx) {
		             Planner p(io, ctx);
		             return runPlan(io, notes, p.rename(n, "tetris.nds", "Tetris.nds"));
	             },
	             [n](const std::string &base) {
		             const Tree t = snapshot(base);
		             check(t.count(n + "/Tetris.nds") && !t.count(n + "/tetris.nds") && t.count(n + "/saves/Tetris.sav"),
		                   "case-only rename: the game and its save take the new case (one entry each, never a clash with itself)");
	             }});

	s.push_back({"rename a game", standardCard,
	             [n](Io &io, Notes &notes, const Context &ctx) {
		             Planner p(io, ctx);
		             return runPlan(io, notes, p.rename(n, "Zelda.nds", "Zelda Phantom Hourglass.nds"));
	             },
	             [n](const std::string &base) {
		             const Tree t = snapshot(base);
		             check(t.count(n + "/Zelda Phantom Hourglass.nds") && t.count(n + "/saves/Zelda Phantom Hourglass.sav"),
		                   "rename: the save takes the new name with the game");
		             check(storeOrder(base, n)[2] == "Zelda Phantom Hourglass.nds" &&
		                       iniGet(base, Files.library, "RECENT", "2") == n + "/Zelda Phantom Hourglass.nds" &&
		                       iniGet(base, Files.timesPlayed, n, "Zelda Phantom Hourglass.nds") == "3",
		                   "rename: its place in the order, Recent and its play count follow the name");
	             }});

	s.push_back({"move a game with a long name",
	             [n](const std::string &base) {
		             standardCard(base);
		             const std::string g(180, 'L');
		             put(base, n + "/" + g + ".nds", "ROM:long");
		             put(base, n + "/saves/" + g + ".sav", "SAVE:long:saves:" + g + ".sav");
	             },
	             [n](Io &io, Notes &notes, const Context &ctx) {
		             Planner p(io, ctx);
		             return runPlan(io, notes, p.move(n, std::string(180, 'L') + ".nds", n + "/RPGs"));
	             },
	             [n](const std::string &base) {
		             const Tree t = snapshot(base);
		             check(t.count(n + "/RPGs/" + std::string(180, 'L') + ".nds") && t.count(n + "/RPGs/saves/" + std::string(180, 'L') + ".sav"),
		                   "long name: a 184-character game moves with its save (path still inside the menu's 255 bytes)");
	             }});

	s.push_back({"hide a game", standardCard,
	             [n](Io &io, Notes &, const Context &) {
		             Result r;
		             const Refusal no = setHiddenChecked(io, n + "/Zelda.nds", true);
		             r.kind = no ? Result::Refused : Result::Done;
		             r.refusal = no;
		             return r;
	             },
	             [n](const std::string &base) {
		             FatSim sim(base);
		             Info i;
		             sim.info(n + "/Zelda.nds", i);
		             check(i.hidden && !recentShows(i, false) && recentShows(i, true),
		                   "hide (decision 12): the game is hidden, Recent leaves it out, and shows it again with hidden files shown");
		             Info mk;
		             sim.info(n + "/Mario Kart DS.nds", mk);
		             check(recentShows(mk, false), "hide: a game that is not hidden stays in Recent");
	             }});

	s.push_back({"make a folder on a card with no order file yet",
	             [n](const std::string &base) {
		             standardCard(base);
		             ::unlink(host(base, "sd:/_nds/TWiLightMenu/extras/gameorder.ini").c_str());
	             },
	             [n](Io &io, Notes &notes, const Context &ctx) {
		             Planner p(io, ctx);
		             return runPlan(io, notes, p.createFolder(n, V({"RPGs", "Zelda.nds"}), 0));
	             },
	             [n](const std::string &base) {
		             check(storeOrder(base, n) == V({"New folder", "RPGs", "Zelda.nds"}),
		                   "first order: the order file is made, and the real order store reads the new folder's place");
	             }});

	// The undo path: a card that fills up half way (a save's rename refused).
	// Deleted: a game goes away, comes back, or goes for good.
	auto away = [](const std::string &base, const std::string &folder, const std::string &game) {
		FatSim sim(base);
		const Context ctx = menuContext();
		FileNotes notes(sim, ctx.files);
		std::vector<std::string> gone;
		return putAway(sim, notes, ctx, folder, game, "", gone);
	};
	auto renamed = [](const std::string &base, const std::string &folder, const std::string &name, const std::string &to) {
		FatSim sim(base);
		const Context ctx = menuContext();
		FileNotes notes(sim, ctx.files);
		Planner p(sim, ctx);
		return runPlan(sim, notes, p.rename(folder, name, to));
	};
	auto putAwayOp = [](const std::string &folder, const std::string &game) {
		return [folder, game](Io &io, Notes &notes, const Context &ctx) {
			std::vector<std::string> gone;
			return putAway(io, notes, ctx, folder, game, "", gone);
		};
	};
	auto putBackOp = [](const std::string &name) {
		return [name](Io &io, Notes &notes, const Context &ctx) {
			Planner p(io, ctx);
			return runPlan(io, notes, p.putBack("sd:", name));
		};
	};
	const std::vector<std::string> wholeRow = V({"RPGs", "Mario Kart DS.nds", "Zelda.nds", "Pokemon Black Version.nds", "Pokemon White Version.nds", "Racing"});
	s.push_back({"Deleted: a game goes away, the first one", standardCard, putAwayOp(n, "Zelda.nds"), [n, wholeRow](const std::string &base) {
		             const Tree t = snapshot(base);
		             check(!t.count(n + "/Zelda.nds") && t.count("sd:/Deleted/Zelda.nds") && t.at("sd:/Deleted/Zelda.nds").content == "ROM:zelda",
		                   "goes away: the game is in Deleted, whole");
		             check(t.count(n + "/saves/Zelda.sav") && t.at(n + "/saves/Zelda.sav").content == "SAVE:zelda:saves:Zelda.sav", "goes away: its save has not moved");
		             check(storeOrder(base, n) == wholeRow && iniGet(base, Files.library, "RECENT", "2") == n + "/Zelda.nds",
		                   "goes away: its place in the row and in Recent waits for it (no such file: nobody shows it)");
	             }});
	s.push_back({"Deleted: a game goes away, its name is taken there",
	             [n, away](const std::string &base) {
		             standardCard(base);
		             away(base, n, "Zelda.nds");
		             put(base, n + "/Zelda.nds", "ROM:zelda-again");
	             },
	             putAwayOp(n, "Zelda.nds"), [n](const std::string &base) {
		             const Tree t = snapshot(base);
		             check(t.at("sd:/Deleted/Zelda.nds").content == "ROM:zelda" && t.count("sd:/Deleted/Zelda (2).nds") &&
		                       t.at("sd:/Deleted/Zelda (2).nds").content == "ROM:zelda-again",
		                   "name taken: both are there, the second as \"Zelda (2).nds\"");
	             }});
	s.push_back({"Deleted: a game comes back",
	             [n, away](const std::string &base) {
		             standardCard(base);
		             away(base, n, "Zelda.nds");
	             },
	             putBackOp("Zelda.nds"), [n](const std::string &base) {
		             Tree now = snapshot(base);
		             now.erase("sd:/Deleted");
		             standardCard(base + "-fresh");
		             const Tree fresh = snapshot(base + "-fresh");
		             hostRemoveTree(base + "-fresh");
		             check(now == fresh, "comes back: the card is what it was before, save, row, Recent and play counts too " + firstDifference(fresh, now));
	             }});
	s.push_back({"Deleted: a game comes back as itself from \"Zelda (2).nds\"",
	             [n, away](const std::string &base) {
		             standardCard(base);
		             away(base, n, "Zelda.nds");
		             put(base, n + "/Zelda.nds", "ROM:zelda-again");
		             away(base, n, "Zelda.nds");
	             },
	             putBackOp("Zelda (2).nds"), [n](const std::string &base) {
		             const Tree t = snapshot(base);
		             check(t.count(n + "/Zelda.nds") && t.at(n + "/Zelda.nds").content == "ROM:zelda-again" && t.count("sd:/Deleted/Zelda.nds"),
		                   "comes back from \"(2)\": under its own name, the older one stays in Deleted");
	             }});
	s.push_back({"Deleted: the folder a deleted game came from gets another name",
	             [n, away](const std::string &base) {
		             standardCard(base);
		             away(base, n + "/RPGs", "Chrono Trigger.nds");
	             },
	             [n](Io &io, Notes &notes, const Context &ctx) {
		             Planner p(io, ctx);
		             return runPlan(io, notes, p.rename(n, "RPGs", "Role games"));
	             },
	             [n](const std::string &base) {
		             const Tree t = snapshot(base);
		             check(t.count(ListKey) && t.at(ListKey).content.find("Chrono Trigger.nds from " + n + "/Role games/Chrono Trigger.nds ") == 0,
		                   "folder renamed: the list knows where the game belongs now");
	             }});
	s.push_back({"Deleted: everything moves out of the folder a deleted game came from",
	             [n, away](const std::string &base) {
		             standardCard(base);
		             away(base, n + "/RPGs", "Chrono Trigger.nds");
	             },
	             [n](Io &io, Notes &notes, const Context &ctx) {
		             Planner p(io, ctx);
		             return runPlan(io, notes, p.moveAllOut(n, "RPGs"));
	             },
	             [n](const std::string &base) {
		             const Tree t = snapshot(base);
		             check(t.count(ListKey) && t.at(ListKey).content.find("Chrono Trigger.nds from " + n + "/Chrono Trigger.nds ") == 0 &&
		                       t.count(n + "/saves/Chrono Trigger.sav"),
		                   "folder emptied: the game belongs where its save went");
	             }});
	s.push_back({"Deleted: a game comes back into a folder that was renamed twice",
	             [n, away, renamed](const std::string &base) {
		             standardCard(base);
		             away(base, n + "/RPGs", "Chrono Trigger.nds");
		             renamed(base, n, "RPGs", "Role games");
		             renamed(base, n, "Role games", "Old ones");
	             },
	             putBackOp("Chrono Trigger.nds"), [n](const std::string &base) {
		             const Tree t = snapshot(base);
		             check(t.count(n + "/Old ones/Chrono Trigger.nds") && t.count(n + "/Old ones/saves/Chrono Trigger.sav") && !t.count(ListKey),
		                   "folder renamed twice: back beside its save, and no older line comes to light");
		             check(storeOrder(base, n + "/Old ones") == V({"Secret.nds", "Chrono Trigger.nds"}), "folder renamed twice: in its place in the row");
	             }});
	s.push_back({"Deleted: the oldest goes for good",
	             [n, away](const std::string &base) {
		             standardCard(base);
		             away(base, n, "Zelda.nds");
		             away(base, n, "Mario Kart DS.nds");
	             },
	             [](Io &io, Notes &notes, const Context &ctx) { return removeOldest(io, notes, ctx, "sd:"); }, [n](const std::string &base) {
		             const Tree t = snapshot(base);
		             check(!t.count("sd:/Deleted/Zelda.nds") && t.count("sd:/Deleted/Mario Kart DS.nds") && t.count(n + "/saves/Zelda.sav"),
		                   "for good: the one deleted first, and only that; its save stays");
		             check(storeOrder(base, n) == V({"RPGs", "Mario Kart DS.nds", "Pokemon Black Version.nds", "Pokemon White Version.nds", "Racing"}) &&
		                       iniGet(base, Files.library, "RECENT", "2").empty() && iniGet(base, Files.library, "RECENT", "0") == n + "/Mario Kart DS.nds",
		                   "for good: now its lines in the row and in Recent go");
	             }});

	Scenario undo{"a move that fails half way puts everything back", standardCard,
	              [n](Io &io, Notes &notes, const Context &ctx) {
		              Planner p(io, ctx);
		              return runPlan(io, notes, p.move(n, "Mario Kart DS.nds", n + "/RPGs"));
	              },
	              [n](const std::string &base) {
		              const Tree t = snapshot(base);
		              check(t.count(n + "/Mario Kart DS.nds") && t.count(n + "/saves/Mario Kart DS.sav") && !t.count(n + "/RPGs/Mario Kart DS.nds"),
		                    "undo: after a failure half way, the game and its saves are back where they were");
	              }};
	undo.failAt = 6;   // journal file, intent, ramdisks folder, game, .srm, sidecar -> the first save's rename
	undo.want = Result::Undone;
	s.push_back(undo);
	return s;
}

// ------------------------------------------------------------ Part 6 / 7 ----
struct KillStats {
	int runs = 0, bad = 0, cuts = 0;
	std::vector<std::string> first;
};

static void note(KillStats &k, const std::string &what) {
	++k.bad;
	if (k.first.size() < 6) k.first.push_back(what);
}

// Boot: recovery on a fresh card view, then everything a boot must leave.
static Recovery boot(const std::string &base, const Context &ctx) {
	FatSim sim(base);
	FileNotes notes(sim, ctx.files);
	return recover(sim, notes, "sd:", planNext(sim, ctx));
}

static bool settledState(const std::string &base, const Context &ctx, const Tree &want, std::string &why) {
	const Tree got = snapshot(base);
	if (!(got == want)) {
		why = firstDifference(want, got);
		return false;
	}
	if (!journalClosed(base)) {
		why = "the journal still holds an open operation";
		return false;
	}
	std::string w;
	if (!savesWithGames(got, &w)) {
		why = w;
		return false;
	}
	// Boot again: nothing left to do, and nothing changes.
	const Recovery again = boot(base, ctx);
	if (again.kind != Recovery::Nothing || !(snapshot(base) == want)) {
		why = "a second boot still found work, or changed the card";
		return false;
	}
	return true;
}

// The menu wrote down that this file's data has two names.
static bool remembersPair(const std::string &base, const std::string &path) {
	FatSim sim(base);
	Info i;
	DeletedList list(sim, "sd:");
	return sim.info(path, i) && list.read() && list.hasTwoNames(i.id);
}

static void powerCuts(const Scenario &s, const std::string &scratch, bool level2) {
	const Context ctx = menuContext();
	const std::string base = scratch + "/run";
	// The operation once, whole: what it does, and every write it makes.
	s.setup(base);
	const Tree before = snapshot(base);
	std::vector<Call> calls;
	Tree after;
	{
		FatSim sim(base);
		PowerIo io(sim);
		io.failAt = s.failAt;
		FileNotes notes(io, ctx.files);
		const Result r = s.op(io, notes, ctx);
		calls = io.calls;
		after = snapshot(base);
		if (!level2) {
			check(r.kind == s.want, s.name + ": runs to " + (s.want == Result::Done ? "done" : "undone") + " (" + std::to_string(calls.size()) + " card writes)");
			if (s.name.find("in parts") != std::string::npos) {
				int records = 0;
				for (const Call &c : calls)
					if (c.kind == 'o' && c.a == JournalKey) ++records;
				check(records >= 4, s.name + ": went in " + std::to_string(records / 2) + " journal parts (a part's intent and its Continue or Done each)");
			}
			if (s.want == Result::Undone) check(after == before, s.name + ": the card is exactly as it was");
			check(journalClosed(base), s.name + ": the journal is closed afterwards");
			std::string why;
			check(savesWithGames(after, &why), s.name + ": every save is beside its game" + (why.empty() ? "" : " (" + why + ")"));
			if (s.verify) s.verify(base);
		}
	}
	// Where the intent reached the card: cuts up to it change nothing. An
	// operation with no journal (hiding: one entry changed in place) has one
	// write, and a cut before it changes nothing either.
	int intent = -1;
	for (size_t i = 0; i < calls.size() && intent < 0; ++i)
		if (calls[i].kind == 'o' && calls[i].a == JournalKey) intent = (int)i;
	if (intent < 0) intent = (int)calls.size() - 1;
	// The undo path: until the Undo record is on the card the journal still
	// says Forward, and a boot FINISHES the move (the owner asked for it);
	// from then on a boot finishes putting it back.
	Tree forward = after;
	int undoRecord = -1;
	if (s.failAt >= 0) {
		s.setup(base);
		{
			FatSim sim(base);
			PowerIo io(sim);
			FileNotes notes(io, ctx.files);
			s.op(io, notes, ctx);
		}
		forward = snapshot(base);
		// The rule, not a discovery: the decision to undo is on the card
		// before the first thing is put back - the very next write.
		undoRecord = s.failAt + 1;
		if (!level2)
			check(undoRecord < (int)calls.size() && calls[undoRecord].kind == 'o' && calls[undoRecord].a == JournalKey,
			      s.name + ": the undo is written down before the first thing is put back");
		after = before;
	}
	auto expected = [&](int at) -> const Tree & {
		if (at <= intent) return before;
		if (s.failAt >= 0 && at <= undoRecord) return forward;
		return after;
	};
	KillStats k;
	for (int at = 0; at < (int)calls.size(); ++at) {
		for (const Cut how : cutsFor(calls[at].kind, level2)) {
			s.setup(base);
			bool fired = false;
			{
				FatSim sim(base);
				PowerIo io(sim, at, how);
				io.failAt = s.failAt;
				FileNotes notes(io, ctx.files);
				s.op(io, notes, ctx);
				fired = io.fired;
			}
			if (!fired) continue;
			++k.cuts;
			const Tree cut = snapshot(base);
			const std::string label = s.name + " / write " + std::to_string(at) + " (" + std::string(1, calls[at].kind) + " " + calls[at].a + ") cut " +
			                          cutName(how);
			const Tree &want = expected(at);
			// What the cut really left, for Part 7: a rename that lost both names
			// or kept both (a folder cannot be hard-linked, so its "both" is a
			// plain cut), judged from the card as a boot would.
			bool anomaly = false;
			if (how == Cut::Neither || how == Cut::Both) {
				FatSim look(base);
				Info a, b;
				look.info(calls[at].a, a);
				look.info(calls[at].b, b);
				// A rename that changes only case names one entry twice: on this
				// (case-insensitive) Mac it cannot be split into two entries, so
				// only its "neither" is modelled.
				if (sameName(calls[at].a, calls[at].b)) anomaly = !a.exists;
				else anomaly = (!a.exists && !b.exists) || (a.exists && b.exists && a.id && a.id == b.id);
			}
			const Recovery rec = boot(base, ctx);
			++k.runs;
			std::string why;
			const bool picture = within(calls[at].a, ctx.files.icons);
			const bool noteFile = !picture && calls[at].a.find("/_nds/TWiLightMenu/") != std::string::npos;
			if (!level2) {
				if (!settledState(base, ctx, want, why)) note(k, label + ": " + why);
				continue;
			}
			// Part 7: cut inside one card call.
			// Nothing the owner kept may be gone: every tagged file of the card
			// before is still on it, or in a lost chain a disk check finds -
			// unless the finished operation itself removes it.
			const std::map<std::string, int> was = census(base, before), meant = census(base, after);
			const Tree got = snapshot(base);
			const std::map<std::string, int> now = census(base, got);
			bool destroyed = anyCorrupt(got);
			for (const auto &kv : was) {
				auto it = now.find(kv.first);
				if (!meant.count(kv.first)) continue;
				if (it == now.end() || it->second < 1) destroyed = true;
			}
			if (destroyed) {
				note(k, label + ": data was destroyed or lost without a trace");
				continue;
			}
			if (!unsafeFoldersEmpty(base)) {
				note(k, label + ": a file went into a folder whose cluster the FAT calls free");
				continue;
			}
			if (anomaly && !noteFile) {
				// A step's rename lost or doubled: reported, and nothing touched.
				if (rec.kind != Recovery::Anomaly) note(k, label + ": recovery did not report the anomaly");
				else if (!(snapshot(base) == cut)) note(k, label + ": recovery changed the card around an anomaly");
				else if (rec.anomaly == State::CrossLinked && !remembersPair(base, calls[at].a)) note(k, label + ": two names for one file, and nobody remembers");
				else if (!journalClosed(base)) note(k, label + ": the journal was left open after an anomaly");
				else if (picture && !cut.count("sd:/roms/nds/RPGs/Chrono Trigger.nds"))
					note(k, label + ": the picture's trouble left the folder without the name its notes have");
				continue;
			}
			if (anomaly && how == Cut::Both && noteFile) {
				// A note file under two names: no removal until a disk check parts them.
				if (rec.kind != Recovery::Unfinished) {
					note(k, label + ": recovery went on over a cross-linked note file");
					continue;
				}
				// The disk check (chkdsk / First Aid): each name gets its own copy.
				std::set<ino_t> seen;
				std::function<void(const std::string &)> part = [&](const std::string &h) {
					for (const std::string &name : hostList(h)) {
						const std::string p = h + "/" + name;
						struct stat st;
						if (lstat(p.c_str(), &st) != 0) continue;
						if (S_ISDIR(st.st_mode)) {
							part(p);
							continue;
						}
						if (st.st_nlink > 1 && !seen.insert(st.st_ino).second) {
							const std::string bytes = hostRead(p);
							unlink(p.c_str());
							hostWrite(p, bytes);
						}
					}
				};
				part(base + "/card-sd");
				boot(base, ctx);
			}
			if (!settledState(base, ctx, want, why)) note(k, label + ": " + why);
		}
		// Recovery cut at each of its own writes (Level 1 only).
		if (!level2 && s.nested && s.failAt < 0 && at > intent && (at - intent) % s.nestedEvery == 0) {
			// How many writes does this recovery make?
			s.setup(base);
			{
				FatSim sim(base);
				PowerIo io(sim, at, Cut::Before);
				io.failAt = s.failAt;
				FileNotes notes(io, ctx.files);
				s.op(io, notes, ctx);
			}
			int recoveryWrites = 0;
			{
				FatSim sim(base);
				PowerIo io(sim);
				FileNotes notes(io, ctx.files);
				recover(io, notes, "sd:", planNext(io, ctx));
				recoveryWrites = (int)io.calls.size();
			}
			for (int j = 0; j < recoveryWrites; ++j)
				for (const Cut how : {Cut::Before, Cut::Half}) {
					s.setup(base);
					{
						FatSim sim(base);
						PowerIo io(sim, at, Cut::Before);
						io.failAt = s.failAt;
						FileNotes notes(io, ctx.files);
						s.op(io, notes, ctx);
					}
					bool fired = false;
					{
						FatSim sim(base);
						PowerIo io(sim, j, how);
						FileNotes notes(io, ctx.files);
						recover(io, notes, "sd:", planNext(io, ctx));
						fired = io.fired;
					}
					if (!fired) continue;
					++k.cuts;
					boot(base, ctx);
					++k.runs;
					std::string why;
					if (!settledState(base, ctx, after, why))
						note(k, s.name + " / write " + std::to_string(at) + " cut, then recovery write " + std::to_string(j) + " cut " + cutName(how) +
						            ": " + why);
				}
		}
	}
	for (const std::string &f : k.first) std::printf("  first failures: %s\n", f.c_str());
	if (level2)
		check(k.bad == 0, s.name + ": " + std::to_string(k.cuts) + " cuts inside a card call - never made worse, anomalies reported, the rest recovered");
	else
		check(k.bad == 0, s.name + ": " + std::to_string(k.cuts) + " power cuts (every write, before and half way, and inside recovery) - each boot leaves the card as it was or as asked");
	totalCuts += k.cuts;
}

// A file swapped in while the power was off (from a computer) where a cut-off
// deletion had not reached yet: recovery must not delete the newcomer.
// The newcomer may begin at the cluster the old one left (samePlace: the same id).
static void swappedWhileOff(const std::string &scratch, bool samePlace) {
	if (!selected("recovery never removes a file that changed")) return;
	const Context ctx = menuContext();
	const std::string base = scratch + "/swapped", n = "sd:/roms/nds";
	standardCard(base);
	int intent = -1;
	{
		FatSim sim(base);
		PowerIo io(sim);
		FileNotes notes(io, ctx.files);
		Planner p(io, ctx);
		runPlan(io, notes, p.deleteGame(n, "Zelda.nds"));
		for (size_t i = 0; i < io.calls.size() && intent < 0; ++i)
			if (io.calls[i].kind == 'o' && io.calls[i].a == JournalKey) intent = (int)i;
	}
	standardCard(base);
	{
		FatSim sim(base);
		PowerIo io(sim, intent + 1, Cut::Before);   // the deletion itself never happens
		FileNotes notes(io, ctx.files);
		Planner p(io, ctx);
		runPlan(io, notes, p.deleteGame(n, "Zelda.nds"));
	}
	const std::string file = host(base, n + "/Zelda.nds");
	struct stat was, is;
	const bool had = ::stat(file.c_str(), &was) == 0;
	if (!samePlace) ::rename(file.c_str(), (scratch + "/swapped-old").c_str());   // kept outside the card, so its id is not free
	put(base, n + "/Zelda.nds", "ROM:zelda-new-and-bigger");
	check(had && ::stat(file.c_str(), &is) == 0 && (was.st_ino == is.st_ino) == samePlace, "the newcomer lies where this case wants it");
	const Recovery rec = boot(base, ctx);
	const Tree t = snapshot(base);
	check(t.count(n + "/Zelda.nds") && t.at(n + "/Zelda.nds").content == "ROM:zelda-new-and-bigger" && rec.kind == Recovery::Anomaly &&
	          rec.anomaly == State::Replaced && journalClosed(base),
	      std::string("recovery never removes a file that changed while the power was off (it says so, and closes the journal)") +
	          (samePlace ? ", on the old one's place" : ""));
	check(say(rec) == "\"Zelda.nds\" was changed, so it wasn't moved.",
	      "the words for it: " + say(rec));
}

// The same in a folder that was just made: it cannot go again with somebody's file in it, and that is no reason to try at every start.
static void blockedInNewFolder(const std::string &scratch) {
	if (!selected("a clash in the new folder while the power is off")) return;
	const Context ctx = menuContext();
	const std::string base = scratch + "/blocked-new", n = "sd:/roms/nds";
	std::string f;
	standardCard(base);
	const Tree before = snapshot(base);
	auto make = [&](Io &io) { FileNotes notes(io, ctx.files); Planner p(io, ctx); runPlan(io, notes, p.dropCreate(n, "Zelda.nds", "Mario Kart DS.nds")); };
	int gameMoved = -1;
	{
		FatSim sim(base);
		PowerIo io(sim);
		make(io);
		for (size_t i = 0; i < io.calls.size() && gameMoved < 0; ++i)
			if (io.calls[i].kind == 'r' && io.calls[i].a == n + "/Zelda.nds") gameMoved = (int)i, f = parentOf(io.calls[i].b);
	}
	standardCard(base);
	{
		FatSim sim(base);
		PowerIo io(sim, gameMoved, Cut::Before);
		make(io);
	}
	put(base, f + "/Zelda.nds", "ROM:zelda-of-somebody");
	const Recovery rec = boot(base, ctx);
	const Tree got = snapshot(base);
	bool stands = got.count(f + "/Zelda.nds") && got.at(f + "/Zelda.nds").content == "ROM:zelda-of-somebody";
	for (const auto &x : before) stands &= got.count(x.first) && got.at(x.first).content == x.second.content;
	check(gameMoved > 0 && stands && rec.kind == Recovery::Undone && journalClosed(base) && boot(base, ctx).kind == Recovery::Nothing,
	      "a clash in the new folder while the power is off: the game is back, the newcomer keeps the folder, the journal is closed (" + std::to_string((int)rec.kind) + ")");
}

static std::vector<std::string> bigRowFor(int games) {
	std::vector<std::string> row;
	for (int i = games - 1; i >= 0; --i) row.push_back("Game number " + std::to_string(i) + " with a longish title.nds");
	return row;
}

// A move cut after the game went; while the power is off something takes the
// place its save was going to. The boot cannot finish, so it undoes: the game
// is back with its saves, the newcomer untouched, the journal closed.
static void blockedWhileOff(const std::string &scratch) {
	if (!selected("a clash that appears while the power is off")) return;
	const Context ctx = menuContext();
	const std::string base = scratch + "/blocked", n = "sd:/roms/nds";
	standardCard(base);
	int gameMoved = -1;
	{
		FatSim sim(base);
		PowerIo io(sim);
		FileNotes notes(io, ctx.files);
		Planner p(io, ctx);
		runPlan(io, notes, p.move(n, "Zelda.nds", n + "/RPGs"));
		for (size_t i = 0; i < io.calls.size() && gameMoved < 0; ++i)
			if (io.calls[i].kind == 'r' && io.calls[i].a == n + "/Zelda.nds") gameMoved = (int)i;
	}
	standardCard(base);
	const Tree before = snapshot(base);
	{
		FatSim sim(base);
		PowerIo io(sim, gameMoved + 1, Cut::Before);
		FileNotes notes(io, ctx.files);
		Planner p(io, ctx);
		runPlan(io, notes, p.move(n, "Zelda.nds", n + "/RPGs"));
	}
	put(base, n + "/RPGs/saves/Zelda.sav", "SAVE:newcomer:saves:Zelda.sav");
	const Recovery rec = boot(base, ctx);
	Tree want = before;
	Node newcomer;
	newcomer.content = "SAVE:newcomer:saves:Zelda.sav";
	want[n + "/RPGs/saves/Zelda.sav"] = newcomer;
	const Tree got = snapshot(base);
	check(rec.kind == Recovery::Undone && got == want && journalClosed(base) && boot(base, ctx).kind == Recovery::Nothing,
	      "a clash that appears while the power is off: the boot undoes the move (game back with its saves, the newcomer untouched)" +
	          std::string(got == want ? "" : " - " + firstDifference(want, got)));
	check(say(rec) == "Your DSi turned off while moving \"Zelda.nds\". It's back where it was.", "the words for it: " + say(rec));
}

// A big "Move everything out" (100 games: about six parts) cut in its first
// part; while the power is off a file with the name of a game in the LAST part
// turns up in the parent. The boot finishes the first part, runs the next ones,
// cannot plan the last, and closes the batch: the rest stays in the folder, the
// owner is told why, the journal is closed - after the parts' own records.
static void batchStopped(const std::string &scratch) {
	if (!selected("a batch that cannot go on")) return;
	const Context ctx = menuContext();
	const std::string base = scratch + "/stopped", n = "sd:/roms/nds";
	auto setup = [&]() {
		standardCard(base);
		for (int i = 0; i < 100; ++i) {
			const std::string g = "Game number " + std::to_string(i) + " with a longish title";
			put(base, n + "/Big/" + g + ".nds", "ROM:big" + std::to_string(i));
			put(base, n + "/Big/saves/" + g + ".sav", "SAVE:big" + std::to_string(i) + ":saves:" + g + ".sav");
		}
	};
	setup();
	int cutAt = -1;
	{
		FatSim sim(base);
		PowerIo io(sim);
		FileNotes notes(io, ctx.files);
		moveAllOutAll(io, notes, ctx, n, "Big", bigRowFor(100));
		int records = 0;
		for (size_t i = 0; i < io.calls.size() && cutAt < 0; ++i)
			if (io.calls[i].kind == 'o' && io.calls[i].a == JournalKey && ++records == 1) cutAt = (int)i + 5;   // inside part 1
	}
	setup();
	{
		FatSim sim(base);
		PowerIo io(sim, cutAt, Cut::Before);
		FileNotes notes(io, ctx.files);
		moveAllOutAll(io, notes, ctx, n, "Big", bigRowFor(100));
	}
	// Game 99 is last in the folder's listing, so it is in the last part.
	put(base, n + "/Game number 99 with a longish title.nds", "FILE:someone else's");
	const Recovery rec = boot(base, ctx);
	const Tree t = snapshot(base);
	std::string why;
	check(rec.kind == Recovery::Stopped && rec.refusal.why == Why::NameTaken && journalClosed(base) && t.count(n + "/Big") &&
	          savesWithGames(t, &why) && boot(base, ctx).kind == Recovery::Nothing,
	      "a batch that cannot go on after a power cut: the finished part stays, the rest stays in the folder, the journal is closed");
	check(say(rec) == "Some files couldn't be moved out of \"Big\". There's already a \"Game number 99 with a longish title.nds\" in \"nds\".",
	      "the words for it: " + say(rec));
}

// A big "Move everything out" cut in its first part, then a boot whose card
// fails a read while it plans a later part: the batch must stay open (never
// given up on a card hiccup), and the next boot finishes it.
static void batchCardError(const std::string &scratch) {
	if (!selected("a batch that meets a card error")) return;
	const Context ctx = menuContext();
	const std::string base = scratch + "/carderror", n = "sd:/roms/nds";
	auto setup = [&]() {
		standardCard(base);
		for (int i = 0; i < 100; ++i) {
			const std::string g = "Game number " + std::to_string(i) + " with a longish title";
			put(base, n + "/Big/" + g + ".nds", "ROM:big" + std::to_string(i));
			put(base, n + "/Big/saves/" + g + ".sav", "SAVE:big" + std::to_string(i) + ":saves:" + g + ".sav");
		}
	};
	setup();
	Tree after;
	int cutAt = -1, records = 0;
	{
		FatSim sim(base);
		PowerIo io(sim);
		FileNotes notes(io, ctx.files);
		moveAllOutAll(io, notes, ctx, n, "Big", bigRowFor(100));
		after = snapshot(base);
		for (size_t i = 0; i < io.calls.size(); ++i)
			if (io.calls[i].kind == 'o' && io.calls[i].a == JournalKey && ++records == 1) cutAt = (int)i + 5;
	}
	setup();
	{
		FatSim sim(base);
		PowerIo io(sim, cutAt, Cut::Before);
		FileNotes notes(io, ctx.files);
		moveAllOutAll(io, notes, ctx, n, "Big", bigRowFor(100));
	}
	// The boot reads folders only to plan the later parts: learn how many reads
	// it makes (on a throw-away copy of the card), then fail one two thirds of
	// the way in - a later part's planning.
	int bootLists = 0;
	{
		const std::string copy = scratch + "/carderror-copy";
		hostRemoveTree(copy);
		::system(("cp -R '" + base + "' '" + copy + "'").c_str());
		FatSim csim(copy);
		PowerIo cio(csim);
		FileNotes cnotes(cio, ctx.files);
		recover(cio, cnotes, "sd:", planNext(cio, ctx));
		bootLists = cio.lists;
		hostRemoveTree(copy);
	}
	Recovery first;
	{
		FatSim sim(base);
		PowerIo io(sim);
		io.failListAt = bootLists * 2 / 3;
		FileNotes notes(io, ctx.files);
		first = recover(io, notes, "sd:", planNext(io, ctx));
	}
	const bool open = !journalClosed(base);
	const Recovery second = boot(base, ctx);
	std::string why;
	const Tree got = snapshot(base);
	check(first.kind == Recovery::Unfinished && open && second.kind == Recovery::Finished && got == after && journalClosed(base),
	      "a batch that meets a card error while a boot finishes it stays open, and the next boot finishes it (100 games with their row: " +
	          std::to_string(records / 2) + " parts)" +
	          std::string(got == after ? "" : " - " + firstDifference(after, got)));
}

// What the menu may remove from Deleted by itself, and what it never does.
static void deletedRules(const std::string &scratch) {
	if (!selected("Deleted: the rules")) return;
	const Context ctx = menuContext();
	const std::string base = scratch + "/rules", n = "sd:/roms/nds";
	std::vector<std::string> gone;
	auto away = [&](const std::string &folder, const std::string &game) {
		FatSim sim(base);
		FileNotes notes(sim, ctx.files);
		return putAway(sim, notes, ctx, folder, game, "", gone).kind;
	};
	auto oldest = [&]() {
		FatSim sim(base);
		FileNotes notes(sim, ctx.files);
		return removeOldest(sim, notes, ctx, "sd:");
	};
	auto back = [&](const std::string &name) {
		FatSim sim(base);
		FileNotes notes(sim, ctx.files);
		Planner p(sim, ctx);
		return runPlan(sim, notes, p.putBack("sd:", name));
	};

	standardCard(base);
	put(base, "sd:/Deleted/Mine.nds", "ROM:mine");
	check(oldest().refusal.why == Why::Nothing && back("Mine.nds").refusal.why == Why::Gone && snapshot(base).count("sd:/Deleted/Mine.nds"),
	      "Deleted: the rules / a game somebody put into a folder called Deleted is never removed to make room");
	away(n, "Zelda.nds");
	put(base, "sd:/Deleted/Zelda.nds", "ROM:another file, put there by a computer");
	check(oldest().refusal.why == Why::Nothing, "Deleted: the rules / nor is one that changed since the menu put it there");

	standardCard(base);
	away(n, "Zelda.nds");
	put(base, n + "/Zelda.nds", "ROM:zelda-again");
	check(back("Zelda.nds").refusal.why == Why::NameTaken && snapshot(base).at("sd:/Deleted/Zelda.nds").content == "ROM:zelda" &&
	          snapshot(base).at(n + "/Zelda.nds").content == "ROM:zelda-again",
	      "Deleted: the rules / its place is taken: it stays in Deleted, nothing is replaced");
	check(oldest().kind == Result::Done && storeOrder(base, n).size() == 6 && iniGet(base, Files.library, "RECENT", "2") == n + "/Zelda.nds",
	      "Deleted: the rules / it goes for good: the new game of its name keeps its place in the row and in Recent");

	standardCard(base);
	put(base, "sd:/Old/x.txt", "x");
	put(base, n + "/Deleted/y.txt", "y");
	{
		FatSim sim(base);
		Planner p(sim, ctx);
		check(p.rename("sd:/", "Old", "deleted").refusal.why == Why::NameTaken && p.move(n, "Deleted", "sd:/").refusal.why == Why::NameTaken &&
		          !p.rename("sd:/", "Old", "Older").refusal && !p.rename(n, "RPGs", "Removed").refusal,
		      "Deleted: the rules / no folder of somebody's own gets that name at the top of a card, not in capitals or small letters");
	}

	standardCard(base);
	away(n + "/RPGs", "Chrono Trigger.nds");
	hostRemoveTree(host(base, n + "/RPGs"));
	check(back("Chrono Trigger.nds").kind == Result::Done && snapshot(base).count(n + "/Chrono Trigger.nds"),
	      "Deleted: the rules / its folder was removed by a computer: it comes back into the one above");

	// A power cut leaves a moved game under two names; one of them is deleted, then the card is full.
	standardCard(base);
	int at = -1;
	for (int run = 0; run < 2; ++run) {
		standardCard(base);
		FatSim sim(base);
		PowerIo io(sim, at, run ? Cut::Both : Cut::None);
		FileNotes notes(io, ctx.files);
		Planner p(io, ctx);
		runPlan(io, notes, p.move(n, "Zelda.nds", n + "/RPGs"));
		for (size_t i = 0; i < io.calls.size() && at < 0; ++i)
			if (io.calls[i].kind == 'r' && io.calls[i].a == n + "/Zelda.nds") at = (int)i;
	}
	check(boot(base, ctx).anomaly == State::CrossLinked && away(n, "Zelda.nds") == Result::Done && oldest().refusal.why == Why::Nothing &&
	          snapshot(base).at(n + "/RPGs/Zelda.nds").content == "ROM:zelda",
	      "Deleted: the rules / one of two names for one file lies in Deleted: it is never removed, wherever the other is");

	standardCard(base);
	away(n, "Zelda.nds");
	away(n, "Mario Kart DS.nds");
	{
		FatSim sim(base);
		FileNotes notes(sim, ctx.files);
		gone.clear();
		int tries = 0;
		auto never = [&tries]() { ++tries; return Err::Full; };
		const Err e = withRoom(sim, notes, ctx, "sd:", 1000000, never, gone);
		check(e == Err::Full && tries == 1 && gone.empty() && snapshot(base).count("sd:/Deleted/Zelda.nds") && snapshot(base).count("sd:/Deleted/Mario Kart DS.nds"),
		      "Deleted: the rules / all of them together would not be room enough: none goes");
	}

	standardCard(base);
	gone.clear();
	bool all = true;
	for (int i = 0; i < 62; ++i) {
		const std::string g = "Game " + std::to_string(i) + ".nds";
		put(base, n + "/" + g, "ROM:many" + std::to_string(i));
		all = all && away(n, g) == Result::Done && (i > 60 || gone.empty());
	}
	check(all && gone == V({"Game 0.nds"}) && !snapshot(base).count("sd:/Deleted/Game 0.nds") && snapshot(base).count("sd:/Deleted/Game 61.nds"),
	      "Deleted: the rules / 60 games stay in it and the 61st while it can be undone: only the 62nd takes the place of the oldest");
	hostRemoveTree(host(base, "sd:/Deleted"));
	put(base, n + "/Next.nds", "ROM:next");
	gone.clear();
	check(away(n, "Next.nds") == Result::Done && gone.empty() && back("Next.nds").kind == Result::Done,
	      "Deleted: the rules / a computer emptied Deleted: its lines make way by themselves");
}

// ------------------------------------------------------------ Part 5 --------
struct RefusalCase {
	std::string name;
	std::function<void(const std::string &)> setup;
	std::function<Outcome(Planner &)> plan;
	Why why;
	std::string words;
};

static void refusals(const std::string &scratch) {
	const std::string n = "sd:/roms/nds";
	const std::string base = scratch + "/refuse";
	const std::string deep = n + "/" + std::string(230, 'D');
	std::vector<RefusalCase> cases = {
	    {"a name clash (decision 11)", [n](const std::string &b) { standardCard(b); put(b, n + "/RPGs/Zelda.nds", "ROM:zelda2"); },
	     [n](Planner &p) { return p.move(n, "Zelda.nds", n + "/RPGs"); }, Why::NameTaken, "There's already a \"Zelda.nds\" in \"RPGs\"."},
	    {"a name clash on the SD card itself", [](const std::string &b) { standardCard(b); put(b, "sd:/Zelda.nds", "ROM:zelda-root"); },
	     [n](Planner &p) { return p.move(n, "Zelda.nds", "sd:/"); }, Why::NameTaken, "There's already a \"Zelda.nds\" on the SD card."},
	    {"a name clash that differs only in case", [n](const std::string &b) { standardCard(b); put(b, n + "/RPGs/ZELDA.NDS", "ROM:zelda2"); },
	     [n](Planner &p) { return p.move(n, "Zelda.nds", n + "/RPGs"); }, Why::NameTaken, "There's already a \"Zelda.nds\" in \"RPGs\"."},
	    {"a save already there (a deleted game's kept save)", [n](const std::string &b) { standardCard(b); put(b, n + "/RPGs/saves/Zelda.sav", "SAVE:zeldaold:saves:Zelda.sav"); },
	     [n](Planner &p) { return p.move(n, "Zelda.nds", n + "/RPGs"); }, Why::SaveTaken, "\"RPGs\" already has a save named \"Zelda.sav\"."},
	    {"two games sharing one save file",
	     [n](const std::string &b) {
		     standardCard(b);
		     put(b, n + "/Tetris.nds", "ROM:tetris");
		     put(b, n + "/Tetris.gba", "ROM:tetrisgba");
		     put(b, n + "/Tetris.sav", "SAVE:tetris::Tetris.sav");
	     },
	     [n](Planner &p) { return p.move(n, "Tetris.nds", n + "/RPGs"); }, Why::SharedSave,
	     "\"Tetris.nds\" and \"Tetris.gba\" share a save, so they have to stay together."},
	    {"a path too long for the menu", [deep](const std::string &b) { standardCard(b); dir(b, deep); },
	     [n, deep](Planner &p) { return p.move(n, "Zelda.nds", deep); }, Why::TooDeep, "That's too many folders deep."},
	    {"between the SD card and a game card", standardCard, [n](Planner &p) { return p.move(n, "Zelda.nds", "fat:/"); }, Why::OtherCard,
	     "You can't move games between the SD card and a flashcard."},
	    {"a folder into itself", [n](const std::string &b) { standardCard(b); dir(b, n + "/RPGs/Sub"); },
	     [n](Planner &p) { return p.move(n, "RPGs", n + "/RPGs/Sub"); }, Why::IntoItself, "You can't put a folder inside itself."},
	    {"a full card",
	     [](const std::string &b) {
		     standardCard(b);
		     FatSim sim(b);
		     sim.state().freeBytes = 4096;
		     sim.persist();
	     },
	     [n](Planner &p) { return p.move(n, "Zelda.nds", n + "/RPGs"); }, Why::CardFull, "The SD card is full."},
	    {"a folder listed from a fixed list", [n](const std::string &b) { standardCard(b); put(b, n + "/RPGs/dirInfo.twlm.ini", "FILE:dirinfo"); },
	     [n](Planner &p) { return p.move(n, "Zelda.nds", n + "/RPGs"); }, Why::FixedList, "Porchlight adds games to \"RPGs\" automatically."},
	    {"a folder dropped onto a game", standardCard, [n](Planner &p) { return p.dropCreate(n, "RPGs", "Zelda.nds"); }, Why::OnlyGames,
	     "To make a folder, drop a game onto another game."},
	    {"a folder that is not empty (decision 10)", standardCard, [n](Planner &p) { return p.deleteFolder(n, "RPGs"); }, Why::NotEmpty,
	     "RPGs has 1 game, 1 hidden game, 2 saves and 1 other file in it."},
	    {"a name the card cannot take", standardCard, [n](Planner &p) { return p.rename(n, "Zelda.nds", "Zelda: Spirit.nds"); }, Why::BadName,
	     "Names can't include \\ / : * ? \" < > or |"},
	    {"a name computers keep for themselves", standardCard, [n](Planner &p) { return p.rename(n, "Zelda.nds", "CON.nds"); }, Why::BadName,
	     "That name can't be used."},
	    {"a name the menu uses itself", standardCard, [n](Planner &p) { return p.rename(n, "RPGs", "saves"); }, Why::BadName,
	     "That name can't be used."},
	    {"a rename onto another game's name in another case", standardCard, [n](Planner &p) { return p.rename(n, "Zelda.nds", "MARIO KART DS.NDS"); },
	     Why::NameTaken, "There's already a \"MARIO KART DS.NDS\" in \"nds\"."},
	    {"a rename that would share another game's saves",
	     [n](const std::string &b) {
		     standardCard(b);
		     put(b, n + "/Metroid.gba", "ROM:metroid");
	     },
	     [n](Planner &p) { return p.rename(n, "Zelda.nds", "Metroid.nds"); }, Why::SharedName,
	     "With that name, \"Metroid.nds\" would share a save with \"Metroid.gba\"."},
	    {"an earlier change still open in the journal",
	     [](const std::string &b) {
		     standardCard(b);
		     FatSim sim(b);
		     Journal j(sim, "sd:");
		     j.ensure();
		     Plan open;
		     open.op = Op::Move;
		     open.name = "x";
		     j.write(recordBytes(Phase::Forward, open));
	     },
	     [n](Planner &p) { return p.move(n, "Zelda.nds", n + "/RPGs"); }, Why::Unfinished, "Restart to finish your last change."},
	};
	Context ctx = menuContext();
	for (const RefusalCase &c : cases) {
		if (!selected(c.name)) continue;
		c.setup(base);
		const Tree before = snapshot(base);
		const bool journalBefore = hostExists(host(base, JournalKey));
		FatSim sim(base);
		PowerIo io(sim);
		Planner planner(io, ctx);
		const Outcome o = c.plan(planner);
		const bool nothingWritten = io.calls.empty() && snapshot(base) == before && hostExists(host(base, JournalKey)) == journalBefore;
		check(o.refusal.why == c.why && nothingWritten, "refused while planning, nothing written: " + c.name);
		check(say(o.refusal) == c.words, "the words for " + c.name + ": " + say(o.refusal));
	}
	if (!selected("a locked card")) return;
	// A locked card: planning passes (it only reads), the journal write is refused, nothing changes.
	standardCard(base);
	{
		FatSim sim(base);
		sim.state().locked = true;
		sim.persist();
	}
	const Tree before = snapshot(base);
	FatSim sim(base);
	FileNotes notes(sim, ctx.files);
	Planner planner(sim, ctx);
	const Result r = runPlan(sim, notes, planner.move(n, "Zelda.nds", n + "/RPGs"));
	check(r.kind == Result::Refused && r.refusal.why == Why::CardLocked && snapshot(base) == before && say(r.refusal) == "The SD card or this file is locked.",
	      "a locked card: refused before the first change, nothing written, and it says so");
	// A busy (paused) game.
	standardCard(base);
	ctx.busy = {n + "/Zelda.nds"};
	{
		FatSim s2(base);
		Planner p2(s2, ctx);
		const Outcome o = p2.deleteGame(n, "Zelda.nds", "The Legend of Zelda");
		check(o.refusal.why == Why::Busy && say(o.refusal) == "Close \"The Legend of Zelda\" first.", "a paused game cannot be deleted or moved: \"Close ... first.\"");
	}
}

// ------------------------------------------------------------ Part 1 --------
static void names() {
    {
        IniText ini;
        Note note;
        std::string v;
        auto put = [&](const std::string &path, const char *group) { ini.set("GENRE", navGenreKey(path), group); };
        auto at = [&](const std::string &path) { return ini.get("GENRE", navGenreKey(path), v) ? v : "absent"; };
        put("sd:/a/One.nds", "3"); put("sd:/A/Nest/Café.nds", "7"); put("sd:/a2/One.nds", "4");
        put("fat:/A/One.nds", "8"); put("sd:/B/one.nds", "5");
        ini.set("OTHER", navGenreKey("sd:/a/One.nds"), "1");
        note.kind = NoteKind::RecentRekey; note.a = "sd:/A/"; note.b = "sd:/B";
        check(Edit::library(ini, note) && at("sd:/a/one.nds") == "absent" && at("sd:/b/one.nds") == "3" &&
              at("sd:/B/Nest/Café.nds") == "7" && at("sd:/a2/One.nds") == "4" && at("fat:/A/One.nds") == "8" &&
              ini.get("OTHER",navGenreKey("sd:/a/One.nds"),v) && v == "1", "genre follows a folder and its children, never lookalikes or copies");
        const std::string once = ini.write();
        check(!Edit::library(ini,note) && ini.write() == once, "genre replay leaves a moved folder intact");
        note.kind = NoteKind::RecentRename; note.a = "sd:/B/ONE.nds"; note.b = "sd:/C/Two.nds";
        check(Edit::library(ini,note) && at(note.a) == "absent" && at(note.b) == "3" && !Edit::library(ini,note),
              "a genre-only move survives replay");
        note.a = note.b; note.b = "sd:/c/TWO.NDS";
        check(!Edit::library(ini,note) && at(note.a) == "3", "case-only change preserves a genre");
        note.kind = NoteKind::RecentDrop;
        Edit::library(ini,note);
        check(at(note.b) == "3", "soft delete keeps the original choice for restore");
    }
	check(sameName("Mario.nds", "MARIO.NDS") && sameName("Pokémon.nds", "POKÉMON.NDS") && sameName("Ελληνικά", "ΕΛΛΗΝΙΚΆ") &&
	          sameName("Привет", "ПРИВЕТ") && !sameName("Mario.nds", "Mario .nds"),
	      "names: compared without case, as FatFs does, for Latin, Greek and Cyrillic");
	check(checkNewName("New folder") == NameProblem::None && checkNewName("a:b") == NameProblem::BadCharacter &&
	          checkNewName("x.") == NameProblem::BadEnd && checkNewName("x ") == NameProblem::BadEnd && checkNewName(" x") == NameProblem::LeadingSpace &&
	          checkNewName("CON") == NameProblem::Reserved && checkNewName("lpt1.txt") == NameProblem::Reserved &&
	          checkNewName("Saves") == NameProblem::MenuName && checkNewName("_hidden") == NameProblem::MenuName &&
	          checkNewName(std::string(255, 'a')) == NameProblem::None && checkNewName(std::string(256, 'a')) == NameProblem::TooLong &&
	          checkNewName(std::string("\xC3\x28")) == NameProblem::NotText,
	      "names: new names follow FAT's rules and the menu's (bad characters, trailing dot or space, reserved, 255 units, 'saves')");
	check(autoFolderName(V({"New folder", "NEW FOLDER 2", "readme.txt"})) == "New folder 3" && autoFolderName(V({})) == "New folder" &&
	          autoFolderName(V({"Pokemon"}), "Pokemon") == "Pokemon 2" && autoFolderName(V({}), "saves") == "New folder",
	      "names: automatic folder names never clash, without case, and never take a menu name");
	check(sharedTitleWords("Pokemon Black Version", "Pokemon White Version") == "Pokemon" &&
	          sharedTitleWords("Zelda: Spirit Tracks", "Zelda: Phantom Hourglass") == "Zelda" && sharedTitleWords("Tetris", "Mario Kart") == "" &&
	          sharedTitleWords("Mario Kart DS", "Mario Kart DS") == "Mario Kart DS" && sharedTitleWords("1 2", "1 2") == "",
	      "names: a dropped-on folder is named after what the two titles share, when that is a real word");
	check(menuSaveName("Mario.nds", ".sav") == "Mario.sav" && menuSaveName("a.nds.b.nds", ".sav") == "a.sav.b.sav",
	      "names: the menu's own save names, replaceAll() and all");
	{
		Note moved;
		moved.kind = NoteKind::RecentRekey;
		moved.a = "sd:/roms/nds/RPGs";
		moved.b = "sd:/roms/nds/Racing/RPGs";
		std::string romPath = "sd:/roms/nds/rpgs/Chrono Trigger.nds", romFolder = "sd:/roms/nds/RPGs/", other = "sd:/roms/nds/RPGs2", none = "null";
		const bool a = followSetting(romPath, moved, false), b = followSetting(romFolder, moved, true), c = followSetting(other, moved, true),
		           d = followSetting(none, moved, true);
		check(a && romPath == "sd:/roms/nds/Racing/RPGs/Chrono Trigger.nds" && b && romFolder == "sd:/roms/nds/Racing/RPGs/" && !c &&
		          other == "sd:/roms/nds/RPGs2" && !d,
		      "names: the menu's own copy of the last-played path and folders follows a move (without case, keeping a trailing slash, not a look-alike)");
	}
	check(parentOf("sd:/a/b") == "sd:/a" && parentOf("sd:/a") == "sd:/" && nameOf("sd:/a/b") == "b" && within("sd:/A/b", "sd:/a") &&
	          !within("sd:/ab", "sd:/a") && folderForm("sd:/a/") == "sd:/a" && folderForm("sd:/") == "sd:/",
	      "names: paths in getcwd() form");
}

// ------------------------------------------------------------ Part 2 --------
// The mark "put aside" (navFolderOrderStore.h) goes with the order it is about, and with an order laid anew it is gone.
static void testAsideFollows() {
	const std::string before = "[ORDER]\r\nsd:/a = x:y\r\nsd:/a/in = z\r\nsd:/c = q\r\n[ASIDE]\r\nsd:/a = 1\r\nsd:/a/in = 1\r\nsd:/b = 1\r\n";
	const auto after = [&](NoteKind kind, const char *a, const char *b, int pos, const std::vector<std::string> &list) {
		IniText i; i.parse(before);
		Note n; n.kind = kind; n.a = a; n.b = b; n.pos = pos; n.list = list;
		Edit::order(i, n);
		const std::string once = i.write(); Edit::order(i, n);
		check(i.write() == once, "a note about an order, twice, is once");
		std::string marked, v;
		for (const std::string &k : i.items("ASIDE")) marked += k + "|";
		return marked;
	};
	const std::string moved = after(NoteKind::OrderRekey, "sd:/a", "sd:/b", 1, {});
	check(moved == "sd:/b/in|sd:/b|" || moved == "sd:/b|sd:/b/in|", "a renamed folder keeps its order put aside: " + moved);
	check(after(NoteKind::OrderRekey, "sd:/c", "sd:/b", 1, {}) == "sd:/a|sd:/a/in|", "an old mark of the same path does not put the order of the one that came aside");
	check(after(NoteKind::OrderDrop, "sd:/a", "", -1, {}) == "sd:/b|", "a deleted folder leaves no mark");
	check(after(NoteKind::OrderSet, "sd:/a", "", -1, {"y", "x"}) == "sd:/a/in|sd:/b|", "an order laid anew is in force");
}

static void iniText(const std::string &scratch) {
	struct Edit {
		const char *what;
		std::function<void(CIniFile &)> real;
		std::function<void(IniText &)> ours;
	};
	const std::string sample =
	    "; a comment\r\n[ORDER]\r\nsd:/roms/nds = a.nds:b.nds\r\n\r\n  sd:/roms/gba   =   x.gba  \r\n[OTHER]\nk=v\n\n[ORDER]\nsd:/dup = z\r\n";
	std::vector<Edit> edits = {
	    {"a changed value", [](CIniFile &c) { c.SetString("ORDER", "sd:/roms/nds", "b.nds:a.nds"); },
	     [](IniText &i) { i.set("ORDER", "sd:/roms/nds", "b.nds:a.nds"); }},
	    {"a new item in a section", [](CIniFile &c) { c.SetString("ORDER", "sd:/roms/new", "q.nds"); },
	     [](IniText &i) { i.set("ORDER", "sd:/roms/new", "q.nds"); }},
	    {"a new section", [](CIniFile &c) { c.SetString("NEW", "k", "v=w"); }, [](IniText &i) { i.set("NEW", "k", "v=w"); }},
	    {"an erased item",
	     [](CIniFile &c) {
		     NavFolderOrder::OrderIni &o = static_cast<NavFolderOrder::OrderIni &>(c);
		     o.erase("ORDER", "sd:/roms/gba");
	     },
	     [](IniText &i) { i.erase("ORDER", "sd:/roms/gba"); }},
	    {"an empty value", [](CIniFile &c) { c.SetString("OTHER", "k", ""); }, [](IniText &i) { i.set("OTHER", "k", ""); }},
	};
	const std::string path = scratch + "/ini-real.ini";
	bool all = true;
	for (const Edit &e : edits) {
		hostWrite(path, sample);
		NavFolderOrder::OrderIni real;
		real.LoadIniFile(path);
		e.real(real);
		real.SaveIniFile(path);
		const std::string theirs = hostRead(path);
		IniText ours;
		ours.parse(sample);
		e.ours(ours);
		const bool same = ours.write() == theirs;
		if (!same) std::printf("  ini differs for %s:\n---\n%s---\n%s---\n", e.what, theirs.c_str(), ours.write().c_str());
		all = all && same;
	}
	check(all, "ini: every edit writes the bytes CIniFile writes (comments, blank lines, spaces, first-section-wins, '=' in values)");
	IniText i;
	i.parse(withTrailer("[ORDER]\r\nsd:/x = a.nds\r\n"));
	std::string v;
	check(i.get("ORDER", "sd:/x", v) && v == "a.nds" && trailerHolds(withTrailer("abc\r\n")) && !trailerHolds("abc\r\n") &&
	          !trailerHolds(withTrailer("abc\r\n").substr(0, 8)),
	      "ini: the replace trailer is a comment every reader skips, and proves a file complete");
	// The real order store reads a replaced order file, trailer and all.
	hostWrite(path, withTrailer("[ORDER]\r\nsd:/roms/nds = b.nds:a.nds\r\n"));
	NavFolderOrder::Store store;
	store.setPath(path);
	std::vector<std::string> names;
	check(store.get("sd:/roms/nds", names) && names == V({"b.nds", "a.nds"}), "ini: the real order store reads what a note wrote");
}

// ------------------------------------------------------------ Part 3 --------
static void journal(const std::string &scratch) {
	const std::string base = scratch + "/journal";
	standardCard(base);
	FatSim sim(base);
	Journal j(sim, "sd:");
	check(j.ensure() == Err::Ok, "journal: made once at its full size");
	Info i;
	sim.info(JournalKey, i);
	check(i.size == JournalBytes, "journal: " + std::to_string(JournalBytes) + " bytes, never grown or cut again");
	JournalRecord rec;
	bool any = false;
	check(j.newest(rec, any) && !any, "journal: a new journal holds no record");
	j.write("first");
	j.write("second");
	check(j.newest(rec, any) && any && rec.payload == "second", "journal: the newest record wins");
	// Tear the third record half way: the second stays readable.
	PowerIo cut(sim, 0, Cut::Half);
	Journal j2(cut, "sd:");
	j2.follow(rec.seq);
	j2.write("third, cut off by the power");
	Journal j3(sim, "sd:");
	check(j3.newest(rec, any) && any && rec.payload == "second", "journal: a record cut off half way leaves the one before it");
	std::string bytes;
	sim.read(JournalKey, bytes);
	for (size_t k = 0; k < bytes.size(); ++k) bytes[k] = (char)(bytes[k] ^ 0x5A);
	check(!journalNewest(bytes, rec), "journal: spoiled bytes are never taken for a record");
	check(sim.info(JournalKey, i) && i.size == JournalBytes, "journal: writing it never changed its size");
	// A game card with no _nds folder at all: the journal's folders are made.
	hostMkdirs(base + "/card-fat/games");
	Journal onFat(sim, "fat:");
	Info fi;
	check(onFat.ensure() == Err::Ok && sim.info("fat:/_nds/TWiLightMenu/nav-fileops.jnl", fi) && fi.size == JournalBytes,
	      "journal: made on a card that has no _nds folder yet");
	// Made ahead of need it says that it is whole: the next start leaves it where it is, though nothing was ever moved.
	check(onFat.settle() == Err::Ok && sim.info("fat:/_nds/TWiLightMenu/nav-fileops.jnl", fi) && !fi.exists, "journal: one without a record goes at the next start");
	check(onFat.prepare() == Err::Ok && onFat.prepare() == Err::Ok, "journal: made ahead of need");
	check(onFat.settle() == Err::Ok && sim.info("fat:/_nds/TWiLightMenu/nav-fileops.jnl", fi) && fi.exists, "journal: one that was made whole stays, with nothing in it yet");
	check(onFat.newest(rec, any) && any && rec.payload.empty() && rec.seq == 0, "journal: a new one holds an empty record");
	// A card that reads only its first half slot: with a record in it, it is the journal and stays; without one it was cut off while it was made.
	const std::string half = host(base, "fat:/_nds/TWiLightMenu/nav-fileops.jnl");
	onFat.write("the first one goes behind");
	onFat.write("a move that is not finished");
	const bool shorter = ::truncate(half.c_str(), JournalSlotBytes / 2) == 0;
	check(shorter && onFat.settle() == Err::Ok && sim.info("fat:/_nds/TWiLightMenu/nav-fileops.jnl", fi) && fi.exists, "journal: one that breaks off inside its first slot keeps its record");
	hostWrite(half, std::string(JournalSlotBytes / 2, '\0'));
	check(onFat.settle() == Err::Ok && sim.info("fat:/_nds/TWiLightMenu/nav-fileops.jnl", fi) && !fi.exists, "journal: one that was cut off while it was made goes, and is made again");
}

// Settings acknowledgement uses the same checked replacement as the notes.
static void settingsAcknowledgement(const std::string &scratch) {
 if(!selected("rename a folder settings acknowledgement"))return;
 const std::string base=scratch+"/settings-ack",old="sd:/roms/nds/RPGs",next="sd:/roms/nds/Adventure";
 auto rekey=[](const std::string &a,const std::string &b) {
  Note note;note.kind=NoteKind::RecentRekey;note.a=a;note.b=b;return note;
 };
 auto setup=[&]() {
  standardCard(base);
  const std::vector<std::string> keys={"ROM_PATH","SECONDARY_ROM_PATH","ROM_FOLDER",
    "SECONDARY_ROM_FOLDER","INITIAL_ROM_FOLDER","INITIAL_SECONDARY_ROM_FOLDER"};
  check(FileNotes::settingKeys()==keys,"settings record covers all six owner fields");
  IniText initial=iniOf(base,Files.settingsSource);
  for(size_t i=0;i<keys.size();++i)initial.set("SRLOADER",keys[i],old+(i<2?"/Chrono Trigger.nds":""));
  put(base,Files.settingsSource,initial.write());
  FatSim io(base);FileNotes notes(io,Files);
  const auto out=Planner(io,menuContext()).rename("sd:/roms/nds","RPGs","Adventure");
  check(!out.refusal && runPlan(io,notes,out).kind==Result::Done,"settings acknowledgement setup rename");
  IniText saved;check(notes.readSettingsFollow(saved)==Err::Ok,"settings record readable");
  std::string path=old+"/Chrono Trigger.nds";
  check(FileNotes::followSavedSetting(saved,"ROM_PATH",path) && path==next+"/Chrono Trigger.nds","durable snapshot follows original value");
  for(size_t i=0;i<keys.size();++i) {
   std::string value=old+(i<2?"/Chrono Trigger.nds":"");
   check(FileNotes::followSavedSetting(saved,keys[i],value) && value==next+(i<2?"/Chrono Trigger.nds":""),
     "durable snapshot follows every owner field");
  }
  check(!FileNotes::followSavedSetting(saved,"ROM_PATH",path),"snapshot is idempotent after save");
  path="sd:/operator-chosen/Game.nds";
  check(!FileNotes::followSavedSetting(saved,"ROM_PATH",path),"snapshot preserves an operator's different value");
  IniText settings;settings.parse(hostRead(base+"/card-sd/_nds/TWiLightMenu/settings.ini"));
  Edit::settings(settings,rekey(old,next));
  put(base,Files.settingsSource,settings.write());
 };
 setup();std::vector<Call> calls;
 {FatSim sim(base);PowerIo io(sim);FileNotes notes(io,Files);check(notes.settingsSaved()==Err::Ok,"settings acknowledgement completes");calls=io.calls;}
 for(size_t at=0;at<calls.size();++at)for(Cut cut:cutsFor(calls[at].kind,false)) {
  setup();{FatSim sim(base);PowerIo io(sim,at,cut);FileNotes notes(io,Files);notes.settingsSaved();check(io.fired,"settings acknowledgement cut reached");}
  FatSim sim(base);FileNotes notes(sim,Files);IniText saved;
  check(notes.settle()==Err::Ok && notes.readSettingsFollow(saved)==Err::Ok,"settings acknowledgement cut settles");
  std::string path=iniGet(base,Files.settingsSource,"SRLOADER","ROM_PATH");
  FileNotes::followSavedSetting(saved,"ROM_PATH",path);
  check(path==next+"/Chrono Trigger.nds","cut acknowledgement never restores an old path");
  ++totalCuts;
 }
 // Compose multiple operations without a settings save, then reuse an old name.
 standardCard(base);FatSim io(base);FileNotes notes(io,Files);IniText saved;
 check(notes.apply({rekey(old,next)})==Err::Ok &&
       notes.apply({rekey(next,old+"2")})==Err::Ok &&
       notes.apply({rekey(old,next+"2")})==Err::Ok,"settings snapshot composes across unsaved operations");
 check(notes.readSettingsFollow(saved)==Err::Ok,"composed snapshot reads");
 std::string path=old+"/Chrono Trigger.nds";
 FileNotes::followSavedSetting(saved,"ROM_PATH",path);
 check(path==old+"2/Chrono Trigger.nds","reusing the source name never retargets an older reference");
}

// ------------------------------------------------------------ main ----------
int main(int argc, char **argv) {
	setvbuf(stdout, nullptr, _IOLBF, 0);
	if (argc < 2) {
		std::fprintf(stderr, "usage: %s <scratch-dir> [--quick]\n", argv[0]);
		return 2;
	}
	const std::string scratch = argv[1];
	bool quick = false;
	for (int i = 2; i < argc; ++i) {
		const std::string a = argv[i];
		if (a == "--quick") quick = true;
		else if (a == "--only" && i + 1 < argc) only = argv[++i];
	}
	std::printf("== Part 1: names ==\n");
	names();
	std::printf("\n== Part 2: the .ini text ==\n");
	iniText(scratch);
	testAsideFollows();
	std::printf("\n== Part 3: the journal ==\n");
	journal(scratch);
	std::printf("\n== Part 4 and 6: every operation, then a power cut at every write ==\n");
	const std::vector<Scenario> all = scenarios();
	for (const Scenario &s : all) {
		if (!selected(s.name)) continue;
		Scenario t = s;
		if (quick) t.nested = false;
		powerCuts(t, scratch, false);
	}
	swappedWhileOff(scratch, false);
	swappedWhileOff(scratch, true);
	blockedWhileOff(scratch);
	blockedInNewFolder(scratch);
	batchStopped(scratch);
	batchCardError(scratch);
	deletedRules(scratch);
	std::printf("\n== Part 5: refusals ==\n");
	refusals(scratch);
	std::printf("\n== Part 7: cuts inside one card call ==\n");
	for (const Scenario &s : all) {
		if (s.want != Result::Done || !selected(s.name)) continue;
		powerCuts(s, scratch, true);
	}
	Files.settings.clear();
	for(const auto &s:all) {
		if(s.name.find("rename a folder")!=0 || !selected(s.name))continue;
		Scenario t=s;t.name+=" with deferred settings";if(quick)t.nested=false;
		powerCuts(t,scratch,false);powerCuts(t,scratch,true);
	}
	settingsAcknowledgement(scratch);
	Files=testFiles();

	std::printf("\n%d power cuts in all\n", totalCuts);
	if (failures) {
		std::printf("FAIL: file operations (%d failed checks)\n", failures);
		return 1;
	}
	std::printf("PASS: file operations\n");
	return 0;
}
