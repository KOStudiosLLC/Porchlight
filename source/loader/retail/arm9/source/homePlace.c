/* homePlace.c - HOME_HOP=1, a TRIAL (home_hop.h): the game that is about to start gets ONE of the places for games that wait, and with it files of its own
 * for all that the loader's part keeps on the card for a game (lanes/SWITCH/ONCE.md). So a game that waits is never in the way of the one that runs, and
 * a reset always finds the programs of its own game. The places themselves are the menu's (six files, each in one piece): without them all is as ever. */
#ifdef HOME_HOP
#include <stdbool.h>
#include <stdio.h>
#include <strings.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include "home_hop.h"

static char path[] = HOP_SPOT_PATH;
static HopHead head[HOP_SPOTS];
static HopPaths paths;

static int spotOpen(int k, int how) { path[sizeof path - 1 - HOP_DIGIT] = (char)('1' + k); return open(path, how); }
static bool sectorAt(int fd, bool write_, unsigned sector, void *p)
{
	return lseek(fd, sector * 512, SEEK_SET) == (off_t)(sector * 512) && (write_ ? write(fd, p, 512) : read(fd, p, 512)) == 512;
}
static bool headPut(int k, unsigned state)
{
	const int fd = spotOpen(k, O_RDWR);
	if (fd < 0) return false;
	if (state == HOP_EMPTY) memset(&head[k], 0, sizeof head[k]);
	head[k].state = state;
	const bool ok = sectorAt(fd, true, 0, &head[k]);
	return close(fd) == 0 && ok;
}
/* A file of the place's own, at least so long. What it holds is the loader's matter. No room on the card: nothing of it stays there. */
bool homeFileThere(const char *where, unsigned bytes)
{
	struct stat st;
	if (stat(where, &st) == 0 && S_ISREG(st.st_mode) && st.st_size >= (off_t)bytes) return true;
	FILE *f = fopen(where, "wb");
	if (!f) return false;
	bool ok = fseek(f, bytes - 1, SEEK_SET) == 0 && fputc(0, f) == 0;
	if (fclose(f)) ok = false;
	if (ok && stat(where, &st) == 0 && st.st_size >= (off_t)bytes) return true;
	remove(where);
	return false;
}
static bool named(char *to, const char *from) { return strlen(from) < HOP_PATH_BYTES && strcpy(to, from); }

/* The new game's word that it has really run (home_hop.h HOP_SIGN_AT), in the page file of its place. give: this start is asked for it. */
static bool sign(int k, unsigned start, bool give)
{
	static char page[] = HOP_PAGE_PATH;
	page[sizeof page - 1 - HOP_DIGIT] = (char)('1' + k);
	unsigned word[3] = { HOP_SIGN_MAGIC, start, 0 };
	const int fd = open(page, O_RDWR);
	if (fd < 0) return false;
	bool ok = lseek(fd, HOP_SIGN_AT, SEEK_SET) == (off_t)HOP_SIGN_AT
		&& (give ? write(fd, word, sizeof word) : read(fd, word, sizeof word)) == (int)sizeof word;
	if (close(fd)) ok = false;
	return ok && (give || (word[0] == HOP_SIGN_MAGIC && word[1] == start && word[2]));
}
static bool noted(int k) { return head[k].state == HOP_WAITS && (head[k].ends[0] | head[k].ends[1]); }
static bool notePut(int k, unsigned start)
{
	head[k].endsTurn = start;
	if (!start) head[k].ends[0] = head[k].ends[1] = 0;
	return headPut(k, HOP_WAITS);
}
/* A game that was closed for another one that has begun since: over, if that one has run; else it waits as before. One whose start is still to come: homePlaceTake. */
static void notesEnd(void)
{
	for (int k = 0; k < (int)HOP_SPOTS; ++k) {
		if (!noted(k) || !head[k].endsTurn) continue;
		bool ran = false;
		for (int r = 0; r < (int)HOP_SPOTS; ++r)
			if (head[r].state == HOP_RUNS && head[r].turn == head[k].endsTurn && head[r].root[0] == head[k].ends[0] && head[r].root[1] == head[k].ends[1]) ran = sign(r, head[r].turn, false);
		if (ran) headPut(k, HOP_EMPTY);
		else notePut(k, 0);
	}
}
/* What stands in the places. same: a bit for each that holds this very game, waiting or left running; other: those of them with another save: that one goes on
 * waiting, and this start gets a place beside it. runs: the one that runs, -1: none. Read once: one game a start. */
static unsigned there, same, other, turn;
static int runs;
static void placesRead(const char *game, const char *save)
{
	static bool known;
	if (known) return;
	known = true;
	runs = -1;
	for (int k = 0; k < (int)HOP_SPOTS; ++k) {
		const int fd = spotOpen(k, O_RDONLY);
		if (fd < 0) continue;
		HopHead *h = &head[k];
		if (lseek(fd, 0, SEEK_END) == (off_t)(HOP_PLACE_SECTORS * 512) && sectorAt(fd, false, 0, h)) {
			there |= 1u << k;
			if (h->magic != HOP_HEAD_MAGIC || (h->state != HOP_WAITS && h->state != HOP_RUNS)) memset(h, 0, sizeof *h);
			else {
				if (h->turn > turn) turn = h->turn;
				if (game && sectorAt(fd, false, HOP_AT_PATHS, &paths) && !strncasecmp(paths.game, game, HOP_PATH_BYTES)) {
					same |= 1u << k;
					if (strncasecmp(paths.save, save ? save : "", HOP_PATH_BYTES)) other |= 1u << k;
				}
				if (h->state == HOP_RUNS && (runs < 0 || h->turn > head[runs].turn)) runs = k;
			}
		}
		close(fd);
	}
	notesEnd();
}
/* Home has started this game itself, without the menu (home_switch.h HomeStartFile): somebody chose it, so what our menu does before a start is done here
 * (homePlaceStarts, common/homePlaces.h there). What ran before has ended, and none that waits was what was played last before this start. */
void homePlaceChosen(const char *game, const char *save)
{
	placesRead(game, save);
	uint32_t root[2];
	hopRoot(root, game);
	runs = -1;
	for (int k = 0; k < (int)HOP_SPOTS; ++k) {
		HopHead *h = &head[k];
		if (h->state == HOP_RUNS) {
			if (!(same >> k & 1u)) headPut(k, HOP_EMPTY);
			else if (runs < 0 || h->turn > head[runs].turn) runs = k;
		} else if (h->state == HOP_WAITS && h->root[0] == root[0] && h->root[1] == root[1]) {
			h->root[0] = h->root[1] = 0;
			headPut(k, HOP_WAITS);
		}
	}
}
/* Is this not the game that was played last? Our menu ends what ran before it starts anything (common/homePlaces.h there); a start that came past it (B held at
 * power-on, a restart through the title program, another program's) has only the name of the game a menu started last, and another one was played since, by a
 * hop. Or none runs, and that other one waits (the power went between the two). Or a game could not be brought back (refused), or this one waits for other
 * programs than these (an update): only the menu can say that it starts anew. Then the menu opens instead: nothing is guessed and nothing goes without a word.
 * Not again and again: a menu that can not write the card, or one that knows nothing of places, would never get out of it. Ours puts the count back. */
static int asks = -1;
bool homePlaceAsks(const char *game, const char *save, const unsigned software[2])
{
	placesRead(game, save);
	uint32_t root[2];
	hopRoot(root, game);
	int last = runs, refused = -1;
	for (int k = 0; k < (int)HOP_SPOTS; ++k) {
		const HopHead *h = &head[k];
		const bool its = (same >> k & 1u) && !(other >> k & 1u), from = h->root[0] == root[0] && h->root[1] == root[1];
		if (h->state != HOP_WAITS) continue;
		if (its && !h->refused && h->tries >= 9) head[k].refused = HOP_NO_CARD;      /* so often it was to go on and never came to it. (Not after three: POWER held in such a start counts as well, and a game must not be lost by that. Who gives it up sooner closes it in Home) */
		if (h->refused ? its || from : its && software && (h->software[0] != software[0] || h->software[1] != software[1])) refused = k;
		if (runs < 0 && from && (last < 0 || h->turn > head[last].turn)) last = k;
	}
	if (last >= 0 && !(same >> last & 1u) && head[last].root[0] == root[0] && head[last].root[1] == root[1]) asks = last;
	if (refused >= 0) {
		asks = refused;
		if (!head[asks].refused) head[asks].refused = HOP_NO_BUILD;
	}
	return asks >= 0 && head[asks].asked < 3;
}
bool homePlaceAsked(void) { head[asks].asked++; return headPut(asks, head[asks].state); }
/* Every start of anything ends what ran before; and a game that is started anew does not wait any more. (One without a place leaves its waiting self alone: a
 * new save ends that by the rule for saves, and without one nothing has changed.) */
static uint32_t begins[2];      /* the stamp of a game that is started anew, in a place of its own */
static void othersEnd(int but)
{
	for (int k = 0; k < (int)HOP_SPOTS; ++k)
		if (k != but && (head[k].state == HOP_RUNS || (same >> k & 1u))) headPut(k, HOP_EMPTY);
		else if (noted(k) && !head[k].endsTurn && (head[k].ends[0] != begins[0] || head[k].ends[1] != begins[1])) notePut(k, 0);      /* it was to end for another start than this one */
}
void homePlaceNone(void)
{
	placesRead(NULL, NULL);
	same = 0;
	othersEnd(-1);
}
/* The hop itself: its first cluster; the bootloader looks whether it is in one piece. 0: this game has no place, so nothing is to be read for it */
extern int hopPlace;
unsigned homePlaceCode(void)
{
	struct stat st;
	return hopPlace && stat(HOP_CODE_FILE, &st) == 0 && S_ISREG(st.st_mode) && st.st_size == HOP_CODE_BYTES ? st.st_ino : 0;
}
static int goes;
int homePlaceGoesOn(void) { return goes; }      /* 1: in the visit before the game (the bootloader's straight way); 2: that did not come off the last time: the game is loaded as ever, and it goes on at its first blank */
/* Its number, 1 to 6; 0: none. First the place that holds this very game: what its reset left for this start (the programs, the record) lies in the files
 * beside it and is not touched. Else the one that ran last, else an empty one; never one in which another game waits. */
int homePlaceTake(const char *game, const char *save, const unsigned software[2])
{
	placesRead(game, save);
	same &= ~other;
	static char page[] = HOP_PAGE_PATH, reset[] = HOP_RESET_PATH;
	int k = -1;
	/* It waits, and for these very programs: it goes on where it was left (homehop/source/hop7.c goOn). Its place says so until the first piece of it is read */
	for (int i = 0; i < (int)HOP_SPOTS; ++i)
		if ((same >> i & 1u) && head[i].state == HOP_WAITS && !head[i].refused && head[i].software[0] == software[0] && head[i].software[1] == software[1] && (k < 0 || head[i].turn > head[k].turn)) k = i;
	if (k >= 0) {
		othersEnd(k);
		page[sizeof page - 1 - HOP_DIGIT] = (char)('1' + k);
		const bool once = head[k].tries++;
		if (homeFileThere(page, 0x600000) && headPut(k, HOP_WAITS)) goes = once ? 2 : 1;      /* (counted before: a start that hangs is one, too) */
		return goes ? k + 1 : 0;
	}
	if (runs >= 0 && (same >> runs & 1u)) k = runs;
	for (int i = 0; i < (int)HOP_SPOTS && k < 0; ++i) if (same >> i & 1u) k = i;
	const bool goesOn = k >= 0 && head[k].state == HOP_RUNS;
	if (k < 0) k = runs;
	for (int i = 0; i < (int)HOP_SPOTS && k < 0; ++i) if ((there >> i & 1u) && head[i].state == HOP_EMPTY) k = i;
	if (k >= 0) hopRoot(begins, game);
	othersEnd(k);
	if (k < 0 || !headPut(k, HOP_EMPTY)) return 0;

	page[sizeof page - 1 - HOP_DIGIT] = reset[sizeof reset - 1 - HOP_DIGIT] = (char)('1' + k);
	if (!homeFileThere(page, 0x600000)) return 0;
	struct stat st;
	if (!goesOn || stat(reset, &st) || st.st_size < 0x50) {   /* nothing of another game's reset */
		const unsigned nothing[0x50 / 4] = { 0xFFFFFFFF };
		FILE *f = fopen(reset, "wb");
		if (!f) return 0;
		const bool ok = fwrite(nothing, sizeof nothing, 1, f) == 1;
		if (fclose(f) || !ok) return 0;
	}
	memset(&paths, 0, sizeof paths);
	if (!named(paths.game, game) || !named(paths.save, save ? save : "")) return 0;
	const int fd = spotOpen(k, O_RDWR);
	if (fd < 0) return 0;
	bool ok = sectorAt(fd, true, HOP_AT_PATHS, &paths);
	if (close(fd)) ok = false;
	HopHead *h = &head[k];
	h->magic = HOP_HEAD_MAGIC; h->turn = turn + 1;
	h->software[0] = software[0]; h->software[1] = software[1];
	h->root[0] = begins[0]; h->root[1] = begins[1];
	for (int i = 0; i < (int)HOP_SPOTS && ok; ++i)      /* one was closed for this start: asked for the sign first, then the note, and only then does this place say that it runs */
		if (i != k && noted(i)) notePut(i, sign(k, h->turn, true) ? h->turn : 0);
	return ok && headPut(k, HOP_RUNS) ? k + 1 : 0;
}
#endif
