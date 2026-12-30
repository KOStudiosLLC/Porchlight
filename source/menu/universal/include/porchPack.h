#pragma once
// porchPack.h - what an update of Porchlight looks like. The same file is copied onto a card by hand or fetched in pieces from a plain web page.
//
//   Head     1024 bytes, signed. A copy of it alone is what a DSi asks for to learn whether there is something new.
//   List     which files the version is made of, and every file as a row of pieces: ours, not ours, or filled with one value. Its sum is in the head.
//   Data     our pieces, each once.
//   Text     what is new, of this version and those before it (porchNews.h). Its sum is in the head. An update without it, or with a wrong one, goes in all the same.
//
// Head and list together are the version's "version.lst": it lies on the card beside the version that runs, and says what is where in its files. So
// nothing has to be known about the insides of a program here: a piece the new version wants is looked for by its sum among the pieces on the card.
// Pieces that are not ours are never in an update. They come from the running version's files, or from the person's own official ones.
#include <cstdint>
#include <cstring>

namespace PorchPack {

#if defined(__arm__)
#define PORCH_ARM_CODE __attribute__((target("arm"), noinline))
#else
#define PORCH_ARM_CODE
#endif
struct Sha256 {
	uint32_t h[8]; uint64_t n; uint8_t part[64];
	Sha256() { begin(); }
	void begin(void) {
		static const uint32_t a[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
		memcpy(h, a, sizeof h); n = 0;
	}
	void add(const void *data, uint32_t size) {
		const uint8_t *p = (const uint8_t *)data;
		uint32_t have = (uint32_t)n & 63; n += size;
		if (have) {
			const uint32_t k = size < 64 - have ? size : 64 - have;
			memcpy(part + have, p, k); p += k; size -= k; have += k;
			if (have < 64) return;
			block(part);
		}
		for (; size >= 64; p += 64, size -= 64) block(p);
		memcpy(part, p, size);
	}
	void end(uint8_t out[32]) {
		const uint64_t bits = n * 8; const uint8_t one = 0x80, zero[64] = {};
		add(&one, 1); add(zero, (uint32_t)(120 - (n & 63)) & 63);
		uint8_t l[8]; for (int i = 0; i < 8; i++) l[i] = (uint8_t)(bits >> (56 - 8 * i));
		add(l, 8);
		for (int i = 0; i < 32; i++) out[i] = (uint8_t)(h[i >> 2] >> (24 - 8 * (i & 3)));
	}
	static void of(const void *p, uint32_t size, uint8_t out[32]) { Sha256 s; s.add(p, size); s.end(out); }
private:
	// Most of an update's time goes by in here. In thumb code, which the menu is made of, nothing can be turned on the way: ARM code, and eight rounds in one
	// so that no letter has to move.
	PORCH_ARM_CODE void block(const uint8_t *p) {
		static const uint32_t K[64] = {
			0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
			0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
			0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
			0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
		uint32_t w[16], a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], k = h[7];
		for (int i = 0; i < 16; i++, p += 4) w[i] = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
#define PORCH_TURN(x, n) ((x) >> (n) | (x) << (32 - (n)))
#define PORCH_ROUND(a, b, c, d, e, f, g, k, j) \
			k += (PORCH_TURN(e, 6) ^ PORCH_TURN(e, 11) ^ PORCH_TURN(e, 25)) + (g ^ (e & (f ^ g))) + K[i + j] + w[(i & 15) + j]; \
			d += k; k += (PORCH_TURN(a, 2) ^ PORCH_TURN(a, 13) ^ PORCH_TURN(a, 22)) + ((a & b) | (c & (a | b)));
		for (int i = 0; i < 64; i += 8) {
			if (i && !(i & 15)) for (int j = 0; j < 16; j++) {
				const uint32_t s = w[(j + 1) & 15], t = w[(j + 14) & 15];
				w[j] += (PORCH_TURN(s, 7) ^ PORCH_TURN(s, 18) ^ s >> 3) + w[(j + 9) & 15] + (PORCH_TURN(t, 17) ^ PORCH_TURN(t, 19) ^ t >> 10);
			}
			PORCH_ROUND(a, b, c, d, e, f, g, k, 0) PORCH_ROUND(k, a, b, c, d, e, f, g, 1) PORCH_ROUND(g, k, a, b, c, d, e, f, 2) PORCH_ROUND(f, g, k, a, b, c, d, e, 3)
			PORCH_ROUND(e, f, g, k, a, b, c, d, 4) PORCH_ROUND(d, e, f, g, k, a, b, c, 5) PORCH_ROUND(c, d, e, f, g, k, a, b, 6) PORCH_ROUND(b, c, d, e, f, g, k, a, 7)
		}
#undef PORCH_ROUND
#undef PORCH_TURN
		h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += k;
	}
};

constexpr uint32_t kHeadBytes = 1024, kSignedBytes = 960, kFormat = 1, kRowsPerFile = 20000, kMostTextBytes = 32768 - 64;
struct Head {
	uint8_t magic[8];               // "PORCHUP1"
	uint32_t format;                // what the DSi has to understand; a higher one needs Setup on a computer
	uint32_t number;                // 1, 2, 3 ... : a version with a lower one, or the same, is never taken
	uint32_t starter;               // which BOOT.NDS it needs at least (porchSwitch.h kVersion)
	uint32_t listBytes, dataBytes;  // the list begins behind the head, the data behind the list
	uint8_t test, spare0[3];        // 1: signed with the test key. A release knows no such key
	char version[16];               // "0.2"
	char base[48];                  // the official version its pieces are from, for a sentence
	uint8_t listSum[32];
	char news[3][128];              // three sentences, UTF-8
	uint32_t textBytes;             // of the text behind the data; 0: none
	uint8_t textSum[32];
	uint8_t spare[412];
	uint8_t signature[64];          // Ed25519 over the 960 bytes before it
};
static_assert(sizeof(Head) == kHeadBytes, "head");
constexpr char kHeadMagic[9] = "PORCHUP1", kListMagic[9] = "PORCHLS1";

struct ListHead { uint8_t magic[8]; uint32_t files, officials, rows, spare; };
struct Official { char path[60]; uint32_t bytes; uint8_t sum[32]; };                    // from the card's root, "/_nds/..."; or the same below the kept ones
struct File { char path[60]; uint32_t bytes; uint8_t sum[32]; uint32_t firstRow, rows; uint8_t place, kind, spare[2]; };        // place: which name it is in mark.bin, for ever. 0 is version.lst itself
enum From : uint8_t { Ours = 0, Fill = 1, OnlyThere = 2, FromOfficial = 16 };           // OnlyThere: not ours and made by Setup; only a version that has it can hand it on
struct Row {
	uint8_t sum[16];                // the first half of its SHA-256
	uint32_t is;                    // length (up to 64 KB) | from << 24
	uint32_t where;                 // Ours: in the data. FromOfficial + n: in the n-th official file. Fill: the value
	uint32_t length(void) const { return is & 0xFFFFFF; }
	uint8_t from(void) const { return (uint8_t)(is >> 24); }
};
static_assert(sizeof(ListHead) == 24 && sizeof(Official) == 96 && sizeof(File) == 108 && sizeof(Row) == 24, "list");
constexpr uint32_t kPieceBytes = 65536, kMostListBytes = 512 * 1024;

inline bool word(const char *s, unsigned size) { for (unsigned i = 0; i < size; i++) if (!s[i]) return i > 0; return false; }
// The head alone: right kind, right words. Not: signed.
inline bool sane(const Head &h) {
	if (memcmp(h.magic, kHeadMagic, 8) || !h.number || !word(h.version, sizeof h.version) || !word(h.base, sizeof h.base)) return false;
	for (auto &n : h.news) if (n[sizeof n - 1]) return false;
	return h.listBytes >= sizeof(ListHead) && h.listBytes <= kMostListBytes && h.dataBytes < 0x10000000;          // a text that is too long is not asked for, that is all: a later version may have more to say
}

} // namespace PorchPack
