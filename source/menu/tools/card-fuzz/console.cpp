// The console's own calls the readers use, as the BIOS and libnds do them.
#include "card.h"
#include <nds.h>
static PersonalDataShim g_person;
PersonalDataShim *PersonalData = &g_person;

// SWI 11h/12h: the length stands in the data itself; what `dst` has room for, nobody asks.
void decompress(const void *data, void *dst, DecompressType) {
	const u8 *in = static_cast<const u8 *>(data);
	u8 *out = static_cast<u8 *>(dst);
	const u32 length = in[1] | in[2] << 8 | in[3] << 16;
	in += 4;
	for (u32 at = 0; at < length;) {
		u8 bits = *in++;
		for (int i = 0; i < 8 && at < length; ++i, bits <<= 1) {
			if (!(bits & 0x80)) { out[at++] = *in++; continue; }
			const u8 a = *in++, b = *in++;
			const u32 back = ((a & 15) << 8 | b) + 1;
			Card::must(back <= at, "unpacking copies from in front of its own start");
			for (int n = (a >> 4) + 3; n > 0 && at < length; --n, ++at) out[at] = out[at - back];
		}
	}
}
extern "C" void tonccpy(void *dst, const void *src, unsigned size) { if (size) memcpy(dst, src, size); }
extern "C" void __toncset(void *dst, u32 fill, unsigned size) { for (unsigned i = 0; i < size; ++i) static_cast<u8 *>(dst)[i] = u8(fill >> (i & 3) * 8); }
extern "C" u16 *cardScreen(int which) { Card::Aside own; static u16 *const s[2] = {new u16[256 * 96](), new u16[256 * 96]()}; return s[which]; }
extern "C" u16 *cardPalette(int which) { Card::Aside own; static u16 *const p[2] = {new u16[256](), new u16[256]()}; return p[which]; }
extern "C" { bool cardDSi = true; }
