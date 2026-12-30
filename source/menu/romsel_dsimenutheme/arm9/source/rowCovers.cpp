#include "rowCovers.h"
#ifndef HOME_GUEST
#include "rowCoverMake.h"
#include "common/firmFile.h"
#else
#include "homeGuestRuntime.h"
#endif
#include <algorithm>
#include <errno.h>
#include <memory>
#include <new>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cardRun.h"
#include "common/systemdetails.h"
#include "navGameIdentity.h"
#include "navTrace.h"        // navTicks
#include "navCatalogue.h"   // navLogNote
#include "myDSiMode.h"

namespace RowCovers {
namespace {
static_assert(KeySize + 3 == NavGameIdentity::KeySize);        // "en/" (Name)
constexpr char Path[] = "sd:/_nds/TWiLightMenu/rowcovers.bin";
constexpr unsigned MostPlaces = 4096;
struct Head { char magic[4]; u16 version, sectors, places, first, across, down, spine; };
struct Place { char key[KeySize]; u16 form; u32 source; };
static_assert(sizeof(Place) == 16);

enum class State : u8 { Unseen, Table, Sectors, On, None /* no such file yet */, Off } state = State::Unseen;
FILE *file = nullptr; Head head; std::unique_ptr<CardRunSpan[]> pieces;   // where the file lies: on a much used card in some hundred pieces
std::unique_ptr<u32[]> names; unsigned read = 0;               // of each place's key; 0: a free one
struct Slot { Cover *cover = nullptr; bool whole = false; } slots[Slots];
#ifdef HOME_GUEST
// One block for all of them, taken and given back whole: Home has little room, and small things that came to lie between eight pieces kept it in pieces.
std::unique_ptr<Cover[]> block;
bool gets(Slot &s, u32 room) {
	if (!block && room >= sizeof(Cover) * Slots) block.reset(new (std::nothrow) Cover[Slots]);
	return (s.cover = block ? &block[&s - slots] : nullptr);
}
void giveBack() { for (auto &s : slots) s = {}; block.reset(); }
#else
bool gets(Slot &s, u32 room) { return room >= sizeof(Cover) && (s.cover = new (std::nothrow) Cover); }
void giveBack() { for (auto &s : slots) { delete s.cover; s = {}; } }
#endif
bool grown = false;                                             // a cover is wanted that lies past the pieces looked up: they are, again, when the row rests
bool longer = true;                                             // a cover was made since they were: without that, one past them is one the file has lost
#ifndef HOME_GUEST
bool noRoom = false;                                            // the card takes nothing more, or the file has no free place: nothing is made in this session any more
#endif
Slot *coming = nullptr; char asked[KeySize];
#ifndef HOME_GUEST
cardRunHandle request = -1;
#endif
// The last few names something is known of.
struct Few {
	char name[48][KeySize];   // more than a page has tiles: with fewer the row never came to rest over a page of games without artwork
	unsigned next = 0;
	bool has(const char *key) const { for (auto &n : name) if (!strcmp(n, key)) return true; return false; }
	void add(const char *key) { if (!has(key)) strcpy(name[next++ % std::size(name)], key); }
	void cut(const char *key) { for (auto &n : name) if (!strcmp(n, key)) n[0] = 0; }
};
struct Kept {                                                   // from the first look for the file on
	char failed[KeySize]; int fails;                           // the name the card last failed at, and how often in a row
	CardRun places;
	Few absentees /* not in the file */, stale /* there, but not its artwork's any more, or spoiled */;
#ifndef HOME_GUEST
	Few hopeless;                                              // nothing to make one of, or no place for it
#endif
};
std::unique_ptr<Kept> kept;

u32 nameOf(const char *key) { u32 h = 2166136261u; for (; *key; ++key) h = (h ^ u8(*key)) * 16777619u; return h ? h : 1; }
bool off(const char *why) { if (file) fclose(file); file = nullptr; names.reset(); state = State::Off; navLogNote(why); return true; }
bool sound(const Cover &c) {
	u32 sum = 0;
	for (const u16 v : c.colour) sum += v;
	const u32 *dots = reinterpret_cast<const u32 *>(c.front);
	for (int i = 0; i < (Front + Spine) / 4; ++i) sum += dots[i];
	return sum == c.own;
}
int placeOf(const char *key) {
	const u32 name = nameOf(key);
	for (unsigned i = 0; i < head.places; ++i) if (names[i] == name) return int(i);
	return -1;
}
#ifndef HOME_GUEST
bool asks(Cover *to, u32 from) { return (request = cardRunSubmit(&kept->places, to, from * 512, sizeof(Cover))) >= 0; }
// 0: on its way, 1: it is here, -1: called off, -2: the card failed at it
int came() {
	const int is = cardRunPoll(request);
	if (is == CARDRUN_PENDING) return 0;
	const bool here = is == CARDRUN_DONE && cardRunDelivered(request) == sizeof(Cover);
	cardRunCancel(request); request = -1;                      // the reader has few places for requests: this one's is given back, whatever became of it
	return here ? 1 : is == CARDRUN_ERR_CANCELLED ? -1 : -2;
}
void calledOff() { cardRunCancel(request); request = -1; }
#else
// HOME'S READER WAITS for what it reads (cardRun.cpp), and so did the row. A cover goes by a read nobody waits for (hgSdPost): one, or two where the
// file has a seam in it. Never while another's is on its way, for that one would be waited for.
u32 readFrom = 0, readDone = 0, readNow = 0, readNumber = 0;
bool postsNext() {
	CardRun &run = kept->places; u32 at = readFrom + readDone, lba = 0;
	readNow = 0;
	for (int i = 0; i < run.runCount; ++i) {
		const CardRunSpan &s = run.spans()[i];
		if (at < s.sectors) { lba = s.lba + at; readNow = std::min<u32>(s.sectors - at, Sectors - readDone); break; }
		at -= s.sectors;
	}
	readNumber = readNow ? hgSdPost(lba, readNow, reinterpret_cast<u8 *>(coming->cover) + readDone * 512) : 0;
	return readNumber;
}
bool asks(Cover *, u32 from) { readFrom = from; readDone = 0; return postsNext(); }
int came() {
	if (readNumber) {
		const int is = hgSdPosted(readNumber, false);
		if (!is) return 0;
		readNumber = 0;
		if (is < 0) return -2;
		if ((readDone += readNow) == u32(Sectors)) return 1;
	}
	if (hgSdPostOpen()) return 0;                              // the second piece, when nobody else's is on its way
	return postsNext() ? 0 : -1;
}
void calledOff() { if (readNumber) hgSdPosted(readNumber, true); readNumber = 0; }   // the card may be writing there: until it has done with it
#endif
u32 sourceOf(const u16 *front, const u16 *spine) {             // as make.py has it
	u32 f = 0, s = 0;
	for (int i = 0; i < Front; ++i) f += front[i] & 0x7FFF;
	if (spine) for (int i = 0; i < Spine; ++i) s += spine[i] & 0x7FFF;
	return f + s * 3;
}
void take() {
	if (!coming) return;
	const int is = came();
	if (!is) return;
	const bool came = is > 0;
	Slot &s = *coming; coming = nullptr;
	s.whole = came && !strncmp(s.cover->key, asked, KeySize) && (s.cover->form & 1) && sound(*s.cover);
	if (s.whole) return;
	s.cover->key[0] = 0;
	if (came) kept->stale.add(asked);                 // (cancelled: somebody needed the reader; it is asked for again)
	if (is != -2) return;
	// A bad place on the card: it would be asked for in every pass of the resting row. Not stale: the menu would write there again.
	if (strcmp(kept->failed, asked)) { strcpy(kept->failed, asked); kept->fails = 0; }
	if (++kept->fails >= 3) { kept->absentees.add(asked); kept->failed[0] = 0; navLogNote("row covers: the card fails at one, it is left alone"); }
}
}

bool on() { return state == State::On; }
void polls() { take(); }
bool absent() { return state == State::Off || state == State::None; }

bool opens() {
#ifndef HOME_GUEST
	if (longer && state == State::On && !making()) grown = true;    // a cover was made: looked up now, not when the row first runs into it
#endif
	if (state == State::On && grown && !coming) { grown = false; state = State::Sectors; }
	switch (state) {
	case State::Unseen: {
		static_assert(sizeof(Head) == 18);
#ifndef HOME_GUEST                                             // (Home has the menu's own way to the card switched off and reads through the game's loader)
		if (!isDSiMode() || !sys().isRunFromSD() || !cardRunAvailable()) return off("row covers: not on this card");
#endif
		if (!kept) kept.reset(new (std::nothrow) Kept());
		if (!kept) return off("row covers: no memory");
		file = fopen(Path, "rb");
		if (!file && errno != ENOENT) return off("row covers: the file does not open");   // (it is there: not to be begun anew)
		if (!file) { state = State::None; navLogNote("row covers: no file yet"); return true; }
		if (fread(&head, sizeof head, 1, file) != 1 || memchr(head.magic, 0, sizeof head.magic)) { fclose(file); file = nullptr; state = State::None; navLogNote("row covers: a file that was never finished"); return true; }   // (makes() names it last)
		if (memcmp(head.magic, "TWRC", 4) || head.version != 1 || head.sectors != Sectors || !head.places || head.places > MostPlaces
		    || head.first != 1 + (head.places + 31) / 32 || head.across != 128 || head.down != 128 || head.spine != 16 || fseek(file, 512, SEEK_SET)) return off("row covers: not a file of this form");
		names.reset(new (std::nothrow) u32[head.places]());
		if (!names) return off("row covers: no memory for the table");
		read = 0; state = State::Table; return true;
	}
	case State::Table: {
		Place some[128];                                       // 2 KB a step
		const unsigned n = std::min<unsigned>(std::size(some), head.places - read);
		if (fread(some, sizeof(Place), n, file) != n) return off("row covers: the table ends too soon");
		for (unsigned i = 0; i < n; ++i) names[read + i] = some[i].key[0] && !some[i].key[KeySize - 1] && (some[i].form & 1) ? nameOf(some[i].key) : 0;
		if ((read += n) == head.places) state = State::Sectors;
		return true;
	}
	case State::Sectors: {
		if (!file) file = fopen(Path, "rb");
		if (!file || fseek(file, 0, SEEK_END)) return off("row covers: its sectors are not to be had");
		const u32 most = cardRunMostRuns(u32(ftell(file)));
		std::unique_ptr<CardRunSpan[]> all(new (std::nothrow) CardRunSpan[most]);
		CardRun &places = kept->places;
		places.lent = all.get(); places.lentRoom = all ? int(most) : 0;
		if (!cardRunOpenAsSectors(&places, Path, file)) {
			char note[96]; snprintf(note, sizeof note, "row covers: its sectors are not to be had (%s)", cardRunLastError());
			places.lent = nullptr; return off(note);
		}
		if (all) {                                             // only as long as it is
			std::unique_ptr<CardRunSpan[]> own(new (std::nothrow) CardRunSpan[places.runCount]);
			if (own) { std::copy_n(all.get(), places.runCount, own.get()); all = std::move(own); }
			pieces = std::move(all); places.lent = pieces.get(); places.lentRoom = places.runCount;
		}
		fclose(file); file = nullptr; state = State::On; longer = false;
		char note[64]; snprintf(note, sizeof note, "row covers: %u places in %d runs", head.places, places.runCount); navLogNote(note);
		return true;
	}
	default: return false;
	}
}

const Cover *have(const Name &key) {
	if (!*key) return nullptr;
	take();
	for (auto &s : slots) if (s.whole && !strcmp(s.cover->key, key)) return s.cover;
	return nullptr;
}

bool mayCome(const Name &key) { return !have(key) && !(kept && (kept->absentees.has(key) || kept->stale.has(key))) && !(coming && !strcmp(asked, key)); }

u32 roomStill() {
#ifdef HOME_GUEST
	return block || absent() ? 0 : sizeof(Cover) * Slots;
#else
	return 0;
#endif
}

void step(const Name *keys, int count, bool may, u32 room) {
	if (state != State::On) return;
	take();
	if (coming || !may || cardRunBusy()) return;
#ifdef HOME_GUEST
	if (hgSdPostOpen()) return;
#endif
	CardRun &places = kept->places; Few &absentees = kept->absentees, &stale = kept->stale;
	count = std::min(count, Slots);
	for (int i = 0; i < count; ++i) {
		const Name &key = keys[i];
		if (!key[0] || have(key) || absentees.has(key) || stale.has(key)) continue;
		const int at = placeOf(key);
		if (at < 0) { absentees.add(key); continue; }
		if (!places.armed || (head.first + u32(at) * Sectors) * 512 + sizeof(Cover) > places.size) { if (longer) grown = true; else stale.add(key); continue; }   // made since the file was opened, or cut off with its end
		Slot *to = nullptr;
		for (auto &s : slots) {
			if (!s.cover) { if (!to) to = &s; continue; }
			bool wanted = false;
			for (int k = 0; s.whole && k < count; ++k) wanted |= !strcmp(s.cover->key, keys[k]);
			if (!wanted) { to = &s; break; }
		}
		if (!to) return;
		if (!to->cover && !gets(*to, room)) return;
		to->whole = false; to->cover->key[0] = 0;
		strcpy(asked, key);
		coming = to;
		if (!asks(to->cover, head.first + u32(at) * Sectors)) coming = nullptr;
		return;
	}
}

void changed(const Name &key, const u16 *front, const u16 *spine) {
	const Cover *const c = have(key);
	if (c && c->source != sourceOf(front, spine)) kept->stale.add(key);
}

bool inFile(const Name &key) { return *key && placeOf(key) >= 0; }
// The row rests over it and draws it dithered, so no sum tells whether it is still that picture: how far apart the two are does.
bool flatSeen(const Name &key, const u16 *front) {
	const Cover *const c = have(key);
	if (!c || !(c->form & Flat)) return false;
	u32 apart = 0, dots = 0;
	for (int i = 0; i < Front; i += 13, ++dots) for (int s = 0; s < 15; s += 5) apart += abs(int(front[i] >> s & 31) - int(c->colour[c->front[i]] >> s & 31));
	if (apart < dots * 3 * 3) return false;
	kept->stale.add(key); return true;
}

#ifndef HOME_GUEST
namespace {
constexpr unsigned NewPlaces = 1024; constexpr size_t Piece = 4096;
struct Job {
	enum class At : u8 { Read, Cut, Room, Lay, Name } at = At::Read;
	char key[KeySize], path[96]; u32 done = 0; int place = -1; bool spined = false;
	Cover cover; u16 dots[Front + Spine], order[Front + Spine]; Make<Colours> cut;
};
std::unique_ptr<Job> job;
// Never again in this session: its artwork is not one, or the card does not take it.
void gives(const char *why) { char note[80]; snprintf(note, sizeof note, "row covers: %s %s", job->key, why); navLogNote(note); kept->hopeless.add(job->key); job.reset(); }
bool put(long at, const void *from, size_t bytes, const char *how) {
	FILE *f = fopen(Path, how);
	const bool more = f && !fseek(f, 0, SEEK_END) && at + long(bytes) > ftell(f);
	const bool wrote = f && !fseek(f, at, SEEK_SET) && fwrite(from, 1, bytes, f) == bytes;
	if (wrote && more) firmFile(f, Path);                      // it got longer: what is in it goes on the card before its size does
	const bool closed = f && fclose(f) == 0;
	return wrote && closed;
}
}
bool making() { return bool(job); }
bool makesOnCard() { return job && job->at != Job::At::Cut; }
bool lacks(const Name &key) { return *key && !noRoom && kept && !kept->hopeless.has(key) && (kept->stale.has(key) || state == State::None || (state == State::On && placeOf(key) < 0)); }
bool wantsFlat(const Name &key) { return *key && !noRoom && kept && (state == State::On || state == State::None) && kept->hopeless.has(key) && (kept->stale.has(key) || state == State::None || placeOf(key) < 0); }
bool makesFlat(const Name &key, const u16 *front, u32 room) {
	if (job || !wantsFlat(key) || room < sizeof(Job) || sys().cardsAreReadOnly()) return false;
	job.reset(new (std::nothrow) Job);
	if (!job) return false;
	Job &j = *job;
	strcpy(j.key, key); memcpy(j.dots, front, Front * sizeof(u16));
	j.cover.source = sourceOf(j.dots, nullptr); j.cover.form = 1 | Flat;
	memset(j.cover.key, 0, KeySize); strcpy(j.cover.key, j.key); memset(j.cover.spine, 0, Spine);
	j.cut.begin(j.dots, Front, nullptr, Spine, j.order); j.at = Job::At::Cut; return true;
}
bool makes(const Name &key, const char *path, u32 room) {
	if (state != State::On && state != State::None) return false;
	if (!job) {
		if (!lacks(key) || room < sizeof(Job) || sys().cardsAreReadOnly()) return false;
		job.reset(new (std::nothrow) Job);
		if (!job) return false;
		strcpy(job->key, key); snprintf(job->path, sizeof job->path, "%s", path);
		return true;
	}
	Job &j = *job;
	switch (j.at) {
	case Job::At::Read: {                                      // front, then spine: a piece a step
		FILE *f = fopen(j.path, "rb");
		if (!f) { kept->hopeless.add(j.key); job.reset(); return true; }   // a game without artwork
		u8 is[32]; bool good = true;
		if (!j.done) { good = fread(is, 1, 32, f) == 32 && !memcmp(is, "TWCB\1", 5) && is[5] <= 7 && (is[5] & 1) && is[12] == 128 && is[13] == 128 && is[14] == 16; j.spined = is[5] & 4; }
		const int total = Front + (j.spined ? Spine : 0), n = std::min<int>(Piece, (int(j.done) < Front ? Front : total) - j.done);
		good = good && !fseek(f, 32 + 2 * long(int(j.done) < Front ? j.done : j.done + Front), SEEK_SET) && fread(j.dots + j.done, 2, n, f) == size_t(n);
		fclose(f);
		if (!good) { gives("has no artwork of this form"); return true; }
		if (int(j.done += n) < total) return true;
		j.cover.source = sourceOf(j.dots, j.spined ? j.dots + Front : nullptr); j.cover.form = j.spined ? 5 : 1;
		memset(j.cover.key, 0, KeySize); strcpy(j.cover.key, j.key); memset(j.cover.spine, 0, Spine);
		j.cut.begin(j.dots, Front, j.spined ? j.dots + Front : nullptr, Spine, j.order); j.at = Job::At::Cut; return true;
	}
	case Job::At::Cut: {
		const u32 since = navTicks();
		while (j.cut.step(j.cover.colour, j.cover.front)) if (navTicksToUs(navTicks() - since) > 1500) return true;
		u32 sum = 0; const u32 *const dots = reinterpret_cast<const u32 *>(j.cover.front);
		for (const u16 v : j.cover.colour) sum += v;
		for (int i = 0; i < (Front + Spine) / 4; ++i) sum += dots[i];
		j.cover.own = sum; j.done = 0; j.at = state == State::None ? Job::At::Room : Job::At::Lay; return true;
	}
	case Job::At::Room: {                                      // a new file: its empty table first, and what makes it one last
		constexpr u32 Table = (1 + NewPlaces / 32) * 512;
		memset(j.order, 0, Piece);
		if (j.done < Table) {
			const u32 n = std::min<u32>(Piece, Table - j.done);
			if (!put(j.done, j.order, n, j.done ? "r+b" : "wb")) { state = State::Off; noRoom = true; gives("cannot be written"); return true; }
			j.done += n; return true;
		}
		head = Head{{'T', 'W', 'R', 'C'}, 1, Sectors, NewPlaces, 1 + NewPlaces / 32, 128, 128, 16};
		names.reset(new (std::nothrow) u32[NewPlaces]());
		if (!names || !put(4, &head.version, sizeof head - 4, "r+b") || !put(0, head.magic, 4, "r+b")) { state = State::Off; noRoom = true; names.reset(); gives("cannot be written"); return true; }
		state = State::On; kept->places.armed = false; j.done = 0; j.at = Job::At::Lay; return true;
	}
	case Job::At::Lay: {
		if (j.place < 0) {
			j.place = placeOf(j.key);
			for (unsigned i = 0; j.place < 0 && i < head.places; ++i) if (!names[i]) j.place = int(i);
			if (j.place < 0) { noRoom = true; gives("finds no free place"); return true; }
		}
		const u32 n = std::min<u32>(Piece, sizeof(Cover) - j.done);
		if (!put((head.first + long(j.place) * Sectors) * 512 + j.done, reinterpret_cast<const u8 *>(&j.cover) + j.done, n, "r+b")) { noRoom = true; gives("cannot be written"); return true; }
		if ((j.done += n) == sizeof(Cover)) j.at = Job::At::Name;
		return true;
	}
	case Job::At::Name: {
		Place is{}; strcpy(is.key, j.key); is.form = j.cover.form; is.source = j.cover.source;
		if (!put(512 + long(j.place) * sizeof(Place), &is, sizeof is, "r+b")) { noRoom = true; gives("cannot be written"); return true; }
		names[j.place] = nameOf(j.key); longer = true;
		kept->stale.cut(j.key); kept->absentees.cut(j.key);
		for (auto &s : slots) if (s.whole && !strcmp(s.cover->key, j.key)) memcpy(s.cover, &j.cover, sizeof(Cover));
		char note[64]; snprintf(note, sizeof note, "row covers: %s made, place %d", j.key, j.place); navLogNote(note);
		job.reset(); if (coming) { calledOff(); coming = nullptr; }
		return true;
	}
	}
	return false;
}
#endif

// Around 1.3 ms: two dots a turn.
__attribute__((target("arm"), optimize("O2"))) void paint(const Cover &c, u16 *front, u16 *spine) {
	const u16 *const colour = c.colour;
	const auto lay = [colour](const u8 *from, u16 *to, int dots) {
		u32 *out = reinterpret_cast<u32 *>(to);
		for (const u8 *const end = from + dots; from < end; from += 4) {
			const u32 four = *reinterpret_cast<const u32 *>(from);
			*out++ = colour[four & 255] | u32(colour[four >> 8 & 255]) << 16;
			*out++ = colour[four >> 16 & 255] | u32(colour[four >> 24]) << 16;
		}
	};
	lay(c.front, front, Front);
	if (c.form & 4) lay(c.spine, spine, Spine);
}

void drop() {
	if (coming) { calledOff(); coming = nullptr; }
	giveBack();
#ifndef HOME_GUEST
	job.reset();
#endif
}
}
