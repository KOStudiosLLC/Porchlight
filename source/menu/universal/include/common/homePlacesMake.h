// THE PLACES THEMSELVES (home_hop.h): seven files, each in one piece, and a page file for each, made once and beforehand by the menu, never while a game starts. The
// loader's rule is the same with however many there are: open games = places less one. A page comes before its place, so what counts as a place has all it needs.
// Behind hoprule.h, which reads the card's own order.
// Nobody waits for it: a step is a few sectors, small enough to stand beside a running clip (fileBrowse.cpp), and the card is whole after each.
// First a file is one sector long and that is emptied, for what was there before is still there, an older place perhaps. Then only its chain grows, a sector of
// the card's table a step; its length stays, so the file is nobody's place yet. Left in the middle (a game starts, the power goes) the next start of the menu goes on
// along the same chain. A place counts by its length alone: that is written last, and only after the chain has been looked at. Whole is in one piece.
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <algorithm>
#define PLACE_BYTES (HOP_PLACE_SECTORS * 512u)
#define PAGE_BYTES 0x600000u                    // homePlace.c in the loader asks for at least so many
#define PLACES_LEAVE (32u << 20)                // so much stays free for everything else
#define PLACES_TRIES 6u                         // so often one is made anew further on, if it did not come out in one piece


enum class PlaceFile { None, Part, Good, Pieces, Odd };   // Part: ours, still growing; Pieces: whole and empty, but not in one, or of no cluster; Odd: somebody else's. Not ours to remove
// How many bytes its chain has in one piece from the beginning, whatever its length says; at the most so many
static uint32_t placeChain(const char *path, uint32_t most) {
	HopEntry e;
	if (!volumeRead() || !atPath(path, &e) || e.cluster < 2u || !nextCluster(e.cluster)) return 0;      // (its first one free: the power went while it was taken away)
	const uint32_t bytes = clusterSectors * 512u;
	uint32_t c = e.cluster, has = bytes;
	for (; has < most && nextCluster(c) == c + 1u; c++) has += bytes;
	return std::min(has, most);
}
// *has: that, where it is not whole yet
static PlaceFile placeLook(const char *path, uint32_t whole, bool place, uint32_t *has) {
	struct stat st;
	*has = 0;
	if (stat(path, &st)) return PlaceFile::None;
	if (S_ISREG(st.st_mode) && st.st_size == 0) return PlaceFile::None;   // the power went while it was made
	if (!S_ISREG(st.st_mode)) return PlaceFile::Odd;
	if (!place && st.st_size >= (off_t)whole) return PlaceFile::Good;
	*has = placeChain(path, whole);
	if (st.st_size < (off_t)whole) return *has ? PlaceFile::Part : PlaceFile::Pieces;
	if (st.st_size == (off_t)whole && *has == whole) return PlaceFile::Good;
	HopEntry e;
	if (st.st_size > (off_t)whole || !volumeRead() || !atPath(path, &e) || e.cluster < 2u || !look(sectorOf(e.cluster), rulePart, 512u)) return PlaceFile::Odd;
	for (unsigned i = 0; i < 128u; i++) if (rulePart[i]) return PlaceFile::Odd;
	return PlaceFile::Pieces;
}

// All of the card's table that FatFs and the library's store below it still hold goes to the card. Without it that store puts its pages there in the order it needs
// them for something else: a link to a cluster that the card still calls free, and the next new file gets that cluster.
// First what the store holds, then what FatFs had in hand last: where the chain comes to a new sector of the table that is the old one, with the link; the new
// one, where the cluster is marked as the end, is on the card before it.
static bool placesOut() { ruleFlush(); const bool ok = access(HOP_CODE_FILE, F_OK) == 0; ruleFlush(); return ok; }

// What the card says itself of its free room (its second sector): how many clusters are free and after which one FatFs looks for the next. All ones: nothing
static uint32_t cardClusters, cardFree, cardNext;
static bool cardSays() {
	const uint8_t *b = (const uint8_t *)ruleFat;
	cardFree = cardNext = ~0u;
	if (!volumeRead()) return false;
	const uint32_t from = fatStart - rule16(b + 14), info = from + rule16(b + 48);
	cardClusters = (rule32(b + 32) - (clusterStart - from)) / clusterSectors + 2u;
	if (!look(info, ruleFat, 512u)) return false;
	if (ruleFat[0] == 0x41615252u && ruleFat[121] == 0x61417272u) cardFree = ruleFat[122], cardNext = ruleFat[123];
	return true;
}
// Where is room for so many bytes in one stretch? FatFs looks for its next free cluster at one go, over all that is taken: behind 30 GB of games that is seconds,
// and it takes every small gap on the way. So the stretch is looked for here, a piece of the card's table in each call, and FatFs is told where it begins. *room: the
// bytes it has, with something to spare or less than asked for. False: go on asking
// First where FatFs stands, as long as nothing there is taken. Then from the end of the card: a computer fills it from the front, so the long stretch lies there, and is
// found in two or three calls where the way over everything before it is over a thousand: a game started in the first seconds came before that (27 Dec 2026).
static bool placeRoom(uint32_t need, uint32_t *room) {
	static uint32_t at, sectors, seen, run, best, bestFrom;      // the first two in sectors of the table, the others clusters
	static bool ahead;
	*room = 0;
	const bool begins = !sectors;
	if (begins && !cardSays()) return true;                         // (from here on the size of a cluster is known)
	const uint32_t bytes = clusterSectors * 512u, leave = PLACES_LEAVE / bytes;
	if (begins) {
		if (!cardFree || (need && cardFree < cardClusters && cardFree < leave)) return true;
		sectors = (cardClusters + 127u) / 128u;
		seen = run = best = 0;
		at = (cardNext < cardClusters ? cardNext : 0u) / 128u;
		ahead = true;
		return false;
	}
	const uint32_t want = (need + bytes - 1u) / bytes + 2u * HOP_SPOTS + leave;      // (each file ends in a cluster of its own)
	uint32_t n = ahead ? sectors - at : at;
	if (n > RULE_READ) n = RULE_READ;
	if (!ahead) at -= n;
	if (!look(fatStart + at, rulePart, n << 9)) { sectors = 0; return true; }
	for (uint32_t k = 0; k < n * 128u && best < want; k++) {
		const uint32_t i = ahead ? k : n * 128u - 1u - k, c = at * 128u + i;
		if (c < 2u || c >= cardClusters || rulePart[i] & 0x0FFFFFFFu || (ahead && cardNext < cardClusters && c <= cardNext)) { run = 0; continue; }
		seen++;
		if (++run > best) best = run, bestFrom = ahead ? c + 1u - run : c;
	}
	if (ahead) at += n;
	if (best < want && ahead && run && at < sectors) return false;
	if (best < want && ahead) { ahead = false; at = sectors; seen = run = best = 0; return false; }
	if (best < want && at) return false;
	const uint32_t most = best >= want ? best : std::min(best, seen > leave ? seen - leave : 0u);
	sectors = 0;                            // (the next question begins anew)
	if (!best) return true;
	ruleFlush();
	if (!cardSays()) return true;
	uint32_t *const next = ruleNext(cardNext, cardFree, cardClusters);
	if (!next) return true;
	if (*next != bestFrom - 1u) *next = bestFrom - 1u, ruleNextNew(next);
	*room = most * bytes;
	return true;
}
// THE SAME ONCE A START OF THE MENU, for all that is written from then on, in the menu and in Home over a paused game. A computer that has written to the card leaves FatFs
// at the first small gap of all, and when that is full the next file waits for the way over everything behind it: Home stood still for a second or two (27 Dec 2026).
static bool roomKnown;
static bool roomStep() {
	uint32_t room;
	return roomKnown || (roomKnown = placeRoom(0, &room));
}
// A card without room for all of them: that is noted on it with the room it has, and nobody tries again until that is another by 64 MB. note: they did not all come out just now
static bool placesFailed(bool note) {
	static const char path[] = HOP_FOLDER "places.no";
	uint32_t is = cardSays() ? cardFree / (2048u / clusterSectors) : 0u, was = 0;     // MB
	const int fd = open(path, note ? O_RDWR | O_CREAT : O_RDONLY, 0666);
	if (fd < 0) return false;
	const bool ok = note ? write(fd, &is, 4) == 4 : read(fd, &was, 4) == 4;
	close(fd);
	return !note && ok && (is > was ? is - was : was - is) < 64u;
}

static bool placesSearch;                       // the next step only reads: it looks for free room in the card's table
// One step, a few sectors: for a moment when nobody presses anything. True: there is nothing more to do. Places that hold a game are never touched.
static bool placesMakeStep() {
	static const uint32_t nothing[128] __attribute__((aligned(32))) = {};
	enum { Look, Open, Grow, Empty, Seen, Close };
	static unsigned at, tries, lacks, step;     // at: 0 to 13 look, 14 is there room, 15 to 28 make; lacks: a bit each. In both a page, then its place
	static uint32_t need, room, has, from;      // from: the file's first cluster
	static int fd;
	static bool over;
	static char place[] = HOP_SPOT_PATH, page[] = HOP_PAGE_PATH;
	if (over) return true;
	const auto name = [](unsigned k) { place[sizeof place - 1 - HOP_DIGIT] = page[sizeof page - 1 - HOP_DIGIT] = '1' + k; };
	const unsigned files = 2 * HOP_SPOTS, n = at < files ? at : at - files - 1;
	const bool its = n & 1;                     // a place, else a page
	const char *const path = its ? place : page;
	const uint32_t whole = its ? PLACE_BYTES : PAGE_BYTES;
	const auto put = [](uint32_t where) { return lseek(fd, where, SEEK_SET) == (off_t)where && write(fd, nothing, 512) == 512; };
	name(n / 2);
	if (at < files) {
		if (at == 0 && (access(HOP_CODE_FILE, F_OK) || !volumeRead() || placesFailed(false))) return over = true;       // this loader has no such thing, or the card is of another kind
		const PlaceFile is = placeLook(path, whole, its, &has);
		if (is == PlaceFile::Odd) return over = true;            // somebody else has been at them: all stays as it is
		if (is != PlaceFile::Good) { lacks |= 1u << n; need += is == PlaceFile::Pieces ? whole : whole - has; }
		return over = ++at == files && !lacks;
	}
	if (at == files) {
		placesSearch = !placeRoom(need, &room);
		if (placesSearch) return false;
		at++;
		if (room >= need || room >= 3 * (PAGE_BYTES + PLACE_BYTES)) return false;      // (fewer than three places are of no use)
		if (room) placesFailed(true);
		return over = true;
	}
	if (!(lacks >> n & 1)) return over = ++at > 2 * files;
	bool ok = true;
	switch (step) {
		case Look: {
			const PlaceFile is = placeLook(path, whole, its, &has);
			if (is == PlaceFile::Odd) return over = true;
			if (is == PlaceFile::Good) { lacks &= ~(1u << n); tries = 0; return false; }
			if (is == PlaceFile::Pieces) { unlink(path); return false; }
			if (room < whole - has) { placesFailed(true); return over = true; }
			room -= whole - has;
			step = Open;
			if (is == PlaceFile::Part) return false;
			fd = open(path, O_RDWR | O_CREAT, 0666);         // new: one sector, emptied
			ok = fd >= 0 && put(0) && placesOut();           // (its cluster is marked as taken before the file says that it has one)
			if (fd >= 0 && close(fd)) ok = false;
			break;
		}
		case Open:
			fd = open(path, O_RDWR);
			{ HopEntry e; ok = fd >= 0 && put(0) && volumeRead() && atPath(path, &e) && e.cluster >= 2u; from = ok ? e.cluster : 0; }     // (emptied again: its length may have come to the card before that)
			has = 512;
			step = Grow;
			break;
		case Grow:
			{       // to the first cluster of the next sector of the table, and no further: in one step no link is followed by more in the new one
				const uint32_t bytes = clusterSectors * 512u, last = from + (has + bytes - 1u) / bytes - 1u, to = (last / 128u + 1u) * 128u - from + 1u;
				has = to < whole / bytes ? to * bytes : whole;
			}
			ok = lseek(fd, has, SEEK_SET) == (off_t)has && placesOut();
			if (has == whole) step = its ? Seen : Empty;
			break;
		case Empty:
			ok = put(HOP_SIGN_AT & ~511u);
			step = Close;
			break;
		case Seen:
			if (!placesOut()) ok = false;
			else if (placeChain(path, whole) == whole) step = Close;
			else {                                  // the next one begins behind it: FatFs goes on where it was
				if (lseek(fd, 0, SEEK_SET) || ftruncate(fd, 0)) ok = false;
				if (close(fd)) ok = false;
				step = Look;
				if (++tries >= PLACES_TRIES) { unlink(path); placesFailed(true); return over = true; }
			}
			break;
		case Close:
			ok = put(whole - 512u);
			if (close(fd)) ok = false;
			step = Look;                            // and looked at once more
			break;
	}
	return over = !ok;
}
