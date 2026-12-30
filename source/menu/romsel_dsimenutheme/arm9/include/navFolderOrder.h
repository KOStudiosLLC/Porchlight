#pragma once
// Reordering: what the owner decided on 2026-09-22, as plain rules.
//
//   - X (or touching and holding a tile) lifts the selected entry, and it stays
//     lifted: Left/Right move it, L/R move it a page, A, X or Down drops it, B puts
//     it back where it came from.
//   - The Back ("..") tile can never be lifted or displaced.
//   - Both ends of the row answer the same way when the entry runs into them.
//   - Order is per folder. A folder that has been arranged by hand keeps that
//     order whatever the global sort is; every other folder keeps the global
//     sort. "Reset order" forgets one folder's arrangement.
//   - A drop that cannot be saved changes nothing, and says so.
//
// Everything here is pure C++ with no libnds: fileBrowse.cpp decides how these
// look and sound, and tools/host-tests/nav_reorder_test.py compiles this same
// header on the Mac to prove the rules. The file store that goes with it is in
// navFolderOrderStore.h.
#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace NavFolderOrder {

constexpr int PageSize = 40;             // tiles per page, as everywhere in the browser
constexpr const char *BackName = "..";   // the Back tile's entry

// Owner decision 6: in the DSi library view a hand-made order always wins over
// the global sort. Everywhere else the stock rule stands: a saved order is only
// used while the global sort is Custom.
inline bool savedOrderApplies(bool libraryView, bool customSort) { return libraryView || customSort; }

// ---------------------------------------------------------------------------
// The listing
// ---------------------------------------------------------------------------

// Put `entries` into a folder's saved order. They arrive in the global sort's
// order. Every entry the saved order names comes first, in the saved order;
// every entry it does not name (copied onto the card since) follows, still in
// the global sort's order. Saved names that are no longer in the folder are
// skipped, and a name saved twice counts once, at its first place.
//
// A plain rank and a stable sort, never a comparator that looks at two flags:
// the stock Custom sort's comparator was not a strict weak ordering (a new
// folder, a saved file and a saved folder could each sort before the next),
// which std::sort is allowed to punish by reading outside the vector.
template <class Entry, class NameOf>
void applySaved(std::vector<Entry> &entries, const std::vector<std::string> &saved, NameOf nameOf) {
	if (saved.empty() || entries.size() < 2) return;
	std::vector<std::pair<std::string, int>> rank;
	rank.reserve(saved.size());
	for (int i = 0; i < (int)saved.size(); ++i) rank.emplace_back(saved[i], i);
	std::stable_sort(rank.begin(), rank.end(),
	                 [](const std::pair<std::string, int> &a, const std::pair<std::string, int> &b) { return a.first < b.first; });
	rank.erase(std::unique(rank.begin(), rank.end(),
	                       [](const std::pair<std::string, int> &a, const std::pair<std::string, int> &b) { return a.first == b.first; }),
	           rank.end());
	const int unknown = (int)saved.size();
	std::vector<int> key(entries.size()), order(entries.size());
	for (size_t i = 0; i < entries.size(); ++i) {
		const std::string &name = nameOf(entries[i]);
		const auto it = std::lower_bound(rank.begin(), rank.end(), name,
		                                 [](const std::pair<std::string, int> &p, const std::string &n) { return p.first < n; });
		key[i] = (it != rank.end() && it->first == name) ? it->second : unknown;
		order[i] = (int)i;
	}
	std::stable_sort(order.begin(), order.end(), [&key](int a, int b) { return key[a] < key[b]; });
	std::vector<Entry> sorted;
	sorted.reserve(entries.size());
	for (int i : order) sorted.push_back(std::move(entries[i]));
	entries.swap(sorted);
}

// The names to save for a listing: everything in it, in order, except the
// Back tile, which is never part of an order.
template <class Entry, class NameOf>
std::vector<std::string> namesOf(const std::vector<Entry> &listing, NameOf nameOf) {
	std::vector<std::string> names;
	names.reserve(listing.size());
	for (const Entry &e : listing) {
		const std::string &name = nameOf(e);
		if (name != BackName) names.push_back(name);
	}
	return names;
}

// Take the entry at `from` out and put it back in at `to`, which is where it
// ends up. False, and nothing changed, when either index is outside the list.
template <class T>
bool move(std::vector<T> &list, int from, int to) {
	const int n = (int)list.size();
	if (from < 0 || from >= n || to < 0 || to >= n) return false;
	if (from == to) return true;
	T item = std::move(list[from]);
	list.erase(list.begin() + from);
	list.insert(list.begin() + to, std::move(item));
	return true;
}

// ---------------------------------------------------------------------------
// The carry
// ---------------------------------------------------------------------------

// One lifted entry. `origin` is where it was lifted from and `target` is where
// it lands if it is dropped now, both as indices into the listing. The row on
// screen is the listing without the entry, with a gap at `target`; dropping
// takes it out at `origin` and puts it in at `target`.
struct Carry {
	enum class Lift { Ok, BackTile, Nothing };

	int origin = -1, target = -1, count = 0;
	bool back = false;   // listing[0] is the Back tile

	static Lift check(int index, int count, bool back) {
		if (index < 0 || index >= count) return Lift::Nothing;
		if (back && index == 0) return Lift::BackTile;
		return Lift::Ok;
	}
	Lift begin(int index, int listingSize, bool backTileFirst) {
		const Lift result = check(index, listingSize, backTileFirst);
		if (result == Lift::Ok) {
			origin = target = index;
			count = listingSize;
			back = backTileFirst;
		}
		return result;
	}
	bool active() const { return origin >= 0; }
	bool moved() const { return active() && target != origin; }
	int page() const { return target / PageSize; }
	int slot() const { return target % PageSize; }

	// The slots the entry may take on page p: never slot 0 of the first page
	// when that is the Back tile, never past the last entry.
	int firstSlot(int p) const { return (p == 0 && back) ? 1 : 0; }
	int lastSlot(int p) const { return std::min(PageSize - 1, count - 1 - p * PageSize); }

	// Left/Right stay on the page; its two ends are the row's ends.
	bool canStep(int dir) const {
		const int s = slot() + dir;
		return active() && s >= firstSlot(page()) && s <= lastSlot(page());
	}
	bool step(int dir) {
		if (!canStep(dir)) return false;
		target += dir;
		return true;
	}
	// L/R: to the first slot the next or previous page allows.
	bool canTurn(int dir) const {
		const int p = page() + dir;
		return active() && p >= 0 && p * PageSize <= count - 1;
	}
	bool turn(int dir) {
		if (!canTurn(dir)) return false;
		const int p = page() + dir;
		target = p * PageSize + firstSlot(p);
		return true;
	}
	// Where the arrow keys actually took the cursor, clamped to what is legal.
	void follow(int index) {
		if (!active()) return;
		const int p = std::max(0, std::min(index, count - 1)) / PageSize;
		const int s = std::max(firstSlot(p), std::min(index - p * PageSize, lastSlot(p)));
		target = p * PageSize + s;
	}
	void cancel() { target = origin; }
};

// ---------------------------------------------------------------------------
// The carry's keys
// ---------------------------------------------------------------------------
// A step blocks the carry loop for about ten frames while the row slides, and
// the loop used to read the pad once per pass: a key tapped while a step slid
// by was never seen, so quick Right taps moved the entry fewer slots than
// pressed. Now the arrows, L and R come from the VBlank queue Browse uses, one
// press - or a held arrow's repeat - per pass, and A, B, X and Y from a latch
// sampled at VBlank too (both navInput.h). Every press counts, however long a
// step takes. What each one does, in the order they were pressed:
//   - an arrow press is one step, or at a row end one bump (decision 5);
//   - a held arrow's repeats step too, and when they run into an end bump once
//     and then lean on it quietly;
//   - L/R turn the page, or bump on the first or last page;
//   - a drop (A, X, Down, letting go of the stylus) comes after the arrows already
//     queued, so Right, Right, A lands two slots over however quick it is;
//   - B and Y put the entry back, and the arrows queued before them go with it
//     rather than moving the cursor once the carry is over.

// The pad's bits as libnds and the queue number them (fileBrowse.cpp checks).
constexpr unsigned KeyRight = 1u << 4, KeyLeft = 1u << 5, KeyUp = 1u << 6, KeyDown = 1u << 7,
                   KeyR = 1u << 8, KeyL = 1u << 9;
// At most this many keys are ever waiting in the queue (its capacity).
constexpr int CarryQueueMax = 16;

// How a carry ends: not yet, dropped where it is, put back (B), or put back
// on the way to the hide/delete prompt (Y).
enum class CarryEnd { None, Dropped, Cancelled, HidePrompt };

// What one key asks of the carry.
struct CarryMove {
	enum Kind { None, Step, Bump, Turn, Drop, Back };
	Kind kind = None;
	int dir = 0;
};

struct CarryKeys {
	bool leaning = false;   // an arrow is held against a row end: its repeats stay quiet
	bool above = false;     // Up took the entry into the row above: Down is the way back, never a move

	// `key` is one key from the queue (and any remote one), `repeat` that it is
	// a held arrow's repeat. The entry was lifted: Down puts it down again,
	// and from the row above it goes back to where it was lifted.
	CarryMove move(unsigned key, bool repeat, const Carry &carry) {
		CarryMove m;
		if (key & (KeyLeft | KeyRight)) {
			m.dir = (key & KeyLeft) ? -1 : +1;
			if (carry.canStep(m.dir)) {
				m.kind = CarryMove::Step;
				leaning = false;
			} else {
				m.kind = (repeat && leaning) ? CarryMove::None : CarryMove::Bump;
				leaning = true;
			}
		} else if (key & (KeyL | KeyR)) {
			m.dir = (key & KeyL) ? -1 : +1;
			m.kind = carry.canTurn(m.dir) ? CarryMove::Turn : CarryMove::Bump;
		} else if (key & KeyDown) {
			m.kind = above ? CarryMove::Back : CarryMove::Drop;
		}
		return m;
	}

	// One pass of the carry loop. `end` is what the pass's buttons asked for,
	// `key`/`repeat` what the queue handed over this pass (0 for nothing).
	// `next(key, repeat)` takes the next queued key without waiting, false when
	// there is none; `act(move)` carries a move out against the carry (a step,
	// a bump or a page turn - the carry follows). Returns how the carry ends,
	// or CarryEnd::None to keep carrying.
	template <class Next, class Act>
	CarryEnd pass(CarryEnd end, unsigned key, bool repeat, const Carry &carry, Next next, Act act) {
		if (end == CarryEnd::Cancelled || end == CarryEnd::HidePrompt) {
			while (next(key, repeat)) {}
			return end;
		}
		if (end == CarryEnd::Dropped) {
			// Take out what is queued now - anything pressed from here on is
			// Browse's again - then carry it out, stopping at a drop of its own.
			unsigned queued[CarryQueueMax];
			int n = 0;
			for (bool more = key != 0; more; more = next(key, repeat))
				if (!repeat && n < CarryQueueMax) queued[n++] = key;
			for (int i = 0; i < n; ++i) {
				const CarryMove m = move(queued[i], false, carry);
				if (m.kind == CarryMove::Back) return CarryEnd::Cancelled;
				if (m.kind == CarryMove::Drop) break;
				if (m.kind != CarryMove::None) act(m);
			}
			return CarryEnd::Dropped;
		}
		const CarryMove m = move(key, repeat, carry);
		if (m.kind == CarryMove::Drop) return CarryEnd::Dropped;
		if (m.kind == CarryMove::Back) return pass(CarryEnd::Cancelled, 0, false, carry, next, act);
		if (m.kind != CarryMove::None) act(m);
		return CarryEnd::None;
	}
};

// ---------------------------------------------------------------------------
// Where a drop goes: between two tiles, or into one
// ---------------------------------------------------------------------------
// (The lead's design under the owner's delegation, 2026-09-25, iPhone-like.)
// A step leaves the carried entry in the GAP between two tiles, and dropping
// there is a reorder (decision 112). Held still in the gap for DwellFrames, the
// tile it last stepped over - beside the gap, on the side it came from - comes
// under it and opens to receive it, and dropping then is a file operation: a
// game onto a game makes a folder (145), anything onto a folder goes into it
// (113). Any key closes that tile again: an arrow closes it and steps on from
// the gap, B only closes it ("Not now") - and it stays closed until the next
// step, so it does not open again under a still hand. The Back tile never
// opens.
//
// The dwell counts frames (VBlanks, not loop passes - a pass can take two)
// only while the row is at rest and no key is down, so walking the row never
// opens anything: a held arrow repeats every 6 frames (after 18) and taps come
// 8-20 frames apart, and a step's glide takes ~14 frames to come to rest.
// 30 frames of stillness after that (0.5 s; a tile opens ~0.73 s after the
// last press) is a deliberate pause - the lead's "about half a second", the
// dwell of an iPhone icon held over another - and still short enough to
// answer at once when it is wanted.
struct CarryDwell {
	static constexpr int DwellFrames = 30;
	int lastDir = 0;   // the way the last step went; 0: none since the lift or a page turn
	int still = 0;     // frames at rest with no key down
	int open = -1;     // listing index of the tile open to receive, or -1

	// The tile the entry last stepped over (a listing index), or -1. The row on
	// screen is the listing without the entry, with the gap at carry.target.
	int passed(const Carry &c) const {
		if (!c.active() || !lastDir) return -1;
		const int row = lastDir > 0 ? c.target - 1 : c.target;
		if (row < 0 || row > c.count - 2 || row / PageSize != c.page()) return -1;
		const int index = row >= c.origin ? row + 1 : row;
		if (c.back && index == 0) return -1;   // the Back tile never opens
		return index;
	}
	void stepped(int dir) { lastDir = dir; still = 0; open = -1; }
	void turned() { lastDir = 0; still = 0; open = -1; }
	// A key while a tile is open: it closes, and nothing opens again until the
	// next step (B means "not now"). True when one was open.
	bool close() {
		still = 0;
		if (open < 0) return false;
		open = -1;
		lastDir = 0;
		return true;
	}
	// One pass of the carry loop, `frames` VBlanks after the last. `atRest`: the
	// row's glide has stopped; `keyDown`: a key is down or waiting;
	// `receives(index)`: that tile can take the entry. True when a tile opens.
	template <class Receives>
	bool tick(const Carry &c, bool atRest, bool keyDown, int frames, Receives receives) {
		if (open >= 0) return false;
		if (!atRest || keyDown) { still = 0; return false; }
		if (frames > 0) still = still + frames < DwellFrames ? still + frames : DwellFrames;
		if (still < DwellFrames) return false;
		const int t = passed(c);
		if (t < 0 || !receives(t)) return false;   // nothing here opens: it stays a gap
		open = t;
		return true;
	}
	// The row's half step that brings the open tile under the entry (px, + right).
	int hoverShift() const { return open < 0 ? 0 : (lastDir > 0 ? 38 : -38); }
};

// Drop the carried entry. The new order is saved FIRST and the listing changes
// only once the save has succeeded, so a failed save leaves the listing exactly
// as it was before the lift. `save` gets the folder's complete new order.
enum class Drop { Unmoved, Saved, SaveFailed };
template <class Entry, class NameOf, class Save>
Drop drop(std::vector<Entry> &listing, const Carry &carry, NameOf nameOf, Save save) {
	if (!carry.moved()) return Drop::Unmoved;
	// A listing that is not the one the entry was lifted from cannot be
	// rearranged safely; treat it as a failed save, which puts everything back.
	if (carry.count != (int)listing.size()) return Drop::SaveFailed;
	std::vector<std::string> names;
	names.reserve(listing.size());
	for (const Entry &e : listing) names.push_back(nameOf(e));
	if (!move(names, carry.origin, carry.target)) return Drop::SaveFailed;
	names.erase(std::remove(names.begin(), names.end(), std::string(BackName)), names.end());
	if (!save(names)) return Drop::SaveFailed;
	move(listing, carry.origin, carry.target);
	return Drop::Saved;
}

// ---------------------------------------------------------------------------
// The stylus
// ---------------------------------------------------------------------------

// How long a tile has to be held before it lifts, and how far the stylus may
// wander while it is held. A drag starts at 2px when nothing can lift; a hold
// has to survive a resting stylus, so it gets a little more.
constexpr uint32_t HoldLiftVblanks = 24;   // about 0.4 s
constexpr int HoldSlopPx = 4;

// Which tile a touch on the row is on, relative to the selected one: the same
// zones a tap has always used (the selected tile spans 96..159).
inline int rowTouchOffset(int px) {
	if (px < 34) return -2;   // the middle of the gap: just beside a tile is still that tile
	if (px < 96) return -1;
	if (px < 160) return 0;
	if (px < 222) return 1;
	return 2;
}

// While a stylus carries the entry, which way it asks it to go this frame.
// Dragging along the row steps it once per StepPx of travel; holding the stylus
// near either screen edge keeps it stepping, paced by the step itself. An edge
// counts only once the stylus has been away from it, so lifting the tile at
// the far left does not start it running left on its own.
struct TouchDrag {
	static constexpr int StepPx = 38;    // half a lifted slot
	static constexpr int EdgePx = 28;
	static constexpr int ScreenW = 256;

	int anchor = 0;
	bool edgesLive = false;
	bool pushBumped = false;   // one bump per push against an end, not one per frame

	static bool inEdge(int x) { return x < EdgePx || x >= ScreenW - EdgePx; }
	void begin(int x) {
		anchor = x;
		edgesLive = !inEdge(x);
		pushBumped = false;
	}
	int want(int x) {
		if (!edgesLive && !inEdge(x)) edgesLive = true;
		if (edgesLive && x < EdgePx) { anchor = x; return -1; }
		if (edgesLive && x >= ScreenW - EdgePx) { anchor = x; return +1; }
		if (x - anchor >= StepPx) { anchor += StepPx; return +1; }
		if (anchor - x >= StepPx) { anchor -= StepPx; return -1; }
		return 0;
	}
};

// ---------------------------------------------------------------------------
// The two "no"s (owner decisions 4 and 5)
// ---------------------------------------------------------------------------
// Pixel offsets by frame since the event; both come to rest at 0. These are the
// smallest motions that make the refusal readable, nothing more: the motion
// and sound pass replaces them.

// Row end: the carried tile leans toward the end it hit and settles back.
constexpr uint32_t NudgeFrames = 8;
inline int nudgeOffset(uint32_t age) {
	static const int8_t shape[NudgeFrames] = {0, 2, 4, 4, 3, 2, 1, 0};
	return age < NudgeFrames ? shape[age] : 0;
}

// The Back tile: a short shake, as a head shakes no.
constexpr uint32_t BackShakeFrames = 14;
inline int backShakeOffset(uint32_t age) {
	static const int8_t shape[BackShakeFrames] = {0, 3, 3, -3, -3, 3, 3, -2, -2, 1, 1, -1, 0, 0};
	return age < BackShakeFrames ? shape[age] : 0;
}

} // namespace NavFolderOrder
