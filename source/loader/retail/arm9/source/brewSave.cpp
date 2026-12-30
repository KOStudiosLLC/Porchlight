/*
 * The battery save of a Mega Drive or Super Nintendo game, whose emulator gets the game as a disk in memory (home_brewsave.h): the file on the
 * card, made ready before the program starts, and what a write that was cut off left to do.
 */
#ifdef HOME_KEEPER
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <ctime>
#include <sys/stat.h>
#include <unistd.h>
#include <nds.h>
#include "configuration.h"
#include "firm.h"
#include "home_brewsave.h"

static const char* const own = "sd:" BSV_FILE;
enum { OWN_BYTES = BSV_SECTORS * 512 + BSV_SEENS * sizeof(BsvSeen) };

static bool sectors(bool write, u32 at, void* data, u32 bytes) {
	FILE* const f = std::fopen(own, write ? "r+b" : "rb");
	if (!f) return false;
	bool done = std::fseek(f, at * 512, SEEK_SET) == 0 && (write ? std::fwrite(data, 1, bytes, f) : std::fread(data, 1, bytes, f)) == bytes;
	if (std::fclose(f) != 0) done = false;
	return done;
}
/* A file from its first byte on: a new one, or (is) the one that is there, in its place. That gets longer if need be and never shorter: made anew, the library
 * would give its place away at once and go on naming it until the new one is closed. Its size is on the card last (firm.h). */
static bool writeAll(const std::string& path, bool is, const void* data, u32 bytes) {
	FILE* const f = std::fopen(path.c_str(), is ? "r+b" : "wb");
	if (!f) return false;
	bool done = std::fwrite(data, 1, bytes, f) == bytes;
	if (firmClose(f, path.c_str()) != 0) done = false;
	return done;
}

/* 1: there; 0: not there; -1: nobody knows (the library says "not there" for a card that can not be read as well: so it is asked twice) */
static int look(const std::string& path, struct stat* info) {
	bool absent = true;  // One I/O error then ENOENT is not two missing-file replies.
	for (int n = 0; n < 2; n++) {
		errno = 0;
		if (stat(path.c_str(), info) == 0) return 1;
		if (errno != ENOENT) absent = false;
	}
	return absent ? 0 : -1;
}
/* A whole new save beside the old one, with a note that says so: the console went off before the old one was whole again. If it goes off here once
 * more the file may have today's time without all of its contents: so the note says first since when. What the loader itself changes goes the same
 * way (make). False: it is still to do. */
static bool finish(void) {
	static BsvNote note, none;
	static_assert(sizeof(BsvNote) == 512, "one sector");
	if (!sectors(false, BSV_NOTE, &note, sizeof note)) return false;
	if (note.magic != BSV_MAGIC) return true;
	const u32 check = note.check, bytes = note.bytes;
	note.check = 0;
	if (check == bsvSum((u32*)&note, sizeof note, BSV_SEED, 0) && bytes && bytes <= BSV_MAX && !(bytes & 3) && !note.path[sizeof note.path - 1]) {
		struct stat info;
		const int is = look(note.path, &info);
		if (is < 0) return false;
		const bool same = is && (u32)info.st_size >= bytes;
		const u32 its = is ? (u32)info.st_mtime : 0;
		/* still the file it was about: not written since, or by the loader itself (cut off while it made it, it has no size yet and no time) */
		if ((same || note.make) && (!is || !info.st_size || its == note.time || (note.begun && its + 2 >= note.begun && its <= note.begun + 60))) {
			u32* const data = (u32*)std::malloc(bytes);
			bool done = data && sectors(false, BSV_DATA, data, bytes);
			if (done && bsvSum(data, bytes, BSV_SEED, 0) == note.sum) {
				if (is) note.time = its;        /* (cut off here a third time: it may still have the time of the second) */
				note.begun = std::time(nullptr);
				note.check = bsvSum((u32*)&note, sizeof note, BSV_SEED, 0);
				done = sectors(true, BSV_NOTE, &note, sizeof note) && writeAll(note.path, is, data, bytes);
				if (!done && !is) {     /* (no room for a new one: nothing is lost, and the next game's is not held up) */
					unlink(note.path);
					done = true;
				}
			}
			std::free(data);
			if (!done) return false;
		}
	}
	return sectors(true, BSV_NOTE, &none, sizeof none);
}

/* How much save memory a game says it has, as its emulator reads it; 0: none. */
static u32 saveBytes(const char* path, bool md) {
	static u8 h[0x4000];
	FILE* const f = std::fopen(path, "rb");
	if (!f) return 0;
	u32 bytes = 0;
	const auto read = [&](u32 at, u32 n) { return std::fseek(f, at, SEEK_SET) == 0 && std::fread(h, 1, n, f) == n; };
	if (md) {
		static u8 plain[0x200];
		const auto sega = [&] { return std::memcmp(plain + 0x100, "SEGA", 4) == 0 || std::memcmp(plain + 0x101, "SEGA", 4) == 0; };
		// Both layouts need this much. On a short read the static header
		// still belongs to the preceding disk, never to this one.
		if (!read(0, sizeof plain)) { std::fclose(f); return 0; }
		std::memcpy(plain, h, sizeof plain);
		if (!sega() && read(0x200, 0x4000))     /* .smd: the odd bytes of 16 KB, then the even ones */
			for (u32 i = 0; i < 0x200; i++) plain[i] = h[(i & 1 ? 0 : 0x2000) + i / 2];
		if (sega() && plain[0x1B0] == 'R' && plain[0x1B1] == 'A') {
			const auto word = [&](u32 at) { return (u32)plain[at] << 24 | (u32)plain[at + 1] << 16 | (u32)plain[at + 2] << 8 | plain[at + 3]; };
			const u32 start = word(0x1B4), end = word(0x1B8);
			if (start == end) bytes = start == 0x200001 ? 0x80 : 0;
			else if (end > start) bytes = (end | 1) - (start & ~1) + 1;
			if (bytes >= 0x10000) bytes = 0;
		}
	} else {
		std::fseek(f, 0, SEEK_END);
		const u32 size = std::ftell(f), ahead = size % 1024 == 512 ? 512 : 0;       /* a copier's header */
		int best = 0;
		for (u32 hi = 0; hi < 2; hi++) {
			if (!read(ahead + (hi ? 0xFFC0 : 0x7FC0), 0x40)) continue;
			const u32 sum = h[0x1E] | h[0x1F] << 8, inverse = h[0x1C] | h[0x1D] << 8;
			const int fits = ((sum ^ inverse) == 0xFFFF ? 4 : 0) + ((h[0x15] & 1) == hi ? 2 : 0) + (h[0x3D] & 0x80 ? 1 : 0);
			if (fits <= best) continue;
			best = fits;
			bytes = h[0x18] >= 1 && h[0x18] <= 5 ? 1024u << h[0x18] : 0;     /* (more than 32 KB: the emulator has no room for it) */
		}
		if (best < 3) bytes = 0;
	}
	std::fclose(f);
	return bytes & 3 ? 0 : bytes;
}

/* A file as an emulator reads its save: so many bytes, and nothing behind a shorter one. */
static bool readAs(const std::string& path, u32 has, u8* data, u32 bytes) {
	std::memset(data, 0, bytes);
	FILE* const f = std::fopen(path.c_str(), "rb");
	const u32 n = has < bytes ? has : bytes;
	const bool done = f && std::fread(data, 1, n, f) == n;
	if (f) std::fclose(f);
	return done;
}
static bool empty(const u8* data, u32 bytes) { return std::memcmp(data, data + 4, bytes - 4) == 0; }
static bool canWrite(const std::string& path) {
	FILE* const f = std::fopen(path.c_str(), "r+b");
	if (f) std::fclose(f);
	return f != nullptr;
}
/* The file once more under a name that is free: .old, .old2, ... */
static bool keepOld(const std::string& path, u32 bytes) {
	struct stat info;
	std::string old;
	int is = 1;
	for (u32 n = 1; is == 1 && n < 100; n++) is = look(old = path + ".old" + (n > 1 ? std::to_string(n) : ""), &info);
	if (is) return false;
	static u8 part[0x4000];
	FILE *const from = std::fopen(path.c_str(), "rb"), *const to = from ? std::fopen(old.c_str(), "wb") : nullptr;
	bool done = to != nullptr;
	for (u32 at = 0, n; done && at < bytes; at += n) {
		n = bytes - at < sizeof part ? bytes - at : sizeof part;
		done = std::fread(part, 1, n, from) == n && std::fwrite(part, 1, n, to) == n;
	}
	if (from) std::fclose(from);
	if (to && firmClose(to, old.c_str()) != 0) done = false;
	if (to && !done) unlink(old.c_str());
	return done;
}

/* The player is told, or asked; true: take the one beside the game after all. (homebrew.cpp; none: it is not) */
bool (*brewSaveAsk)(int what) = nullptr;

/* The game's save, made ready. It has the game's whole name (an emulator leaves out the extension: two consoles' games would share it). There is none
 * yet: made, from the one beside the game that has the name an emulator gives it, or empty. One beside the game with contents
 * that this game has not had yet (BsvSeen) was put there by somebody: it takes the place of ours, unless it is empty or too short. Any other one does not,
 * and where that was not to be expected the player is asked, once (brewSaveAsk). One of ours that is too short was put there by
 * somebody too: it is read as an emulator reads it. What a longer one has behind the save is left alone. What gives up its place is kept (keepOld); the one beside the game is never changed.
 * file: its first cluster, bytes, bsvSum; the first cluster of our own file. False: the game would start without it, nothing of it is kept. */
static bool ready(const std::string& game, const std::string& save, const u32 bytes, u32 file[4]) {
	struct stat info;
	int is = look(own, &info);
	if (is < 0) return false;
	const bool lost = !is || info.st_size < OWN_BYTES;
	if (!lost && !finish()) return false;               /* (the place for a new save still holds the only whole one of some game) */
	/* (an older menu leaves the path of the last game there) */
	if (save.compare(0, 4, "sd:/") != 0 || save.size() >= sizeof BsvNote::path || save.substr(save.rfind('/') + 1) != game.substr(game.rfind('/') + 1) + ".srm") return false;

	static BsvSeen seen[BSV_SEENS];
	if (lost) {
		u8* const none = (u8*)std::calloc(1, OWN_BYTES);
		const bool made = none && writeAll(own, is, none, OWN_BYTES);
		std::free(none);
		if (!made || stat(own, &info) != 0) return false;
	}
	const u32 ownCluster = info.st_ino;
	if (!sectors(false, BSV_SEEN, seen, sizeof seen)) return false;

	is = look(save, &info);
	if (is < 0 || (is && (!S_ISREG(info.st_mode) || !canWrite(save)))) return false;
	const bool have = is, fits = have && (u32)info.st_size >= bytes;
	const u32 ourTime = have ? (u32)info.st_mtime : 0, ourBytes = have ? (u32)info.st_size : 0;
	u8* const data = (u8*)std::malloc(bytes * 2);
	if (!data) return false;
	u8* const theirs = data + bytes;
	bool good = true, change = !fits;
	if (have) good = readAs(save, ourBytes, data, bytes);
	else std::memset(data, 0, bytes);

	BsvSeen now = { 0x811C9DC5u, 0 };
	for (const char c : save) now.path = (now.path ^ (u8)c) * 0x01000193u;
	now.path |= 1;
	const BsvSeen* was = nullptr;
	for (u32 i = 0; !was && i < BSV_SEENS; i++) if (seen[i].path == now.path) was = &seen[i];
	const std::string usual = game.substr(0, game.rfind('.')) + ".srm";
	is = look(usual, &info);
	if (is < 0) good = false;
	if (was) now.sum = was->sum;
	if (good && is && S_ISREG(info.st_mode)) {
		good = readAs(usual, info.st_size, theirs, bytes);      /* (one is there and can not be read: nothing is put in its place) */
		now.sum = bsvSum((u32*)theirs, bytes, BSV_SEED, 0) | 1;
		bool had = false;
		for (const BsvSeen& s : seen) if (s.path && s.sum == now.sum) had = true;
		if (good && (!have || (!(was && was->sum == now.sum) && std::memcmp(data, theirs, bytes) != 0))) {
			const bool whole = (u32)info.st_size >= bytes && !empty(theirs, bytes);
			bool take = !have || (whole && was && !had);
			if (!take && brewSaveAsk && (was || !had)) take = brewSaveAsk(whole ? BSV_ASK_BESIDE : BSV_ASK_EMPTY) && whole;
			if (take) { std::memcpy(data, theirs, bytes); change = true; }
		}
	}
	if (good && change && have && !keepOld(save, ourBytes)) {       /* (no room for it: ours goes on as it is) */
		good = fits && readAs(save, bytes, data, bytes);
		change = false;
		now.path = 0;
	}
	static BsvNote form;                            /* what a write needs to say */
	form.bytes = bytes;
	std::strcpy(form.path, save.c_str());
	if (good && change) {
		firmFolder(save.substr(0, save.rfind('/')).c_str());
		form.magic = BSV_MAGIC;
		form.sum = bsvSum((u32*)data, bytes, BSV_SEED, 0);
		form.time = ourTime;
		form.make = 1;
		form.check = 0;
		form.check = bsvSum((u32*)&form, sizeof form, BSV_SEED, 0);
		good = sectors(true, BSV_DATA, data, bytes) && sectors(true, BSV_NOTE, &form, sizeof form) && finish();
		form.magic = form.sum = form.make = form.check = 0;
	}
	good = good && stat(save.c_str(), &info) == 0 && S_ISREG(info.st_mode) && (u32)info.st_size >= bytes && readAs(save, bytes, theirs, bytes) && std::memcmp(data, theirs, bytes) == 0;
	const u32 sum = bsvSum((u32*)data, bytes, BSV_SEED, 0);
	std::free(data);
	if (!good) return false;
	if (now.path && !(was && std::memcmp(was, &now, sizeof now) == 0)) {        /* the latest first, and each once */
		u32 at = 0;
		while (at < BSV_SEENS - 1 && !(seen[at].path == now.path && seen[at].sum == now.sum)) at++;
		std::memmove(seen + 1, seen, at * sizeof seen[0]);
		seen[0] = now;
		if (!sectors(true, BSV_SEEN, seen, sizeof seen)) return false;
	}
	form.time = info.st_mtime;                      /* (the hold's note: but for the sum) */
	if (!sectors(true, BSV_FORM, &form, sizeof form)) return false;
	file[0] = info.st_ino;
	file[1] = bytes;
	file[2] = sum;
	file[3] = ownCluster;
	return true;
}
void brewSaveReady(const configuration* conf, u32 file[4]) {
	const std::string game = conf->homebrewDisk;
	const char* const end = std::strrchr(conf->homebrewDisk, '.');
	const bool md = end && (strcasecmp(end, ".gen") == 0 || strcasecmp(end, ".md") == 0), snes = end && (strcasecmp(end, ".smc") == 0 || strcasecmp(end, ".sfc") == 0);
	const u32 bytes = md || snes ? saveBytes(game.c_str(), md) : 0;
	if (bytes && !ready(game, conf->homebrewSave ? conf->homebrewSave : "", bytes, file) && brewSaveAsk) brewSaveAsk(BSV_ASK_NONE);
}
#endif
