// What is heard: a theme's music and its start (sound.cpp loadStream, tool/adpcm-xq.c), the music packs, a theme's effects and a
// game's own clip (gameSfx.cpp). The file: kind, second kind, two bytes for nothing, then the sound.
// bits: 32
// sources: romsel_dsimenutheme/arm9/source/tool/adpcm-xq.c romsel_dsimenutheme/arm9/source/tool/adpcm-lib.c
// include: romsel_dsimenutheme/arm9/source romsel_dsimenutheme/arm9/include universal/include
// cut: romsel_dsimenutheme/arm9/source/sound.cpp musicKind noMusic SoundControl::loadStream SoundControl::firstPiece populateSfxBankTable SoundControl::reloadSfxData
// cut: romsel_dsimenutheme/arm9/source/gameSfx.cpp ringUsed readBudget noteSourceWrap sourceAtEnd closeClip readWavHeader openCandidate stageRead nextSrcSample refill
#include "card.h"
#include <algorithm>
#include <memory>
#include <nds.h>
#include "graphics/themefilenames.h"
#include "tool/adpcm-xq.h"
#include "navStepLoud.h"
int folderClickLoud = NavStepLoud::Least;
#include "common/twlmenusettings.h"
ThemeFilenames::ThemeFilenames() : _uiDirectory("sd:/theme") {}
TWLSettings::TWLSettings() {}
static void music(int n) { ms().dsiMusic = decltype(TWLSettings::dsiMusic)(n); }
static struct Machine { bool isRunFromSD() { return true; } } machine;
#define sys() machine
#define logPrint(...) ((void)0)
#define HG_GUEST_VALUE(menu, home) (menu)
#define HG_SFX_RATE(menu, home) (menu)
extern "C" { bool fadeType, showProgressIcon, showProgressBar; int progressBarLength; }
off_t getFileSize(const char *path) { struct stat st; return stat(path, &st) ? 0 : st.st_size; }
static void clearText(bool) {} static void updateText(bool) {} void displayNowLoading() {}
#define printLarge(...) ((void)0)
#define STR_PREPARING_MUSIC ""

// The music's two buffers, and the sound chip's words.
typedef u32 mm_word; typedef u32 mm_stream_formats;
struct mm_stream { mm_word sampling_rate, buffer_length; mm_word (*callback)(mm_word, void *, mm_stream_formats); mm_word format, timer; bool manual; };
struct mm_sound_effect { struct { mm_word id; }; int rate; int handle; int volume, panning; };
enum { MM_STREAM_8BIT_MONO, MM_STREAM_8BIT_STEREO, MM_STREAM_16BIT_MONO, MM_STREAM_16BIT_STEREO, MM_TIMER0 = 0 };
#define STREAMING_BUF_LENGTH 96000
static s16 *play_stream_buf, *fill_stream_buf;
static bool alloc_streaming_buf() { if (!play_stream_buf) { play_stream_buf = (s16 *)std::malloc(STREAMING_BUF_LENGTH * 2); fill_stream_buf = (s16 *)std::malloc(STREAMING_BUF_LENGTH * 2); } return true; }
static void resetStreamSettings() {}
static void *toncset(void *p, int v, u32 n) { return memset(p, v, n); }
static mm_word on_stream_request(mm_word n, void *, mm_stream_formats) { return n; }
static FILE *stream_source, *stream_start_source; static u32 seekPos;
struct SoundControl {
	void loadStream(bool prepMsg); void firstPiece(s32 most); void reloadSfxData(); void banksNow() {}
	mm_stream stream; bool due = false, loopingPoint = false, sfxDataLoaded = false; static constexpr s32 FirstAll = 2 * 96000; s32 firstAt = FirstAll;
	mm_sound_effect snd_launch, snd_select, snd_stop, snd_wrong, snd_back, snd_switch, mus_startup;
} sound;
enum { SFX_STARTUP, SFX_WRONG, SFX_LAUNCH, SFX_STOP, SFX_SWITCH, SFX_SELECT, SFX_BACK, SFX_MENU, MSL_NSONGS = 0, MSL_NSAMPS = 7 };
static mm_word SOUNDBANK[MSL_NSAMPS]; static int launchOwn; static char *SFX_DATA;
static void armDCacheFlush(const volatile void *, u32) {}
#include "cut/musicKind.inc"

// A clip, in the ring the mixer empties.
#define GAMESFX_ASSUMED_RAW_RATE 16000
#define GAMESFX_READ_MIN 256
#define GAMESFX_READ_MAX 4096
#define GAMESFX_BUF_LENGTH 16384
struct CardRun { bool armed; };
static CardRun clipRun; static void cardRunClose(CardRun *) {} static bool cardRunOpen(CardRun *, const char *, FILE *) { return false; }
static s16 ring[GAMESFX_BUF_LENGTH], *gamesfx_buf = ring; static volatile s32 gamesfx_fill_ptr, gamesfx_play_ptr;
static FILE *clipFile; static char clipKey[192]; static u32 dataStart, dataEnd, srcRate, outRate = 16000, clipPos, clipPhysEnd, clipDataBytes, resampStep = 65536, resampAcc;
static bool sourceEof, loopClip, srcStalled; static s16 resampPrev, resampNext, stage[512]; static int stageLen, stagePos; static u32 statRefills, statDelivered, statLoopStart, statLoopLen, statStalls;
static char gamePreviewBucket(const char *) { return 'A'; }
static u32 clipTell() { return ftell(clipFile); }
static void clipSeek(u32 at) { clipPos = at; fseek(clipFile, at, SEEK_SET); }
static u32 clipRead(void *to, u32 n) { const u32 got = fread(to, 1, n, clipFile); clipPos += got; return got; }
#include "cut/ringUsed.inc"

using Card::Bytes;
const unsigned headerBytes = 4 + 64;
static std::string wav(int kind, int channels, int bits, u32 rate, int block, const std::string &sound, bool list = false) {
	Bytes b, f; f.u16(kind).u16(channels).u32(rate).u32(rate * block).u16(block).u16(bits);
	if (kind == 0x11) f.u16(2).u16((block - 4 * channels) * (channels ^ 3) + 1);
	b.text("RIFF").u32(4 + 8 + f.size() + 8 + sound.size()).text("WAVEfmt ").u32(f.size()).append(f);
	if (list) b.text("LIST").u32(6).text("INFOab");
	if (kind == 0x11) b.text("fact").u32(4).u32(1000);
	return b.text("data").u32(sound.size()) + sound;
}
static std::string packedSound(int channels, int block, int blocks) {
	std::string s; for (int i = 0; i < blocks; ++i) { Bytes one; for (int c = 0; c < channels; ++c) one.u16(i * 99).u8(i % 89).u8(0); one.pattern(block - 4 * channels); s += one; } return s;
}
void seeds(const Add &add) {
	const auto file = [&](int kind, int second, const std::string &s) { add(std::string{char(kind), char(second), 0, 0} + s); };
	const std::string plain = wav(1, 1, 16, 32000, 2, Bytes().pattern(9000));
	file(0, 0, plain); file(0, 1, wav(1, 2, 8, 16000, 2, Bytes().pattern(5000))); file(0, 2, plain);
	file(0, 0, wav(0x11, 1, 4, 22050, 256, packedSound(1, 256, 5))); file(0, 1, wav(0x11, 2, 4, 32000, 512, packedSound(2, 512, 3), true)); file(0, 0, wav(0x11, 1, 4, 22050, 256, packedSound(1, 256, 3).substr(0, 600)));
	file(1, 0, plain); file(1, 1, plain); file(2, 0, plain);
	Bytes bank; bank.u16(MSL_NSAMPS).u16(0).u32(0).u32(0); for (int i = 0; i < MSL_NSAMPS; ++i) bank.u32(40 + i * 40); for (int i = 0; i < MSL_NSAMPS; ++i) bank.u32(32).u32(0).pattern(32);
	file(3, 0, bank);
	for (int second : {0, 1, 2}) file(4, second, plain); file(4, 1, wav(1, 1, 16, 16000, 2, Bytes().pattern(600), true)); file(4, 4, Bytes().pattern(3000));
}
static void heard(const char *path) {
	sound.firstAt = SoundControl::FirstAll;
	sound.loadStream(true);
	Card::must(!showProgressBar && !showProgressIcon, "the bar of a conversion that is over");
	if (stream_source) {
		Card::must(sound.stream.sampling_rate >= 4000 && sound.stream.sampling_rate <= 48000, "music of a speed the mixer does not play");
		Card::must(sound.firstAt == SoundControl::FirstAll, "the music's first piece is not whole");
		fclose(stream_source);
	}
	if (stream_start_source) fclose(stream_start_source);
	stream_source = stream_start_source = nullptr;
}
void one(const uint8_t *data, size_t size) {
	if (size < 4) return;
	const int kind = data[0] % 5, second = data[1];
	const char *const rest = (const char *)data + 4; const size_t n = size - 4;
	static const std::string own = wav(1, 1, 16, 16000, 2, Bytes().pattern(4000));
	static bool made; if (!made) { made = true; Card::put(TFN_DEFAULT_SOUND_BG, own); Card::folder("sd:/theme/sound/x"); Card::folder(TFN_SYSTEM_SOUND_ADDON_DIRECTORY "/x"); }
	switch (kind) {
	case 0: {                               // a theme's own, with a start part or without
		music(3); ms().theme = TWLSettings::EThemeDSi;
		const std::string music = TFN_SOUND_BG, start = TFN_START_SOUND_BG;
		if (second & 2) mkdir(music.c_str(), 0777); else Card::put(music, rest, n);
		if (second & 1) Card::put(start, rest, n);
		heard(music.c_str());
		if (second & 2) rmdir(music.c_str()); else unlink(music.c_str());
		if (second & 1) unlink(start.c_str());
		for (const std::string &c : {std::string(TFN_SOUND_BG_CACHE), std::string(TFN_START_SOUND_BG_CACHE)}) {
			struct stat st; if (stat(c.c_str(), &st) == 0) { Card::must(st.st_size > 0 && st.st_size <= n * 8, "what was unpacked is no music"); unlink(c.c_str()); }
		}
		break; }
	case 1:                                 // the shop's music out of a pack
		music(2); Card::put(TFN_SHOP_LOOP_SOUND_BG, rest, n); if (second & 1) Card::put(TFN_SHOP_START_SOUND_BG, rest, n);
		heard(TFN_SHOP_LOOP_SOUND_BG); unlink(TFN_SHOP_LOOP_SOUND_BG); if (second & 1) unlink(TFN_SHOP_START_SOUND_BG);
		break;
	case 2: music(1); Card::put(TFN_DEFAULT_SOUND_BG, rest, n); heard(TFN_DEFAULT_SOUND_BG); Card::put(TFN_DEFAULT_SOUND_BG, own); break;
	case 3: {                               // the theme's effects
		music(3); const std::string bank = TFN_SOUND_EFFECTBANK; Card::put(bank, rest, n);
		memset(SOUNDBANK, 0, sizeof SOUNDBANK); SFX_DATA = nullptr;
		sound.reloadSfxData();
		if (SFX_DATA) for (mm_word at : SOUNDBANK) { Card::must(at >= (u32)SFX_DATA && at + 8 <= (u32)SFX_DATA + n, "an effect outside its file"); Card::touch((void *)at, 8 + *(u32 *)at); }
		delete[] SFX_DATA; SFX_DATA = nullptr; unlink(bank.c_str());
		break; }
	case 4: {                               // a game's own clip, played for some seconds
		const char *const ending = second & 4 ? ".raw" : ".wav";
		Card::put(std::string("sd:/clips/A/Game") + ending, rest, n);
		loopClip = second & 1; outRate = second & 2 ? 32000 : 16000; sourceEof = false; stageLen = stagePos = 0; gamesfx_fill_ptr = gamesfx_play_ptr = 0; resampAcc = 65536; resampPrev = resampNext = 0; statDelivered = statStalls = 0;
		if (openCandidate("sd:/clips", "Game", ending)) {
			resampStep = (u32)(((u64)srcRate << 16) / outRate);
			for (int i = 0; i < 40; ++i) { refill(); Card::must(gamesfx_fill_ptr >= 0 && gamesfx_fill_ptr < GAMESFX_BUF_LENGTH, "outside the ring"); gamesfx_play_ptr = gamesfx_fill_ptr; }
			Card::must(sourceEof || (loopClip ? statDelivered > 2000 : statStalls < 30), "a clip that waits for ever");
			closeClip();
		}
		break; }
	}
}
