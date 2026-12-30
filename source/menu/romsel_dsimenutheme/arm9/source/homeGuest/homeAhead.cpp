#include "homeAhead.h"
#if defined(HOME_GUEST) && defined(HOME_GUEST_HW)
#include <algorithm>
#include <cstdio>
#include "gameCase.h"
#include "gamePreview.h"
#include "gameWait.h"
#include "homeGuestRuntime.h"
#include "homeStartGo.h"
#include "menuHome.h"
#include "navAdpcm.h"
#include <malloc.h>
#include <unistd.h>
extern "C" char *fake_heap_end;

namespace {
constexpr u32 Piece = 16384;     // a quarter of a picture's time at a console's card
const char *scene;               // the loader whose waiting scene is still to be read; null: none

bool hops;                       // the held game stays open and is written away first
bool own;                        // this start is Home's own, not the console's restart

// The theme's launch voice. After a Close it lies where it can ring on through the next start (keeps). Else it is in Home's own memory, taken
// only where the ending's pictures and the start's other pieces have theirs; if not while they are painted, then after them.
constexpr u32 Leaves = 128 * 1024;
FILE *voiceFile; u8 *voiceRoom; u32 voiceBytes, voiceGot, voiceSkew; bool voiceHop, voiceCut, voiceMay, voiceRang, voiceAsked, voiceKeeps, voiceGoes; LaunchVoice::Sample voiceIs;
// Where all of it finds no place, for Home's memory reaches up there, it is written in the sound chip's own 4-bit format, a quarter as long: for that one
// there always is (hgStartup.c, HG_VOICE_KEEPS). What is read of it goes through here.
struct Four { s16 *in; u32 room, made, all; NavAdpcmMaker maker; } four;
// What the heap hands out ends at `to`, for as long as the voice lies above; 0: where it did.
bool heapEnds(u32 to) {
	static char *whole;
	if (!hgHeapEndsAt(to)) return false;
	if (whole) fake_heap_end = whole;
	whole = nullptr;
	if (to && to < (u32)fake_heap_end) { whole = fake_heap_end; fake_heap_end = (char *)to; }
	return true;
}
bool voiceEnd(bool whole) {
	if (voiceFile) fclose(voiceFile);
	voiceFile = nullptr;
	if (!whole) {
		if (voiceHop) { u32 no; hgSdHop(HGA_SD_HOP_VOICE, 0, nullptr, 0, &no); } if (voiceGoes) homeSoundStays(); else if (voiceRang && !voiceHop) homeSoundVoiceStop();
		if (voiceKeeps) heapEnds(0); else free(voiceRoom);
		free(four.in); four = {};
		voiceRoom = nullptr; voiceRang = voiceGoes = voiceKeeps = voiceHop = false;
	}
	return false;
}
// In a piece the loader lends, above all that Home has in use, and where the next start uses nothing before the sound is over (launchVoice.h).
u8 *keeps(u32 bytes) {
	if (!VOICE_AT_CLICK) return nullptr;   // the way before: it lies in Home's own memory and rings when the next start has the sound hardware
	const HomeGuestBoot *b = hgBoot();
	if (!homeMenuStayed() && !hops) return nullptr;
	for (u32 i = 0; i < b->lentCount && i < HGA_LENT_MAX; ++i) {
		const u32 to = homeStartRoom(bytes, b->lent[i].end), from = to - ((bytes + 31) & ~31);
		if (!to || from < b->lent[i].start || from >= to) continue;
		if ((!b->lend || ((HomeGuestLend)b->lend)(to) >= to) && heapEnds(from)) return (u8 *)from;
	}
	return nullptr;
}
bool fourTakes() {
	if (voiceIs.format != 1 || !voiceBytes) return false;
	const u32 all = voiceBytes / 2 & ~7;
	for (four.room = 8192; four.room >= 1024; four.room /= 2) if ((four.in = (s16 *)memalign(32, four.room + 32))) break;
	if (!four.in) return false;
	voiceRoom = keeps(4 + all / 2);
	if (!voiceRoom) { free(four.in); four = {}; return false; }
	four.all = all; four.made = 0; voiceSkew = 0; voiceKeeps = true;
	return true;
}
// A piece of it: read, let fall where it was cut, and written.
__attribute__((target("arm"), optimize("O2"))) bool fourStep(u32 most) {
	const u32 at = ftell(voiceFile), skew = at & 31, left = (four.all - four.made) * 2;
	const u32 want = std::min({left, most, four.room}) & ~15;       // eight samples make a word
	s16 *const in = (s16 *)((u8 *)four.in + skew);                  // the card's sectors on cache lines
	if (!want || fread(in, 1, want, voiceFile) != want) return voiceEnd(false);
	const u32 n = want / 2;
	if (voiceCut) LaunchVoice::fallsBy(in, four.made, n, four.all, LaunchVoice::hz(voiceIs));
	if (!four.made) *(u32 *)voiceRoom = NavAdpcmMaker::begin(four.maker, in, n);
	NavAdpcmMaker m = four.maker;
	u32 *to = (u32 *)(voiceRoom + 4) + four.made / 8;
	for (u32 i = 0; i < n; i += 8) { u32 w = 0; for (int k = 0; k < 32; k += 4) w |= m.put(in[i + k / 4]) << k; *to++ = w; }
	four.maker = m; four.made += n;
	if (four.made < four.all) return true;
	voiceIs.format = 2; voiceIs.words = 1 + four.all / 8; voiceGot = voiceBytes = voiceIs.words * 4;
	free(four.in); four = {};
	return voiceEnd(true);
}
void voiceBegin() {
	voiceEnd(false); voiceAsked = true;
	voiceFile = launchVoiceOpen(voiceIs);
	if (!voiceFile) return;
	voiceBytes = LaunchVoice::kept(voiceIs, voiceCut); voiceGot = 0; voiceSkew = ftell(voiceFile) & 31;   // the card's sectors on cache lines
	if (!voiceBytes) voiceEnd(false);
}
bool voiceStep(u32 most = Piece) {
	if (!voiceFile) return false;
	if (!voiceRoom) {
		voiceRoom = keeps(voiceSkew + voiceBytes); voiceKeeps = voiceRoom;
		// (The held game stays: it rings there or not at all. Home's own mixer and the next start are both busy with that game when the voice would sound.)
		if (!voiceRoom && !fourTakes() && hops) return false;
	}
	if (four.in) return fourStep(most / 2);
	if (!voiceRoom) {
		const auto info = mallinfo(); const u32 top = (u32)sbrk(0), last = (u32)fake_heap_end;
		if (info.fordblks + (last > top ? last - top : 0) < voiceBytes + Leaves) return false;   // not now
		voiceRoom = (u8 *)memalign(32, voiceSkew + voiceBytes);
		if (!voiceRoom) return false;
	}
	u8 *const to = voiceRoom + voiceSkew;
	const u32 piece = voiceBytes - voiceGot < most ? voiceBytes - voiceGot : most;
	if (fread(to + voiceGot, 1, piece, voiceFile) != piece) return voiceEnd(false);
	if ((voiceGot += piece) < voiceBytes) return true;
	if (voiceCut) LaunchVoice::fall(to, voiceIs);
	return voiceEnd(true);
}
}

// After a Close the voice stays for the next start, whichever game that is: it is the theme's. One that has rung is read again.
void homeAheadHops() { hops = true; }
bool homeAheadHopping() { return hops; }
void homeAheadDrop() { scene = nullptr; own = hops = false; if (!homeMenuStayed() || voiceRang) homeAheadGive(); }
void homeAheadGive() { scene = nullptr; voiceEnd(false); voiceAsked = false; }
bool homeAheadRests() {
	if (!homeMenuStayed() || gameCaseInDetails()) return false;   // what a game's page shows has the memory first
	if (!voiceFile) { if (voiceRoom || voiceAsked) return false; voiceBegin(); return true; }
	const u32 had = voiceGot + four.made;
	voiceStep(gamePreviewOwnsTopScreen() ? Piece / 2 : Piece);   // beside a clip less
	return !voiceFile || voiceGot + four.made != had;   // no memory for it now: the card was not used
}
const u8 *homeAheadVoice(LaunchVoice::Sample &s, u32 &bytes) {
	if (!voiceFile && !voiceRoom) voiceBegin();   // the start came without homeAheadBegin
	while (voiceStep()) { }
	if (voiceFile || !voiceRoom) return nullptr;
	s = voiceIs; bytes = voiceBytes;
	return voiceRoom + voiceSkew;
}
bool homeAheadRang() { return voiceRang; }
bool homeAheadAtClick() { return (own || (hops && voiceMay)) && voiceRoom && voiceKeeps; }
bool homeAheadGoes(unsigned click) {
	if (!homeAheadAtClick() || voiceFile || voiceRang) return false;
	const u8 *const at = voiceRoom + voiceSkew;
	DC_FlushRange(at, voiceBytes);
	if (hops) {          // its sound is still in the hardware
		alignas(32) static HgChannel7 c[2]; u32 no = 1;
		c[0] = {HG_VOICE7_RING & ~(3u << 29) | (u32)voiceIs.format << 29 | 127, (u32)at, 0x10000 - 0x1000000 / LaunchVoice::hz(voiceIs), voiceIs.words};
		// The held game's sound is noted down first; then the chip is nobody's, and both sound here at the click. (2: it is noted now.)
		if (hgSdHop(HGA_SD_HOP_VOICE, 2 | !own, c, sizeof(c), &no) && !no && homeSoundGoes(c[0], click)) return voiceRang = voiceHop = voiceGoes = true;
		voiceRang = voiceHop = hgSdHop(HGA_SD_HOP_VOICE, !own, c, sizeof(c), &no) && !no;
		return false;
	}
	voiceRang = voiceGoes = homeSoundGoes({HG_VOICE7_RING & ~(3u << 29) | (u32)voiceIs.format << 29 | 127, (u32)at, 0x10000 - 0x1000000 / LaunchVoice::hz(voiceIs), voiceIs.words}, click);
	return voiceGoes;
}
u32 homeAheadKeeps(u32 &from) { from = (u32)voiceRoom; return voiceGoes || voiceHop ? (from + voiceSkew + voiceBytes + 31) & ~31 : 0; }
bool homeAheadRings() { return (voiceMay || own) && (voiceFile || voiceRoom); }
static u32 voiceHas() { return voiceIs.format == 2 ? NavAdpcm::samples(voiceBytes) : voiceBytes / (voiceIs.format == 1 ? 2 : 1); }
constexpr int Behind = 22;  // what Home still takes from its scene's last picture to the restart: the colour goes over both screens (25 seen, Mini-Land Mayhem!)
int homeAheadLasts() { if (own || homeAheadAtClick()) return 0; const u32 hz = LaunchVoice::hz(voiceIs); return homeAheadRings() && hz ? std::max(0, int(voiceHas() * 60 / hz) + 1 - Behind) : 0; }
// In refreshes: a start that leaves less than Least to the voice has it later, as before; one that leaves too little for all of it lets it fall
// sooner.
void homeAheadRing(int left) {
	constexpr int Least = 45;
	if (left <= 0 && voiceFile && !own) voiceEnd(false);   // too late for it here, and the console's restart does not take it along
	if (own || voiceRang || homeAheadAtClick() || !voiceMay || voiceFile || !voiceRoom) return;   // Home's own start: at the click (homeAheadGoes), or the next start rings it. Here it would be cut off at the hand-over
	const u32 hz = LaunchVoice::hz(voiceIs), one = voiceIs.format == 1 ? 2 : 1, has = voiceHas();
	const u32 fits = (left + Behind) * hz / 60 & ~3u;   // whole words: it has fallen to nothing at its last sample
	u8 *const at = voiceRoom + voiceSkew;
	if (has > fits) {
		if (left + Behind < Least || voiceIs.format == 2) return;
		voiceIs.words = fits * one / 4;
		LaunchVoice::fall(at, voiceIs);
	}
	voiceRang = homeSoundVoice(at, std::min(has, fits), hz, voiceIs.format);
	if (!voiceRang && has > fits) voiceEnd(false);   // no sound here: the later place reads its own
}
void homeAheadBegin(const char *loader, bool ring) {
	if (!voiceFile && !voiceRoom) voiceBegin();
	voiceMay = ring; scene = hops ? nullptr : loader; own = loader;
}
bool homeAheadStep() {
	if (voiceStep()) return true;
	if (scene && !gameWaitPiece(scene)) scene = nullptr;
	return scene;
}
#endif
