// The one way a save file is made or lengthened. Plain stdio, no libnds: tools/host-tests/save_file_test runs exactly this.
//
// A file that cannot be opened is not an empty one: only a save the card says twice is not there (or says itself is empty) is
// made; any other answer leaves the file alone. A card without room takes part of a write and gives no error (FatFs: FR_OK and
// fewer bytes): the length is asked for afterwards, and what is too short goes back to what it was. A game started on a short
// save would have its writes folded into it, the save over itself.
#pragma once
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <memory>
#include <new>
#include <string>
#include "common/firmFile.h"

namespace SaveFile {

struct Look {
	enum Is { Missing, There, Unreadable } is;
	uint32_t size;
	// To be made. Not the same as "no save": an unreadable one is there, or may be.
	bool empty() const { return is == Missing || (is == There && size == 0); }
};

// The file at its first `size` bytes again.
inline void cut(const char *path, uint32_t size) {
	FILE *f = fopen(path, "r+b");
	if (!f) return;
	ftruncate(fileno(f), size);
	fclose(f);
}

inline Look look(const char *path) {
	int gone = 0;
	for (int i = 0; i < 3; ++i) {
		struct stat st;
		errno = 0;
		if (stat(path, &st) == 0) {
			if (!S_ISREG(st.st_mode)) break;
			return {Look::There, (uint32_t)st.st_size};
		}
		if (errno == ENOENT && ++gone == 2) return {Look::Missing, 0};
	}
	return {Look::Unreadable, 0};
}

// Beside `path`, as ".old" (".old2" to ".old9" when that is taken; never over one): the first free name, or nothing.
inline std::string freeAside(const char *path) {
	for (int i = 1; i <= 9; ++i) {
		const std::string to = std::string(path) + (i == 1 ? std::string(".old") : ".old" + std::to_string(i));
		const Look there = look(to.c_str());
		if (there.is != Look::There) return there.is == Look::Missing ? to : std::string();
	}
	return {};
}

// A folder is not ours (bit 4). A read-only save is: it steps aside whole, mark and all, or the newest progress could never come
// home and the next start would begin from the old one.
inline bool movable(const char *path) {
#ifdef FIRM_FILES
	const int attr = FAT_getAttr(path);
	return attr >= 0 && !(attr & 0x10);
#else
	(void)path;
	return true;
#endif
}

// A save that is to be made anew although there is one: the old one stays beside it. Where it went, or nothing: it is where it was.
inline std::string putAside(const char *path) {
	const std::string to = freeAside(path);
	if (to.empty() || !movable(path) || rename(path, to.c_str()) != 0 || look(path).is != Look::Missing) return {};
	return to;
}

// Gone for good: first the name, firmly, then the room. A cut inside a remove() can leave the name on room that is free again: what is
// written there next would be taken for that save, and the next remove() of that name would take its room away. So no ".gone" is used
// twice. Where it can have no new name (a full folder) it only goes.
inline bool away(const char *path) {
	// FatFs can rename a directory and unlink an empty one. A name alone
	// does not mean we found our file, especially after an I/O error.
	const Look found = look(path);
	if (found.is != Look::There) return found.is == Look::Missing;
	if (!movable(path)) return false;
	for (int i = 1; i <= 9; ++i) {
		const std::string gone = std::string(path) + (i == 1 ? std::string(".gone") : ".gone" + std::to_string(i));
		if (look(gone.c_str()).is != Look::Missing) continue;
		if (rename(path, gone.c_str()) == 0) remove(gone.c_str());
		break;
	}
	if (look(path).is != Look::Missing) remove(path);
	return look(path).is == Look::Missing;
}

enum class Made {
	Whole,
	Full,         // the card has no room; the file is what it was
	Unreadable,   // it could not be read or written; the file is what it was
	Broken,       // and it could not be put back either: shorter or longer than it should be
};

// The file at `path`, seen as `before`, gets `size` bytes: `fill(FILE *, from, size)` writes everything behind its old end.
template <class Fill>
Made make(const char *path, const Look &before, uint32_t size, Fill fill) {
	if (before.is == Look::Unreadable) return Made::Unreadable;
	if (before.is == Look::There && before.size >= size) return Made::Whole;
	errno = 0;
	FILE *f = fopen(path, before.is == Look::Missing ? "wb" : "r+b");
	// A new one that cannot be opened: no room for its entry, or for the saves folder before it. One that is there: not a matter of room.
	bool failed = !f, error = !f && (before.is != Look::Missing || errno == EIO || errno == ENODEV);
	if (f) {
		errno = 0;
		fill(f, before.size, size);
		if (fflush(f) != 0 || ferror(f)) failed = true;
		error = errno == EIO || errno == ENODEV || errno == EACCES || errno == EROFS;   // not any code: setting up a buffer leaves one behind
		if (!failed) firmFile(f, path);
		if (fclose(f) != 0) failed = true;
	}
	const Look after = look(path);
	if (!failed && after.is == Look::There && after.size == size) return Made::Whole;
	// Back to what it was. The old bytes were never written to.
	if (before.is == Look::Missing) {
		if (!away(path)) return Made::Broken;
	} else {
		if (after.is != Look::There || after.size != before.size) cut(path, before.size);
		const Look back = look(path);
		if (back.is != Look::There || back.size != before.size) return Made::Broken;
	}
	return error || after.is == Look::Unreadable ? Made::Unreadable : Made::Full;
}

// The start program's card library gives zeros for what a card did not say, and only the first read of them is an error: once a card
// has failed, no comparison counts. The menu's library says so itself and leaves this empty.
inline bool (*cardFailed)(void) = nullptr;

// Byte for byte the same? No as well when one of them cannot be read to its end.
inline bool same(const char *a, const char *b) {
	const size_t part = 0x2000;
	std::unique_ptr<char[]> bytes(new (std::nothrow) char[2 * part]);
	FILE *x = fopen(a, "rb"), *y = fopen(b, "rb");
	bool is = bytes && x && y;
	for (size_t n = part; is && n == part;) {
		n = fread(bytes.get(), 1, part, x);
		is = fread(bytes.get() + part, 1, part, y) == n && !ferror(x) && !ferror(y) && memcmp(bytes.get(), bytes.get() + part, n) == 0;
	}
	if (x) fclose(x);
	if (y) fclose(y);
	return is && !(cardFailed && cardFailed());
}

// Two names for the same clusters (the card's st_ino), as a cut inside a rename can leave them: taking one away frees the other's.
inline bool crossed(const std::string &a, const std::string &b) {
	struct stat x, y;
	return stat(a.c_str(), &x) == 0 && stat(b.c_str(), &y) == 0 && x.st_ino != 0 && x.st_ino == y.st_ino;
}

// The save `from` at `to` too, on another card. It is written beside (".new") and compared with `from` byte for byte; only then
// it takes the place of the one there, and that one stays as ".before" (the last one only). `from` is not touched: who
// wants it gone takes it away after Whole. After a power cut at any moment the same call again finishes it.
inline Made copy(const char *from, const char *to) {
	const Look source = look(from), there = look(to);
	if (source.is == Look::Unreadable || there.is == Look::Unreadable) return Made::Unreadable;
	if (source.empty() || (there.is == Look::There && there.size == source.size && same(from, to))) return Made::Whole;
	const std::string fresh = std::string(to) + ".new", before = std::string(to) + ".before";
	if (there.is == Look::There && !movable(to)) return Made::Unreadable;
	if (crossed(to, fresh) || crossed(to, before) || crossed(fresh, before)) return Made::Broken;
	if (!away(fresh.c_str())) return Made::Unreadable;
	const size_t part = 0x4000;
	std::unique_ptr<char[]> bytes(new (std::nothrow) char[part]);
	FILE *in = bytes ? fopen(from, "rb") : nullptr;
	errno = 0;
	FILE *out = in ? fopen(fresh.c_str(), "wb") : nullptr;
	bool error = !in || (!out && (errno == EIO || errno == ENODEV));
	if (out) {
		errno = 0;
		for (size_t n; (n = fread(bytes.get(), 1, part, in)) > 0 && fwrite(bytes.get(), 1, n, out) == n;) {}
		if (fflush(out) != 0) error = errno == EIO || errno == ENODEV || errno == EACCES || errno == EROFS;
		if (ferror(in)) error = true;
		firmFile(out, fresh.c_str());
		fclose(out);
	}
	if (in) fclose(in);
	bytes.reset();
	if (!out || !same(from, fresh.c_str())) {
		const Look made = look(fresh.c_str());
		away(fresh.c_str());
		return error || (out && made.size >= source.size) ? Made::Unreadable : Made::Full;
	}
	if (there.is == Look::There) {
		away(before.c_str());
		if (rename(to, before.c_str()) != 0) { away(fresh.c_str()); return Made::Unreadable; }
	}
	if (rename(fresh.c_str(), to) != 0) {
		if (there.is == Look::There) rename(before.c_str(), to);
		return Made::Broken;
	}
	// "Done" is not enough: in a folder that an earlier cut left with an end mark before old names, the new name can stand behind
	// the mark, where nobody finds it. Who hears Whole takes `from` away.
	const Look now = look(to);
	return now.is == Look::There && now.size == source.size ? Made::Whole : Made::Broken;
}

inline bool oneCard(const std::string &a, const std::string &b) { return a.compare(0, 3, b, 0, 3) == 0; }

// A flashcard's own system and Unlaunch want the save beside the game, not in the saves folder: it goes there for the game (`home`
// false) and comes back at the next start. On one card too that is no rename: a cut inside one can take both names, and its new name
// can land where nobody finds it. It is copied, and `from` goes when the other one is there.
inline Made move(const std::string &from, const std::string &to, bool home) {
	if (!oneCard(from, to)) return Made::Whole;                                // a program installed on the console has its own save there: nothing is written to it
	if (look(from.c_str()).empty() || crossed(from, to)) return Made::Whole;   // no save, or one with two names: from a cut in an older rename, or the same name
	const Look there = look(to.c_str());
	if (there.is == Look::There && there.size && !same(from.c_str(), to.c_str())) return Made::Whole;   // two saves of one name: each stays where it is, as when this was a rename()
	const Made made = copy(from.c_str(), to.c_str());
	if (made != Made::Whole) return made;
	if (!same(from.c_str(), to.c_str())) return Made::Unreadable;   // the start program's card library may call a save it could not read "not there": nothing to copy, and done
	return away(from.c_str()) || home ? made : Made::Broken;   // out: with one left here nobody could tell afterwards which was played
}

// A DSiWare's two saves, to the game: both or none.
inline Made moveOut(const std::string &pub, const std::string &pubThere, const std::string &prv, const std::string &prvThere) {
	Made made = move(pub, pubThere, false);
	if (made == Made::Whole) made = move(prv, prvThere, false);
	if (made != Made::Whole) move(pubThere, pub, true);
	return made;
}

// A DSiWare on a flashcard is played from the SD card: its saves go there on loan, under names that are the same for every game
// (tempDSiWare.pub), and the menu's next start brings them home. The settings say whose they are, and they are saved first: so what
// still lies on loan from another game is put aside before that (false: it could not be), and a loan is whole or not there.
// It may be the newest save there is, so it is copied, not renamed: a cut inside a rename can take both names.
inline bool noLoan(const char *loan) {
	if (look(loan).is == Look::Missing) return true;
	if (!movable(loan)) return false;   // each failed retirement would leave another .old copy
	const std::string to = freeAside(loan);
	if (to.empty() || copy(loan, to.c_str()) != Made::Whole) return false;
	return away(loan);
}

// Whether one has to go home: only to a place that was there (another flashcard has none). A cut between the two renames of copy()
// leaves only what is beside that place.
inline bool due(const char *loan, const char *to) {
	return look(loan).is != Look::Missing && (look(to).is != Look::Missing || look((std::string(to) + ".before").c_str()).is == Look::There);
}

// Over the one there, where it stands: needs no room. Only for a `from` that stays until this has said yes: a cut leaves `to` half.
inline bool over(const char *from, const char *to) {
	std::unique_ptr<char[]> bytes(new (std::nothrow) char[0x4000]);
	FILE *in = bytes ? fopen(from, "rb") : nullptr, *out = in ? fopen(to, "r+b") : nullptr;
	if (out) for (size_t n; (n = fread(bytes.get(), 1, 0x4000, in)) > 0 && fwrite(bytes.get(), 1, n, out) == n;) {}
	if (in) fclose(in);
	return out && fclose(out) == 0 && same(from, to);
}

// Home, over `to`. Only when it is whole there the loan ends (".bak": the title program plays the last game again from it).
inline Made bringHome(const char *loan, const char *to) {
	const std::string bak = std::string(loan) + ".bak";
	if (!due(loan, to)) return Made::Whole;
	if (!movable(loan)) return Made::Unreadable;
	Made made = copy(loan, to);
	// A full flashcard has no room for a second one beside. The loan is whole until both are the same: after a cut the next start does it again.
	if (made == Made::Full && look(to).size == look(loan).size && over(loan, to)) made = Made::Whole;
	if (made != Made::Whole) return made;
	if (crossed(loan, bak)) return Made::Broken;
	away(bak.c_str());
	rename(loan, bak.c_str());
	return made;
}

} // namespace SaveFile
