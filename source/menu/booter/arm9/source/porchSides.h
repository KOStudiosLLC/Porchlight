#pragma once
// porchSides.h - two menus on one card: Porchlight, and the TWiLight Menu++ that was there before it. Setup keeps the files of that one whole, and the two
// sets of files change places, so each menu finds itself under the names it knows. One of them is live at a time; games and saves belong to both.
// Used by the starter (BOOT.NDS, which stays ours whichever is live) and by the menu, and by the desk tests; like porchSwitch.h it only reads and writes sectors.
//
// As there, nothing is copied: the directory entries exchange first cluster, size and time. The mark (sides.bin) has two places, written in turn, the newest whole
// one counts. Before the first entry changes it holds every entry's place and both values; whoever starts next finishes that first.
// Unlike there, what lies under the names may have been changed in between, by that menu's own updater or on a computer: it is taken as it is then.
#include "porchSwitch.h"

namespace PorchSides {
using namespace PorchSwitch;

constexpr unsigned kPairs = 12, kLong = 6;              // kLong: sectors of the mark
constexpr uint32_t kBytes = 16384, kSecondAt = 8192;
#define PORCH_SETUP "/_nds/TWiLightMenu/setup"
constexpr const char *kCan = "two menus on a card: 1";  // stands in a BOOT.NDS that can
constexpr const char *kFile = PORCH_SETUP "/sides.bin", *kOtherSettings = PORCH_SETUP "/settings.ini";
constexpr const char *kEntry = "/Porchlight.nds";       // this program once more, for the list of the other menu
enum Side : uint8_t { Porchlight, Twilight };
enum Said : uint8_t { Fine, NotWhole, Meddled, CardBad };       // why the last change did not come about

enum Ways : uint8_t { Loose = 1, Out = 2 };             // Loose: the way home does not fail for want of this one. Out: it takes no part in the change that stands half-way
struct Pair { uint8_t kind, ways; char live[64], other[70]; };          // Kind of porchSwitch.h; the paths from the card's root
struct Mark {
	uint8_t magic[8];
	uint32_t seq;
	uint8_t live, wanted, moving, said, count, none[3];     // moving: the entries are being exchanged, and live says already who will be
	uint8_t index[kPairs][2];
	uint32_t sector[kPairs][2];
	Value v[kPairs][2];                     // what the entries held before
	Pair pair[kPairs];
	uint8_t rest[kLong * kSector - 20 - 24 - 96 - 288 - 136 * kPairs - 4];
	uint32_t crc;
};
static_assert(sizeof(Pair) == 136 && sizeof(Mark) == kLong * kSector && kSecondAt >= sizeof(Mark), "kLong sectors");
constexpr uint8_t kSign[8] = {'P', 'L', 'S', 'I', 'D', 'E', 'S', '1'};

inline void markNew(Mark *m) { memset(m, 0, sizeof *m); memcpy(m->magic, kSign, 8); }
inline void markSeal(Mark *m) { m->crc = crc32(m, offsetof(Mark, crc)); }
inline bool markWhole(const Mark *m) {
	if (memcmp(m->magic, kSign, 8) || m->crc != crc32(m, offsetof(Mark, crc)) || m->live > Twilight || m->wanted > Twilight || !m->count || m->count > kPairs) return false;
	for (auto &pair : m->index) for (uint8_t i : pair) if (i >= kSector / 32) return false;
	for (const Pair &p : m->pair) if (p.live[sizeof p.live - 1] || p.other[sizeof p.other - 1]) return false;
	return true;
}

class Sides {
	Volume &card;
	uint32_t slot[2][kLong] = {};
	int newest = 0;
	bool sure = true;
	alignas(32) uint8_t buffer[kSector];

	bool save(void) {                       // over the older one, and looked at afterwards
		m.seq++;
		markSeal(&m);
		for (unsigned i = 0; i < kLong; i++) if (!card.put(slot[!newest][i], (const uint8_t *)&m + i * kSector)) return sure = false;
		newest = !newest;
		return sure = true;
	}
	bool refuse(Said why) { m.wanted = m.live; m.said = why; return save(), false; }
	// The entry holds one of the two values. cutOff: the last write may have reached the card in part, so each 16 bits count alone.
	static bool known(const uint8_t *e, const Value *v, bool cutOff) {
		if (!e[0] || e[0] == 0xE5) return false;
		const Value is = valueAt(e);
		if (same(is, v[0]) || same(is, v[1])) return true;
		if (!cutOff) return false;
		uint8_t a[32], b[32];
		valuePut(a, v[0]); valuePut(b, v[1]);
		for (unsigned i = 0x14; i < 0x20; i += 2) if (get16(e + i) != get16(a + i) && get16(e + i) != get16(b + i)) return false;
		return true;
	}
	bool locate(unsigned f) {
		for (unsigned p = 0; p < 2; p++) {
			Place at;
			if (!card.find(p ? m.pair[f].other : m.pair[f].live, &at, &m.v[f][p])) return false;
			m.sector[f][p] = at.sector; m.index[f][p] = at.index;
		}
		return true;
	}
	bool good(unsigned f, unsigned p) {     // it can be started: all clusters are there, and a program's header is right
		const Value v = m.v[f][p];
		if (!card.chained(v)) return false;
		const uint8_t *b = card.sector(card.sectorAt(v, 0));
		if (!b) return false;
		if (m.pair[f].kind != Program || (v.size == kNoneBytes && !memcmp(b, kNone, kNoneBytes))) return true;
		return v.size >= kSector && crc16(b, 0x15E) == get16(b + 0x15E);
	}
	// What is to become live is good, and no two names lead to the same clusters. Away from Porchlight its own files have to be good as well, or nobody could come
	// back. Home goes whatever became of the other menu's files, and without those of the loose ones that are not there any more.
	bool whole(void) {
		const bool away = m.wanted == Twilight;
		for (unsigned f = 0; f < m.count; f++) {
			m.pair[f].ways &= ~Out;
			if (locate(f) && good(f, 1) && (!away || good(f, 0))) continue;
			if (card.unread() || away || !(m.pair[f].ways & Loose)) return false;
			m.pair[f].ways |= Out;
		}
		for (unsigned a = 0; a < m.count * 2u; a++) for (unsigned b = 0; b < a; b++) {
			if ((m.pair[a / 2].ways | m.pair[b / 2].ways) & Out) continue;
			const uint32_t x = m.v[a / 2][a % 2].cluster;
			if (x && x == m.v[b / 2][b % 2].cluster) return false;
		}
		return true;
	}
	// Every entry to what its partner held. Looks at all of them before it writes the first.
	enum Outcome { Done, Changed, Card };
	Outcome apply(bool cutOff) {
		for (int pass = 0; pass < 2; pass++) for (unsigned n = 0; n < m.count * 2u; n++) {
			const uint32_t s = m.sector[n / 2][n % 2];
			bool before = m.pair[n / 2].ways & Out; // or this sector was done with an earlier entry
			for (unsigned k = 0; k < n; k++) before |= m.sector[k / 2][k % 2] == s && !(m.pair[k / 2].ways & Out);
			if (before) continue;
			if (!card.holds(s)) return Changed;     // the mark came here from a larger card
			const uint8_t *now = card.sector(s);
			if (!now) return Card;
			memcpy(buffer, now, kSector);
			bool other = false;
			for (unsigned k = n; k < m.count * 2u; k++) {
				if (m.sector[k / 2][k % 2] != s || m.pair[k / 2].ways & Out) continue;
				uint8_t *e = buffer + m.index[k / 2][k % 2] * 32;
				const Value to = m.v[k / 2][!(k % 2)];
				if (!known(e, m.v[k / 2], cutOff)) return Changed;
				if (!same(valueAt(e), to)) { valuePut(e, to); other = true; }
			}
			if (pass && other && !card.put(s, buffer)) return Card;
		}
		return Done;
	}
	// A computer was at the files while a change stood half-way: some names hold what nobody here knows. Porchlight is to be live then, with what it still has, and
	// never a mixture: each pair that nobody touched goes home. Of a pair that was touched, both names may have led to the same clusters: the one that was replaced gave
	// them away, and the kept one would still lead to them. So it lets go of them, and nobody frees them: some room is lost, no file is. Setup puts that one back.
	bool homeward(void) {
		const unsigned ours = m.live == Twilight ? 0 : 1;       // which of the two values was Porchlight's file
		for (unsigned f = 0; f < m.count; f++) {
			if (m.pair[f].ways & Out) continue;
			Place at[2]; Value is[2]{}; bool there[2], intact = true;
			for (unsigned p = 0; p < 2; p++) {
				uint8_t e[32] = {1};
				there[p] = card.find(p ? m.pair[f].other : m.pair[f].live, &at[p], &is[p]);
				valuePut(e, is[p]);
				intact = intact && there[p] && known(e, m.v[f], true);
			}
			if (card.unread()) return false;
			if (intact && card.sound(m.v[f][ours])) {
				Value theirs = m.v[f][!ours];
				if (!card.sound(theirs)) theirs.cluster = theirs.size = 0;
				if (card.unread()) return false;
				for (unsigned p = 0; p < 2; p++) {
					const Value to = p ? theirs : m.v[f][ours];
					const uint8_t *b = card.sector(at[p].sector);
					if (!b) return false;
					memcpy(buffer, b, kSector);
					valuePut(buffer + at[p].index * 32, to);
					if (!same(is[p], to) && !card.put(at[p].sector, buffer)) return false;
				}
				continue;
			}
			if (card.unread()) return false;
			if (there[1] && card.firstOf(is[1]) && !(intact && card.firstOf(is[0]) != card.firstOf(is[1])) && !card.letGo(at[1], false, buffer)) return false;
		}
		return true;
	}
	bool finish(bool cutOff) {
		Outcome o = apply(cutOff);
		for (int tries = 0; o == Card && tries < 3; tries++) o = apply(true);
		if (o == Changed) { if (homeward()) m.live = m.wanted = Porchlight; else o = Card; }
		if (o == Card) return false;            // the mark still says "moving": the next start goes on
		m.moving = 0; m.said = o == Changed ? Meddled : Fine;
		return save() && o == Done;
	}

public:
	Mark m;
	explicit Sides(Volume &v) : card(v) { markNew(&m); }

	bool open(void) {
		Place p; Value v;
		if (!card.find(kFile, &p, &v) || v.size < kBytes || !card.chained(v)) return false;
		bool there = true;
		for (unsigned i = 0; i < 2; i++) for (unsigned k = 0; k < kLong; k++) there = (slot[i][k] = card.sectorAt(v, i * kSecondAt + k * kSector)) && there;
		return there;
	}
	// False: neither place holds a whole mark, or one cannot be read (card.unread())
	bool load(void) {
		bool any = false;
		static Mark n;
		for (int i = 0; i < 2; i++) {
			for (unsigned k = 0; k < kLong; k++) { const uint8_t *b = card.sector(slot[i][k]); if (!b) return markNew(&m), false; memcpy((uint8_t *)&n + k * kSector, b, kSector); }
			if (!markWhole(&n) || (any && (int32_t)(n.seq - m.seq) <= 0)) continue;
			m = n; newest = i; any = true;
		}
		if (!any) markNew(&m);
		return any;
	}
	bool saved(void) const { return sure; }
	// The menu, where load() found no mark: nothing but what it made itself may stand there, or somebody else's file would be written over
	bool blank(void) {
		for (unsigned i = 0; i < 2; i++) for (unsigned k = 0; k < kLong; k++) {
			const uint8_t *b = card.sector(slot[i][k]);
			if (!b) return false;
			if (!k && !memcmp(b, kSign, sizeof kSign)) break;       // one that was cut off
			for (unsigned n = 0; n < kSector; n++) if (b[n]) return false;
		}
		return true;
	}
	// Before start(), unless a change stands half-way. The power went while the menu made one of these files: its name may be on the card and the file table not, and
	// then it leads to clusters that count as free (porchSwitch.h, mend). Whoever is given them next would lose them with this name, so it becomes an empty file.
	bool mended(void) {
		for (const char *path : {kFile, kOtherSettings, kEntry}) {
			Place p; Value v;
			if (card.find(path, &p, &v) && (v.size || card.firstOf(v)) && !(path == kOtherSettings ? card.sound(v) : card.chained(v)) && !card.unread() && !card.letGo(p, false, buffer)) return false;
			if (card.unread()) return false;
		}
		return true;
	}
	uint32_t byteAt(uint32_t sector) const { for (unsigned i = 0; i < 2; i++) for (unsigned k = 0; k < kLong; k++) if (sector && slot[i][k] == sector) return i * kSecondAt + k * kSector; return ~0u; }   // as in Switch
	bool halfWay(void) const { return m.moving; }
	bool twilight(void) const { return m.live == Twilight; }

	// The starter's whole part, before it opens anything; only after load() said yes. home: Porchlight is asked for, by L+R at power-on or by its own name in the
	// other menu. True: the files have changed places.
	bool start(bool home) {
		if (m.moving) return finish(true);
		if (home && m.wanted != Porchlight) { m.wanted = Porchlight; if (m.live == Porchlight) return save(), false; }      // asked for the other one, then thought better of it
		if (m.wanted == m.live) return false;
		if (!whole()) return !card.unread() && refuse(NotWhole);
		m.live = m.wanted; m.moving = 1; m.said = Fine;
		return save() && finish(false);
	}
	// The menu: at the next start the other one.
	bool ask(Side to) {
		if (m.moving) return false;
		m.wanted = to;
		if (save()) return true;
		m.wanted = m.live; return false;
	}
};

} // namespace PorchSides
