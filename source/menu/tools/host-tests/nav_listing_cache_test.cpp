// RAM folder listings (navListingCache) - host harness.
//
// Built by nav_listing_cache_test.py, which pastes the EXACT production code
// in at the markers below, unedited:
//   - fileBrowse.cpp: struct DirEntry, extension(), nameEndsWith(),
//     recalculateBoxesCount(), the static_asserts that pin navListing.h to
//     libfat and TWLSettings, navApplySortInputs(), navListingSignature() and
//     getDirectoryContents() - the scan, the sort and the cache lookup/store
//     around them;
//   - navListing.h (included as it is) and navListingInputs.h (pasted, its two
//     includes stood in for below): the one listing definition the row, the
//     folder tile and the 3D folder's papers share - the gates, the .md check,
//     the comparators and the order-file reads;
//   - navFsHooks.cpp: every write wrapper, as linked on the console;
//   - navCatalogue.h: the directory capacity rules;
// and links navListingCache.cpp as it is. Only the card, the settings and the
// logging are fakes. The fake card counts what a listing costs: opendir,
// readdir steps, FAT_getAttr and stat lookups, access() probes, INI loads and
// the bgOperations() service calls the scan makes between steps.
//
// Part A  the cache on its own: keys, budget, eviction, invalidation rules.
// Part B  Enter/Back through the real getDirectoryContents(): a hit touches
//         nothing on the card and equals a fresh scan; every way the menu can
//         change a listing, made through the real wrapper, is seen.
// Part C  a negative control: a change that bypasses the wrappers IS caught
//         by this harness's comparison, so Part B's equalities mean something.
// Part D  the owner's Enter/Back loop from the v59e28 log, with and without
//         the cache: exact card operations, and time from the log's own
//         per-folder scan measurements.
// Part E  a one-off card read error lasts one visit, never the whole run.
// Part F  hide, unhide, delete, reorder and a launch that comes back, under
//         each of the five sort orders, in the DSi library view and out of it:
//         the row and the folder tile's summary of it always equal the card,
//         with a negative control per order.
// Part H  a gameorder.ini written by the stock move-apps (92694a8ea) shows the
//         order it showed there, folders and games alike, in the library view
//         and out of it; built again with the store not reading that layout,
//         it must fail.
// Part G  what the signature holds beyond the settings: one folder reached by
//         two spellings, a hand-made order changed with the write unheard, the
//         library view switched. The runner also builds this part with each of
//         those taken out of navListingSignature(), and each must then fail.
//
// The INI files are real files, read and written by the real CIniFile
// (universal/source/common/inifile.cpp) and the real order store
// (navFolderOrderStore.h), as nav_reorder_test.cpp does it: the runner starts
// this harness in a scratch directory that holds an "sd:" folder, so the menu's
// own paths ("sd:/_nds/TWiLightMenu/extras/gameorder.ini") are real relative
// paths there. inifile.cpp is built with its fopen() routed through iniFopen()
// below: a relative name is the fake card's working directory's, a read counts
// as an INI load, and an open for writing reaches the production write wrapper
// (__wrap__open_r) as newlib's fopen() reaches _open_r on the console - so the
// listings hear a save without the harness telling them.
#include <algorithm>
#include <cerrno>
#include <cinttypes>
#include <climits>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <map>
#include <string>
#include <string_view>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <vector>
#include <dirent.h>

#include "common/inifile.h"
#include "navFolderOrderStore.h"   // before the libc names below are faked: its file is the host's
#include "navBeside.h"
#include "navListingCache.h"

using namespace std;

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int32_t s32;

static int failures = 0, checks = 0;
#define CHECK(cond, ...)                                                   \
	do {                                                                   \
		++checks;                                                          \
		if (!(cond)) {                                                     \
			++failures;                                                    \
			std::printf("FAIL %s:%d: ", __FILE__, __LINE__);               \
			std::printf(__VA_ARGS__);                                      \
			std::printf("\n");                                             \
		}                                                                  \
	} while (0)

// ---------------------------------------------------------------------------
// Fake settings and platform
// ---------------------------------------------------------------------------
namespace TWLSettings {
enum TSortMethod { ESortAlphabetical = 0, ESortRecent = 1, ESortMostPlayed = 2, ESortFileType = 3, ESortCustom = 4 };
}
struct FakeMs {
	bool showHidden = false;
	bool showDirectories = true;
	bool hideEmptyBoxes = false;
	int sortMethod = TWLSettings::ESortAlphabetical;
	int secondaryDevice = 0;
	std::string romfolder[2];
	int pagenum[2] = {0, 0};
	int cursorPosition[2] = {0, 0};
};
static FakeMs gMs;
static FakeMs &ms() { return gMs; }
#define PAGENUM (ms().pagenum[ms().secondaryDevice])

struct FakeSys {
	bool runFromSD = true;
	bool isRunFromSD() const { return runFromSD; }
	bool dsDebugRam() const { return false; }
};
static FakeSys gSys;
static FakeSys &sys() { return gSys; }
static bool dsiFeatures() { return true; }
static bool navLibraryRecent() { return false; }
// navLibraryEnabled(): the DSi library view, where a hand-made order applies
// under every sort. Switchable, because the listing depends on it.
static bool gLibraryView = true;
static bool navLibraryEnabled() { return gLibraryView; }

// --- the INI files' side of the card: real files under ./sd: (see the top) ---
// Real libc here, above the fakes the production code is compiled against.
static FILE *hostFopen(const char *p, const char *mode) { return std::fopen(p, mode); }
static void hostMkdirs(const std::string &path) {
	for (size_t at = path.find('/'); at != std::string::npos; at = path.find('/', at + 1))
		::mkdir(path.substr(0, at).c_str(), 0777);
	::mkdir(path.c_str(), 0777);
}
static std::string parentOf(const std::string &path) {
	const size_t slash = path.rfind('/');
	return slash == std::string::npos ? std::string() : path.substr(0, slash);
}
// Written straight to the file: nothing on the console's side hears it.
static void hostWrite(const std::string &path, const std::string &text) {
	hostMkdirs(parentOf(path));
	FILE *f = std::fopen(path.c_str(), "wb");
	if (!f) {
		std::printf("FAIL harness: cannot write %s\n", path.c_str());
		std::exit(2);
	}
	std::fwrite(text.data(), 1, text.size(), f);
	std::fclose(f);
}
static void hostRemove(const std::string &path) { std::remove(path.c_str()); }
static bool hostExists(const std::string &path) { return ::access(path.c_str(), F_OK) == 0; }
static void hostRemoveTree(const std::string &path) {
	if (DIR *d = ::opendir(path.c_str())) {
		while (dirent *e = ::readdir(d)) {
			if (!std::strcmp(e->d_name, ".") || !std::strcmp(e->d_name, "..")) continue;
			const std::string child = path + "/" + e->d_name;
			struct stat st;
			if (::lstat(child.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) hostRemoveTree(child);
			else std::remove(child.c_str());
		}
		::closedir(d);
		::rmdir(path.c_str());
	}
}

static std::vector<std::string> gNotes;
static bool navTrace() { return true; }
static u32 gTick = 0;
static u32 navTicks() { return gTick += 3; }
static u32 navTicksToUs(u32 t) { return t; }
static void navLogNote(const char *t) { gNotes.push_back(t); }
static bool navTransitionHolding() { return false; }
static void navIoDelay() {}
static void logPrint(const char *, ...) {}
template <class... A> static void printSmall(A &&...) {}
static const std::string STR_UNABLE_TO_OPEN_DIRECTORY = "Unable to open the directory.";
u32 navBgOpsSndTicks = 0, navBgOpsObjTicks = 0;

// What one listing cost, in card operations.
struct Ops {
	int opendirs = 0, readdirs = 0, getattrs = 0, stats = 0, accesses = 0, iniLoads = 0, opens = 0, service = 0;
	int card() const { return opendirs + readdirs + getattrs + stats + accesses + iniLoads + opens; }
};
static Ops gOps;
// Something bgOperations() runs mid-scan (the theme music cache, the preview
// log): a test can make it write, once, on a chosen service call.
static int gDuringScanAt = 0;
static void (*gDuringScan)() = nullptr;
static void bgOperations(bool) {
	++gOps.service;
	if (gDuringScan && --gDuringScanAt == 0) {
		void (*act)() = gDuringScan;
		gDuringScan = nullptr;
		act();
	}
}

// ---------------------------------------------------------------------------
// Fake card: two devices, FAT order = creation order, names compared without
// case as FAT does.
// ---------------------------------------------------------------------------
#define ATTR_HIDDEN 0x02
#define ATTR_DIRECTORY 0x10

struct Node {
	std::string name;
	bool dir = false;
	bool hidden = false;
	u32 size = 0;
	u32 mtime = 0;
	std::string content;   // only the .md files' headers are ever read
	std::vector<Node> kids;
};

static std::string lowerStr(std::string s) {
	for (char &c : s)
		if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
	return s;
}

struct Card {
	Node sd, fat;
	// devkitPro's getcwd() form, as this toolchain's libsysbase builds it
	// (_concatenate_path in the linked ARM9: a trailing '/' is dropped unless
	// the character before it is the device's ':'): "sd:/roms/nds", and only
	// the device root keeps its slash, "sd:/".
	std::string cwd = "sd:/";
	u32 clock = 1000;

	Node *root(const std::string &dev) { return dev == "sd:" ? &sd : (dev == "fat:" ? &fat : nullptr); }

	// Absolute path parts: device + components. False if it cannot resolve.
	bool parts(const char *path, std::string &dev, std::vector<std::string> &out) {
		std::string p(path), base;
		const size_t colon = p.find(':');
		const size_t slash = p.find('/');
		if (colon != std::string::npos && (slash == std::string::npos || colon < slash)) {
			dev = lowerStr(p.substr(0, colon + 1));
			base = p.substr(colon + 1);
			if (base.empty() || base[0] != '/') return false;
		} else {
			dev = cwd.substr(0, cwd.find(':') + 1);
			base = (!p.empty() && p[0] == '/') ? p : cwd.substr(cwd.find(':') + 1) + "/" + p;
		}
		out.clear();
		size_t i = 0;
		while (i < base.size()) {
			while (i < base.size() && base[i] == '/') ++i;
			size_t j = i;
			while (j < base.size() && base[j] != '/') ++j;
			if (j > i) {
				const std::string c = base.substr(i, j - i);
				if (c == "..") {
					if (out.empty()) return false;
					out.pop_back();
				} else if (c != ".") {
					out.push_back(c);
				}
			}
			i = j;
		}
		return root(dev) != nullptr;
	}

	Node *child(Node *n, const std::string &name) {
		for (Node &k : n->kids)
			if (lowerStr(k.name) == lowerStr(name)) return &k;
		return nullptr;
	}

	Node *find(const char *path, Node **parentOut = nullptr, std::string *leaf = nullptr) {
		std::string dev;
		std::vector<std::string> ps;
		if (!parts(path, dev, ps)) return nullptr;
		Node *n = root(dev), *parent = nullptr;
		for (size_t i = 0; i < ps.size(); ++i) {
			parent = n;
			n = n->dir ? child(n, ps[i]) : nullptr;
			if (!n) {
				if (i + 1 == ps.size() && parentOut) {
					*parentOut = parent;
					if (leaf) *leaf = ps[i];
				}
				return nullptr;
			}
		}
		if (parentOut) *parentOut = parent;
		if (leaf) *leaf = ps.empty() ? "" : ps.back();
		return n;
	}

	Node &add(const char *path, bool dir, u32 size = 0, bool hidden = false) {
		Node *parent = nullptr;
		std::string leaf;
		Node *n = find(path, &parent, &leaf);
		if (n) return *n;
		Node k;
		k.name = leaf;
		k.dir = dir;
		k.size = dir ? 0 : size;
		k.hidden = hidden;
		k.mtime = ++clock;
		parent->kids.push_back(k);
		return parent->kids.back();
	}

	// devkitPro's chdir(): the new working directory is the path as it was GIVEN,
	// "." and ".." resolved in the text (libsysbase's _concatenate_path) - not as
	// the card spells it, so one folder can be the working directory under two
	// spellings (Part G). Every component must exist. A readdir-driven Enter
	// gives the card's own spelling (enter()).
	bool chdir(const std::string &to) {
		std::string dev;
		std::vector<std::string> ps;
		if (!parts(to.c_str(), dev, ps)) return false;
		Node *n = root(dev);
		std::string out = dev + "/";
		for (size_t i = 0; i < ps.size(); ++i) {
			n = child(n, ps[i]);
			if (!n || !n->dir) return false;
			out += (i ? "/" : "") + ps[i];
		}
		cwd = out;
		return true;
	}

	// A name in the working directory, spelled the way the menu's own chdir()
	// arguments reach it.
	std::string join(const std::string &name) const { return cwd.back() == '/' ? cwd + name : cwd + "/" + name; }
};
static Card card;

// --- injected read errors, each one-shot: armed by a test, spent by the first
// call it matches, and reported the way the real call reports a card error.
static std::string gFailGetAttr;   // FAT_getAttr(name) returns -1
static std::string gFailStat;      // stat(name) returns -1
static std::string gFailOpen;      // fopen(name) returns NULL
static std::string gFailRead;      // fopen(name) succeeds, every read fails
static int gFailReaddirAt = 0;     // the Nth readdir() returns NULL with errno set
static bool gFailAccess = false;   // the next access() fails with EIO, not ENOENT
static bool spend(std::string &armed, const char *name) {
	if (armed.empty() || lowerStr(armed) != lowerStr(name)) return false;
	armed.clear();
	errno = EIO;
	return true;
}

// --- the libc and libfat surface getDirectoryContents() and the hooks use ---
static char *fakeGetcwd(char *buf, size_t size) {
	if (card.cwd.size() + 1 > size) return nullptr;
	std::memcpy(buf, card.cwd.c_str(), card.cwd.size() + 1);
	return buf;
}
static int fakeAccess(const char *name, int) {
	++gOps.accesses;
	if (gFailAccess) {
		gFailAccess = false;
		errno = EIO;
		return -1;
	}
	if (card.find(name)) return 0;
	errno = ENOENT;   // what FatFs's FR_NO_FILE becomes (libfat's fr_to_errno)
	return -1;
}
struct fakeDirent {
	char d_name[256];
	unsigned char d_type;
};
#ifdef DT_DIR
#undef DT_DIR
#endif
#define DT_DIR 4
struct FakeDIR {
	std::vector<Node> snapshot;
	size_t next = 0;
	fakeDirent ent;
};
// FatFs, under the modern libfat, never returns "." or ".." (the v59e28 log's
// `stale why: dotdot 0`). The old libfat did, first, in every folder but the
// root - and getDirectoryContents() still has the path for it (backFound, the
// ".." kept at the front). gDotEntries puts the card in that mode.
static bool gDotEntries = false;
static FakeDIR *fakeOpendir(const char *path) {
	++gOps.opendirs;
	Node *n = card.find(path);
	if (!n || !n->dir) return nullptr;
	FakeDIR *d = new FakeDIR;
	if (gDotEntries && n != &card.sd && n != &card.fat) {
		Node dot, dotdot;
		dot.name = ".";
		dot.dir = true;
		dotdot.name = "..";
		dotdot.dir = true;
		d->snapshot.push_back(dot);
		d->snapshot.push_back(dotdot);
	}
	d->snapshot.insert(d->snapshot.end(), n->kids.begin(), n->kids.end());
	return d;
}
// POSIX lets readdir() leave errno alone at the end of a folder; devkitPro's
// zeroes it. The scan must be right under both, so this switches between them.
static bool gPosixReaddir = false;
static fakeDirent *fakeReaddir(FakeDIR *d) {
	++gOps.readdirs;
	if (gFailReaddirAt > 0 && --gFailReaddirAt == 0) {
		errno = EIO;
		return nullptr;
	}
	if (d->next >= d->snapshot.size()) {
		if (!gPosixReaddir) errno = 0;   // devkitPro's readdir_r turns the driver's end-of-folder ENOENT into 0
		return nullptr;
	}
	const Node &k = d->snapshot[d->next++];
	std::snprintf(d->ent.d_name, sizeof(d->ent.d_name), "%s", k.name.c_str());
	d->ent.d_type = k.dir ? DT_DIR : 8;
	return &d->ent;
}
static int fakeClosedir(FakeDIR *d) {
	delete d;
	return 0;
}
static int FAT_getAttr(const char *name) {
	++gOps.getattrs;
	if (spend(gFailGetAttr, name)) return -1;
	if (!std::strcmp(name, ".") || !std::strcmp(name, "..")) return ATTR_DIRECTORY;
	Node *n = card.find(name);
	if (!n) return -1;
	return (n->hidden ? ATTR_HIDDEN : 0) | (n->dir ? ATTR_DIRECTORY : 0);
}
// The host's <sys/stat.h> may spell st_mtime as a macro; this struct is the card's.
#ifdef st_mtime
#undef st_mtime
#endif
struct fakeStat {
	uint64_t st_size;
	uint64_t st_mtime;
};
static int fakeStat(const char *name, struct fakeStat *st) {
	++gOps.stats;
	if (spend(gFailStat, name)) return -1;
	if (!std::strcmp(name, "..")) {
		st->st_size = 0;
		st->st_mtime = 1;
		return 0;
	}
	Node *n = card.find(name);
	if (!n) return -1;
	st->st_size = n->size;
	st->st_mtime = n->mtime;
	return 0;
}

// The .md header check opens files by name: a real FILE* over the node's bytes,
// so the production fseek/fread/ferror/fclose run as they are. An injected read
// error is a directory stream, whose reads fail for real (EISDIR, ferror set).
static std::string gOpenBuf;
static FILE *fakeFopen(const char *name, const char *mode) {
	++gOps.opens;
	if (spend(gFailOpen, name)) return nullptr;
	Node *n = card.find(name);
	if (!n || n->dir) {
		errno = ENOENT;
		return nullptr;
	}
	if (spend(gFailRead, name)) return std::fopen("/", mode);
	if (n->content.empty()) return std::fopen("/dev/null", mode);
	gOpenBuf = n->content;
	return fmemopen(&gOpenBuf[0], gOpenBuf.size(), "r");
}

// The order files, where the menu keeps them. Real files (see the top).
std::string gameOrderIniPath = "sd:/_nds/TWiLightMenu/extras/gameorder.ini";
std::string recentlyPlayedIniPath = "sd:/_nds/TWiLightMenu/extras/recentlyplayed.ini";
std::string timesPlayedIniPath = "sd:/_nds/TWiLightMenu/extras/timesplayed.ini";

// The production code below refers to these by their libc names.
#define getcwd fakeGetcwd
#define access fakeAccess
#define opendir fakeOpendir
#define readdir fakeReaddir
#define closedir fakeClosedir
#define dirent fakeDirent
#define DIR FakeDIR
#define stat fakeStat
#define fopen fakeFopen

// navDirWalk.h's class as the listing sees it. Here it never knows more than the name, as on a card whose library it does not
// recognise: the listing then asks by name, which is the path these parts count.
static unsigned vblankCount = 0;
struct NavDirWalk {
	struct Extra { bool known = false; int attrs = -1; uint32_t size = 0, time = 0; };
	DIR *dir;
	explicit NavDirWalk(DIR *d, bool = true) : dir(d) {}
	dirent *next(Extra &x) { x = Extra(); ++vblankCount; return readdir(dir); }
};

// ---------------------------------------------------------------------------
// navCatalogue.h's capacity rules, pasted by the runner.
// ---------------------------------------------------------------------------
// PRODUCTION_CAPACITY_RULES

// ---------------------------------------------------------------------------
// The one listing definition: navListing.h as it is - included after the libc
// names above, so its .md check opens files on the fake card - and
// navListingInputs.h, pasted by the runner with its two includes stood in for
// by the fake CIniFile and the capacity rules above.
// ---------------------------------------------------------------------------
#include "navListing.h"
#include "navFirstFolder.h"
// PRODUCTION_LISTING_INPUTS

// ---------------------------------------------------------------------------
// fileBrowse.cpp, pasted by the runner.
// ---------------------------------------------------------------------------
// PRODUCTION_DIRENTRY

int file_count = 0;
int last_used_box = 0;
// The button strip is held while the list is read again (graphics/navFooter.h): the reader takes the hold
// when it starts and gives it back on every way out. Counted here; listHere() checks it for every listing.
static int footerHolds = 0, footerHoldsTaken = 0;
struct NavFooterListHold {
	NavFooterListHold() { ++footerHolds; ++footerHoldsTaken; }
	~NavFooterListHold() { --footerHolds; }
};
static int fileStartPos = 0;
static bool backFound = false;
bool dirInfoIniFound = false;
bool pageLoaded[NAV_DIRINFO_MAX_PAGES] = {false};
char path[PATH_MAX] = {0};
static std::vector<DirEntry> navBrowseEntries;
static std::string navBrowsePath;
static bool navRestoreBrowseListing = false;
static int navBrowseFileStart = 0;
static void navRecentListing(std::vector<DirEntry> &, const std::vector<std::string_view> &) {}
// fileBrowse.cpp's own store of the hand-made orders, the real one.
static NavFolderOrder::Store navOrderStore;

// PRODUCTION_LISTING_CODE

// ---------------------------------------------------------------------------
// navFsHooks.cpp, pasted by the runner, with its real-call halves faked by the
// card below.
// ---------------------------------------------------------------------------
struct _reent {
	int _errno;
};
static std::vector<std::string> gCatalogueNotes;
void navCatalogueNoteChange(const char *p) { gCatalogueNotes.push_back(p ? p : "(unknown)"); }
// graphics/themePackIo.cpp's hook (the prepared theme drops itself on a theme
// or colour-table write): the harness records what it is told.
static std::vector<std::string> gThemePackNotes;
void themePackNoteChange(const char *p) { gThemePackNotes.push_back(p ? p : "(unknown)"); }
// The tiles read ahead and the kept answers hear of the same writes (nav_page_ahead_test, nav_game_kept_test).
namespace NavPageAhead { void noteChange(const char *) {} }
void navGameNoteChange(const char *) {}
void gamePreviewNoteChange(const char *) {}
// So do the kept names (kept_names_test.py); here nothing is known absent, so every read reaches the card.
namespace NavKeptNames { bool absent(const char *) { return false; } void noteChange(const char *) {} }

extern "C" {
int __real__open_r(struct _reent *r, const char *p, int flags, int mode);
int __real__stat_r(struct _reent *, const char *, struct stat *) { return -1; }   // not reached here
int __real__unlink_r(struct _reent *r, const char *p);
int __real__rename_r(struct _reent *r, const char *from, const char *to);
int __real__rmdir_r(struct _reent *r, const char *p);
int __real_rmdir(const char *p);
int __real_mkdir(const char *p, mode_t mode);
int __real_FAT_setAttr(const char *p, unsigned attr);
}

// PRODUCTION_FS_HOOKS

static int failWith(struct _reent *r, int e) {
	if (r) r->_errno = e;
	errno = e;
	return -1;
}
extern "C" int __real__open_r(struct _reent *r, const char *p, int flags, int) {
	Node *parent = nullptr;
	Node *n = card.find(p, &parent);
	if (!n) {
		if (!(flags & O_CREAT) || !parent) return failWith(r, ENOENT);
		n = &card.add(p, false, 0);
	}
	if (flags & O_TRUNC) n->size = 0;
	if (NavListingCache::openChangesListing(flags)) n->mtime = ++card.clock;
	return 3;
}
extern "C" int __real__unlink_r(struct _reent *r, const char *p) {
	Node *parent = nullptr;
	Node *n = card.find(p, &parent);
	if (!n || n->dir || !parent) return failWith(r, ENOENT);
	parent->kids.erase(parent->kids.begin() + (n - parent->kids.data()));
	return 0;
}
extern "C" int __real__rename_r(struct _reent *r, const char *from, const char *to) {
	Node *parent = nullptr;
	Node *n = card.find(from, &parent);
	if (!n || !parent || card.find(to)) return failWith(r, EEXIST);
	Node moved = *n;
	parent->kids.erase(parent->kids.begin() + (n - parent->kids.data()));
	Node *toParent = nullptr;
	std::string leaf;
	card.find(to, &toParent, &leaf);
	if (!toParent) return failWith(r, ENOENT);
	moved.name = leaf;
	toParent->kids.push_back(moved);
	return 0;
}
extern "C" int __real__rmdir_r(struct _reent *r, const char *p) {
	Node *parent = nullptr;
	Node *n = card.find(p, &parent);
	if (!n || !n->dir || !parent || !n->kids.empty()) return failWith(r, ENOTEMPTY);
	parent->kids.erase(parent->kids.begin() + (n - parent->kids.data()));
	return 0;
}
extern "C" int __real_rmdir(const char *p) {
	struct _reent r{0};
	return __real__rmdir_r(&r, p);
}
extern "C" int __real_mkdir(const char *p, mode_t) {
	if (card.find(p)) return failWith(nullptr, EEXIST);
	card.add(p, true);
	return 0;
}
extern "C" int __real_FAT_setAttr(const char *p, unsigned attr) {
	Node *n = card.find(p);
	if (!n) return failWith(nullptr, ENOENT);
	n->hidden = (attr & ATTR_HIDDEN) != 0;
	return 0;
}

// inifile.cpp's fopen() (see the top). What newlib's fopen() hands _open_r for
// each mode, through the production wrapper - or, while gHooksDeaf, straight to
// the card, as a write the wrappers never heard would.
static bool gHooksDeaf = false;
FILE *iniFopen(const char *name, const char *mode) {
	const std::string p = std::strchr(name, ':') ? std::string(name) : card.join(name);
	if (std::strpbrk(mode, "wa+")) {
		int flags = mode[0] == 'w' ? (O_WRONLY | O_CREAT | O_TRUNC) : mode[0] == 'a' ? (O_WRONLY | O_CREAT | O_APPEND) : O_RDWR;
		if (std::strchr(mode, '+')) flags = (flags & ~O_ACCMODE) | O_RDWR;
		struct _reent r{0};
		if (gHooksDeaf) __real__open_r(&r, p.c_str(), flags, 0666);
		else __wrap__open_r(&r, p.c_str(), flags, 0666);
		hostMkdirs(parentOf(p));
	} else {
		++gOps.iniLoads;
	}
	return hostFopen(p.c_str(), mode);
}

// ---------------------------------------------------------------------------
// The menu, as far as listings go: what browseForFile() does on every entry
// (chdir, then getDirectoryContents with main.cpp's extension list), and the
// menu's own writes, each made through the wrapper the console links.
// ---------------------------------------------------------------------------
static const std::vector<std::string_view> kExts = {".nds", ".dsi", ".ids", ".srl", ".app", ".argv", ".agb", ".gba", ".mb"};
static std::vector<std::string_view> gExts = kExts;

struct Listing {
	std::vector<DirEntry> entries;
	int fileCount = 0, fileStartPos = 0;
	bool backFound = false, dirInfo = false;
	Ops ops;
};

static Listing listHere() {
	Listing l;
	const Ops before = gOps;
	const int holdsBefore = footerHoldsTaken;
	getDirectoryContents(l.entries, gExts);
	CHECK(footerHoldsTaken == holdsBefore + 1 && footerHolds == 0,
	      "the button strip's hold: taken %d time(s) for one listing, %d still held after it", footerHoldsTaken - holdsBefore, footerHolds);
	l.fileCount = file_count;
	l.fileStartPos = fileStartPos;
	l.backFound = backFound;
	l.dirInfo = dirInfoIniFound;
	l.ops.opendirs = gOps.opendirs - before.opendirs;
	l.ops.readdirs = gOps.readdirs - before.readdirs;
	l.ops.getattrs = gOps.getattrs - before.getattrs;
	l.ops.stats = gOps.stats - before.stats;
	l.ops.accesses = gOps.accesses - before.accesses;
	l.ops.iniLoads = gOps.iniLoads - before.iniLoads;
	l.ops.service = gOps.service - before.service;
	return l;
}

// What the card says right now, whatever is cached: the same function, run
// with the cache out of reach (running from "fat:" makes an "sd:" folder
// uncacheable, so it neither reads nor stores).
static Listing freshHere() {
	const bool keep = gSys.runFromSD;
	gSys.runFromSD = false;
	Listing l = listHere();
	gSys.runFromSD = keep;
	return l;
}

static bool same(const Listing &a, const Listing &b, std::string *why = nullptr) {
	auto say = [&](const std::string &s) {
		if (why) *why = s;
		return false;
	};
	if (a.entries.size() != b.entries.size())
		return say("size " + std::to_string(a.entries.size()) + " vs " + std::to_string(b.entries.size()));
	for (size_t i = 0; i < a.entries.size(); ++i) {
		const DirEntry &x = a.entries[i], &y = b.entries[i];
		if (x.name != y.name || x.isDirectory != y.isDirectory || x.position != y.position ||
		    x.customPos != y.customPos || x.fileSize != y.fileSize || x.fatTime != y.fatTime || x.beside != y.beside || x.fullPath != y.fullPath)
			return say("entry " + std::to_string(i) + ": " + x.name + " vs " + y.name);
	}
	if (a.fileCount != b.fileCount) return say("file_count");
	if (a.fileStartPos != b.fileStartPos) return say("fileStartPos");
	if (a.backFound != b.backFound) return say("backFound");
	if (a.dirInfo != b.dirInfo) return say("dirInfo");
	return true;
}

static std::string names(const Listing &l) {
	std::string s;
	for (const DirEntry &e : l.entries) s += (s.empty() ? "" : ",") + e.name;
	return s;
}

static Listing go(const std::string &to) {
	CHECK(card.chdir(to), "chdir %s from %s", to.c_str(), card.cwd.c_str());
	return listHere();
}
static Listing enter(const std::string &name) { return go(card.join(name)); }
static Listing back() { return go(card.join("..")); }

// The listing here, from wherever it comes, must be what the card says.
static void expectFresh(const char *what) {
	const Listing a = listHere();
	const Listing b = freshHere();
	std::string why;
	CHECK(same(a, b, &why), "%s: listing differs from the card at %s (%s)\n    got   %s\n    card  %s", what,
	      card.cwd.c_str(), why.c_str(), names(a).c_str(), names(b).c_str());
}

// The menu's writes, by the calls the console makes for them.
static struct _reent gReent{0};
static int menuFopenWrite(const std::string &p) { return __wrap__open_r(&gReent, p.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0666); }
static int menuFopenAppend(const std::string &p) { return __wrap__open_r(&gReent, p.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0666); }
static int menuFopenRead(const std::string &p) { return __wrap__open_r(&gReent, p.c_str(), O_RDONLY, 0); }
static int menuRemove(const std::string &p) { return __wrap__unlink_r(&gReent, p.c_str()); }
static int menuRename(const std::string &a, const std::string &b) { return __wrap__rename_r(&gReent, a.c_str(), b.c_str()); }
static int menuMkdir(const std::string &p) { return __wrap_mkdir(p.c_str(), 0777); }
static int menuRmdir(const std::string &p) { return __wrap__rmdir_r(&gReent, p.c_str()); }
// fileBrowse.cpp's hide/unhide: FAT_setAttr(name, FAT_getAttr(name) ^ ATTR_HIDDEN).
static int menuToggleHidden(const std::string &name) {
	const int attr = FAT_getAttr(name.c_str());
	return __wrap_FAT_setAttr(name.c_str(), (unsigned)(attr ^ ATTR_HIDDEN));
}
// The drop of a carried entry (fileBrowse.cpp carryRun()): the folder's whole
// new order saved through the order store - the real one, over the real file,
// its save heard through iniFopen() - and the sort left as it is.
static bool menuReorder(const std::vector<std::string> &order) {
	char cwd[PATH_MAX];
	fakeGetcwd(cwd, sizeof(cwd));
	std::vector<std::string> names;
	for (const std::string &n : order)
		if (n != "..") names.push_back(n);
	const bool saved = navOrderStore.save(cwd, names);
	CHECK(saved, "the order store saved %s's new order", cwd);
	return saved;
}
// A launch, as fileBrowse.cpp writes it before handing over (the same calls):
// extras/ made, the game moved to the front of this folder's RECENT list, its
// play count raised - each file saved by the real CIniFile.
static void menuLaunch(const std::string &name) {
	char cwd[PATH_MAX];
	fakeGetcwd(cwd, sizeof(cwd));
	menuMkdir("sd:/_nds/TWiLightMenu/extras");
	CIniFile recentlyPlayedIni(recentlyPlayedIniPath);
	std::vector<std::string> recentlyPlayed;
	recentlyPlayedIni.GetStringVector("RECENT", cwd, recentlyPlayed, ':');
	std::vector<std::string>::iterator it = std::find(recentlyPlayed.begin(), recentlyPlayed.end(), name);
	if (it != recentlyPlayed.end()) {
		recentlyPlayed.erase(it);
	}
	recentlyPlayed.insert(recentlyPlayed.begin(), name);
	recentlyPlayedIni.SetStringVector("RECENT", cwd, recentlyPlayed, ':');
	recentlyPlayedIni.SaveIniFile(recentlyPlayedIniPath);
	CIniFile timesPlayedIni(timesPlayedIniPath);
	timesPlayedIni.SetInt(cwd, name, (timesPlayedIni.GetInt(cwd, name, 0) + 1));
	timesPlayedIni.SaveIniFile(timesPlayedIniPath);
}
// The order files as they were before this run: written straight to the card,
// with nothing kept in RAM yet to hear it (or, in the negative controls, to
// show that an unheard change IS stale).
static void iniBefore(const std::string &file, const std::string &text) { hostWrite(file, text); }

// ---------------------------------------------------------------------------
// The owner's card, as far as the v59e28 log shows it: sd:/roms holds gba,
// nds and one more; sd:/roms/nds holds fifteen genre folders; plus the dot
// files a Mac leaves, which the scan reads and skips.
// ---------------------------------------------------------------------------
static const char *kGenres[15] = {"Action & Shooters", "Action RPGs", "Arcade & Racing", "Brain & Puzzle",
                                  "Cozy & Life", "Fighting", "Kids & Movies", "Mario & Kirby", "Music & Rhythm",
                                  "Party", "Platformers", "Pokemon", "RPGs", "Sports", "Strategy"};

static void buildOwnerCard() {
	card = Card();
	card.sd.dir = true;
	card.fat.dir = true;
	card.add("sd:/_nds", true);
	card.add("sd:/_nds/TWiLightMenu", true);
	card.add("sd:/_nds/TWiLightMenu/extras", true);
	card.add("sd:/_nds/TWiLightMenu/cat", true);
	card.add("sd:/_nds/TWiLightMenu/icons", true);
	card.add("sd:/_nds/TWiLightMenu/preview.log", false, 100000);
	card.add("sd:/roms", true);
	card.add("sd:/roms/._.DS_Store", false, 4096);
	card.add("sd:/roms/gba", true);
	card.add("sd:/roms/nds", true);
	card.add("sd:/roms/Homebrew", true);
	card.add("sd:/roms/.DS_Store", false, 6148);
	card.add("sd:/roms/nds/._.DS_Store", false, 4096);
	card.add("sd:/roms/nds/.DS_Store", false, 6148);
	card.add("sd:/roms/nds/.Spotlight-V100", true);
	card.add("sd:/roms/nds/._Action RPGs", false, 4096);
	for (int i = 0; i < 15; ++i) {
		const std::string g = std::string("sd:/roms/nds/") + kGenres[i];
		card.add(g.c_str(), true);
		for (int k = 0; k < 4 + (i % 5) * 3; ++k) {
			char name[160];
			std::snprintf(name, sizeof(name), "%s/%s Game %02d (USA) (En,Fr,Es).nds", g.c_str(), kGenres[i], k);
			card.add(name, false, 8u * 1024 * 1024 + (u32)k * 4096);
		}
		card.add((g + "/saves").c_str(), true);
	}
	card.add("sd:/roms/gba/Advance Wars (USA).gba", false, 8u * 1024 * 1024);
	card.add("sd:/roms/Homebrew/DSi Tool App.nds", false, 512 * 1024);
	card.add("sd:/roms/Homebrew/Radio Check.nds", false, 300 * 1024);
	card.add("fat:/roms", true);
	card.add("fat:/roms/cart game.nds", false, 1024);
	card.cwd = "sd:/roms";
}

// A Mega Drive image header, as far as getDirectoryContents() checks it: the
// entry point at 4..7 (big-endian) and "SEGA" at 0x100.
static std::string mdHeader(bool valid) {
	std::string h(0x104, '\0');
	if (valid) {
		h[6] = 0x02;   // entry point 0x200
		std::memcpy(&h[0x100], "SEGA", 4);
	} else {
		h[4] = h[5] = h[6] = h[7] = (char)0xFF;
	}
	return h;
}

static void resetAll() {
	NavListingCache::resetForTest();
	gFailGetAttr.clear();
	gFailStat.clear();
	gFailOpen.clear();
	gFailRead.clear();
	gFailReaddirAt = 0;
	gFailAccess = false;
	gPosixReaddir = false;
	gExts = kExts;
	gMs = FakeMs();
	gSys = FakeSys();
	gLibraryView = true;
	gHooksDeaf = false;
	// The INI side of the card: empty but for extras/, as on a card before any
	// launch, reorder or dirInfo.twlm.ini. The store forgets what it read.
	hostRemoveTree("sd:");
	hostMkdirs("sd:/_nds/TWiLightMenu/extras");
	navOrderStore = NavFolderOrder::Store();
	navOrderStore.setPath(gameOrderIniPath);
	gNotes.clear();
	gCatalogueNotes.clear();
	buildOwnerCard();
}

// ---------------------------------------------------------------------------
// Part A: the cache on its own
// ---------------------------------------------------------------------------
struct Rec {
	std::string name;
	bool isDirectory = false;
	int position = 0;
	bool customPos = false;
	u32 fileSize = 0;
	u32 fatTime = 0;
	uint8_t beside = 0;
};

static std::vector<Rec> recs(int n, size_t nameLen, const char *stem) {
	std::vector<Rec> v;
	for (int i = 0; i < n; ++i) {
		Rec r;
		char b[16];
		std::snprintf(b, sizeof(b), "%04d", i);
		r.name = std::string(stem) + b;
		if (r.name.size() < nameLen) r.name += std::string(nameLen - r.name.size(), 'x');
		r.position = i;
		r.fileSize = (u32)i * 100;
		r.fatTime = (u32)i + 7;
		r.beside = i & 15;
		r.isDirectory = (i % 3) == 0;
		r.customPos = (i % 5) == 0;
		v.push_back(r);
	}
	return v;
}

// Is a listing kept for `cwd` under `sig`? (A restore: it counts as a use.)
static bool kept(const char *cwd, uint32_t sig = 1) {
	NavListingCache::Meta m;
	std::vector<Rec> out;
	return NavListingCache::restore(cwd, sig, out, m);
}

static void partA() {
	using namespace NavListingCache;
	std::printf("Part A: the cache on its own\n");
	std::string k;

	// --- keys
	CHECK(normalise("sd:/roms/nds/", nullptr, k) && k == "sd:/roms/nds", "trailing slash: %s", k.c_str());
	CHECK(normalise("SD:/ROMS/NDS", nullptr, k) && k == "sd:/roms/nds", "case: %s", k.c_str());
	CHECK(normalise("sd:/", nullptr, k) && k == "sd:/", "root: %s", k.c_str());
	CHECK(normalise("sd:/roms//nds/./x/../", nullptr, k) && k == "sd:/roms/nds", "dots: %s", k.c_str());
	CHECK(normalise("sd:\\roms\\nds", nullptr, k) && k == "sd:/roms/nds", "backslash: %s", k.c_str());
	CHECK(normalise("sd:/roms/Game. ", nullptr, k) && k == "sd:/roms/game", "trailing dot/space: %s", k.c_str());
	CHECK(normalise("Game.nds", "sd:/roms/nds/", k) && k == "sd:/roms/nds/game.nds", "relative: %s", k.c_str());
	CHECK(normalise("../x", "sd:/roms/nds/", k) && k == "sd:/roms/x", "dotdot relative: %s", k.c_str());
	CHECK(normalise("/_nds/a", "sd:/roms/", k) && k == "sd:/_nds/a", "device-less absolute: %s", k.c_str());
	CHECK(normalise("sd:x", "sd:/roms/", k) && k == "sd:/roms/x", "device-relative, same device: %s", k.c_str());
	CHECK(!normalise("fat:x", "sd:/roms/", k), "device-relative on another device cannot resolve");
	CHECK(!normalise("x", nullptr, k), "relative without a cwd cannot resolve");
	CHECK(!normalise("sd:/..", nullptr, k), "above the root cannot resolve");
	CHECK(!normalise("", "sd:/", k), "empty cannot resolve");
	CHECK(onDevice("sd:/roms/", "sd:") && onDevice("SD:/", "sd:") && !onDevice("fat:/roms", "sd:") &&
	          !onDevice("sdx:/", "sd:") && !onDevice("sd:", "sd:"),
	      "onDevice");

	// --- which opens are writes
	CHECK(!openChangesListing(O_RDONLY), "O_RDONLY is not a write");
	CHECK(openChangesListing(O_WRONLY | O_CREAT | O_TRUNC), "\"wb\"");
	CHECK(openChangesListing(O_WRONLY | O_CREAT | O_APPEND), "\"ab\"");
	CHECK(openChangesListing(O_RDWR), "\"r+b\"");
	CHECK(openChangesListing(O_RDONLY | O_CREAT), "O_CREAT alone");

	// --- the signature covers every setting the scan reads
	const std::vector<std::string_view> e1 = {".nds", ".gba"}, e2 = {".nds"}, e3 = {".nds", ".gbc"};
	const uint32_t s0 = signature(false, true, 0, true, e1);
	CHECK(s0 == signature(false, true, 0, true, e1), "signature is stable");
	CHECK(s0 != signature(true, true, 0, true, e1), "showHidden");
	CHECK(s0 != signature(false, false, 0, true, e1), "showDirectories");
	CHECK(s0 != signature(false, true, 4, true, e1), "sortMethod");
	CHECK(s0 != signature(false, true, 0, false, e1), "capacity");
	CHECK(s0 != signature(false, true, 0, true, e2), "extension removed");
	CHECK(s0 != signature(false, true, 0, true, e3), "extension changed");

	// --- round trip, including an empty folder and non-ASCII names
	resetForTest();
	std::vector<Rec> a = recs(40, 30, "Game ");
	a[3].name = "Pok\xc3\xa9mon Black.nds";
	Meta m{41, 7, true}, m2;
	CHECK(store("sd:/roms/nds/", 5, a, m), "store 40");
	std::vector<Rec> b;
	CHECK(restore("SD:/roms/nds", 5, b, m2), "restore under another spelling of the same folder");
	bool eq = a.size() == b.size() && m2.fileCount == 41 && m2.fileStartPos == 7 && m2.backFound;
	for (size_t i = 0; eq && i < a.size(); ++i)
		eq = a[i].name == b[i].name && a[i].isDirectory == b[i].isDirectory && a[i].position == b[i].position &&
		     a[i].customPos == b[i].customPos && a[i].fileSize == b[i].fileSize && a[i].fatTime == b[i].fatTime && a[i].beside == b[i].beside;
	CHECK(eq, "round trip is exact");
	CHECK(!restore("sd:/roms/nds", 6, b, m2), "another signature misses");
	CHECK(!kept("sd:/roms/nds", 5), "and the listing kept under the old signature is gone");
	std::vector<Rec> none;
	CHECK(store("sd:/empty", 1, none, m) && restore("sd:/empty", 1, b, m2) && b.empty(), "an empty folder is kept");

	// --- the budget, the folder limit, and the way up protected
	resetForTest();
	const char *chain[3] = {"sd:/", "sd:/a", "sd:/a/b"};
	for (const char *c : chain) store(c, 1, recs(20, 40, "x"), m);
	for (int i = 0; i < kMaxFolders + 4; ++i) {
		const std::string p = "sd:/a/b/c" + std::to_string(i);
		store(p.c_str(), 1, recs(20, 40, "y"), m);
		// Storing a child of sd:/a/b: its whole way up must survive.
		CHECK(stats().folders <= kMaxFolders && stats().bytes <= kBudgetBytes, "bounded after %d", i);
	}
	CHECK(kept("sd:/", 1) && kept("sd:/a", 1) && kept("sd:/a/b", 1), "the way up from the last stored folder is kept");
	CHECK(stats().evictions > 0, "something was evicted");
	CHECK(stats().bytes <= kBudgetBytes, "bytes %u within %zu", stats().bytes, kBudgetBytes);

	// An 8.3 alias in the folder's own path: never a key. A change spelled with
	// the long name could not reach a listing kept under the alias.
	resetForTest();
	const char *whyNot = nullptr;
	CHECK(!store("sd:/ROMS~1/nds", 1, recs(3, 10, "a"), m, &whyNot) && whyNot &&
	          std::strcmp(whyNot, "8.3 alias in the path") == 0,
	      "a folder reached by its alias is not kept (%s)", whyNot ? whyNot : "");
	CHECK(!store("sd:/roms/Best~2", 1, recs(3, 10, "a"), m), "nor one whose name merely looks like one");
	CHECK(!kept("sd:/ROMS~1/nds") && stats().unkeyable == 2 && stats().folders == 0, "unkeyable counted, nothing kept");
	CHECK(store("sd:/roms/tilde~x", 1, recs(3, 10, "a"), m), "a tilde without a digit is an ordinary name");

	// mix(): the one door for inputs the scan comes to read later.
	CHECK(mix(s0, 1) != s0 && mix(s0, 1) != mix(s0, 2) && mix(mix(s0, 1), 2) != mix(mix(s0, 2), 1),
	      "mix() changes the signature, by value and by order");

	// The scan window guard closes the window however a scan ends: an early
	// return that never stored must not leave a later scan of the same folder
	// looking raced.
	resetForTest();
	{
		ScanWindow w;
		w.begin("sd:/early");
		noteChange("sd:/early/x.nds", nullptr, Change::Write);   // marks that scan
	}   // ...which ends here without a store, as a dirInfo folder's does
	CHECK(store("sd:/early", 1, recs(3, 10, "e"), m), "the guard closed the window: nothing lingers to mark a later store");
	resetForTest();
	scanBegin("sd:/early");
	noteChange("sd:/early/x.nds", nullptr, Change::Write);
	CHECK(!store("sd:/early", 1, recs(3, 10, "e"), m, &whyNot) && std::strcmp(whyNot, "changed while scanned") == 0,
	      "while a raced scan in the same window is not (%s)", whyNot);
	discardScan("sd:/early");
	CHECK(stats().readErrors == 1 && stats().folders == 0, "discardScan counts and keeps nothing");

	// Byte budget, not only the folder count: big listings evict each other.
	resetForTest();
	for (int i = 0; i < 5; ++i) store(("sd:/big" + std::to_string(i)).c_str(), 1, recs(200, 60, "z"), m);
	CHECK(stats().bytes <= kBudgetBytes && stats().folders < 5, "byte budget binds: %d folders, %u bytes",
	      stats().folders, stats().bytes);

	// Too big on its own: not kept, and what was kept for that folder goes too.
	resetForTest();
	store("sd:/huge", 1, recs(10, 20, "h"), m);
	CHECK(kept("sd:/huge"), "small listing kept");
	CHECK(!store("sd:/huge", 1, recs(900, 60, "h"), m), "900 long names do not fit");
	CHECK(!kept("sd:/huge"), "the older listing of the same folder is not left behind");
	CHECK(stats().tooBig == 1, "counted as too big");

	// --- invalidation rules
	resetForTest();
	for (const char *c : {"sd:/", "sd:/roms", "sd:/roms/nds", "sd:/roms/nds/rpg", "sd:/roms/nds/rpg/deep", "sd:/roms2"})
		store(c, 1, recs(3, 10, "r"), m);
	noteChange("sd:/_nds/TWiLightMenu/preview.log", nullptr, Change::Write);
	CHECK(stats().folders == 6, "a log append drops nothing");
	noteChange("sd:/roms/nds/rpg/Game.nds", nullptr, Change::Remove);
	CHECK(!kept("sd:/roms/nds/rpg") && kept("sd:/roms/nds") && kept("sd:/roms/nds/rpg/deep"),
	      "a file change drops its folder only");
	store("sd:/roms/nds/rpg", 1, recs(3, 10, "r"), m);
	noteChange("sd:/roms/nds/rpg", nullptr, Change::Rename);
	CHECK(!kept("sd:/roms/nds") && !kept("sd:/roms/nds/rpg") && !kept("sd:/roms/nds/rpg/deep") && kept("sd:/roms") &&
	          kept("sd:/roms2"),
	      "a folder change drops its parent, itself and everything under it, and no sibling that merely shares a prefix");
	noteChange("sd:/roms", nullptr, Change::Attr);
	CHECK(!kept("sd:/") && !kept("sd:/roms") && kept("sd:/roms2"), "a top-level folder's parent is the root");
	// The top lists "roms" by whether a game is in it, however deep; no other folder's inside matters to it.
	for (const char *c : {"sd:/", "sd:/games"}) store(c, 1, recs(3, 10, "r"), m);
	noteChange("sd:/games/a/x.nds", nullptr, Change::Write);
	noteChange("sd:/roms2/nds/x.nds", nullptr, Change::Write);
	CHECK(kept("sd:/"), "a game in another folder leaves the top alone");
	noteChange("sd:/roms/nds/x.nds", nullptr, Change::Write);
	CHECK(!kept("sd:/") && kept("sd:/games"), "a game copied into roms/nds drops the top");
	store("sd:/roms", 1, recs(3, 10, "r"), m);
	noteChange("x.nds", "sd:/roms/", Change::Write);
	CHECK(!kept("sd:/roms"), "relative path resolved against the working directory");
	store("sd:/roms", 1, recs(3, 10, "r"), m);
	noteChange("SD:/ROMS/X.NDS", nullptr, Change::Write);
	CHECK(!kept("sd:/roms"), "case does not hide a change");
	store("sd:/roms", 1, recs(3, 10, "r"), m);
	store("sd:/games", 1, recs(3, 10, "r"), m);
	noteChange("fat:/roms/x.nds", nullptr, Change::Write);
	CHECK(!kept("sd:/roms") && kept("sd:/games"),
	      "the same path on another device drops it too (fat: can be a second name for the SD card), and nothing else");
	store("sd:/roms", 1, recs(3, 10, "r"), m);
	const uint32_t allBefore = stats().dropAlls;
	noteChange("sd:/_nds/TWiLightMenu/extras/gameorder.ini", nullptr, Change::Write);
	CHECK(stats().folders == 0 && stats().dropAlls == allBefore + 1, "a sort input drops everything");
	store("sd:/roms", 1, recs(3, 10, "r"), m);
	noteChange("sd:/roms/Pok\xc3\xa9mon/x.sav", nullptr, Change::Write);
	CHECK(stats().folders == 0, "a non-ASCII path drops everything (FAT folds case beyond ASCII)");
	store("sd:/roms", 1, recs(3, 10, "r"), m);
	const int standing = stats().folders;
	noteChange("sd:/_nds/TWiLightMenu/cache/~8119cc21.img", nullptr, Change::Write);
	CHECK(standing && stats().folders == standing, "a drawn case's own file (\"~\" and digits, nothing in front) drops no list");
	noteChange("sd:/ROMS~1/x.sav", nullptr, Change::Write);
	CHECK(stats().folders == 0, "an 8.3 alias drops everything");
	store("sd:/roms", 1, recs(3, 10, "r"), m);
	noteChange("fat:relative", "sd:/roms/", Change::Write);
	CHECK(stats().folders == 0, "an unresolvable path drops everything");
	store("sd:/roms", 1, recs(3, 10, "r"), m);
	noteChange("sd:/", nullptr, Change::Attr);
	CHECK(stats().folders == 0, "the device root itself drops everything");
	CHECK(takeDropNote() != nullptr && takeDropNote() == nullptr, "a drop leaves one note for the next listing");
}

// ---------------------------------------------------------------------------
// Part B: Enter/Back through the real getDirectoryContents()
// ---------------------------------------------------------------------------
static void partB() {
	std::printf("Part B: Enter/Back through the real getDirectoryContents()\n");
	resetAll();

	// First visits scan and keep; revisits touch nothing on the card.
	Listing roms = listHere();
	CHECK(roms.ops.readdirs > 0 && roms.ops.stats == 3, "first roms listing scans: %d readdir %d stat",
	      roms.ops.readdirs, roms.ops.stats);
	CHECK(names(roms) == "gba,Homebrew,nds", "roms: %s", names(roms).c_str());
	Listing nds = enter("nds");
	CHECK(nds.entries.size() == 15 && nds.ops.stats == 15, "nds scan: %zu entries", nds.entries.size());
	Listing rpg = enter("Action RPGs");
	CHECK(rpg.ops.card() > 0, "Action RPGs scanned");
	Listing b1 = back();
	CHECK(b1.ops.card() == 0 && b1.ops.service == 0, "Back to nds reads nothing: %d card ops, %d service",
	      b1.ops.card(), b1.ops.service);
	CHECK(same(b1, nds), "and gives the same listing");
	Listing b2 = back();
	CHECK(b2.ops.card() == 0 && same(b2, roms), "Back to roms reads nothing");
	Listing e2 = enter("nds");
	CHECK(e2.ops.card() == 0, "Enter into a folder left a moment ago reads nothing");
	Listing e3 = enter("Action RPGs");
	CHECK(e3.ops.card() == 0, "nor does one visited earlier");
	expectFresh("revisit");
	bool sawHit = false;
	for (const std::string &n : gNotes) sawHit = sawHit || n.find("nav: dir cache hit entries=") == 0;
	CHECK(sawHit, "hits are logged");

	// --- hide and unhide (FAT_setAttr), in the folder and from its parent
	go("sd:/roms/nds/Action RPGs");
	menuToggleHidden("Action RPGs Game 01 (USA) (En,Fr,Es).nds");
	expectFresh("hide a game");
	CHECK(listHere().entries.size() == rpg.entries.size() - 1, "the hidden game is gone");
	menuToggleHidden("Action RPGs Game 01 (USA) (En,Fr,Es).nds");
	expectFresh("unhide it");
	back();
	menuToggleHidden("Cozy & Life");
	expectFresh("hide a folder from its parent");
	CHECK(listHere().entries.size() == 14, "14 genres after hiding one");
	menuToggleHidden("Cozy & Life");
	expectFresh("unhide the folder");

	// --- unhide by rename (".name" -> "name"), relative to the working directory
	enter("Arcade & Racing");
	{
		struct _reent r{0};
		__real__open_r(&r, "sd:/roms/nds/Arcade & Racing/.Secret Racer.nds", O_WRONLY | O_CREAT, 0);   // put there before this run
	}
	NavListingCache::resetForTest();
	listHere();
	menuRename(".Secret Racer.nds", "Secret Racer.nds");
	expectFresh("unhide by rename");
	bool found = false;
	for (const DirEntry &e : listHere().entries) found = found || e.name == "Secret Racer.nds";
	CHECK(found, "the renamed game is listed");

	// --- a game moved between two kept folders: only the SOURCE side's report
	// can drop the folder it left
	go("sd:/roms/nds/Fighting");
	const size_t fightingBefore = listHere().entries.size();
	go("sd:/roms/nds/Arcade & Racing");
	listHere();
	menuRename("sd:/roms/nds/Fighting/Fighting Game 00 (USA) (En,Fr,Es).nds",
	           "sd:/roms/nds/Arcade & Racing/Fighting Game 00 (USA) (En,Fr,Es).nds");
	expectFresh("a game moved in");
	go("sd:/roms/nds/Fighting");
	expectFresh("the folder it moved out of");
	CHECK(listHere().entries.size() == fightingBefore - 1, "the moved game is gone from where it was");
	go("sd:/roms/nds/Arcade & Racing");

	// --- delete (remove -> _unlink_r)
	const size_t beforeDelete = listHere().entries.size();
	menuRemove("Secret Racer.nds");
	expectFresh("delete a game");
	CHECK(listHere().entries.size() == beforeDelete - 1, "one fewer after delete");

	// --- rename a folder: parent, itself and below are all dropped; a new folder
	// with the old name must not inherit the old listing
	go("sd:/roms/nds/Brain & Puzzle");
	const Listing puzzle = listHere();
	back();
	menuRename("sd:/roms/nds/Brain & Puzzle", "sd:/roms/nds/Puzzle");
	expectFresh("rename a folder, seen from its parent");
	menuMkdir("sd:/roms/nds/Brain & Puzzle");
	Listing reborn = enter("Brain & Puzzle");
	CHECK(reborn.entries.empty() && !puzzle.entries.empty(), "a new folder under an old name is listed fresh (%zu)",
	      reborn.entries.size());
	expectFresh("new folder under an old name");
	back();
	menuRmdir("sd:/roms/nds/Brain & Puzzle");
	expectFresh("rmdir");

	// --- reorder (move-app): gameorder.ini plus Custom sort
	go("sd:/roms/nds/Party");
	Listing party = listHere();
	std::vector<std::string> order;
	for (const DirEntry &e : party.entries) order.push_back(e.name);
	std::reverse(order.begin(), order.end());
	menuReorder(order);
	expectFresh("reorder");
	CHECK(listHere().entries.front().name == order.front(), "the custom order is what is listed");
	// Change the order again with the sort already Custom: only the INI moves.
	std::rotate(order.begin(), order.begin() + 1, order.end());
	listHere();
	menuReorder(order);
	expectFresh("reorder again, same sort");
	CHECK(listHere().entries.front().name == order.front(), "the second order is what is listed");

	// --- sort method changed with no write at all
	gMs.sortMethod = TWLSettings::ESortFileType;
	expectFresh("sort method changed");
	gMs.sortMethod = TWLSettings::ESortAlphabetical;
	expectFresh("sort method back");

	// --- Recent after a launch: recentlyplayed.ini and timesplayed.ini
	go("sd:/roms/nds/RPGs");
	gMs.sortMethod = TWLSettings::ESortRecent;
	Listing rpgs = listHere();
	const std::string last = rpgs.entries.back().name;
	go("sd:/roms/nds");
	listHere();
	go("sd:/roms/nds/RPGs");
	menuLaunch(last);
	expectFresh("recently played after a launch");
	CHECK(listHere().entries.front().name == last, "the game just played sorts first");
	gMs.sortMethod = TWLSettings::ESortMostPlayed;
	listHere();
	menuLaunch(rpgs.entries[1].name);
	expectFresh("times played after a launch");
	gMs.sortMethod = TWLSettings::ESortAlphabetical;

	// --- card writes by the menu itself
	go("sd:/roms/nds/Sports");
	listHere();
	const NavListingCache::Stats s0 = NavListingCache::stats();
	menuFopenAppend("sd:/_nds/TWiLightMenu/preview.log");
	menuFopenWrite("sd:/_nds/TWiLightMenu/settings.ini");
	menuFopenRead("sd:/roms/nds/Sports/Sports Game 00 (USA) (En,Fr,Es).nds");
	CHECK(NavListingCache::stats().drops == s0.drops, "log, settings and reads drop nothing");
	CHECK(listHere().ops.card() == 0, "Sports is still served from RAM after them");
	menuMkdir("saves2");   // a folder the scan lists: must appear
	expectFresh("mkdir in a kept folder");
	menuFopenWrite("Sports Game 00 (USA) (En,Fr,Es).sav");   // next to the ROM: not listed, but a change
	expectFresh("a save written next to a ROM");
	menuFopenWrite("Sports Game 01 (USA) (En,Fr,Es).nds");   // a listed file rewritten: size and time change
	expectFresh("a listed file rewritten");
	go("sd:/roms/nds/Sports/saves");
	listHere();
	go("sd:/roms/nds/Sports");
	listHere();
	menuFopenWrite("sd:/roms/nds/Sports/saves/Sports Game 00.sav");
	CHECK(listHere().ops.card() == 0, "a write inside a subfolder leaves the parent's listing alone");
	go("sd:/roms/nds/Sports/saves");
	expectFresh("the subfolder itself");
	go("sd:/roms/nds/Sports");
	menuFopenWrite("SD:/ROMS/NDS/SPORTS/New Game.nds");
	expectFresh("a write spelled in capitals");
	menuFopenWrite("sd:/roms/nds/Sports/Pok\xc3\xa9mon Sports.nds");
	expectFresh("a non-ASCII name");
	iniBefore("sd:/roms/nds/Sports/dirInfo.twlm.ini", "[INFO]\nGAMES = 0\n");
	menuFopenWrite("sd:/roms/nds/Sports/dirInfo.twlm.ini");
	Listing di = listHere();
	CHECK(di.dirInfo, "a dirInfo.twlm.ini written here switches the folder to it");
	CHECK(freshHere().dirInfo, "as the card says");
	Listing di2 = listHere();
	CHECK(di2.ops.accesses > 0, "and a dirInfo listing is never served from RAM");
	menuRemove("sd:/roms/nds/Sports/dirInfo.twlm.ini");
	hostRemove("sd:/roms/nds/Sports/dirInfo.twlm.ini");
	expectFresh("dirInfo.twlm.ini removed again");

	// --- a write that lands in the folder WHILE it is being scanned: the scan
	// read the folder before the write, so what it built must not be kept
	go("sd:/roms/nds/Strategy");
	NavListingCache::resetForTest();
	gDuringScanAt = 3;
	gDuringScan = [] { menuFopenWrite("sd:/roms/nds/Strategy/Written Mid Scan.nds"); };
	Listing mid = listHere();
	CHECK(gDuringScan == nullptr, "the mid-scan write happened");
	bool midHas = false;
	for (const DirEntry &e : mid.entries) midHas = midHas || e.name == "Written Mid Scan.nds";
	CHECK(!midHas, "the scan that raced it could not see it (the card was read first)");
	CHECK(NavListingCache::stats().racedScans == 1 && NavListingCache::stats().folders == 0,
	      "so its listing was not kept (raced %u, kept %d)", NavListingCache::stats().racedScans,
	      NavListingCache::stats().folders);
	expectFresh("after a write raced the scan");
	// A write somewhere else during a scan does not stop the listing being kept.
	NavListingCache::resetForTest();
	gDuringScanAt = 2;
	gDuringScan = [] { menuFopenAppend("sd:/_nds/TWiLightMenu/preview.log"); };
	go("sd:/roms/nds/Pokemon");   // the scan
	CHECK(gDuringScan == nullptr, "the mid-scan append happened");
	CHECK(listHere().ops.card() == 0, "a mid-scan log append elsewhere still lets the folder be kept");
	// Nor does one that cannot be placed get past it.
	NavListingCache::resetForTest();
	gDuringScanAt = 2;
	gDuringScan = [] { struct _reent r{0}; __wrap__open_r(&r, "fat:relative.bin", O_WRONLY | O_CREAT, 0); };
	go("sd:/roms/nds/Platformers");   // the scan
	CHECK(gDuringScan == nullptr, "the unplaceable mid-scan write happened");
	CHECK(listHere().ops.card() > 0, "an unplaceable mid-scan write keeps the listing from being kept");
	expectFresh("after an unplaceable mid-scan write");

	// --- settings the scan reads
	go("sd:/roms");
	listHere();
	gMs.showHidden = true;
	expectFresh("show hidden on");
	gMs.showHidden = false;
	gMs.showDirectories = false;
	expectFresh("show directories off");
	NavGames::found = true;    // a row of games stands on its folders
	expectFresh("show directories off, and the games found");
	{ bool folders = false; for (const DirEntry &e : listHere().entries) folders |= e.isDirectory && e.name != ".."; CHECK(folders, "Folders: Hide does not empty a row of games"); }
	NavGames::found = false;
	gMs.showDirectories = true;
	gExts.push_back(".gbc");
	expectFresh("extension list changed");
	gExts.pop_back();
	expectFresh("extension list back");

	// --- the other device: a Slot-1 card browsed from an SD boot is never kept
	go("fat:/roms");
	Listing f1 = listHere();
	Listing f2 = listHere();
	CHECK(f1.ops.card() > 0 && f2.ops.card() > 0, "fat: is scanned every time when running from sd:");

	// --- the budget holds across a long browse
	resetAll();
	listHere();       // sd:/roms, as at boot
	enter("nds");
	for (int i = 0; i < 15; ++i) {
		enter(kGenres[i]);
		back();
		CHECK(NavListingCache::stats().bytes <= NavListingCache::kBudgetBytes &&
		          NavListingCache::stats().folders <= NavListingCache::kMaxFolders,
		      "bounded while browsing");
	}
	Listing up = back();
	CHECK(up.ops.card() == 0, "the way up survived a long browse (roms from RAM)");
	std::printf("  budget after browsing all 15 genres: %d folders, %u of %zu bytes, %u evictions\n",
	            NavListingCache::stats().folders, NavListingCache::stats().bytes, NavListingCache::kBudgetBytes,
	            NavListingCache::stats().evictions);

	// --- a card driver that returns "." and "..": backFound, the ".." kept at the
	// front and fileStartPos all come back from RAM exactly as a scan sets them
	resetAll();
	gDotEntries = true;
	listHere();
	Listing dd = enter("nds");
	CHECK(!dd.backFound && !dd.entries.empty() && dd.entries.front().name != ".." && dd.fileStartPos == 15,
	      "the library's row has no tile for the way up, whatever the card says of it: backFound %d first %s fileStartPos %d", dd.backFound,
	      dd.entries.empty() ? "" : dd.entries.front().name.c_str(), dd.fileStartPos);
	card.add("sd:/roms/nds/Party/Bare", true);
	go("sd:/roms/nds/Party/Bare");
	Listing bare = listHere();
	CHECK(bare.backFound && bare.entries.size() == 1 && bare.entries.front().name == ".." && bare.fileStartPos == 1,
	      "but an empty folder has it as its only tile: backFound %d, %zu tiles", bare.backFound, bare.entries.size());
	resetAll();
	gLibraryView = false;
	gDotEntries = true;
	listHere();
	dd = enter("nds");
	CHECK(dd.backFound && !dd.entries.empty() && dd.entries.front().name == ".." && dd.fileStartPos == 16,
	      "the \"..\" path is taken: backFound %d first %s fileStartPos %d", dd.backFound,
	      dd.entries.empty() ? "" : dd.entries.front().name.c_str(), dd.fileStartPos);
	enter("Party");
	Listing ddBack = back();
	CHECK(ddBack.ops.card() == 0 && same(ddBack, dd), "and a Back into it restores all of it from RAM");
	// What the last listing left in the globals must never leak into a hit.
	back();                // sd:/roms: it has a ".." in this mode
	backFound = false;
	fileStartPos = 99;
	Listing romsAgain = listHere();
	CHECK(romsAgain.ops.card() == 0 && romsAgain.backFound && same(romsAgain, freshHere()),
	      "sd:/roms from RAM with its own backFound and fileStartPos (%d, %d)", romsAgain.backFound,
	      romsAgain.fileStartPos);
	go("sd:/");            // the device root: no ".." even in this mode
	listHere();
	backFound = true;
	fileStartPos = 99;
	Listing rootAgain = listHere();
	CHECK(rootAgain.ops.card() == 0 && !rootAgain.backFound && same(rootAgain, freshHere()),
	      "the device root from RAM with its own backFound and fileStartPos (%d, %d)", rootAgain.backFound,
	      rootAgain.fileStartPos);
	gDotEntries = false;
	gLibraryView = true;

	// --- the whole card, once, then everything again: every listing equals the card
	resetAll();
	for (int round = 0; round < 2; ++round) {
		go("sd:/roms");
		expectFresh("roms");
		go("sd:/roms/nds");
		expectFresh("nds");
		for (int i = 0; i < 15; ++i) {
			go(std::string("sd:/roms/nds/") + kGenres[i]);
			expectFresh(kGenres[i]);
		}
	}
}

// ---------------------------------------------------------------------------
// Part C: the comparison can see a stale listing
// ---------------------------------------------------------------------------
static void partC() {
	std::printf("Part C: negative control\n");
	resetAll();
	go("sd:/roms/nds/Party");
	listHere();
	// Delete a game behind the cache's back: straight at the card, no wrapper.
	struct _reent r{0};
	__real__unlink_r(&r, "sd:/roms/nds/Party/Party Game 00 (USA) (En,Fr,Es).nds");
	const Listing a = listHere(), b = freshHere();
	CHECK(!same(a, b), "a change that bypasses the wrappers leaves a stale listing, and this harness sees it");
	// Hide behind its back: same.
	resetAll();
	go("sd:/roms/nds/Party");
	listHere();
	__real_FAT_setAttr("sd:/roms/nds/Party/Party Game 01 (USA) (En,Fr,Es).nds", ATTR_HIDDEN);
	CHECK(!same(listHere(), freshHere()), "an unreported hide is caught too");
	// And the same two through the wrappers are not stale (Part B's claim).
	resetAll();
	go("sd:/roms/nds/Party");
	listHere();
	menuRemove("sd:/roms/nds/Party/Party Game 00 (USA) (En,Fr,Es).nds");
	menuToggleHidden("Party Game 01 (USA) (En,Fr,Es).nds");
	CHECK(same(listHere(), freshHere()), "through the wrappers both are seen");
	// The catalogue hears every write too (its memo is forgotten under cat/).
	gCatalogueNotes.clear();
	menuFopenWrite("sd:/_nds/TWiLightMenu/cat/party_12345678.idx");
	CHECK(!gCatalogueNotes.empty() && gCatalogueNotes.back() == "sd:/_nds/twilightmenu/cat/party_12345678.idx",
	      "the catalogue is told, normalised: %s", gCatalogueNotes.empty() ? "" : gCatalogueNotes.back().c_str());
	// So is the prepared theme, with the same path (it decides for itself).
	gThemePackNotes.clear();
	menuFopenWrite("sd:/_nds/TWiLightMenu/dsimenu/themes/Cinnamoroll/grf/box.bmp");
	CHECK(!gThemePackNotes.empty() && gThemePackNotes.back() == "sd:/_nds/twilightmenu/dsimenu/themes/cinnamoroll/grf/box.bmp",
	      "the prepared theme is told, normalised: %s", gThemePackNotes.empty() ? "" : gThemePackNotes.back().c_str());
	// errno survives a wrapper.
	errno = 0;
	gReent._errno = 0;
	const int res = menuRemove("sd:/roms/nds/Party/no such game.nds");
	CHECK(res == -1 && gReent._errno == ENOENT, "the real call's errno is what the caller sees (%d)", gReent._errno);
}

// ---------------------------------------------------------------------------
// Part D: the owner's loop, with and without the cache
// ---------------------------------------------------------------------------
// v59e28, `nav: dir scan` lines on the test DSi (DSi), in ms, service included:
//   sd:/roms/nds (15 folders, 20 steps): 175.0 166.2 157.1 154.5 149.7 145.9 142.0 133.0
//   sd:/roms     (3 entries,   6 steps):  70.0  68.2  67.6  67.3  65.9  65.8  65.2
static double mean(const std::vector<double> &v) {
	double s = 0;
	for (double x : v) s += x;
	return s / v.size();
}
static const double kNdsScanMs = mean({175.0, 166.2, 157.1, 154.5, 149.7, 145.9, 142.0, 133.0});
static const double kRomsScanMs = mean({70.0, 68.2, 67.6, 67.3, 65.9, 65.8, 65.2});
// Per step elsewhere: nds's 153 ms over 20 steps.
static const double kPerStepMs = kNdsScanMs / 20.0;

static double scanMs(const std::string &cwd, const Ops &o) {
	if (!o.card()) return 0.0;
	if (lowerStr(cwd) == "sd:/roms/nds") return kNdsScanMs;
	if (lowerStr(cwd) == "sd:/roms") return kRomsScanMs;
	return kPerStepMs * o.readdirs;
}

struct Tally {
	int moves = 0, scans = 0, cardOps = 0, service = 0;
	double ms = 0;
};

static Tally runLoop(bool cache, const std::vector<std::string> &moves, bool print) {
	resetAll();
	gSys.runFromSD = cache;   // running from fat: puts every sd: folder out of the cache's reach
	Tally t;
	std::vector<std::string> all = {"boot"};
	all.insert(all.end(), moves.begin(), moves.end());
	for (const std::string &m : all) {
		// "boot" is the menu's first listing, of sd:/roms, as the log's session began.
		const Listing l = (m == "boot") ? listHere() : ((m == "B") ? back() : enter(m));
		const double ms = scanMs(card.cwd, l.ops);
		t.moves++;
		t.scans += l.ops.card() ? 1 : 0;
		t.cardOps += l.ops.card();
		t.service += l.ops.service;
		t.ms += ms;
		if (print)
			std::printf("    %-4s %-28s readdir %2d getAttr %2d stat %2d access %d service %2d  ~%6.1f ms\n",
			            m == "boot" ? "boot" : (m == "B" ? "B" : "A"), card.cwd.c_str(), l.ops.readdirs, l.ops.getattrs, l.ops.stats,
			            l.ops.accesses, l.ops.service, ms);
	}
	return t;
}

static void partD() {
	std::printf("Part D: Enter/Back cost, from the v59e28 measurements\n");
	// The log's own sequence: roms -> A nds -> B roms, eight times.
	std::vector<std::string> owner;
	for (int i = 0; i < 8; ++i) {
		owner.push_back("nds");
		owner.push_back("B");
	}
	std::printf("  without the cache (the v59e28 build):\n");
	const Tally before = runLoop(false, owner, true);
	std::printf("  with the cache:\n");
	const Tally after = runLoop(true, owner, true);
	std::printf("  owner's loop, %d moves: scans %d -> %d, card ops %d -> %d, scan time %.0f -> %.0f ms "
	            "(mean per move %.1f -> %.1f ms)\n",
	            before.moves, before.scans, after.scans, before.cardOps, after.cardOps, before.ms, after.ms,
	            before.ms / before.moves, after.ms / after.moves);
	CHECK(after.scans == 2, "only the first listing of each of the two folders scans (%d)", after.scans);
	CHECK(before.scans == before.moves, "without the cache every move scans");

	// A wider browse: into three genres and back out, twice.
	std::vector<std::string> browse = {"nds", "Action RPGs", "B", "Arcade & Racing", "B", "Party", "B", "B"};
	std::vector<std::string> twice = browse;
	twice.insert(twice.end(), browse.begin(), browse.end());
	const Tally wb = runLoop(false, twice, false);
	const Tally wa = runLoop(true, twice, false);
	std::printf("  genre browse, %d moves: scans %d -> %d, card ops %d -> %d, scan time %.0f -> %.0f ms\n", wb.moves,
	            wb.scans, wa.scans, wb.cardOps, wa.cardOps, wb.ms, wa.ms);
	CHECK(wa.scans == 5, "each of the five folders scans once (%d)", wa.scans);
}

// ---------------------------------------------------------------------------
// Part E: a one-off card read error lasts one visit, never the whole run
// ---------------------------------------------------------------------------
// Each case: arm one failure, visit (the scan lists what it could, as it always
// has, and differs from the card), visit again - which must scan again and now
// match the card - and a third time, which may come from RAM.
static void readErrorCase(const char *what, const std::string &folder, void (*arm)()) {
	resetAll();
	gExts.push_back(".md");
	const NavListingCache::Stats s0 = NavListingCache::stats();
	arm();
	const Listing hurt = go(folder);
	const Listing truth = freshHere();
	std::string why;
	CHECK(!same(hurt, truth, &why), "%s: the failed scan lists something else (control)", what);
	CHECK(NavListingCache::stats().readErrors == s0.readErrors + 1 && NavListingCache::stats().stores == s0.stores,
	      "%s: counted as a read error, nothing kept", what);
	const Listing next = listHere();
	CHECK(next.ops.card() > 0, "%s: the next visit scans again (%d card ops)", what, next.ops.card());
	CHECK(same(next, truth, &why), "%s: and lists what is on the card (%s)", what, why.c_str());
	const Listing third = listHere();
	if (truth.dirInfo)   // a dirInfo.twlm.ini folder is never kept, error or not
		CHECK(third.ops.card() > 0 && same(third, truth), "%s: a dirInfo folder is read from the card every time", what);
	else
		CHECK(third.ops.card() == 0 && same(third, truth), "%s: a clean scan is then kept as usual", what);
	bool noted = false;
	for (const std::string &n : gNotes) noted = noted || n.find("nav: dir cache not kept (read error)") == 0;
	CHECK(noted, "%s: the log says why it was not kept", what);
}

static void partE() {
	std::printf("Part E: one-off read errors\n");
	// The reviewer's case: a failed FAT_getAttr reads as "hidden" - 16 on the
	// card, 15 in the scan, and before this fix 15 from RAM for the whole run.
	readErrorCase("FAT_getAttr", "sd:/roms/nds", [] { gFailGetAttr = "Party"; });
	{
		resetAll();
		gFailGetAttr = "Party";
		const Listing l = go("sd:/roms/nds");
		CHECK(l.entries.size() == 14 && freshHere().entries.size() == 15, "FAT_getAttr: 14 listed of 15 on the card");
	}
	readErrorCase("stat", "sd:/roms/nds/Sports", [] { gFailStat = "Sports Game 01 (USA) (En,Fr,Es).nds"; });
	readErrorCase("readdir", "sd:/roms/nds/RPGs", [] { gFailReaddirAt = 4; });
	readErrorCase("dirInfo probe", "sd:/roms/nds/Fighting", [] {
		card.add("sd:/roms/nds/Fighting/dirInfo.twlm.ini", false, 64);
		iniBefore("sd:/roms/nds/Fighting/dirInfo.twlm.ini", "[INFO]\nGAMES = 3\n[LIST]\n0 = a.nds\n1 = b.nds\n2 = c.nds\n");
		gFailAccess = true;
	});
	readErrorCase(".md open", "sd:/roms/gba", [] {
		card.add("sd:/roms/gba/Sonic.md", false, 0x104).content = mdHeader(true);
		card.add("sd:/roms/gba/Not A Game.md", false, 0x104).content = mdHeader(false);
		gFailOpen = "Not A Game.md";   // listed unchecked
	});
	readErrorCase(".md read", "sd:/roms/gba", [] {
		card.add("sd:/roms/gba/Sonic.md", false, 0x104).content = mdHeader(true);
		card.add("sd:/roms/gba/Not A Game.md", false, 0x104).content = mdHeader(false);
		gFailRead = "Sonic.md";   // judged on bytes that never arrived, and dropped
	});
	// And the .md check itself, clean: the valid one listed, the other not.
	resetAll();
	gExts.push_back(".md");
	card.add("sd:/roms/gba/Sonic.md", false, 0x104).content = mdHeader(true);
	card.add("sd:/roms/gba/Not A Game.md", false, 0x104).content = mdHeader(false);
	const Listing md = go("sd:/roms/gba");
	bool sonic = false, bad = false;
	for (const DirEntry &e : md.entries) {
		sonic = sonic || e.name == "Sonic.md";
		bad = bad || e.name == "Not A Game.md";
	}
	CHECK(sonic && !bad && NavListingCache::stats().readErrors == 0, "the .md check on a clean card: one of two listed");
	CHECK(listHere().ops.card() == 0, "and that clean scan is kept");

	// A readdir() that leaves errno alone at the end, as POSIX allows: the
	// dirInfo probe just before the scan leaves ENOENT there, and it must not
	// read as an error at the end of every folder.
	resetAll();
	gPosixReaddir = true;
	listHere();
	enter("nds");
	const Listing posixBack = back();
	CHECK(posixBack.ops.card() == 0 && NavListingCache::stats().readErrors == 0,
	      "with a POSIX readdir a clean scan is still kept (read errors %u)", NavListingCache::stats().readErrors);
	gFailReaddirAt = 3;
	go("sd:/roms/nds/Party");
	CHECK(NavListingCache::stats().readErrors == 1 && listHere().ops.card() > 0,
	      "and a real readdir error is still one");
}

// ---------------------------------------------------------------------------
// Part F: hide, unhide, delete, reorder and a launch that comes back, under
// each of the five sort orders, through the merged listing - the RAM listings
// in front of getDirectoryContents() on navListing.h's one definition. After
// every change, each folder kept before it (the one changed, its parent and a
// sibling) lists exactly what the card says, and so does the folder tile's
// summary of it: NavListing::summariseRow()'s count and first game, which is
// what navFolderPreviewReconcile() hands the tile on every relist. Each change
// is chosen to move the first game under the order in force, so a stale
// listing would show on the tile as well as in the row. Per order, a negative
// control makes that kind of change behind the wrappers' back and this check
// sees it.
// ---------------------------------------------------------------------------
static std::string tileSummary(const Listing &l) {
	int items = 0;
	const DirEntry *first = nullptr;
	NavListing::summariseRow(l.entries, l.backFound, &items, &first);
	return std::to_string(items) + " items, first " + (first ? first->name : std::string("none"));
}

static std::string firstGame(const Listing &l) {
	for (const DirEntry &e : l.entries)
		if (!e.isDirectory) return e.name;
	return std::string();
}

static std::string lastGame(const Listing &l) {
	for (size_t i = l.entries.size(); i-- > 0;)
		if (!l.entries[i].isDirectory) return l.entries[i].name;
	return std::string();
}

// The first listing of `folder` after a change, held against the card.
static Listing checkFolder(const char *order, const char *change, const std::string &folder) {
	const Listing listed = go(folder);
	const Listing truth = freshHere();
	std::string why;
	CHECK(same(listed, truth, &why), "%s, %s: %s lists what the card does not (%s)\n    got   %s\n    card  %s", order,
	      change, folder.c_str(), why.c_str(), names(listed).c_str(), names(truth).c_str());
	CHECK(tileSummary(listed) == tileSummary(truth), "%s, %s: %s tile summary \"%s\", card \"%s\"", order, change,
	      folder.c_str(), tileSummary(listed).c_str(), tileSummary(truth).c_str());
	return listed;
}

static void partF() {
	std::printf("Part F: hide, unhide, delete, reorder, reset, a launch that comes back - each sort order, both views\n");
	static const struct {
		int sort;
		const char *name;
	} orders[] = {{TWLSettings::ESortAlphabetical, "Alphabetical"}, {TWLSettings::ESortRecent, "Recent"},
	              {TWLSettings::ESortMostPlayed, "Most Played"}, {TWLSettings::ESortFileType, "File type"},
	              {TWLSettings::ESortCustom, "Custom"}};
	const std::string nds = "sd:/roms/nds", party = "sd:/roms/nds/Party", sports = "sd:/roms/nds/Sports";
	auto game = [](int k) {
		char n[96];
		std::snprintf(n, sizeof(n), "Party Game %02d (USA) (En,Fr,Es).nds", k);
		return std::string(n);
	};
	for (const bool library : {true, false}) {
		for (const auto &base : orders) {
			char name[40];
			std::snprintf(name, sizeof(name), "%s%s", base.name, library ? "" : " (no library)");
			const struct {
				int sort;
				const char *name;
			} o = {base.sort, name};
			resetAll();
			gLibraryView = library;
			// A game of another kind, which File type puts first (.gba before .nds).
			card.add("sd:/roms/nds/Party/Party Pack (USA).gba", false, 4u * 1024 * 1024);
			// What the order files said before this run, keyed as the menu keys them
			// (the folder's getcwd() form), so each order has its own first game. A
			// hand-made order is seeded where it would not simply win: under Custom,
			// and outside the library view (where only Custom uses it).
			iniBefore(recentlyPlayedIniPath, "[RECENT]\n" + party + " = " + game(7) + ":" + game(3) + "\n");
			iniBefore(timesPlayedIniPath, "[" + party + "]\n" + game(5) + " = 2\n" + game(2) + " = 1\n");
			if (!library || o.sort == TWLSettings::ESortCustom)
				iniBefore(gameOrderIniPath, "[ORDER]\n" + party + " = " + game(11) + ":" + game(1) + "\n");
			gMs.sortMethod = o.sort;
			std::string trail;

			// Kept before any change: the parent, a sibling, the folder itself.
			go(nds);
			go(sports);
			const Listing start = go(party);
			CHECK(go(party).ops.card() == 0, "%s: Party is served from RAM before any change", o.name);
			trail += firstGame(start);

			// 1. Hide the first game, as the Y menu does from inside the folder.
			const std::string target = firstGame(start);
			menuToggleHidden(target);
			const Listing hid = checkFolder(o.name, "hide", party);
			CHECK(firstGame(hid) != target && hid.entries.size() + 1 == start.entries.size(), "%s, hide: gone from the row",
			      o.name);
			trail += " | hide: " + firstGame(hid);
			checkFolder(o.name, "hide", nds);
			CHECK(checkFolder(o.name, "hide", sports).ops.card() == 0, "%s, hide: the sibling is still served from RAM",
			      o.name);

			// 2. Unhide it: listed with hidden files shown, toggled back, hidden files
			// off again.
			gMs.showHidden = true;
			checkFolder(o.name, "hidden files shown", party);
			menuToggleHidden(target);
			checkFolder(o.name, "unhide, hidden files shown", party);
			gMs.showHidden = false;
			const Listing shown = checkFolder(o.name, "unhide", party);
			CHECK(firstGame(shown) == target, "%s, unhide: first again (%s)", o.name, firstGame(shown).c_str());
			trail += " | unhide: " + firstGame(shown);
			checkFolder(o.name, "unhide", nds);
			checkFolder(o.name, "unhide", sports);

			// 3. Delete it.
			go(party);
			menuRemove(target);
			const Listing deleted = checkFolder(o.name, "delete", party);
			CHECK(firstGame(deleted) != target && deleted.entries.size() + 1 == shown.entries.size(), "%s, delete: gone",
			      o.name);
			trail += " | delete: " + firstGame(deleted);
			checkFolder(o.name, "delete", nds);
			CHECK(checkFolder(o.name, "delete", sports).ops.card() == 0, "%s, delete: the sibling is still served from RAM",
			      o.name);

			// 4. Reorder: a carry dropped with the last entry first, saved through the
			// order store. Outside the library view only the stock trigger reorders,
			// and only under Custom, so the sort is Custom for it there. For the
			// Custom row itself the only change is the file and the store.
			if (!library) gMs.sortMethod = TWLSettings::ESortCustom;
			const Listing unordered = go(party);
			std::vector<std::string> order;
			for (size_t i = unordered.entries.size(); i-- > 0;) order.push_back(unordered.entries[i].name);
			menuReorder(order);
			const Listing reordered = checkFolder(o.name, "reorder", party);
			CHECK(firstGame(reordered) == lastGame(unordered), "%s, reorder: the new order's first game leads (%s)", o.name,
			      firstGame(reordered).c_str());
			trail += " | reorder: " + firstGame(reordered);
			checkFolder(o.name, "reorder", nds);
			checkFolder(o.name, "reorder", sports);
			gMs.sortMethod = o.sort;
			checkFolder(o.name, "the order under test again", party);

			// 5. Reset this folder's order (Menu > Preferences): back to the global sort.
			go(party);
			CHECK(navOrderStore.reset(card.cwd), "%s, reset: the order store forgot Party's order", o.name);
			const Listing reset = checkFolder(o.name, "reset order", party);
			trail += " | reset: " + firstGame(reset);
			checkFolder(o.name, "reset order", nds);

			// 6. A launch that comes back: the game now last is played three times
			// (extras/ made, recentlyplayed.ini and timesplayed.ini saved each time),
			// and the menu returns to the folder - in the same run, as after a launch
			// refused once the writes were made, and as a new run, the usual way back,
			// where nothing kept in RAM survives the menu being loaded again.
			const Listing beforeLaunch = go(party);
			const std::string played = lastGame(beforeLaunch);
			for (int k = 0; k < 3; ++k) menuLaunch(played);
			const Listing sameRun = checkFolder(o.name, "launch, same run", party);
			if (o.sort == TWLSettings::ESortRecent || o.sort == TWLSettings::ESortMostPlayed)
				CHECK(firstGame(sameRun) == played, "%s, launch: the game just played leads (%s)", o.name,
				      firstGame(sameRun).c_str());
			trail += " | launch: " + firstGame(sameRun);
			checkFolder(o.name, "launch, same run", nds);
			checkFolder(o.name, "launch, same run", sports);
			NavListingCache::resetForTest();   // the menu, loaded again...
			navOrderStore = NavFolderOrder::Store();
			navOrderStore.setPath(gameOrderIniPath);   // ...and its store, reading the file afresh
			checkFolder(o.name, "launch, new run", party);
			checkFolder(o.name, "launch, new run", nds);

			// Negative control: the same kind of change, behind the wrappers' back.
			const Listing kept = go(party);
			CHECK(go(party).ops.card() == 0, "%s, control: Party is served from RAM", o.name);
			const std::string cwd = card.cwd;
			switch (o.sort) {
			case TWLSettings::ESortRecent:
				iniBefore(recentlyPlayedIniPath, "[RECENT]\n" + cwd + " = " + lastGame(kept) + "\n");
				break;
			case TWLSettings::ESortMostPlayed:
				iniBefore(timesPlayedIniPath, "[" + cwd + "]\n" + lastGame(kept) + " = 99\n");
				break;
			default:
				__real_FAT_setAttr((cwd + "/" + firstGame(kept)).c_str(), ATTR_HIDDEN);
				break;
			}
			const Listing stale = listHere();
			CHECK(stale.ops.card() == 0 && !same(stale, freshHere()) && tileSummary(stale) != tileSummary(freshHere()),
			      "%s, control: a change behind the wrappers' back leaves a stale listing and tile, and this check sees it",
			      o.name);
			std::printf("  %-26s first game: %s\n", o.name, trail.c_str());
		}
	}
}

// ---------------------------------------------------------------------------
// Part G: what the signature carries beyond the settings. Each case is one
// input navListingSignature() folds in; the runner also builds this part with
// that input taken out, and then the case must fail - so each is proved to be
// needed, not only present.
// ---------------------------------------------------------------------------
static void partG() {
	std::printf("Part G: the signature's other inputs\n");
	const std::string party = "sd:/roms/nds/Party";
	auto game = [](int k) {
		char n[96];
		std::snprintf(n, sizeof(n), "Party Game %02d (USA) (En,Fr,Es).nds", k);
		return std::string(n);
	};

	// 1. One folder, two spellings. The cache key folds case, but the order files
	// are keyed by the exact getcwd() string: the Recent list here is Party's
	// under its card spelling only, so the same folder reached as
	// "sd:/ROMS/NDS/party" (a romfolder typed differently, a history path) is
	// listed without it - and must not be handed the other spelling's listing.
	resetAll();
	gMs.sortMethod = TWLSettings::ESortRecent;
	iniBefore(recentlyPlayedIniPath, "[RECENT]\n" + party + " = " + game(9) + "\n");
	const Listing asCard = go(party);
	CHECK(firstGame(asCard) == game(9), "two spellings: the card spelling leads with the game played (%s)",
	      firstGame(asCard).c_str());
	{
		const Listing listed = go("sd:/ROMS/NDS/party");
		const Listing truth = freshHere();
		CHECK(same(listed, truth) && firstGame(truth) != game(9),
		      "two spellings: sd:/ROMS/NDS/party lists its own order, not sd:/roms/nds/Party's (got %s, card %s)",
		      firstGame(listed).c_str(), firstGame(truth).c_str());
	}
	{
		const Listing listed = go(party);
		CHECK(same(listed, freshHere()), "two spellings: and back under the card spelling, its own order again");
	}

	// 1b. The played files read while the row rests: the same lists as without, no card for the files, and nothing missed.
	resetAll();
	iniBefore(recentlyPlayedIniPath, "[RECENT]\n" + party + " = " + game(9) + "\n");
	iniBefore(timesPlayedIniPath, "[" + party + "]\n" + game(5) + " = 2\n" + game(2) + " = 1\n");
	for (const auto method : {TWLSettings::ESortRecent, TWLSettings::ESortMostPlayed}) {
		gMs.sortMethod = method;
		navPlayedForget();
		const Listing without = go(party);
		CHECK(navPlayedAhead() && navPlayedAhead() && !navPlayedAhead(), "played files ahead: two reads and no more");
		NavListingCache::resetForTest();
		CHECK(same(go(party), without) && firstGame(without) == game(method == TWLSettings::ESortRecent ? 9 : 5), "played files ahead: the same list (%s)", firstGame(without).c_str());
	}
	{
		CIniFile times(timesPlayedIniPath);
		times.SetInt(party, game(7), 9); times.SaveIniFile(timesPlayedIniPath);
		const Listing listed = go(party);
		CHECK(firstGame(listed) == game(7), "played files ahead: a write to them is not missed (%s)", firstGame(listed).c_str());
	}

	// 2. A hand-made order changed while the write went unheard - a writer the
	// wrappers do not cover, or one added later without them. The store's
	// revision still moves, so no kept listing survives it.
	resetAll();
	gMs.sortMethod = TWLSettings::ESortAlphabetical;   // the library view: a hand-made order wins over any sort
	const Listing before = go(party);
	CHECK(go(party).ops.card() == 0, "unheard order change: Party is kept first");
	std::vector<std::string> reversed;
	for (size_t i = before.entries.size(); i-- > 0;) reversed.push_back(before.entries[i].name);
	gHooksDeaf = true;
	CHECK(navOrderStore.save(party, reversed), "unheard order change: the store saved it");
	gHooksDeaf = false;
	{
		const Listing listed = listHere();
		const Listing truth = freshHere();
		CHECK(same(listed, truth) && firstGame(truth) == lastGame(before),
		      "unheard order change: the new hand-made order is listed, not the kept one (got %s, card %s)",
		      firstGame(listed).c_str(), firstGame(truth).c_str());
	}

	// 3. The library view switched with a hand-made order in place: under Recent
	// it applies in the view and not out of it.
	resetAll();
	gMs.sortMethod = TWLSettings::ESortRecent;
	iniBefore(recentlyPlayedIniPath, "[RECENT]\n" + party + " = " + game(9) + "\n");
	iniBefore(gameOrderIniPath, "[ORDER]\n" + party + " = " + game(12) + "\n");
	gLibraryView = true;
	const Listing inView = go(party);
	CHECK(firstGame(inView) == game(12), "library view: the hand-made order leads under Recent (%s)", firstGame(inView).c_str());
	gLibraryView = false;
	{
		const Listing listed = listHere();
		const Listing truth = freshHere();
		CHECK(same(listed, truth) && firstGame(truth) == game(9),
		      "library view off: the Recent order again, not the kept one (got %s, card %s)", firstGame(listed).c_str(),
		      firstGame(truth).c_str());
	}
}

// ---------------------------------------------------------------------------
// Part H: a gameorder.ini the stock move-apps wrote. Owners upgrade with that
// file on their cards, so the order it gave must survive the change from
// "positions + the stock predicate" to "the hand-made order on top": wherever
// the stock menu used the file (Custom) - and, in the DSi library view, under
// every sort - the row must be the stock order, folders and games alike;
// elsewhere the stock menu ignored the file, and so must the row.
// ---------------------------------------------------------------------------
// 92694a8ea fileBrowse.cpp:319-334, verbatim: the stock predicate.
static bool dirEntryPredicate(const DirEntry &lhs, const DirEntry &rhs) {
	if (lhs.isDirectory && !lhs.customPos && !rhs.isDirectory) {
		return true;
	}
	if (!lhs.isDirectory && rhs.isDirectory && !rhs.customPos) {
		return false;
	}
	if (lhs.customPos || rhs.customPos) {
		if (!lhs.customPos)	return false;
		else if (!rhs.customPos)	return true;

		if (lhs.position < rhs.position)	return true;
		else return false;
	}
	return strcasecmp(lhs.name.c_str(), rhs.name.c_str()) < 0;
}
// 92694a8ea fileBrowse.cpp:5265-5273, verbatim but for getcwd(): the stock writer.
static void stockWrite(const std::string &folder, const std::vector<DirEntry> &listing) {
	std::vector<std::string> dirNames(listing.size());
	for (unsigned i = 0; i < listing.size(); i++) {
		dirNames[i] = listing[i].name;
	}
	CIniFile gameOrderIni(gameOrderIniPath);
	gameOrderIni.SetStringVector("ORDER", folder, dirNames, ':');
	gameOrderIni.SaveIniFile(gameOrderIniPath);
}
// 92694a8ea fileBrowse.cpp:600-626, verbatim but for getcwd(): the stock
// Alphabetical and Custom sorts (Recent here has no list, so it sorts as
// Alphabetical does). The Back entry is not in `dirContents` yet, as there.
static void stockSort(const std::string &folder, bool custom, std::vector<DirEntry> &dirContents) {
	if (custom) {
		CIniFile gameOrderIni(gameOrderIniPath);
		std::vector<std::string> gameOrder;
		gameOrderIni.GetStringVector("ORDER", folder, gameOrder, ':');

		for (unsigned i = 0; i < gameOrder.size(); i++) {
			for (DirEntry &dirEntry : dirContents) {
				if (gameOrder[i] == dirEntry.name) {
					dirEntry.position = i;
					dirEntry.customPos = true;
					break;
				}
			}
		}
	}
	sort(dirContents.begin(), dirContents.end(), dirEntryPredicate);
}

static void partH() {
	std::printf("Part H: a gameorder.ini written by the stock move-apps keeps its order\n");
	const std::string party = "sd:/roms/nds/Party";
	for (const bool oldLibfat : {false, true}) {
		resetAll();
		// The old libfat listed "..", so the stock writer wrote it into the list too.
		gDotEntries = oldLibfat;
		card.add("sd:/roms/nds/Party/Minigames", true);
		card.add("sd:/roms/nds/Party/Extras", true);
		// The owner's arrangement in the stock menu: folders among the games. The
		// stock writer saves the listing as it stands after the move.
		gLibraryView = false;
		gMs.sortMethod = TWLSettings::ESortCustom;
		std::vector<DirEntry> arranged = go(party).entries;
		const bool back = !arranged.empty() && arranged.front().name == "..";
		std::reverse(arranged.begin() + (back ? 1 : 0), arranged.end());
		std::rotate(arranged.begin() + (back ? 1 : 0), arranged.begin() + (back ? 1 : 0) + 5, arranged.end());
		stockWrite(party, arranged);
		// A game copied onto the card after the arrangement: not in the file.
		card.add("sd:/roms/nds/Party/Party Late Arrival (USA).nds", false, 1024);
		static const struct {
			bool library;
			int sort;
			const char *what;
		} views[] = {{true, TWLSettings::ESortAlphabetical, "library view, Alphabetical"},
		             {true, TWLSettings::ESortRecent, "library view, Recent"},
		             {true, TWLSettings::ESortCustom, "library view, Custom"},
		             {false, TWLSettings::ESortCustom, "no library view, Custom"},
		             {false, TWLSettings::ESortAlphabetical, "no library view, Alphabetical"},
		             {false, TWLSettings::ESortRecent, "no library view, Recent"}};
		for (const auto &v : views) {
			// As after the upgrade: a new run, whose store reads the stock file.
			NavListingCache::resetForTest();
			navOrderStore = NavFolderOrder::Store();
			navOrderStore.setPath(gameOrderIniPath);
			gLibraryView = v.library;
			gMs.sortMethod = v.sort;
			const Listing got = go(party);
			// The stock menu's order of the same entries.
			std::vector<DirEntry> stock;
			for (const DirEntry &e : got.entries)
				if (e.name != "..") {
					DirEntry fresh = e;
					fresh.position = 0;
					fresh.customPos = false;
					stock.push_back(fresh);
				}
			stockSort(party, v.library || v.sort == TWLSettings::ESortCustom, stock);
			std::string want = got.backFound ? ".." : "";
			for (const DirEntry &e : stock) want += (want.empty() ? "" : ",") + e.name;
			const std::string have = names(got);
			bool folderMoved = false;   // the arrangement really places a folder among the games
			for (size_t i = 1; i < stock.size(); ++i) folderMoved = folderMoved || (stock[i].isDirectory && !stock[i - 1].isDirectory);
			const bool usesFile = v.library || v.sort == TWLSettings::ESortCustom;
			CHECK(have == want && (!usesFile || folderMoved),
			      "stock order (%s, %s): the row shows the stock menu's order%s\n    got   %s\n    stock %s",
			      v.what, oldLibfat ? "file with \"..\"" : "file without \"..\"",
			      usesFile ? ", a folder among the games" : "", have.c_str(), want.c_str());
		}
		// Where the two cannot agree, by design: a FOLDER made after the
		// arrangement is in no list, and the stock predicate had no consistent
		// place for it (not a strict weak ordering). The hand-made order puts it
		// after the arranged entries. Reported, not asserted.
		if (!oldLibfat) {
			card.add("sd:/roms/nds/Party/Zz New Folder", true);
			NavListingCache::resetForTest();
			gLibraryView = true;
			gMs.sortMethod = TWLSettings::ESortCustom;
			const Listing got = go(party);
			int at = -1;
			for (size_t i = 0; i < got.entries.size(); ++i)
				if (got.entries[i].name == "Zz New Folder") at = (int)i;
			std::printf("  note: a folder made after a stock arrangement lists at %d of %zu (after the arranged entries)\n", at,
			            got.entries.size());
		}
	}
	gDotEntries = false;
}

int main(int argc, char **argv) {
	// The runner starts this in a scratch directory it made, marked so, which
	// holds the INI files under ./sd: - and resetAll() empties ./sd:. Anywhere
	// else, refuse rather than touch it.
	if (!hostExists("nav-listing-cache-inicard")) {
		std::printf("FAIL: run from the scratch directory nav_listing_cache_test.py makes (no marker here)\n");
		return 2;
	}
	const std::string only = argc > 1 ? argv[1] : "";
	if (only.empty() || only == "A") partA();
	if (only.empty() || only == "B") partB();
	if (only.empty() || only == "C") partC();
	if (only.empty() || only == "D") partD();
	if (only.empty() || only == "E") partE();
	if (only.empty() || only == "F") partF();
	if (only.empty() || only == "G") partG();
	if (only.empty() || only == "H") partH();
	std::printf("%d checks, %d failures\n", checks, failures);
	if (failures) {
		std::printf("FAIL\n");
		return 1;
	}
	std::printf("PASS\n");
	return 0;
}
