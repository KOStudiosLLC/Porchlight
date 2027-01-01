// porchOther.twl.cpp - the menu's side of "TWiLight Menu++" on the page Your DSi (porchSides.h): the mark for the two menus, what has to lie ready for the other
// one, and the wish for it. BOOT.NDS does the change at the next start. Like porchMenu.h it writes through the card library and reads the mark back from the card.
#include <nds.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include "common/systemdetails.h"
#include "common/twlmenusettings.h"
#include "porchSides.h"
#include "porchIcon.h"
#include "porchGames.h"
#include "porchUpdates.h"
#include "porchDoor.h"
#ifndef HOME_GUEST
extern const DISC_INTERFACE __my_io_dsisd;
namespace {
using namespace PorchSides;
#define ON(path) "sd:" path
constexpr const char *kKept = PORCH_SETUP "/kept", *kStarterHere = ON("/BOOT.NDS"), *kEntryHere = ON("/Porchlight.nds"), *kSettings = ON("/_nds/TWiLightMenu/settings.ini");
struct File { uint8_t kind, ways; const char *path; bool must; };       // ways: Loose (porchSides.h). must: without it there is no other menu to switch to
constexpr File kFiles_[] = {{Program, 0, "/_nds/TWiLightMenu/main.srldr", true}, {Program, 0, "/_nds/TWiLightMenu/dsimenu.srldr", true}, {Program, Loose, "/_nds/TWiLightMenu/settings.srldr", true},
	{Program, Loose, "/_nds/TWiLightMenu/manual.srldr", false}, {Program, 0, "/_nds/nds-bootstrap-release.nds", true}, {Program, Loose, "/_nds/nds-bootstrap-nightly.nds", false}};
bool there(const char *path) { struct stat s; return !stat(path, &s) && s.st_size > 0; }
bool kept(const File &f) { char p[96]; snprintf(p, sizeof p, "sd:%s%s", kKept, f.path); return there(p); }

struct Asks {                                   // on the heap: two sectors' windows and the mark are 7 KB
	Volume card; Sides sides;
	Asks() : card(Disk{[](void *, uint32_t s, uint32_t n, void *to) { return __my_io_dsisd.readSectors(s, n, to); }, put, this}), sides(card) {}
	static bool put(void *c, uint32_t s, const void *from) {
		const uint32_t at = ((Asks *)c)->sides.byteAt(s);
		FILE *f = at == ~0u ? nullptr : fopen(ON(PORCH_SETUP "/sides.bin"), "r+b");       // the menu writes no other sector itself
		if (!f) return false;
		const bool ok = !fseek(f, (long)at, SEEK_SET) && fwrite(from, 1, kSector, f) == kSector && !fflush(f) && !fsync(fileno(f));
		return !fclose(f) && ok;
	}
};
bool made(const char *path, uint32_t bytes) {   // that many, all 0
	struct stat s; if (!stat(path, &s) && s.st_size == (long)bytes) return true;
	FILE *f = fopen(path, "wb"); static const uint8_t none[kSector] = {}; bool ok = f;
	for (uint32_t at = 0; ok && at < bytes; at += sizeof none) ok = fwrite(none, 1, sizeof none, f) == sizeof none;
	ok = ok && !fflush(f) && !fsync(fileno(f));
	return f && !fclose(f) && ok;
}
// A copy, or nothing
bool copied(const char *from, const char *to, uint32_t room, const std::unique_ptr<uint8_t[]> &b) {
	FILE *a = fopen(from, "rb"), *f = a ? fopen(to, "wb") : nullptr; bool ok = f; size_t n;
	while (ok && (n = fread(b.get(), 1, room, a))) ok = fwrite(b.get(), 1, n, f) == n;
	ok = ok && !ferror(a) && !fflush(f) && !fsync(fileno(f));
	if (a) fclose(a);
	if (f) ok = !fclose(f) && ok;
	if (!ok && f) unlink(to);
	return ok;
}
// Its settings begin as ours, but for one line that only ours has: by that Setup tells the two files apart (kit.py, bring_home)
bool settings(uint32_t room, const std::unique_ptr<uint8_t[]> &b) {
	FILE *a = fopen(kSettings, "rb"); size_t n = a ? fread(b.get(), 1, room, a) : 0; if (a) fclose(a);
	if (!n || n == room) return false;
	static constexpr char own[] = "GAME_SFX";
	for (size_t i = 0; i + sizeof own <= n;) {
		const uint8_t *e = (const uint8_t *)memchr(&b[i], '\n', n - i); const size_t next = e ? e + 1 - b.get() : n;
		if (memcmp(&b[i], own, sizeof own - 1)) { i = next; continue; }
		memmove(&b[i], &b[next], n - next); n -= next - i;
	}
	FILE *f = fopen(ON(PORCH_SETUP "/settings.ini"), "wb"); bool ok = f && fwrite(b.get(), 1, n, f) == n && !fflush(f) && !fsync(fileno(f));
	if (f) ok = !fclose(f) && ok;
	if (!ok && f) unlink(ON(PORCH_SETUP "/settings.ini"));
	return ok;
}
bool says(const char *word, uint32_t room, const std::unique_ptr<uint8_t[]> &b) {       // BOOT.NDS has this word in it: it can do that
	FILE *f = fopen(kStarterHere, "rb"); const size_t n = strlen(word); size_t had = 0, got; bool found = false;
	while (f && !found && (got = fread(b.get() + had, 1, room - had, f))) {
		const size_t all = had + got;
		for (size_t i = 0; i + n <= all && !found; i++) found = b[i] == (uint8_t)*word && !memcmp(b.get() + i, word, n);
		had = all < n ? all : n - 1; memmove(b.get(), b.get() + all - had, had);
	}
	if (f) fclose(f);
	return found;
}
// The same program under the name by which it knows that it is started in the other menu, with a title and a picture that say what it does there.
bool entry(uint32_t room, const std::unique_ptr<uint8_t[]> &b) {
	if (!copied(kStarterHere, kEntryHere, room, b)) return false;
	static const char16_t title[] = u"Switch to\nPorchlight";
	FILE *f = fopen(kEntryHere, "r+b"); bool ok = false; uint32_t at = 0;
	// By the code of TWiLight Menu++ (SRLA) that menu takes it for itself and refuses: "already running". So it has the one of homebrew without a code.
	if (f && fread(b.get(), 1, 0x240, f) == 0x240) {
		at = get32(b.get() + 0x68); memcpy(b.get() + 12, "####", 4); memcpy(b.get() + 0x230, "####", 4); put16(b.get() + 0x15E, crc16(b.get(), 0x15E));
		if (fseek(f, 0, SEEK_SET) || fwrite(b.get(), 1, 0x240, f) != 0x240) at = 0;
	}
	if (at && !fseek(f, (long)at, SEEK_SET) && fread(b.get(), 1, 0xA40, f) >= 0x840) {
		const unsigned version = b[0] | b[1] << 8, last = (version & 0xFF) >= 3 ? 8 : (version & 0xFF) == 2 ? 7 : 6;
		for (unsigned i = 0; i < last; i++) { memset(b.get() + 0x240 + i * 256, 0, 256); memcpy(b.get() + 0x240 + i * 256, title, sizeof title); }
		memcpy(b.get() + 0x20, porchIcon, sizeof porchIcon); b[1] = 0;       // a still picture: BOOT.NDS has a moving one behind the titles
		for (unsigned i = 0; i < 3; i++) if (last >= 6 + i) put16(b.get() + 2 + i * 2, crc16(b.get() + 0x20, 0x820 + i * 0x100));
		const size_t n = 0x240 + last * 256;
		ok = !fseek(f, (long)at, SEEK_SET) && fwrite(b.get(), 1, n, f) == n && !fflush(f) && !fsync(fileno(f));
	}
	if (f) ok = !fclose(f) && ok;
	return ok;
}
// A card whose menu never had the nightly loader: there that name must not lead to ours (its settings, or those of one game, may ask for it), so it gets its own
// loader under that name as well. Under another name first: half a copy would pass for a whole one.
bool nightly(uint32_t room, const std::unique_ptr<uint8_t[]> &b) {
	constexpr const char *half = ON(PORCH_SETUP "/kept/_nds/nightly.new"), *name = ON(PORCH_SETUP "/kept/_nds/nds-bootstrap-nightly.nds");
	return !there(ON("/_nds/nds-bootstrap-nightly.nds")) || there(name) || (copied(ON(PORCH_SETUP "/kept/_nds/nds-bootstrap-release.nds"), half, room, b) && (unlink(name), !rename(half, name)));
}
} // namespace

// Porchlight is back: the entry for it in the other menu has done its work. Made anew at the next switch.
void porchOtherBack(void) { if (!access(kEntryHere, F_OK)) unlink(kEntryHere); }

// asks 0: does this card have the other menu, whole enough to offer it. 1: it is wanted from the next start on. 0 then: it is ready; 1: this BOOT.NDS cannot do it; 2: the card did not take it
int porchUpdatesOther(int asks) {
	if (!asks) {
		if (!isDSiMode() || !sys().isRunFromSD()) return 0;
		for (const File &f : kFiles_) if (f.must && !kept(f)) return 0;
		return 1;
	}
	constexpr uint32_t room = 16384; const std::unique_ptr<uint8_t[]> b(new (std::nothrow) uint8_t[room]); const std::unique_ptr<Asks> a(new (std::nothrow) Asks);
	if (!a || !b) return 2;
	if (!says(kCan, room, b)) return 1;
	ms().saveSettings();
	if (!there(ON(PORCH_SETUP "/settings.ini")) && !settings(room, b)) return 2;    // the first time it begins with ours; from then on each menu has its own
	if (!nightly(room, b) || !entry(room, b) || !made(ON(PORCH_SETUP "/sides.bin"), kBytes)) return 2;
	a->card.fresh();
	if (!a->card.mount() || !a->sides.open()) return 2;
	if (!a->sides.load() && !a->sides.blank()) return 2;
	if (a->sides.halfWay() || a->sides.twilight()) return 2;
	Mark &m = a->sides.m; m.count = 0; memset(m.pair, 0, sizeof m.pair);
	const auto pair = [&m](uint8_t kind, uint8_t ways, const char *live, const char *folder, const char *other) { Pair &p = m.pair[m.count++]; p.kind = kind; p.ways = ways; snprintf(p.live, sizeof p.live, "%s", live); snprintf(p.other, sizeof p.other, "%s%s", folder, other); };
	for (const File &f : kFiles_) { char p[72]; snprintf(p, sizeof p, "sd:%s", f.path); if (kept(f) && there(p)) pair(f.kind, f.ways, f.path, kKept, f.path); }
	pair(Plain, Loose, "/_nds/TWiLightMenu/settings.ini", "", kOtherSettings);
	PorchUpdate::Games::waiting(true);              // they come back only to the loader they were left by: closed before the change can come
	return a->sides.ask(Twilight) ? 0 : 2;
}
#endif
