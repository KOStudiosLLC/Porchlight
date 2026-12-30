#include "navKeptNames.h"
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <string>
#include <dirent.h>
#include <nds.h>
#include "common/systemdetails.h"
#include "navTrace.h"
#ifdef HOME_GUEST
#include "screenClock.h"
#endif
namespace {
#ifdef HOME_GUEST
u32 now() { return ScreenClock::now(); }
u32 since(u32 from) { return ScreenClock::us(from); }
constexpr int nth(int n) { return n < 3 ? n : 9 - n; }   // behind what there is in English the cartridges' scans: a start asks for one, and in Home it may come soon; then what a Close asks for
#else
u32 now() { return navTicks(); }
u32 since(u32 from) { return navTicksToUs(navTicks() - from); }
constexpr int nth(int n) { return n; }
#endif
constexpr std::string_view Menu = ":/_nds/twilightmenu/";
// What there is in English comes first: it is little, and each step of the row asks it (navGameIdentity.cpp).
constexpr const char *Names[] = {"en/caseart", "en/caseinside", "en/boxart", "gameinfo", "caseart", "boxart", "caseinside"};
constexpr int Folders = 7;
// The details' folder by its name, whatever stands before it: each look for a file that is not there goes through all of it (readDetails).
constexpr int Details = [] { for (int i = 0; i < Folders; ++i) if (std::string_view(Names[i]) == "gameinfo") return i; return -1; }();
static_assert(Details >= 0, "gameinfo has to stay among the names, in Home too: readDetails waits for it");
NavNameSet sets[Folders];
DIR *dir = nullptr;
int reads = -1;
const char *card() { return sys().isRunFromSD() ? "sd" : "fat"; }

char small(char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
// What follows `start` in `path`, capitals or not; null: it does not begin so.
const char *after(const char *path, std::string_view start) {
	for (const char c : start) if (small(*path++) != c) return nullptr;
	return path;
}
// The folder a file lies in (`at`: from the colon on), and its name there. -1: elsewhere.
int folderOf(const char *at, const char *&name) {
	if (!at || !(at = after(at, Menu))) return -1;
	for (int i = 0; i < Folders; ++i)
		if (const char *const rest = after(at, Names[i]); rest && *rest == '/' && rest[1] && !strchr(rest + 1, '/')) { name = rest + 1; return i; }
	return -1;
}
void ends() { if (dir) closedir(dir); dir = nullptr; reads = -1; }
}

int NavKeptNames::says(const char *path) {
	const char *name;
	const int i = path ? folderOf(after(path, card()), name) : -1;
	return i < 0 || !sets[i].known() ? -1 : !sets[i].absent(name);
}
bool NavKeptNames::absent(const char *path) { return says(path) == 0; }

bool NavKeptNames::readPiece(uint32_t us, int first) {
	if (reads < 0) {
		for (int n = 0; n < Folders && reads < 0; ++n) if (const int i = first < 0 ? nth(n) : (first + n) % Folders; sets[i].wanted()) reads = i;
		if (reads < 0) return false;
		char path[64];
		snprintf(path, sizeof(path), "%s:/_nds/TWiLightMenu/%s", card(), Names[reads]);
		errno = 0;
		dir = opendir(path);
		sets[reads].begin();
		if (!dir) {   // a card without the folder: none of it is there
			if (errno == ENOENT) sets[reads].finish(); else sets[reads].refuse();
			ends();
		}
		return true;
	}
	const u32 started = now();
	do {
		errno = 0;
		const dirent *const e = readdir(dir);
		if (!e) {
			if (errno) sets[reads].refuse(); else sets[reads].finish();
			ends();
			return true;
		}
		if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) sets[reads].add(e->d_name);
	} while (sets[reads].reading() && since(started) < us);
	if (!sets[reads].reading()) ends();
	return true;
}

bool NavKeptNames::readDetails() { return (sets[Details].wanted() || reads == Details) && readPiece(2500, Details); }

void NavKeptNames::noteChange(const char *path) {
	const char *name;
	// A short name: whose, nobody knows. One has something in front of its ~ (navListingCache.cpp, aliasIn): cache/boxes/~1a2b3c4d.new,
	// a case being drawn, is none, and it is written some eight times for just the games that have no case here.
	for (const char *t = path; t && (t = strchr(t, '~')); ++t) if (t != path && t[-1] != '/') { path = nullptr; break; }
	const char *const at = path ? strchr(path, ':') : nullptr;   // whatever the device is called: one card can have two names
	if (const int i = folderOf(at, name); i >= 0) return sets[i].add(name);   // one that has gone stays: that costs its question
	// The folder itself, one above it, or nobody knows: read anew. What lies deeper in it or elsewhere says nothing.
	const std::string_view p = at ? at : "";
	for (int i = 0; i < Folders; ++i) {
		const std::string whole = std::string(Menu) + Names[i];
		if (at && (p.size() > whole.size() || whole.compare(0, p.size(), p) || (p.size() < whole.size() && p.back() != '/' && whole[p.size()] != '/'))) continue;
		if (reads == i) ends();
		sets[i].forget();
	}
}
