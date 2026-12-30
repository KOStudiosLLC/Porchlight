#pragma once
// Games that wait (home_hop.h, the loader's): from Home one goes to a waiting game and back without this menu, so the game that was played last is not always
// the one a menu started last. The places on the card know: each holds the game it is for, a count that grows with every start and hop, and a stamp of the
// start it all began with (root). Used by the menu (homeSwitch.cpp) and by the title program, which can start the last game as well.
#include "common/home_hop.h"
#include "common/startedByHome.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <string>
#include <vector>
#include <sys/stat.h>

// `last`: the game a menu started last, on the console's own card. Returns the game played last if it came from that very start; "": nothing says so (no
// places, or another start since), all is as ever. waitsToo: also one that waits, the one left last. Of two that run (the power went in a hop) the later one.
static inline std::string homePlacePlayed(const std::string &last, bool waitsToo) {
	uint32_t root[2], turn = 0;
	hopRoot(root, last.c_str());
	char place[] = HOP_SPOT_PATH;
	std::string game;
	for (unsigned k = 0; k < HOP_SPOTS; k++) {
		place[sizeof place - 1 - HOP_DIGIT] = '1' + k;
		FILE *f = fopen(place, "rb");
		if (!f) continue;
		HopHead h;
		HopPaths p;
		if (fread(&h, 1, sizeof h, f) == sizeof h && h.magic == HOP_HEAD_MAGIC && (h.state == HOP_RUNS || (waitsToo && h.state == HOP_WAITS))
			&& h.root[0] == root[0] && h.root[1] == root[1] && h.turn > turn && fseek(f, HOP_AT_PATHS * 512, SEEK_SET) == 0
			&& fread(&p, 1, sizeof p, f) == sizeof p && memchr(p.game, 0, sizeof p.game)) {
			turn = h.turn;
			game = p.game;
		}
		fclose(f);
	}
	struct stat st;
	return !game.empty() && stat(game.c_str(), &st) == 0 && S_ISREG(st.st_mode) ? game : "";
}

// The open games that were gone into since the count was `before`. Returns the count as it is now: that of the game played last. One that was to come and could not
// (refused) was not played.
static inline uint32_t homePlacesSince(uint32_t before, std::vector<HomeStarted::Visit> &played) {
	char place[] = HOP_SPOT_PATH;
	uint32_t top = 0;
	for (unsigned k = 0; k < HOP_SPOTS; k++) {
		place[sizeof place - 1 - HOP_DIGIT] = '1' + k;
		FILE *f = fopen(place, "rb");
		if (!f) continue;
		HopHead h;
		HopPaths p;
		struct stat st;
		if (fread(&h, 1, sizeof h, f) == sizeof h && h.magic == HOP_HEAD_MAGIC && (h.state == HOP_WAITS || h.state == HOP_RUNS)) {
			if (h.turn > top) top = h.turn;
			if (h.turn > before && !h.refused && fseek(f, HOP_AT_PATHS * 512, SEEK_SET) == 0 && fread(&p, 1, sizeof p, f) == sizeof p && memchr(p.game, 0, sizeof p.game)
				&& stat(p.game, &st) == 0 && S_ISREG(st.st_mode)) played.push_back({h.turn, p.game});
		}
		fclose(f);
	}
	return top;
}

static inline bool homePlaceIs(FILE *f, HopHead &h, const std::string &game, uint32_t state) {
	HopPaths p;
	h = {};
	return fread(&h, 1, sizeof h, f) == sizeof h && h.magic == HOP_HEAD_MAGIC && h.state == state && fseek(f, HOP_AT_PATHS * 512, SEEK_SET) == 0
		&& fread(&p, 1, sizeof p, f) == sizeof p && memchr(p.game, 0, sizeof p.game) && !strcasecmp(p.game, game.c_str());
}
static inline bool homePlaceClear(FILE *f) {
	HopHead h = {};
	return fseek(f, 0, SEEK_SET) == 0 && fwrite(&h, 1, sizeof h, f) == sizeof h;
}
// This menu starts `game`: what ran before has ended. A game that waits goes on when it is started (homeWaits.cpp has looked), every other one goes on waiting;
// but none of them is what was played last after this start (homePlace.c in the loader asks that by the root). Returns the highest count that is left: this start
// and all that is played after it lie above it (homePlacesSince).
static inline uint32_t homePlaceStarts(const std::string &game) {
	uint32_t root[2], top = 0;
	hopRoot(root, game.c_str());
	char place[] = HOP_SPOT_PATH;
	for (unsigned k = 0; k < HOP_SPOTS; k++) {
		place[sizeof place - 1 - HOP_DIGIT] = '1' + k;
		FILE *f = fopen(place, "r+b");
		if (!f) continue;
		HopHead h;
		const bool its = homePlaceIs(f, h, game, HOP_RUNS), is = h.magic == HOP_HEAD_MAGIC && (h.state == HOP_RUNS || h.state == HOP_WAITS);
		if (is && (its || h.state == HOP_WAITS) && h.turn > top) top = h.turn;
		if (is && !its && h.state == HOP_RUNS) homePlaceClear(f);
		else if (h.magic == HOP_HEAD_MAGIC && h.state == HOP_WAITS && h.root[0] == root[0] && h.root[1] == root[1]) {
			h.root[0] = h.root[1] = 0;
			if (fseek(f, 0, SEEK_SET) == 0) fwrite(&h, 1, sizeof h, f);
		}
		fclose(f);
	}
	return top;
}
// THE OPEN GAMES, for whoever deletes, moves or renames: each one's game and save, whole paths, as its start named them, and the number of its place. Those that wait
// and that nobody has yet found unable to come back; one that was running when the power went has nothing to lose. Reads only, so Home may ask as well (the game it
// stands over is not among them: HomeGuestGameInfo has that one).
struct HomeOpenGame { std::string game, save; unsigned number; uint32_t turn = 0, left = 0; };      // turn, left: this very stay (homeNotes.h shutPlace)
static inline std::vector<HomeOpenGame> homeOpenGames() {
	std::vector<HomeOpenGame> open;
	char place[] = HOP_SPOT_PATH;
	for (unsigned k = 0; k < HOP_SPOTS; k++) {
		place[sizeof place - 1 - HOP_DIGIT] = '1' + k;
		FILE *f = fopen(place, "rb");
		if (!f) continue;
		HopHead h;
		HopPaths p;
		if (fread(&h, 1, sizeof h, f) == sizeof h && h.magic == HOP_HEAD_MAGIC && h.state == HOP_WAITS && !h.refused && fseek(f, HOP_AT_PATHS * 512, SEEK_SET) == 0
			&& fread(&p, 1, sizeof p, f) == sizeof p && memchr(p.game, 0, sizeof p.game) && memchr(p.save, 0, sizeof p.save)) open.push_back({p.game, p.save, k + 1, h.turn, h.left});
		fclose(f);
	}
	return open;
}
// Is `path` such a game, its save, or a folder that holds one of the two (with or without a stroke at its end)?
static inline bool homeOpenGameIn(const HomeOpenGame &g, std::string path) {
	while (!path.empty() && path.back() == '/') path.pop_back();
	if (path.empty()) return false;
	for (const std::string *its : {&g.game, &g.save})
		if (its->size() >= path.size() && !strncasecmp(its->c_str(), path.c_str(), path.size()) && (its->size() == path.size() || (*its)[path.size()] == '/')) return true;
	return false;
}
#ifndef HOME_GUEST
// It is closed, by the player's word: its place is empty from here on, its save as the game last wrote it. false: the card did not take it, or another game is there by
// now: then it is open as before. (In Home the loader does it: HGA_SD_HOP_DROP with the number.)
static inline bool homeOpenGameClose(const HomeOpenGame &g) {
	char place[] = HOP_SPOT_PATH;
	place[sizeof place - 1 - HOP_DIGIT] = '0' + g.number;
	FILE *f = g.number - 1 < HOP_SPOTS ? fopen(place, "r+b") : nullptr;
	if (!f) return false;
	HopHead h;
	const bool ok = homePlaceIs(f, h, g.game, HOP_WAITS) && homePlaceClear(f);
	return fclose(f) == 0 && ok;
}
#endif
// ONE TOO MANY (home_hop.h): the game chosen to close goes on waiting until the one it makes room for has really run.
// homePlaceCloses: this menu starts `game`, and the one in place `number` was chosen: written before the start. False: the card did not take it, start nothing.
static inline bool homePlaceCloses(unsigned number, const std::string &game) {
	char place[] = HOP_SPOT_PATH;
	place[sizeof place - 1 - HOP_DIGIT] = '0' + number;
	FILE *f = number - 1 < HOP_SPOTS ? fopen(place, "r+b") : nullptr;
	if (!f) return false;
	HopHead h;
	bool ok = fread(&h, 1, sizeof h, f) == sizeof h && h.magic == HOP_HEAD_MAGIC && h.state == HOP_WAITS;
	if (ok) {
		hopRoot(h.ends, game.c_str());
		h.endsTurn = 0;
		ok = fseek(f, 0, SEEK_SET) == 0 && fwrite(&h, 1, sizeof h, f) == sizeof h;
	}
	return fclose(f) == 0 && ok;
}
// The menu has opened: every such note is answered now. The new game has left its sign that it has run: the closed one goes, without a word. It has not, or it
// never began: the closed one waits as before. coming: the game a Switch is about to start, whose note is still to be read by that start ("": none).
static inline void homePlaceNotesEnd(const std::string &coming) {
	static HopHead h[HOP_SPOTS];
	uint32_t next[2];
	hopRoot(next, coming.c_str());
	char place[] = HOP_SPOT_PATH, page[] = HOP_PAGE_PATH;
	for (unsigned k = 0; k < HOP_SPOTS; k++) {
		place[sizeof place - 1 - HOP_DIGIT] = '1' + k;
		h[k] = {};
		if (FILE *f = fopen(place, "rb")) {
			if (fread(&h[k], 1, sizeof h[k], f) != sizeof h[k] || h[k].magic != HOP_HEAD_MAGIC) h[k] = {};
			fclose(f);
		}
	}
	for (unsigned k = 0; k < HOP_SPOTS; k++) {
		if (h[k].state != HOP_WAITS || !(h[k].ends[0] | h[k].ends[1])) continue;
		if (!h[k].endsTurn && !coming.empty() && h[k].ends[0] == next[0] && h[k].ends[1] == next[1]) continue;
		bool ran = false;
		for (unsigned r = 0; h[k].endsTurn && r < HOP_SPOTS; r++) {
			if (h[r].state != HOP_RUNS || h[r].turn != h[k].endsTurn || h[r].root[0] != h[k].ends[0] || h[r].root[1] != h[k].ends[1]) continue;
			uint32_t sign[3] = {};
			page[sizeof page - 1 - HOP_DIGIT] = '1' + r;
			if (FILE *f = fopen(page, "rb")) {
				ran = fseek(f, HOP_SIGN_AT, SEEK_SET) == 0 && fread(sign, 1, sizeof sign, f) == sizeof sign && sign[0] == HOP_SIGN_MAGIC && sign[1] == h[r].turn && sign[2];
				fclose(f);
			}
		}
		place[sizeof place - 1 - HOP_DIGIT] = '1' + k;
		if (FILE *f = fopen(place, "r+b")) {
			if (ran) homePlaceClear(f);
			else {
				h[k].ends[0] = h[k].ends[1] = h[k].endsTurn = 0;
				fwrite(&h[k], 1, sizeof h[k], f);
			}
			fclose(f);
		}
	}
}
// The menu has opened: a start that came past it and was sent here (homePlace.c there) has been answered, and may be sent here again. last: the game a menu
// started last, as its settings name it. again: it is to be started again, straight on. Returns the game that was to come and could not, "" for none: this menu
// starts that one now, as if it had been chosen, and so says what became of it (fileBrowse.cpp). Once: after that it is told when somebody chooses it.
// coming: as homePlaceNotesEnd has it.
static inline std::string homePlaceOpened(const std::string &last, bool again, const std::string &coming) {
	std::string refused;
	bool noted = false;
	uint32_t root[2];
	hopRoot(root, last.c_str());
	char place[] = HOP_SPOT_PATH;
	for (unsigned k = 0; k < HOP_SPOTS; k++) {
		place[sizeof place - 1 - HOP_DIGIT] = '1' + k;
		FILE *f = fopen(place, "r+b");
		if (!f) continue;
		HopHead h = {};
		HopPaths p;
		if (fread(&h, 1, sizeof h, f) == sizeof h && h.magic == HOP_HEAD_MAGIC && (h.state == HOP_WAITS || h.state == HOP_RUNS)) {
			noted = noted || h.ends[0] || h.ends[1];
			const bool from = h.root[0] == root[0] && h.root[1] == root[1], tell = h.state == HOP_WAITS && h.refused && (h.asked || (again && from));
			if (tell && fseek(f, HOP_AT_PATHS * 512, SEEK_SET) == 0 && fread(&p, 1, sizeof p, f) == sizeof p && memchr(p.game, 0, sizeof p.game)) refused = p.game;
			if (h.asked || tell) {
				h.asked = 0;
				if (tell) h.root[0] = h.root[1] = 0;
				if (fseek(f, 0, SEEK_SET) == 0) fwrite(&h, 1, sizeof h, f);
			}
		}
		fclose(f);
	}
	if (noted) homePlaceNotesEnd(coming);
	struct stat st;
	return !refused.empty() && stat(refused.c_str(), &st) == 0 && S_ISREG(st.st_mode) ? refused : "";
}
// homeWaits.cpp: this game, with this save, waits. Will it go on where it was left?
enum class HomeWaits { No, GoesOn, Lost };
HomeWaits homeWaits(const std::string &game, const std::string &save, const char *loader);
void homeWaitsNoMore(const std::string &game, const std::string &save);
unsigned homeWaitsNumber(const std::string &game);  // the number of the place it waits in, as far as that is known by now; 0: none
bool homeWaitsKnown(const std::string &game);       // the same as homeWaitsHere, without the card: as far as they have been read
void homeWaitsForget(const std::string &game, unsigned number);      // it was closed
bool homeWaitsAhead();                              // which games wait, read ahead: a place a call; false: all are known
bool homeWaitsHere(const std::string &game);        // is it one of them, whatever its save?
bool homeWaitsCheckAhead(unsigned number, const std::string &game, const std::string &save, const char *loader);   // the question of homeWaits(), asked ahead in steps while the menu rests on it; true: this pass was used
bool homeWaitsPaint();                              // a step of the lower pictures of those that wait (homeWaits.cpp); true: this pass was used
bool homeWaitsPaints();                             // there may be some to paint
void homeWaitsPaintEnd();                           // its memory is wanted: later again
unsigned homePlacesEvery();                         // so many refreshes from one step of either to the next beside a running clip: few while it only reads
bool homePlacesMake();
void homeRoomSoon();        // the card's mark for free room to a long stretch, before a game's start writes (homePlacesMake.h)
bool homePlacesLack();      // they are still to be made on this card (homeWaits.cpp)
