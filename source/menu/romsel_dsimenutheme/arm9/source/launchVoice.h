#pragma once
// THE THEME'S LAUNCH VOICE AS IT GOES INTO THE LOADER: the sound hardware plays it once, by itself, out of memory that the boot helper leaves
// alone (its words keepFrom and keepTo) and the loader's first program does not use. Every start has it: the menu's (sound.cpp, launchStays),
// one after Home's restart, whose menu nobody sees (launchAlone), and Home's own (homeGuest/homeStart.cpp).
#include <nds/ndstypes.h>
#include <stdio.h>
namespace LaunchVoice {
constexpr u32 RoomFrom = 0x02F98000, RoomTo = 0x02FF4000;   // below it lies the in-game menu, 0x02F88000; above, what outlives every start
constexpr int Rings = 90, Falls = 20;               // refreshes from its start: a longer sound ends softly by then
struct Sample { u32 size, version, loop, words; u8 format, repeat; u16 rate; u32 point; };   // as maxmod's banks have it, before the samples
static_assert(sizeof(Sample) == 24);
inline u32 hz(const Sample &s) { return s.rate * 32; }   // as the hardware has it, 1024 = 32768
// The bytes that are kept, 0 for a sound that cannot be: a loop would never end. cut: it was longer, and `s` is as long as what is left.
inline u32 kept(Sample &s, bool &cut) {
	cut = false;
	if (s.repeat != 2 || s.format > 2 || !s.rate || s.words > 0x100000) return 0;
	const u32 bytes = s.words * 4, most = (hz(s) * Rings / 60 * (s.format == 1 ? 2 : 1)) & ~3;
	if (s.format == 2) return bytes > hz(s) / 2 * Rings / 60 ? 0 : bytes;
	if (bytes <= most) return bytes;
	cut = true;
	s.words = most / 4;
	return most;
}
inline void fall(void *samples, const Sample &s) {
	const int wide = s.format == 1 ? 2 : 1, n = s.words * 4 / wide, falls = hz(s) * Falls / 60;
	for (int i = 0; i < falls && i < n; ++i) {
		const int left = i * 256 / falls, level = left * left >> 8;    // from the end back
		if (wide == 2) { s16 *const x = (s16 *)samples + n - 1 - i; *x = *x * level >> 8; }
		else { s8 *const x = (s8 *)samples + n - 1 - i; *x = *x * level >> 8; }
	}
}
// The same for the samples from `at` on, of `all`.
inline void fallsBy(s16 *samples, u32 at, u32 count, u32 all, u32 hz) {
	const int falls = hz * Falls / 60;
	for (u32 i = 0; i < count; ++i) {
		const int back = int(all - 1 - (at + i)); if (back >= falls) continue;
		const int left = back * 256 / falls, level = left * left >> 8;
		samples[i] = samples[i] * level >> 8;
	}
}
}
FILE *launchVoiceOpen(LaunchVoice::Sample &s);   // the bank of the theme's effects, standing at the launch sound's samples (sound.cpp); null: none
