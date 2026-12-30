#include "navPageAhead.h"
#include <algorithm>
#include <cstdio>
#include <malloc.h>
#include <memory>
#include <new>
#include <string>
#include <unistd.h>
#include "common/systemdetails.h"
#include "common/twlmenusettings.h"
#include "dirEntry.h"
#include "fileBrowse.h"
#include "iconTitle.h"
#include "ndsheaderbanner.h"
#include "navCatalogue.h"
#include "navGameKey.h"
#include "navLibrary.h"
#include "navListing.h"
#include "navPageAheadRule.h"
#include "slotRecord.h"
#ifndef HOME_GUEST
extern bool navSlotReady[40];
extern "C" char *fake_heap_end;
namespace {
constexpr int Tiles = 5, Records = 2 * Tiles, Page = 40;     // what stands beside a page's first tile (navSlotWindow)
struct Place {
	int index = -1;
	bool whole = false;                                       // false: seen, and left to the turn (it is in memory anyway, or has a picture of its own)
	std::string name; u32 size = 0, time = 0;
	void of(int at, const DirEntry &e) { index = at; whole = false; name = e.name; size = e.fileSize; time = e.fatTime; }
	bool is(int at, const DirEntry &e) const { return index == at && size == e.fileSize && time == e.fatTime && name == e.name; }
} places[Records];
std::unique_ptr<SlotRecord[]> room;
bool refused = false;
int job = -1, asked = 0, who = -1;                            // who: a page's first tile just read: which game it is comes next
bool known[Page];                                            // slots of this page read since the last drop(): those may be kept
unsigned madeWith = 0; std::string madeIn;

unsigned settingsNow() {
	return unsigned(ms().showCustomIcons) | unsigned(ms().animateDsiIcons) << 1 | (unsigned(ms().getGameLanguage()) & 255) << 8 | (unsigned(ms().getTitleLanguage()) & 255) << 16
	       | unsigned(ms().secondaryDevice) << 2;
}
void stop() { job = -1; asked = 0; }
void giveUp() { if (job >= 0) places[job].index = -1; stop(); }      // half read: asked for again another time
int find(int index, const DirEntry &e) { for (int i = 0; i < Records; ++i) if (places[i].is(index, e)) return i; return -1; }
// A place nobody asks for beside `page`; `itself`: nor on it.
int spare(int page, bool itself) {
	for (int i = 0; i < Records; ++i) {
		const int away = std::abs(places[i].index / Page - page);
		if (places[i].index < 0 || away > 1 || (!away && !itself)) return i;
	}
	return -1;
}
size_t heapFree() {
	const uintptr_t top = (uintptr_t)sbrk(0), end = (uintptr_t)fake_heap_end;
	return mallinfo().fordblks + (end > top ? end - top : 0);
}
bool haveRoom() {
	if (!room && !refused) {
		// Only where the store of covers is not: with it nearly every page is in memory, and its room is spoken for.
		if (heapFree() >= Records * sizeof(SlotRecord) + 1024 * 1024) room.reset(new (std::nothrow) SlotRecord[Records]);
		refused = !room;
	}
	return !!room;
}
// The folder under the row. Apart from the page's: it is asked for in another folder than it was read in, after drop().
constexpr int Shown = 6;                                      // navSlotWindowAt
struct Inner {
	std::string folder; unsigned with = 0;
	Place places[Shown]; bool asked[Shown] = {};
	int count = 0, first = -1, who = -1;                       // first: the one the row will stand on
	std::unique_ptr<SlotRecord[]> room;
	void again() { who = -1; for (int i = 0; i < Shown; ++i) places[i].whole = asked[i] = false; }
} inner;
std::string bare(std::string folder) { while (folder.size() > 1 && folder.back() == '/') folder.pop_back(); return folder; }
bool innerStep() {
	if (!inner.count) return false;
	if (inner.with != settingsNow()) { inner.again(); inner.with = settingsNow(); }
	if (inner.who >= 0) {
		const SlotRecord &r = inner.room[inner.who]; inner.who = -1;
		if (!r.isHomebrew && navGameAhead(r.gameTid, r.headerCRC)) return true;
	}
	for (int i = 0; i < inner.count; ++i) {
		if (inner.asked[i]) continue;
		inner.asked[i] = true;
		Place &p = inner.places[i];
		const char *const name = p.name.c_str();
		if (ms().showCustomIcons && !navIconKnownAbsent(name)) continue;   // a picture of its own: read whole when the folder opens
		if (!inner.room) {
			if (heapFree() < Shown * sizeof(SlotRecord) + 512 * 1024) { inner.count = 0; return false; }
			inner.room.reset(new (std::nothrow) SlotRecord[Shown]);
			if (!inner.room) { inner.count = 0; return false; }
		}
		NavGameLocation there(inner.folder + "/" + p.name);
		if (!there.valid()) return true;
		getGameInfo(false, name, 40, false, true);
		if (!inner.asked[i] || (!isValid[40] && !NavListing::rowIconType(name))) return true;   // written to meanwhile, or it did not open: asked again there
		slotKeep(40, inner.room[i]); p.whole = true;
		if (i == inner.first && isValid[40] && !NavListing::rowIconType(name)) inner.who = i;
		return true;
	}
	return false;
}
void forget() { stop(); who = -1; for (Place &p : places) p.index = -1; std::fill_n(known, Page, false); }
}

// Another listing. Memory has become short meanwhile: the room goes back, for the rest of the session.
void NavPageAhead::drop() { forget(); if (room && heapFree() < 256 * 1024) { room.reset(); refused = true; } }
static void adopt() {
	const std::string &here = ms().romfolder[ms().secondaryDevice];
	if (madeWith == settingsNow() && madeIn == here) return;
	forget(); madeWith = settingsNow(); madeIn = here;
}

void NavPageAhead::noteChange(const char *path) { if (navPageAheadMinds(path)) { forget(); inner.again(); } }

void NavPageAhead::rests() { inner.count = 0; inner.who = -1; inner.room.reset(); }
void NavPageAhead::within(const std::string &folder, const std::vector<DirEntry> &its, int at, int first, int count) {
	inner.folder = bare(folder); inner.count = 0; inner.first = -1; inner.again(); inner.with = settingsNow();
	for (int i = first; i < first + count && i < (int)its.size() && inner.count < Shown; ++i) {
		if (i < 0 || its[i].isDirectory || !its[i].fullPath.empty() || navIndexAheadHas(folder.c_str(), its[i].name.c_str(), its[i].fileSize)) continue;
		if (i == at) inner.first = inner.count;
		inner.places[inner.count++].of(i, its[i]);
	}
}

bool NavPageAhead::step(const std::vector<DirEntry> &row) {
	adopt();
	if (innerStep()) return true;
	if (job >= 0 && (places[job].index >= (int)row.size() || !places[job].is(places[job].index, row[places[job].index]) || std::abs(places[job].index / Page - PAGENUM) != 1)) giveUp();
	if (who >= 0) {
		const Place &p = places[who]; const SlotRecord &r = room[who]; who = -1;
		if (p.index >= 0 && p.whole && !r.isHomebrew && !NavListing::rowIconType(p.name.c_str()) && navGameAhead(r.gameTid, r.headerCRC)) return true;
	}
	for (int way = 1; job < 0 && way >= -1; way -= 2) for (int k = 0; job < 0 && k < Tiles; ++k) {
		const int index = (PAGENUM + way) * Page + k;
		if (index < 0 || index >= (int)row.size()) break;
		const DirEntry &e = row[index];
		if (find(index, e) >= 0) continue;
		for (Place &p : places) if (p.index == index) p.index = -1;     // another file stands there now
		const int at = spare(PAGENUM, false);
		if (at < 0) return false;
		places[at].of(index, e);
		if (e.name == ".." || !e.fullPath.empty() || navEntryServes(index) || (e.isDirectory && navFolderInfoResident(e.name.c_str()))) continue;
		if (!e.isDirectory && !haveRoom()) continue;
		job = at; asked = 0;
	}
	if (job < 0) return false;
	Place &p = places[job];
	const char *const name = p.name.c_str();
	if (row[p.index].isDirectory) { navFolderIconAhead(name); stop(); return true; }
	// A picture of its own in icons/: such a tile is read whole at the turn.
	if (asked < 2 && (!ms().showCustomIcons || navIconKnownAbsent(name))) asked = 2;
	if (asked < 2) {
		char path[256];
		const int n = snprintf(path, sizeof(path), "%s:/_nds/TWiLightMenu/icons/%s.%s", sys().isRunFromSD() ? "sd" : "fat", name, asked ? "png" : "bin");
		if (n >= (int)sizeof(path) || access(path, F_OK) == 0) stop();
		else ++asked;
		return true;
	}
	const int made = job;
	getGameInfo(false, name, 40, false, true);
	// Else dropped meanwhile; or it did not open as a game just then: the turn asks again.
	if (job == made && (isValid[40] || NavListing::rowIconType(name))) { slotKeep(40, room[job]); p.whole = true; if (p.index % Page == 0) who = job; }
	stop();
	return true;
}

bool NavPageAhead::take(const std::vector<DirEntry> &row, int index, int slot) {
	adopt();
	known[slot] = true;                                        // from here or, now, from the card
	if (index < 0 || index >= (int)row.size()) return false;
	if (inner.count && inner.room && inner.with == settingsNow() && inner.folder == bare(madeIn))
		for (int i = 0; i < inner.count; ++i) if (inner.places[i].whole && inner.places[i].is(index, row[index])) { slotGive(inner.room[i], slot); return true; }
	if (!room) return false;
	const int at = find(index, row[index]);
	if (at < 0 || !places[at].whole) return false;
	slotGive(room[at], slot);
	return true;
}

void NavPageAhead::leave(const std::vector<DirEntry> &row, int nextPage) {
	adopt(); giveUp();
	if (!room) return;
	for (int k = 0; k < Tiles; ++k) {
		const int index = PAGENUM * Page + k;
		if (index >= (int)row.size()) break;
		const DirEntry &e = row[index];
		if (!known[k] || !navSlotReady[k] || !isValid[k] || e.isDirectory || !e.fullPath.empty() || navEntryServes(index)) continue;
		int at = find(index, e);
		if (at >= 0 && places[at].whole) continue;
		if (at < 0) at = spare(nextPage, true);
		if (at < 0) return;
		places[at].of(index, e);
		slotKeep(k, room[at]);
		places[at].whole = true;
	}
}
#else
bool NavPageAhead::step(const std::vector<DirEntry> &) { return false; }
bool NavPageAhead::take(const std::vector<DirEntry> &, int, int) { return false; }
void NavPageAhead::leave(const std::vector<DirEntry> &, int) {}
void NavPageAhead::drop() {}
void NavPageAhead::within(const std::string &, const std::vector<DirEntry> &, int, int, int) {}
void NavPageAhead::rests() {}
void NavPageAhead::noteChange(const char *) {}
#endif
