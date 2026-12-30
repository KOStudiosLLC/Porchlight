#pragma once
// porchUpdate.h - from "there is something new" to "it lies whole on the card": what the running version's files give, what the person's own official
// files give, what has to be fetched, and every new file put together and read back. One small piece of work per step(), so a menu can go on around it;
// it can stop after any step, and power can go at any moment: the running version is never written to. What is on the card already is found again by its sums.
//
// The order is the promise: signature, version, the folders, EVERY piece that is on the card already, the room, every program that runs, the names of new files on the card - and only then the first
// byte of data is asked for. So there is never half an update for a reason that could have been known before.
#include <cstdio>
#include <cstdlib>
#include <new>
#include <sys/stat.h>
#include "common/firmFile.h"
#include "monocypher-ed25519.h"
#include "porchPack.h"
#include "porchSwitch.h"
#include "porchGames.h"

namespace PorchUpdate {
using namespace PorchPack;

enum Phase : uint8_t { Idle, AskHead, AskText, AskList, ReadRunning, LookPieces, LookRunning, Build, LookBack, Whole, Failed };
enum Fault : uint8_t {
	NoFault,
	NoAnswer,       // nothing came, or not what was asked for. Tried again later
	NotGenuine,     // not signed by us, or damaged on the way
	NothingNew,     // the same version, or an older one
	TriedBefore,    // it was put in once and did not start
	NotOurs,        // the files on the card are not exactly those of a version we know: another build, or somebody replaced one. Nothing is touched
	NeedsComputer,  // a piece is nowhere on this card, or the update is of a kind this version does not know: Porchlight Setup
	NoRoom,
	CardFault       // the card did not take or give back what was written
};

// Where the bytes of an update come from: a file on the card, or a page. head(): the first kHeadBytes of "latest", or of the file.
struct Source {
	virtual ~Source() {}
	virtual int head(uint8_t *to, uint32_t at, uint32_t size) = 0;                                  // more than 0: so many came. 0: not yet. -1: not going to
	virtual bool known(const Head &) { return true; }                                               // this is the update that will be read; the head is genuine
	virtual int read(uint32_t at, uint8_t *to, uint32_t size, uint32_t until) = 0;                  // the same, out of the update; nothing past until is wanted soon
};
class FileSource : public Source {
	FILE *f;
	int get(uint32_t at, uint8_t *to, uint32_t size) { if (!f || fseek(f, (long)at, SEEK_SET)) return -1; const int n = (int)fread(to, 1, size, f); return n > 0 ? n : -1; }
public:
	explicit FileSource(const char *path) : f(fopen(path, "rb")) {}
	~FileSource() override { if (f) fclose(f); }
	FileSource(const FileSource &) = delete;
	FileSource &operator=(const FileSource &) = delete;
	bool there(void) const { return f; }
	uint32_t length(void) { return f && !fseek(f, 0, SEEK_END) ? (uint32_t)ftell(f) : 0; }
	int head(uint8_t *to, uint32_t at, uint32_t size) override { return get(at, to, size); }
	int read(uint32_t at, uint8_t *to, uint32_t size, uint32_t) override { return get(at, to, size); }
};

struct Card {
	const char *root;                                                       // "sd:", or a folder on the desk
	bool (*room)(void *ctx, uint32_t bytes);                                // is there so much, and some over
	void *ctx;
};
struct Key { uint8_t half[32]; bool test; };                                    // the public half

inline bool genuine(const Head &h, const Key *keys, unsigned n) {
	for (unsigned i = 0; i < n; i++) if (!!h.test == keys[i].test && !crypto_ed25519_check(h.signature, keys[i].half, (const uint8_t *)&h, kSignedBytes)) return true;
	return false;
}

class Update {
	static constexpr uint32_t kStep = 2048, kOut = 32 * 1024, kSync = 256 * 1024, kGap = 16 * 1024;  // a step has to fit into what a picture leaves over; the card takes a whole cluster in little more time than a piece of one
	static bool wordsOnly(unsigned place) { return place >= 6 && place <= 8; }      // PLACES: the manual and the game library. Whatever comes after them is read whole
	static bool newsOnly(unsigned place) { return place == 10; }                 // the news of every version: another one on the card, or none, holds nothing up, and nothing is taken from it
	static constexpr const char *kFolder = PORCH_UPDATE, *kKept = "/_nds/TWiLightMenu/setup/kept";
	struct Seen { uint64_t key; uint32_t at; uint32_t file; };              // a piece of a running file: by half its sum
	struct Stretch { uint32_t row, first, rows, at; Row r[64]; bool bad; }; // a part of the list in memory

	Card card; Source &from; const Key *keys; unsigned keyCount;
	Phase state = Idle; Fault fault = NoFault;
	bool headOnly = false;
	uint32_t had = 0, refused = 0;                                          // refused: the number of a version that was tried and came back
	Head head_{}, was{};
	ListHead lh{}, old{};
	File file[PorchSwitch::kFiles], running[PorchSwitch::kFiles];
	Official off[8];
	unsigned at = 0, tries = 0;                                             // which file, how often
	uint32_t row = 0, rowAt = 0, done = 0, size = 0, synced = 0;            // rowAt: so far in this row; done: so far in this file
	uint32_t want = 0, got = 0, whole = 0, looked = 0;                      // to fetch; fetched; for the words on the screen
	uint16_t mask = 0, uses = 0;                                            // the places that change; the running files that have to be ours to the byte: every program, and what is replaced
	bool again = false;                                                     // going over what lies in the part already
	Seen *seen = nullptr; uint32_t seenCount = 0;
	Stretch list{}, ahead{};
	FILE *out = nullptr, *in = nullptr; char inPath[128] = "";
	Sha256 sum, piece;
	uint8_t *text = nullptr; uint32_t textRoom = 0, textHas_ = 0;           // the caller's; textHas_: so much of it is right
	alignas(32) uint8_t buffer[kStep];

	const char *path(char *to, const char *p, const char *before = "") const { snprintf(to, 128, "%s%s%s", card.root, before, p); return to; }
	const char *part(char *to, unsigned place) const { snprintf(to, 128, "%s%s/in/%02u.NEW", card.root, kFolder, place); return to; }
	bool stop(Fault f) { closeAll(); free(seen); seen = nullptr; fault = f; state = Failed; return false; }
	void closeAll(void) { if (out) fclose(out); if (in) fclose(in); out = in = nullptr; inPath[0] = 0; }
	void bad(uint32_t where, uint32_t bytes) { badAt = where; badBytes = bytes < kPieceBytes ? bytes : (uint32_t)kPieceBytes; }
	static uint64_t keyOf(const uint8_t *s) { uint64_t k; memcpy(&k, s, 8); return k; }
	static uint32_t length(const char *p) { struct stat s; return stat(p, &s) ? 0 : (uint32_t)s.st_size; }
	bool openIn(const char *p) { if (in && !strcmp(p, inPath)) return true; if (in) fclose(in); in = fopen(p, "rb"); snprintf(inPath, sizeof inPath, "%s", in ? p : ""); return in; }
	bool readAt(const char *p, uint32_t where, void *to, uint32_t n) { return openIn(p) && !fseek(in, (long)where, SEEK_SET) && fread(to, 1, n, in) == n; }

	uint32_t rowsAt(const ListHead &l) const { return kHeadBytes + (uint32_t)sizeof l + l.officials * (uint32_t)sizeof(Official) + l.files * (uint32_t)sizeof(File); }
	const Row *rowOf(Stretch &s, uint32_t n) {                              // out of the new list on the card
		if (n < s.first || n >= s.first + s.rows) {
			char p[128]; FILE *f = fopen(part(p, 0), "rb");
			s.first = n; s.rows = lh.rows - n < 64 ? lh.rows - n : 64;
			const bool ok = f && !fseek(f, (long)(rowsAt(lh) + n * sizeof(Row)), SEEK_SET) && fread(s.r, sizeof(Row), s.rows, f) == s.rows;
			if (f) fclose(f);
			if (!ok) { s.rows = 0; return nullptr; }
		}
		return &s.r[n - s.first];
	}
	const Seen *find(const uint8_t *s) const {
		const uint64_t k = keyOf(s); uint32_t a = 0, b = seenCount;
		while (a < b) { const uint32_t m = (a + b) / 2; if (seen[m].key < k) a = m + 1; else b = m; }
		return a < seenCount && seen[a].key == k ? &seen[a] : nullptr;
	}
	// The front of a list that lies on the card: right in itself, nothing longer than it may be.
	static bool readFront(FILE *f, const Head &h, ListHead &l, Official *o, unsigned mostOfficials, File *files) {
		if (fseek(f, kHeadBytes, SEEK_SET) || fread(&l, sizeof l, 1, f) != 1 || memcmp(l.magic, kListMagic, 8)) return false;
		if (!l.files || l.files >= PorchSwitch::kFiles || l.officials > mostOfficials || l.rows > 100000) return false;
		if (h.listBytes != sizeof l + l.officials * sizeof(Official) + l.files * sizeof(File) + l.rows * sizeof(Row)) return false;
		if (o ? fread(o, sizeof *o, l.officials, f) != l.officials : fseek(f, (long)(l.officials * sizeof(Official)), SEEK_CUR)) return false;
		if (fread(files, sizeof *files, l.files, f) != l.files) return false;
		uint32_t next = 0; uint16_t places = 1;
		for (unsigned i = 0; i < l.files; i++) {
			const File &x = files[i];
			if (!word(x.path, sizeof x.path) || strncmp(x.path, "/_nds/", 6) || strstr(x.path, "..") || x.firstRow != next || x.rows > l.rows - next || !x.place || x.place >= PorchSwitch::kFiles || places >> x.place & 1) return false;
			next += x.rows; places |= (uint16_t)(1u << x.place);
		}
		return next == l.rows;
	}
	// (the paths: "sd:", the folder of the kept files and 59 letters make 92 at most)
	const File *runningAt(unsigned place) const { for (unsigned i = 0; i < old.files; i++) if (running[i].place == place) return &running[i]; return nullptr; }
	// The files the version on the card is made of, as rows: what can be taken from where.
	bool learn(FILE *f) {
		seen = (Seen *)malloc(old.rows * sizeof(Seen)); seenCount = 0;
		if (!seen || fseek(f, (long)rowsAt(old), SEEK_SET)) return false;
		for (unsigned i = 0; i < old.files; i++) {
			uint32_t where = 0;
			for (uint32_t n = 0; n < running[i].rows; n++) {
				Row r;
				if (fread(&r, sizeof r, 1, f) != 1) return false;
				if (!newsOnly(running[i].place)) seen[seenCount++] = {keyOf(r.sum), where, i};
				where += r.length();
			}
			if (where != running[i].bytes) return false;
		}
		qsort(seen, seenCount, sizeof *seen, [](const void *a, const void *b) { const uint64_t x = ((const Seen *)a)->key, y = ((const Seen *)b)->key; return x < y ? -1 : x > y; });
		return true;
	}
	bool twin(unsigned i) const { return earlier(i) != i; }
	unsigned earlier(unsigned i) const { for (unsigned k = 0; k < i; k++) if (mask >> file[k].place & 1 && file[k].bytes == file[i].bytes && !memcmp(file[k].sum, file[i].sum, 32)) return k; return i; }

	bool begin(void) { state = AskHead; had = 0; return true; }
	// ---- the head, then the list
	bool askHead(void) {
		const int n = from.head((uint8_t *)&head_ + had, had, kHeadBytes - had);
		if (n < 0) return stop(NoAnswer);
		if ((had += (uint32_t)n) < kHeadBytes) return true;
		if (!sane(head_) || !genuine(head_, keys, keyCount)) return stop(NotGenuine);
		char p[128];
		FILE *f = fopen(path(p, "/version.lst", kFolder), "rb");
		const bool known = f && fread(&was, 1, sizeof was, f) == sizeof was && sane(was);
		if (f) fclose(f);
		if (!known) return stop(NotOurs);                               // put there by hand, or a build that is no release
		if (head_.number <= was.number) return stop(NothingNew);
		if (head_.number == refused) return stop(TriedBefore);
		if (head_.format != kFormat || head_.starter > PorchSwitch::kVersion) return stop(NeedsComputer);
		if (textHas_ && !textThere()) textHas_ = 0;                                 // what lies there is about another version
		if (!text || !head_.textBytes || head_.textBytes > textRoom || textHas_ || !from.known(head_)) return afterText();
		had = 0; state = AskText; return true;
	}
	bool textThere(void) const { uint8_t s[32]; if (textHas_ != head_.textBytes) return false; Sha256::of(text, textHas_, s); return !memcmp(s, head_.textSum, 32); }
	// ---- what is new. Whatever goes wrong here, the update goes on without it
	bool askText(void) {
		const uint32_t begins = kHeadBytes + head_.listBytes + head_.dataBytes, left = head_.textBytes - had, n = left < kStep ? left : kStep;
		const int k = from.read(begins + had, text + had, n, begins + head_.textBytes);
		if (k < 0) return afterText();
		if ((had += (uint32_t)k) < head_.textBytes) return true;
		textHas_ = had; if (!textThere()) textHas_ = 0;
		return afterText();
	}
	bool afterText(void) {
		char p[128]; FILE *f;
		if (headOnly) { state = Whole; return false; }
		if (!from.known(head_)) return stop(NotGenuine);
		mkdir(path(p, kFolder), 0777); mkdir(path(p, "/in", kFolder), 0777); mkdir(path(p, "/old", kFolder), 0777);
		// the list may lie there from the last time
		sum.begin(); had = 0; again = true; state = AskList;
		f = fopen(part(p, 0), "rb");
		Head there;
		if (!f || fread(&there, 1, sizeof there, f) != sizeof there || memcmp(&there, &head_, sizeof there) || length(p) != kHeadBytes + head_.listBytes) again = false;
		if (f) fclose(f);
		if (again) return true;
		return beginList();
	}
	bool beginList(void) {
		char p[128];
		again = false; had = 0; sum.begin();
		out = fopen(part(p, 0), "wb");
		return out && fwrite(&head_, 1, sizeof head_, out) == sizeof head_ ? true : stop(CardFault);
	}
	bool askList(void) {
		char p[128]; const uint32_t left = head_.listBytes - had, n = left < kStep ? left : kStep;
		if (again) {
			if (!readAt(part(p, 0), kHeadBytes + had, buffer, n)) { closeAll(); return beginList(); }
			sum.add(buffer, n); had += n;
		} else {
			const int k = from.read(kHeadBytes + had, buffer, n, kHeadBytes + head_.listBytes);
			if (k < 0) { bad(kHeadBytes + had, n); return stop(NoAnswer); }
			if (!k) return true;
			if (fwrite(buffer, 1, (size_t)k, out) != (size_t)k) return stop(CardFault);
			sum.add(buffer, (uint32_t)k); had += (uint32_t)k;
		}
		if (had < head_.listBytes) return true;
		uint8_t s[32]; sum.end(s);
		const bool right = !memcmp(s, head_.listSum, 32), first = !again;
		const bool shut = !out || !fclose(out);
		out = nullptr;
		if (!right) { closeAll(); if (again) return beginList(); bad(kHeadBytes, head_.listBytes); return stop(NotGenuine); }
		if (!shut) return stop(CardFault);
		closeAll();
		if (first) { again = true; had = 0; sum.begin(); return true; }         // read back from the card, once
		FILE *f = fopen(part(p, 0), "rb");
		const bool fine = f && readFront(f, head_, lh, off, sizeof off / sizeof *off, file);
		if (f) fclose(f);
		if (!fine) return stop(NeedsComputer);                                  // signed by us, and of a kind this version cannot read
		list.rows = ahead.rows = 0; had = 0; sum.begin(); state = ReadRunning;
		return true;
	}
	// ---- the version that runs: its list, then every one of its files
	bool readRunning(void) {
		char p[128]; const uint32_t left = was.listBytes - had, n = left < kStep ? left : kStep;
		if (!readAt(path(p, "/version.lst", kFolder), kHeadBytes + had, buffer, n)) return stop(NotOurs);
		sum.add(buffer, n); had += n;
		if (had < was.listBytes) return true;
		uint8_t s[32]; sum.end(s); closeAll();
		if (memcmp(s, was.listSum, 32)) return stop(NotOurs);
		FILE *f = fopen(path(p, "/version.lst", kFolder), "rb");
		const bool fine = f && readFront(f, was, old, nullptr, 1000, running), learnt = fine && learn(f);
		if (f) fclose(f);
		if (!learnt) return stop(fine && !seen ? CardFault : NotOurs);
		for (unsigned i = 0; i < old.files; i++) if (!newsOnly(running[i].place) && length(path(p, running[i].path)) != running[i].bytes) return stop(NotOurs);
		if (!foldersThere()) return stop(NeedsComputer);
		mask = 1;                                                       // version.lst is always another one
		for (unsigned i = 0; i < lh.files; i++) { const File *r = runningAt(file[i].place); if (!r || r->bytes != file[i].bytes || memcmp(r->sum, file[i].sum, 32) || strcmp(r->path, file[i].path)) mask |= (uint16_t)(1u << file[i].place); }
		uses = 0;
		for (unsigned i = 0; i < old.files; i++) { if (!has(running[i].place)) mask |= (uint16_t)(1u << running[i].place); if (!newsOnly(running[i].place) && (mask >> running[i].place & 1 || !wordsOnly(running[i].place))) uses |= (uint16_t)(1u << i); }       // no longer needed; and what has to be ours to the byte
		at = 0; row = 0; rowAt = 0; want = whole = 0; state = LookPieces;
		return true;
	}
	// Not the manual and the game library if they stay: more than half of all bytes, minutes beside a menu, and no other build is known by them. Their length was right, and so is every piece they give.
	bool lookRunning(void) {
		while (at < old.files && !(uses >> at & 1)) at++;
		if (at == old.files) {
			if (!newNames()) return stop(CardFault);
			closeAll(); at = 0; state = Build; return openPart();
		}
		const File &x = running[at]; char p[128]; path(p, x.path);
		const uint32_t left = x.bytes - done, n = left < kStep ? left : kStep;
		if (n && !readAt(p, done, buffer, n)) return stop(NotOurs);
		sum.add(buffer, n); done += n; looked += n;
		if (done < x.bytes) return true;
		uint8_t s[32]; sum.end(s);
		if (memcmp(s, x.sum, 32)) return stop(NotOurs);
		done = 0; sum.begin(); at++;
		return true;
	}
	bool has(unsigned place) const { for (unsigned i = 0; i < lh.files; i++) if (file[i].place == place) return true; return false; }
	// ---- before anything is fetched: every piece that is not ours is on the card, and how much there is to fetch
	bool officialPath(char *p, unsigned n) const { path(p, off[n].path, kKept); if (length(p) == off[n].bytes) return true; path(p, off[n].path); return length(p) == off[n].bytes; }
	bool lookPieces(void) {
		for (int turn = 0; turn < 32; turn++) {
			while (at < lh.files && (!(mask >> file[at].place & 1) || twin(at) || row >= file[at].rows)) { if (mask >> file[at].place & 1) whole += file[at].bytes; at++; row = 0; }
			if (at == lh.files) {
				if (!card.room(card.ctx, whole + kHeadBytes + lh.rows * (uint32_t)sizeof(Row))) return stop(NoRoom);
				closeAll(); at = 0; done = 0; sum.begin(); state = LookRunning; return true;
			}
			const Row *r = rowOf(list, file[at].firstRow + row);
			if (!r || !r->length() || r->length() > kPieceBytes) return stop(r ? NeedsComputer : CardFault);
			const uint8_t f = r->from(); const Seen *o = f == Fill ? nullptr : find(r->sum);
			if (f == Fill || (o && uses >> o->file & 1)) { row++; continue; }                       // of a file that is read whole next
			if (!o && f == Ours) { if ((uint64_t)r->where + r->length() > head_.dataBytes) return stop(NotGenuine); want += r->length(); row++; continue; }
			if (!o && (f < FromOfficial || (unsigned)(f - FromOfficial) >= lh.officials)) return stop(NeedsComputer);
			const Fault not_ = o ? NotOurs : NeedsComputer; const uint32_t where = o ? o->at : r->where; char p[128]; uint8_t s[32];       // this piece alone
			if (o) path(p, running[o->file].path); else if (!officialPath(p, f - FromOfficial)) return stop(not_);
			if (!rowAt) piece.begin();
			const uint32_t left = r->length() - rowAt, n = left < kStep ? left : kStep;
			if (!readAt(p, where + rowAt, buffer, n)) return stop(not_);
			piece.add(buffer, n); rowAt += n;
			if (rowAt < r->length()) return true;
			rowAt = 0; piece.end(s);
			if (memcmp(s, r->sum, 16)) return stop(not_);
			row++; return true;
		}
		return true;
	}
	// ---- the new files, one after the other
	bool openPart(void) {
		while (at < lh.files && !(mask >> file[at].place & 1)) at++;
		if (at == lh.files) { closeAll(); free(seen); seen = nullptr; return finishUp(); }
		char p[128];
		size = length(part(p, file[at].place)); if (size > file[at].bytes) size = 0;
		row = rowAt = done = synced = 0; again = size > 0; piece.begin(); sum.begin(); tries = 0;
		if (!again) { FILE *f = fopen(p, "wb"); if (!f || fclose(f)) return stop(CardFault); }
		return true;
	}
	bool openOut(void) {                                                    // at the place where the part is right so far
		char p[128]; if (out) return true;
		out = fopen(part(p, file[at].place), "r+b");
		if (out) setvbuf(out, nullptr, _IOFBF, kOut);           // no memory for it: smaller writes
		return out && !fseek(out, (long)done, SEEK_SET);
	}
	// Until where in the data everything will be asked for, small gaps along with it: one question for all of it.
	uint32_t until(uint32_t n, uint32_t where) {
		uint32_t end = where;
		const uint32_t last = file[at].firstRow + file[at].rows;
		for (uint32_t k = n; k < last && k < n + 512; k++) {
			const Row *r = rowOf(ahead, k);
			if (!r) break;
			if (r->from() != Ours || find(r->sum)) continue;
			if (r->where < where || r->where > end + kGap) { if (r->where < where) continue; break; }
			if (r->where + r->length() > end) end = r->where + r->length();
		}
		return end;
	}
	uint32_t reach = 0;
	bool build(void) {
		const File &x = file[at]; char p[128];
		if (row == x.rows) {
			if (done != x.bytes) return stop(NotGenuine);
			const bool fine = !out || !fclose(out); out = nullptr;
			if (!fine) return stop(CardFault);
			done = 0; sum.begin(); state = LookBack; return true;
		}
		const Row *r = rowOf(list, x.firstRow + row);
		if (!r) return stop(CardFault);
		const uint32_t len = r->length(), left = len - rowAt, n = left < kStep ? left : kStep; int k = (int)n;
		if (again) {                                                    // from the last time: is this row there and right
			if (done + left > size || !readAt(part(p, x.place), done, buffer, n)) { again = false; closeAll(); done -= rowAt; rowAt = 0; piece.begin(); return true; }
			piece.add(buffer, n); rowAt += n; done += n;
			if (rowAt < len) return true;
			uint8_t s[32]; piece.end(s); piece.begin(); rowAt = 0;
			if (memcmp(s, r->sum, 16)) { again = false; closeAll(); done -= len; } else { if (r->from() == Ours && !find(r->sum) && !twin(at)) got += len; row++; }
			return true;
		}
		const unsigned same = earlier(at); const Seen *o; bool asked = false;
		if (same != at) { if (!readAt(part(p, file[same].place), done, buffer, n)) return stop(CardFault); }
		else if (r->from() == Fill) memset(buffer, (int)r->where, n);
		else if ((o = find(r->sum))) { if (!readAt(path(p, running[o->file].path), o->at + rowAt, buffer, n)) return stop(CardFault); }
		else if (r->from() >= FromOfficial) { if (!officialPath(p, r->from() - FromOfficial) || !readAt(p, r->where + rowAt, buffer, n)) return stop(CardFault); }
		else {
			const uint32_t base = kHeadBytes + head_.listBytes, where = r->where + rowAt;
			if (where >= reach || !reach) reach = until(x.firstRow + row, r->where);
			k = from.read(base + where, buffer, n, base + (reach > where + n ? reach : where + n)); asked = true;
			if (k < 0) { bad(base + where, n); return stop(NoAnswer); }
			if (!k) return true;
		}
		if (!openOut() || fwrite(buffer, 1, (size_t)k, out) != (size_t)k) return stop(CardFault);
		piece.add(buffer, (uint32_t)k); rowAt += (uint32_t)k; done += (uint32_t)k; if (asked) got += (uint32_t)k;
		if (rowAt < len) return true;
		uint8_t s[32]; piece.end(s); piece.begin(); rowAt = 0;
		if (memcmp(s, r->sum, 16)) {
			if (++tries > 3) { if (asked) bad(kHeadBytes + head_.listBytes + r->where, len); return stop(asked ? NotGenuine : CardFault); }
			done -= len; if (asked) got -= len;
			reach = 0;
			return fseek(out, (long)done, SEEK_SET) ? stop(CardFault) : true;
		}
		row++;
		if (done - synced >= kSync) { synced = done; if (fclose(out)) { out = nullptr; return stop(CardFault); } out = nullptr; }       // so much stays if the power goes
		return true;
	}
	bool lookBack(void) {
		const File &x = file[at]; char p[128]; part(p, x.place);
		if (!done && length(p) != x.bytes) return shorten(p);
		const uint32_t left = x.bytes - done, n = left < kStep ? left : kStep;
		if (n && !readAt(p, done, buffer, n)) return stop(CardFault);
		sum.add(buffer, n); done += n;
		if (done < x.bytes) return true;
		uint8_t s[32]; sum.end(s); closeAll();
		if (memcmp(s, x.sum, 32)) { remove(p); return stop(CardFault); }
		at++; state = Build; reach = 0;
		return openPart();
	}
	bool shorten(const char *p) { closeAll(); remove(p); return stop(CardFault); }          // longer than it should be, and nobody knows why: from the start next time
	static bool stub(const char *p) { FILE *f = fopen(p, "wb"); const bool ok = f && fwrite(PorchSwitch::kNone, 1, PorchSwitch::kNoneBytes, f) == PorchSwitch::kNoneBytes; if (f) firmFile(f, p); return f && !fclose(f) && ok; }
	// Files the running version does not have: their names have to be there to be exchanged, and are made before the first byte is asked for. They lie outside
	// update/, where nobody mends a name after a cut, so each is firm at once; and no folder is made there, that cannot be firm: Porchlight Setup makes it.
	bool newNames(void) {
		char p[128]; struct stat s;
		for (unsigned i = 0; i < lh.files; i++) if (!runningAt(file[i].place) && stat(path(p, file[i].path), &s) && !stub(p)) return false;
		for (unsigned i = 0; i < old.files; i++) if (newsOnly(running[i].place) && !length(path(p, running[i].path)) && !stub(p)) return false;          // gone, or emptied by a computer: also when the new version has none
		return true;
	}
	bool foldersThere(void) {
		char p[128]; struct stat s;
		for (unsigned i = 0; i < lh.files; i++) if (!runningAt(file[i].place)) { path(p, file[i].path); *strrchr(p, '/') = 0; if (stat(p, &s) || !S_ISDIR(s.st_mode)) return false; }
		return true;
	}
	bool finishUp(void) {
		char p[128]; struct stat s;
		for (unsigned i = 0; i < old.files; i++) if (!has(running[i].place) && !stub(part(p, running[i].place))) return stop(CardFault);       // this version has no such file
		for (unsigned i = 0; i < PorchSwitch::kFiles; i++) if (mask >> i & 1) {         // the names the old files go to
			snprintf(p, sizeof p, "%s%s/old/%02u.OLD", card.root, kFolder, i);
			if (stat(p, &s)) { FILE *f = fopen(p, "wb"); if (!f || fclose(f)) return stop(CardFault); }
		}
		state = Whole;
		return false;
	}

public:
	Update(const Card &c, Source &s, const Key *k, unsigned n) : card(c), from(s), keys(k), keyCount(n) {}
	~Update() { closeAll(); free(seen); }
	Update(const Update &) = delete;
	Update &operator=(const Update &) = delete;
	void start(bool onlyTheHead, uint32_t triedAndRefused) { closeAll(); badAt = badBytes = 0; headOnly = onlyTheHead; refused = triedAndRefused; fault = NoFault; begin(); }
	// Where the text about the new version goes, before start(); without it nobody asks for it. has: so much lies there from the last time.
	void textTo(uint8_t *to, uint32_t room, uint32_t has = 0) { text = to; textRoom = room; textHas_ = has; }
	uint32_t textHas(void) const { return textHas_; }
	void noText(void) { if (state == AskText) afterText(); }                // it takes too long
	// One small piece of work. False: nothing more to do, whole() or why() say how it ended.
	bool step(void) {
		switch (state) {
		case AskHead: return askHead();
		case AskText: return askText();
		case AskList: return askList();
		case ReadRunning: return readRunning();
		case LookRunning: return lookRunning();
		case LookPieces: return lookPieces();
		case Build: return build();
		case LookBack: return lookBack();
		default: return false;
		}
	}
	bool isWhole(void) const { return state == Whole; }
	Fault why(void) const { return fault; }
	Phase now(void) const { return state; }
	const Head &head(void) const { return head_; }
	const Head &runs(void) const { return was; }
	uint16_t files(void) const { return mask; }
	// Once the lists were compared: does it end the games that wait?
	bool endsGames(void) const {
		for (unsigned i = 0; mask && i < lh.files; i++) if (mask >> file[i].place & 1 && Games::endedBy(file[i].path)) return true;
		for (unsigned i = 0; mask && i < old.files; i++) if (mask >> running[i].place & 1 && Games::endedBy(running[i].path)) return true;
		return false;
	}
	uint32_t toFetch(void) const { return want; }
	uint32_t fetched(void) const { return got; }
	// How far it is, for a light on the page: bytes read of the running files, of all; bytes put together and read back, of all.
	void far(uint32_t &read, uint32_t &readAll, uint32_t &made, uint32_t &madeAll) const {
		read = looked; readAll = made = 0; madeAll = 3 * whole;
		for (unsigned i = 0; i < old.files; i++) if (uses >> i & 1) readAll += running[i].bytes;
		if (state != Build && state != LookBack && state != Whole) return;
		for (unsigned i = 0; i < at && i < lh.files; i++) if (mask >> file[i].place & 1) made += 3 * file[i].bytes;
		if (state != Whole && at < lh.files) made += state == LookBack ? 2 * file[at].bytes + done : 2 * done;
	}
	uint32_t badAt = 0, badBytes = 0;                                       // NotGenuine, NoAnswer: the piece behind the head that is wrong, or did not come. A file on the card has it: then the copy is damaged
	// The names for mark.bin: every place that this version or the running one has.
	void names(PorchSwitch::Names &n) const {
		memset(&n, 0, sizeof n);
		auto put = [&](unsigned place, unsigned kind, const char *p) { n.file[place].kind = (uint8_t)kind; snprintf(n.file[place].path, sizeof n.file[place].path, "%s", p); if (place >= n.count) n.count = (uint8_t)(place + 1); };
		put(0, PorchSwitch::Plain, PORCH_UPDATE "/version.lst");
		for (unsigned i = 0; i < old.files; i++) put(running[i].place, running[i].kind, running[i].path);
		for (unsigned i = 0; i < lh.files; i++) put(file[i].place, file[i].kind, file[i].path);
	}
};
} // namespace PorchUpdate
