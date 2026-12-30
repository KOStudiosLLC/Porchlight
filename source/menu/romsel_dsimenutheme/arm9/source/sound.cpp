// Modern-toolchain note: access()/F_OK (standard newlib POSIX, confirmed
// present in sys/unistd.h) are no longer pulled in transitively here.
#include <unistd.h>
#include "sound.h"
#include "navThings.h"
#include "launchVoice.h"
#include "navStepLoud.h"
#include "homeSwitch.h"
#include "common/homeGuestFixed.h"
#include "navFx.h"
#include "common/powerTapReply.h"   // MENU_POWER_TAP_REPLY
#include "common/legacyFifoCompat.h"

#include "tool/adpcm-xq.h"

#include "graphics/themefilenames.h"
#include "graphics/ThemeConfig.h"
#include "common/twlmenusettings.h"
#include "common/systemdetails.h"
#include "common/logging.h"
#include "graphics/fontHandler.h"
#include "language.h"
#include "fileCopy.h"
#include "streamingaudio.h"
#include "gameSfx.h"
#include "graphics/launchCard.h"
#include "graphics/launchStill.h"
#ifdef LAUNCH_CARD
#include "common/nds_loader_arm9.h"   // launchKeepsMemory
extern "C" char *fake_heap_end;
#endif
#include "gamePreview.h"
#include "cardRun.h"
#include "startAir.h"
#include "navTrace.h"
#include "myDSiMode.h"
#include "string.h"
#include "common/tonccpy.h"
#include <algorithm>
#include <memory>
#include <new>
#include <cstring>
#include <sys/stat.h>

extern volatile u32 vblankCount;
extern "C" u32 themeAudioTicks(void) { return navTicks(); }

#ifdef HOME_GUEST
extern void homeSoundCue(unsigned);
extern void homeSoundCue(unsigned, int rate, int volume = 255);
#define HOME_CUE(...) homeSoundCue(__VA_ARGS__)
#else
#define HOME_CUE(...) ((void)0)
#endif
#define SFX_STARTUP		0
#define SFX_WRONG		1
#define SFX_LAUNCH		2
#define SFX_STOP		3
#define SFX_SWITCH		4
#define SFX_SELECT		5
#define SFX_BACK		6

#define MSL_NSONGS		0
#define MSL_NSAMPS		7
// The POWER-tap reply's three sounds follow the theme's seven in SOUNDBANK:
// their own menu bank (nitro:/sound/replyfx.bin), loaded once, never unloaded
// with the theme's (tools/power-reply/build_sounds.py).
#define REPLY_NSAMPS	3
// Keep the reply's slots reserved even when its compile-time switch is off.
#define FX_NSAMPS 7
#define FX_FIRST (MSL_NSAMPS + REPLY_NSAMPS)
// The things' sounds (navThings.h), after pick P's.
#define THING_FIRST (FX_FIRST + FX_NSAMPS)
// The page of the paused games (nitro:/sound/pageswap.bin: seven prints, two close cues and the loop), while it is up.
#define SWAP_FIRST (THING_FIRST + NavThings::Count)
#if QUICK_SWAP && !defined(HOME_GUEST)
#define SWAP_NSAMPS 10
#else
#define SWAP_NSAMPS 0
#endif
#define MSL_BANKSIZE (SWAP_FIRST + SWAP_NSAMPS + (SWAP_NSAMPS ? 6 : 0))


extern bool controlTopBright;
void navLogNote(const char *text);   // navCatalogue.cpp: one line in preview.log

extern volatile s16 fade_counter;
extern volatile bool fade_out;

extern volatile s16* play_stream_buf;
extern volatile s16* fill_stream_buf;

// Number of samples filled into the fill buffer so far.
extern volatile s32 filled_samples;

extern volatile bool fill_requested;
extern volatile s32 samples_left_until_next_fill;
extern volatile s32 streaming_buf_ptr;

#define SAMPLES_USED (STREAMING_BUF_LENGTH - samples_left)
#define REFILL_THRESHOLD STREAMING_BUF_LENGTH >> 2

#ifdef SOUND_DEBUG
extern char debug_buf[256];
#endif

extern volatile u32 sample_delay_count;

volatile char* SFX_DATA = (char*)NULL;
int folderClickLoud = NavStepLoud::Least;      // beside the step of the theme that is loaded (Home: menuHome.cpp, as it reads that sound)
mm_word SOUNDBANK[MSL_BANKSIZE] = {0};
static bool launchRingsAlone = false;           // the hidden menu's (launchAlone): nothing but it is heard, and it rings on into the game's start
static u32 liveBytes = 0;                      // SFX_DATA's
static mm_word launchOwn = 0;                  // the bank's own entry of the launch sound, while a copy is the one played (launchStays)

// Published only after mmStreamOpen has finished allocating and priming.
static volatile bool themeStreamReady = false;
void themeAudioVBlank() noexcept {
	if (themeStreamReady) mmStreamUpdate();
}

// Modern Maxmod (source_calico, maxmod-nds 2.1.0) soundbank population.
//
// Root cause of silent SFX: mmSoundBankInMemory() only sets s_mmLoader = NULL
// (reference/mm_loader.c:73) and mmLoadEffect() returns on that gate
// (mm_loader.c:192), so the static SOUNDBANK[] table is never written and
// ARM7 derefs all-zero sample pointers. We replicate mmInitDefaultMem's
// population (mm_loader.c:23-52, installed disasm) manually: fill
// SOUNDBANK with raw main-RAM pointers, armDCacheFlush, before the first
// mmInit and again on reload (ARM7 derefs the SOUNDBANK pointer it received
// at the first mmInit, so an in-place rewrite needs no re-ship / re-mmInit /
// stream reinit and no second bank allocation).
//
// msl_head (mm_msl.h): u16 sampleCount @0, u16 moduleCount @2, u32 reserved[2]
// @4, u32 sampleModuleOffsetTable[] @12 (mmutil msl.c MSL_Export seeks 0x0C).
// These banks carry exactly MSL_NSONGS=0 modules and MSL_NSAMPS=7 samples.
// mm_mas_prefix (installed _mmLoadSample disasm) is {u32 size @0, u32 @4};
// the engine flushes/reads sizeof(prefix)+size bytes at each sample offset.
// Validate the complete header + every offset + every sample record's extent
// and alignment before publishing ANY entry (two-phase).
static bool populateSfxBankTable(const volatile char* data, size_t data_size) {
	const size_t table_off = 12;
	if (data == NULL || data_size < table_off + sizeof(u32) * MSL_NSAMPS) {
		return false;
	}
	const u16 sampleCount = *reinterpret_cast<const volatile u16*>(data);       // @0
	const u16 moduleCount = *reinterpret_cast<const volatile u16*>(data + 2);   // @2
	if (sampleCount != MSL_NSAMPS || moduleCount != MSL_NSONGS) {
		return false;
	}
	const volatile u32* table = reinterpret_cast<const volatile u32*>(data + table_off);
	// Phase 1: validate all offsets + complete, aligned MAS records.
	// An offset inside the header/table region (off < table_off+28) would
	// overlap the header, so it rejects the bank. Extent checks are
	// subtraction-based (data_size - 8) to avoid 32-bit overflow on the
	// target; data_size >= 40 is guaranteed by the min-size check.
	for (u16 i = 0; i < MSL_NSAMPS; i++) {
		const u32 off = table[i];
		if (off < table_off + sizeof(u32) * MSL_NSAMPS ||
		    (off & 3) != 0 ||
		    off > data_size - sizeof(u32) * 2) {
			return false;
		}
		const volatile u32* record = reinterpret_cast<const volatile u32*>(data + off);
		if (record[0] < 20 || record[0] > data_size - off - sizeof(u32) * 2) {
			return false; // incomplete record
		}
	}
	// Phase 2: publish.
	launchOwn = 0;
	for (u16 i = 0; i < MSL_NSAMPS; i++) {
		SOUNDBANK[i] = (mm_word)(data + table[i]);
	}
	armDCacheFlush(SOUNDBANK, sizeof(SOUNDBANK));
	armDCacheFlush(data, data_size);
	// The step's own record: its samples lie behind 24 bytes of head (loop start and length in words, format, rate).
	const u8 *const step = (const u8*)data + table[SFX_SELECT];
	const u32 *const head = (const u32*)step;
	folderClickLoud = NavStepLoud::click(NavStepLoud::loudest(step + 24, std::min((head[2] + head[3]) * 4, head[0] - 16), head[4] & 255, (head[4] >> 16) * 32));
	return true;
}

// The four files with effects. Each is read whole by the function that puts it to use, or, on a way back into the menu, in
// steps behind the first picture (loadOn()): its memory is taken at once all the same, where it always was.
enum { ThemeBank, ReplyBank, FxBank, ThingBank, SwapBank, EndBank, Banks };
struct Bank { FILE *file; char *room; u32 size, got; };
static Bank banks[Banks];
static FILE *themeBank() {
	if (ms().theme == TWLSettings::EThemeSaturn) return fopen(std::string(TFN_SATURN_SOUND_EFFECTBANK).c_str(), "rb");
	FILE *f = nullptr;
	if (ms().dsiMusic == 3 || ms().dsiMusic == 0) f = fopen(std::string(TFN_SOUND_EFFECTBANK).c_str(), "rb");   // 0: the music is off, not the theme's effects
	return f ? f : fopen(std::string(TFN_DEFAULT_SOUND_EFFECTBANK).c_str(), "rb");
}
static bool bankOpen(int which) {
	static const char *const own[Banks] = {nullptr, TFN_SYSTEM_SOUND_DIRECTORY "/replyfx.bin", TFN_SYSTEM_SOUND_DIRECTORY "/fxvocab-P.bin", TFN_SYSTEM_SOUND_DIRECTORY "/things.bin", TFN_SYSTEM_SOUND_DIRECTORY "/pageswap.bin", TFN_SYSTEM_SOUND_DIRECTORY "/endings.bin"};
	static const u32 most[Banks] = {0x01000000, 0x20000, 110 * 1024, 160 * 1024, 64 * 1024, 64 * 1024};
	FILE *f = nullptr;
	if (own[which]) f = fopen(own[which], "rb");
	else f = themeBank();
	if (!f) return false;
	fseek(f, 0, SEEK_END);
	const long size = ftell(f);
	fseek(f, 0, SEEK_SET);
	char *room = size > 0 && u32(size) <= most[which] ? new (std::nothrow) char[size] : nullptr;   // without them the menu runs
	if (!room) { fclose(f); return false; }
	banks[which] = {f, room, u32(size), 0};
	return true;
}
static void bankRead(Bank &b, u32 bytes) {
	bytes = std::min(bytes, b.size - b.got);
	const u32 got = fread(b.room + b.got, 1, bytes, b.file);
	b.got += got;
	if (got < bytes || b.got == b.size) { fclose(b.file); b.file = nullptr; }
}
// The whole file, in memory that is the caller's from here on; what a step has begun is read to its end.
static char *bankWhole(int which, u32 &size) {
	Bank &b = banks[which];
	if (!b.room && !bankOpen(which)) return nullptr;
	if (b.file) bankRead(b, b.size);
	char *room = b.room;
	size = b.size;
	if (b.got < b.size) { delete[] room; room = nullptr; }
	b = {};
	return room;
}

#if MENU_POWER_TAP_REPLY
// The reply's bank: the same MSL layout and the same two-phase validation as
// the theme's, into SOUNDBANK[MSL_NSAMPS..]. Kept for the menu's lifetime.
static char *replyData = NULL;
static bool replyLoaded = false;
static bool loadReplyBank() {
	const size_t table_off = 12;
	u32 size;
	char *data = bankWhole(ReplyBank, size);
	if (!data) return false;
	if (size < table_off + 4 * REPLY_NSAMPS) { delete[] data; return false; }
	const u16 samples = *(const u16 *)data, modules = *(const u16 *)(data + 2);
	bool ok = samples == REPLY_NSAMPS && modules == 0;
	const u32 *table = (const u32 *)(data + table_off);
	for (u16 i = 0; ok && i < REPLY_NSAMPS; i++) {
		const u32 off = table[i];
		ok = off >= table_off + 4 * REPLY_NSAMPS && (off & 3) == 0 && off <= (u32)size - 8;
		if (ok) {
			const u32 len = *(const u32 *)(data + off);
			ok = len >= 20 && len <= (u32)size - off - 8;
		}
	}
	if (!ok) { delete[] data; return false; }
	for (u16 i = 0; i < REPLY_NSAMPS; i++) SOUNDBANK[MSL_NSAMPS + i] = (mm_word)(data + table[i]);
	armDCacheFlush(SOUNDBANK, sizeof(SOUNDBANK));
	armDCacheFlush(data, size);
	replyData = data;
	return true;
}
mm_sfxhand SoundControl::playReply(int which, int rate) {
	if (!sfxDataLoaded || !replyLoaded || which < 0 || which >= REPLY_NSAMPS) return (mm_sfxhand)NULL;
	mm_sound_effect e = {{(mm_word)(MSL_NSAMPS + which)}, (mm_hword)rate, 0, 255, 128};
	return mmEffectEx(&e);
}
#endif

// Pick P is loaded once and kept with the reply when theme SFX are reloaded.
// Validate every offset before publishing any pointer for the ARM7.
static char *fxData = nullptr;
static bool loadFxBank() {
    if (fxData) return true;
    constexpr unsigned header = 12 + 4 * FX_NSAMPS;
    u32 size;
    char *data = bankWhole(FxBank, size);
    if (!data) return false;
    if (size < header) { delete[] data; return false; }
    bool ok = *(const u16 *)data == FX_NSAMPS && *(const u16 *)(data + 2) == 0;
    const u32 *table = (const u32 *)(data + 12);
    for (unsigned i = 0; ok && i < FX_NSAMPS; ++i) {
        const u32 off = table[i];
        ok = off >= header && !(off & 3) && off <= u32(size) - 8;
        if (ok) {
            const u32 length = *(const u32 *)(data + off);
            ok = length >= 20 && length <= u32(size) - off - 8;
        }
    }
    if (!ok) { delete[] data; return false; }
    armDCacheFlush(data, size);
    for (unsigned i = 0; i < FX_NSAMPS; ++i) SOUNDBANK[FX_FIRST + i] = (mm_word)(data + table[i]);
    armDCacheFlush(SOUNDBANK, sizeof(SOUNDBANK));
    fxData = data;
    return true;
}
mm_sfxhand SoundControl::playFx(int which) {
    if (which >= 0 && which < 7) HOME_CUE(7+which);
    if (which < 0 || which >= FX_NSAMPS) return (mm_sfxhand)NULL;
    if (!sfxDataLoaded || !fxData) return owe(FxBank, FX_FIRST + which);
    mm_sound_effect effect = {{(mm_word)(FX_FIRST + which)}, 1024, 0, 255, 128};
    return mmEffectEx(&effect); // additive: theme effects keep their own handles
}

// The things' bank: the same layout and the same two-phase check as pick P's, loaded once and kept.
static char *thingData = nullptr;
static bool loadThingBank() {
    if (thingData) return true;
    constexpr unsigned count = NavThings::Count, header = 12 + 4 * count;
    u32 size;
    char *data = bankWhole(ThingBank, size);
    bool ok = data && size >= header && *(const u16 *)data == count && *(const u16 *)(data + 2) == 0;
    const u32 *table = (const u32 *)(data + 12);
    for (unsigned i = 0; ok && i < count; ++i) {
        const u32 off = table[i];
        ok = off >= header && !(off & 3) && off <= u32(size) - 8;
        if (ok) { const u32 length = *(const u32 *)(data + off); ok = length >= 20 && length <= u32(size) - off - 8; }
    }
    if (!ok) { delete[] data; return false; }
    armDCacheFlush(data, size);
    for (unsigned i = 0; i < count; ++i) SOUNDBANK[THING_FIRST + i] = (mm_word)(data + table[i]);
    armDCacheFlush(SOUNDBANK, sizeof(SOUNDBANK));
    thingData = data;
    return true;
}
mm_sfxhand SoundControl::playThing(int which, int rate, int volume) {
    if (which < 0 || which >= NavThings::Count) return (mm_sfxhand)NULL;
    HOME_CUE(21 + which, rate, volume);
    if (!sfxDataLoaded || !thingData) return owe(ThingBank, THING_FIRST + which, rate, 128, volume);
    mm_sound_effect effect = {{(mm_word)(THING_FIRST + which)}, (mm_hword)rate, 0, (mm_byte)volume, 128};
    return mmEffectEx(&effect);
}
#if SWAP_NSAMPS
static char *swapData = nullptr, *endingData = nullptr;
static void printBank(char *&store, int bank, unsigned count, unsigned first) {
    if (store) return;
    const unsigned header = 12 + 4 * count;
    u32 size;
    char *data = bankWhole(bank, size);
    bool ok = data && size >= header && *(const u16 *)data == count && *(const u16 *)(data + 2) == 0;
    const u32 *table = (const u32 *)(data + 12);
    for (unsigned i = 0; ok && i < count; ++i) {
        const u32 off = table[i];
        ok = off >= header && !(off & 3) && off <= u32(size) - 8;
        if (ok) { const u32 length = *(const u32 *)(data + off); ok = length >= 20 && length <= u32(size) - off - 8; }
    }
    if (!ok) { delete[] data; return; }
    armDCacheFlush(data, size);
    for (unsigned i = 0; i < count; ++i) SOUNDBANK[first + i] = (mm_word)(data + table[i]);
    armDCacheFlush(SOUNDBANK, sizeof(SOUNDBANK));
    store = data;
}
void SoundControl::swapBank() {
    if (sfxDataLoaded) printBank(swapData, SwapBank, SWAP_NSAMPS, SWAP_FIRST);
}
void SoundControl::closeBank() {
    if (sfxDataLoaded) printBank(endingData, EndBank, 6, SWAP_FIRST + SWAP_NSAMPS);
}
mm_sfxhand SoundControl::playSwap(int which, int rate, int volume) {
    if (which < 0 || which >= SWAP_NSAMPS + 6 || !(which < SWAP_NSAMPS ? swapData : endingData)) return 0;
    mm_sound_effect effect = {{(mm_word)(SWAP_FIRST + which)}, (mm_hword)rate, 0, (mm_byte)volume, 128};
    return mmEffectEx(&effect);
}
#endif
void SoundControl::stopFx(mm_sfxhand handle) { if (sfxDataLoaded && handle) mmEffectCancel(handle); }

SoundControl::SoundControl()
	: stream_is_playing(false), stream_start_source(NULL), stream_source(NULL), startup_sample_length(0), seekPos(0)
 {
	// Home (guest build): the sound hardware and the ARM7 that plays maxmod's
	// effects are the paused game's (study W7), so no bank is read or held:
	// every effect is a no-op and no stream opens (beginStream needs one).
	sfxDataLoaded = false;
	if (HG_GUEST_VALUE(false, true)) return;
	if (homeSwitchMenuHidden()) return;   // nothing is heard before the next game; homeSwitch.cpp loads it if the menu shows after all
#ifndef HOME_GUEST
#ifdef START_PICTURE
	extern bool startPictureUp;
	if (!startPictureUp)                  // the start's scene covers the wait
#endif
	if (ms().theme == TWLSettings::EThemeDSi && bankOpen(ThemeBank)) {
#if MENU_POWER_TAP_REPLY
		bankOpen(ReplyBank);
#endif
		bankOpen(FxBank);
		bankOpen(ThingBank);
		due = true;
		return;
	}
#endif
	loadSfxData();
}

// The porch's sound plays on its own channels while the menu is still being read, and rings on over it. mmInit() stops every
// channel, so it comes before that sound with a bank still empty (loadSfxData fills it in place), and maxmod leaves these alone.
static bool mmThere;
static void mmOnce() {
	if (mmThere) return;
	mmThere = true;
	static mm_ds_system sndSys;
	sndSys.mod_count = MSL_NSONGS;
	sndSys.samp_count = MSL_BANKSIZE;
	sndSys.mem_bank = SOUNDBANK;
	sndSys.fifo_channel = 0; // Unused by the modern PXI Maxmod transport.
	mmInit(&sndSys);
}
void soundEarly() { mmOnce(); mmLockChannels(0xFE00); }       // 9 to 15: the moth has 9 and 10
void soundLater() { mmUnlockChannels(0xFE00); }

void SoundControl::bankLoad(int which) {
	if (which == FxBank) loadFxBank();
	else if (which == ThingBank) loadThingBank();
#if MENU_POWER_TAP_REPLY
	else if (which == ReplyBank) replyLoaded = loadReplyBank();
#endif
}

void SoundControl::loadSfxData() {
	if (sfxDataLoaded) return;

	// sndSys (counts, mem_bank=SOUNDBANK, fifo_channel) is populated
	// immediately before the first mmInit, once the soundbank file has been
	// read and SOUNDBANK[] has been filled from the real header.

	// The whole file, however long it is: populateSfxBankTable bounds-checks every offset against its size.
	u32 sfxDataSize;
	SFX_DATA = bankWhole(ThemeBank, sfxDataSize);
	if (!SFX_DATA) return;
	liveBytes = sfxDataSize;

	// Populate SOUNDBANK[] with real raw main-RAM pointers and flush, before
	// the first mmInit (validate first; any failure aborts the load).
	if (!populateSfxBankTable(SFX_DATA, sfxDataSize)) {
		delete[] SFX_DATA;
		SFX_DATA = (char*)NULL;
		sfxDataLoaded = false;
		return;
	}
	// Keep the existing startup-jingle delay, after validating the bank.
	startup_sample_length = ((*(const volatile u32*)(SFX_DATA + 0x10) - 20) >> 1);

	if (!due) for (int which = ReplyBank; which < Banks; ++which) bankLoad(which);   // else each as soon as it is read: the ARM7 looks at SOUNDBANK when it plays
	mmOnce();

	mmLoadEffect(SFX_LAUNCH);
	mmLoadEffect(SFX_SELECT);
	mmLoadEffect(SFX_STOP);
	mmLoadEffect(SFX_WRONG);
	mmLoadEffect(SFX_BACK);
	mmLoadEffect(SFX_SWITCH);
	mmLoadEffect(SFX_STARTUP);
	// mmLoadEffect(SFX_MENU);

	snd_launch = {
	    {SFX_LAUNCH},	    // id
	    (int)(1.0f * (1 << 10)), // rate
	    0,			     // handle
	    255,		     // volume
	    128,		     // panning
	};
	snd_select = {
	    {SFX_SELECT},	    // id
	    (int)(1.0f * (1 << 10)), // rate
	    0,			     // handle
	    255,		     // volume
	    128,		     // panning
	};
	snd_stop = {
	    {SFX_STOP},		     // id
	    (int)(1.0f * (1 << 10)), // rate
	    0,			     // handle
	    255,		     // volume
	    128,		     // panning
	};
	snd_wrong = {
	    {SFX_WRONG},	     // id
	    (int)(1.0f * (1 << 10)), // rate
	    0,			     // handle
	    255,		     // volume
	    128,		     // panning
	};
	snd_back = {
	    {SFX_BACK},		     // id
	    (int)(1.0f * (1 << 10)), // rate
	    0,			     // handle
	    255,		     // volume
	    128,		     // panning
	};
	snd_switch = {
	    {SFX_SWITCH},	    // id
	    (int)(1.0f * (1 << 10)), // rate
	    0,			     // handle
	    255,		     // volume
	    128,		     // panning
	};
	mus_startup = {
	    {SFX_STARTUP},	   // id
	    (int)(1.0f * (1 << 10)), // rate
	    0,			     // handle
	    255,		     // volume
	    128,		     // panning
	};

	sfxDataLoaded = true;
}

// A WAV file's own words on how it is played: 1, plain samples; 0x11, packed ones; 0, not a file this menu can play. Any other
// file under that name was played as noise, and a rate of 0 divides by zero in the mixer.
static int musicKind(FILE *file, mm_stream &stream) {
	u8 head[36];
	if (!file || fseek(file, 0, SEEK_SET) != 0 || fread(head, 1, sizeof head, file) != sizeof head || memcmp(head, "RIFF", 4) || memcmp(head + 8, "WAVE", 4)) return 0;
	const u32 rate = head[0x18] | head[0x19] << 8 | head[0x1A] << 16 | (u32)head[0x1B] << 24;
	const int kind = head[0x14] | head[0x15] << 8, channels = head[0x16] | head[0x17] << 8;
	if (rate < 4000 || rate > 48000 || channels < 1 || channels > 2 || (kind != 1 && kind != 0x11 && kind != 0xFFFE)) return 0;
	stream.format = channels == 2 ? MM_STREAM_8BIT_STEREO : MM_STREAM_16BIT_MONO;
	stream.sampling_rate = rate;
	return kind == 0x11 ? 0x11 : 1;
}
static void noMusic(FILE *&file) { if (file) fclose(file); file = nullptr; }

// The music's first piece on its way, for a change of theme: so many bytes more of it; true: all of it is there.
bool SoundControl::streamStep(u32 bytes) {
	firstPiece(bytes / sizeof(s16));
	return firstAt == FirstAll;
}
// The music that was opened and does not play: another is wanted.
void SoundControl::streamClose() {
	firstAt = FirstAll;
	if (stream_start_source) fclose(stream_start_source);
	if (stream_source) fclose(stream_source);
	stream_start_source = stream_source = NULL;
}

void SoundControl::loadStream(const bool prepMsg, const bool inSteps) {
	// Music off: in Porchlight the stream runs all the same, without a note, because the titles' own sound rides on it (gameSfx.cpp).
	const bool quiet = ms().dsiMusic == 0;
	if (HG_GUEST_VALUE((quiet && (ms().theme != TWLSettings::EThemeDSi || ms().macroMode)) || ms().theme == TWLSettings::EThemeSaturn, true)) { // Home: no music (and no cache folders made)
		return;
	}

	if (!alloc_streaming_buf()) {
		logPrint("Menu music: no memory for its buffers\n");
		return;
	}
	if (!stream_is_playing) streamClose();
	resetStreamSettings();

	bool loopableMusic = false;
	loopingPoint = false;

	mkdir(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/cache" : "fat:/_nds/TWiLightMenu/cache", 0777);
	mkdir(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/cache/music" : "fat:/_nds/TWiLightMenu/cache/music", 0777);
	std::string devicePath = sys().isRunFromSD() ? "sd:" : "fat:";

	stream.sampling_rate = 16000;	 		// 16000Hz
	stream.format = MM_STREAM_16BIT_MONO;  // select format

	if (ms().theme == TWLSettings::EThemeSaturn) {
		stream_source = fopen(std::string(TFN_DEFAULT_SOUND_BG).c_str(), "rb");
	} else {
		switch(ms().dsiMusic) {
			case 0: // Off: a file only so that there is a stream; nothing of it is read
				stream_source = fopen(TFN_DEFAULT_SOUND_BG, "rb");
				break;
			case 5: // HBL
			case 2: // DSi Shop
			{	std::string loopPath = std::string(ms().dsiMusic == 5 ? TFN_HBL_LOOP_SOUND_BG : TFN_SHOP_LOOP_SOUND_BG);
				if (access(loopPath.c_str(), F_OK) == 0) {
					stream_start_source = fopen(std::string(ms().dsiMusic == 5 ? TFN_HBL_START_SOUND_BG : TFN_SHOP_START_SOUND_BG).c_str(), "rb");
					stream_source = fopen(loopPath.c_str(), "rb");
					logPrint(ms().dsiMusic == 5 ? "Using HBL music\n" : "Using DSi Shop music\n");

					if (musicKind(stream_source, stream)) {
						seekPos = 0x2C;
						loopableMusic = true;
						break;
					}
					noMusic(stream_source); noMusic(stream_start_source);   // the theme's, or the menu's own
				}
			}
			case 3: { // Theme
				bool customSkin = false;
				switch (ms().theme) {
					case 0:
					default:
						customSkin = (tfn().uiDirectory() != TFN_FALLBACK_DSI_UI_DIRECTORY);
						break;
					case 1:
						customSkin = (tfn().uiDirectory() != TFN_FALLBACK_3DS_UI_DIRECTORY);
						break;
					//case 4:
					//	customSkin = (tfn().uiDirectory() != TFN_FALLBACK_SATURN_UI_DIRECTORY);
					//	break;
					case 5:
						customSkin = (tfn().uiDirectory() != TFN_FALLBACK_HBLAUNCHER_UI_DIRECTORY);
						break;
				}
				if (customSkin) {
					std::string musicStartPath = TFN_START_SOUND_BG;
					std::string musicPath = TFN_SOUND_BG;
					std::string cacheStartPath = TFN_START_SOUND_BG_CACHE;
					std::string cachePath = TFN_SOUND_BG_CACHE;
					bool closed = false;
					if (access(musicPath.c_str(), F_OK) == 0) {
						loopableMusic = (access(musicStartPath.c_str(), F_OK) == 0);
						if (loopableMusic) {
							logPrint("Using custom theme music\n");
							stream_start_source = fopen(musicStartPath.c_str(), "rb");
						}

						stream_source = fopen(musicPath.c_str(), "rb");
						const int kind = musicKind(stream_source, stream);
						const int channels = stream.format == MM_STREAM_8BIT_STEREO ? 2 : 1;

						if (kind == 0) {
							noMusic(stream_source); noMusic(stream_start_source);
							loopableMusic = false;
						} else if (kind == 0x11) {
							// If music is ADPCM and hasn't been successfully converted yet, do so now
							bool doClearText = false;
							if (loopableMusic && (access(cacheStartPath.c_str(), F_OK) != 0 || getFileSize(cacheStartPath.c_str()) == 0)) { // Start point
								if (prepMsg) {
									clearText(false);
									printLarge(false, 0, 88 - (calcLargeFontHeight(STR_PREPARING_MUSIC) - largeFontHeight()) / 2, STR_PREPARING_MUSIC, Alignment::center);
									updateText(false);
									doClearText = true;
								}
								if (adpcm_main(musicStartPath.c_str(), cacheStartPath.c_str(), channels == 2) == -1) {
									remove(cacheStartPath.c_str());
								}
							}
							if (access(cachePath.c_str(), F_OK) != 0 || getFileSize(cachePath.c_str()) == 0) { // Loop point
								if (prepMsg && !doClearText) {
									clearText(false);
									printLarge(false, 0, 88 - (calcLargeFontHeight(STR_PREPARING_MUSIC) - largeFontHeight()) / 2, STR_PREPARING_MUSIC, Alignment::center);
									updateText(false);
									doClearText = true;
								}
								if (adpcm_main(musicPath.c_str(), cachePath.c_str(), channels == 2) == -1) {
									remove(cachePath.c_str());
								}
							}
							if (prepMsg && doClearText) {
								clearText(false);
								extern void displayNowLoading(void);
								displayNowLoading();
							}
							noMusic(stream_start_source);
							noMusic(stream_source);
							closed = true;
						} else {
							seekPos = 0x2C;
						}
					} else {
						loopableMusic = (access(cacheStartPath.c_str(), F_OK) == 0);
						closed = true;
					}
					if (closed) {
						if (loopableMusic) {
							stream_start_source = fopen(cacheStartPath.c_str(), "rb");
						}
						stream_source = fopen(cachePath.c_str(), "rb");
					}
					if (stream_source) break; // fallthrough if stream_source fails.
					noMusic(stream_start_source); loopableMusic = false; }
				}
			case 4:
			case 1:
			default: {
				const bool use3DSMusic = (ms().dsiMusic == 4 || (ms().dsiMusic == 3 && ms().theme == TWLSettings::ETheme3DS)) && (access(std::string(TFN_DEFAULT_SOUND_BG_3D).c_str(), F_OK) == 0);
				const bool useHBLMusic = (ms().dsiMusic == 3) && (ms().theme == TWLSettings::EThemeHBL) && (access(std::string(TFN_HBL_LOOP_SOUND_BG).c_str(), F_OK) == 0);
				bool useBetterDSiMusic = false;
				if (useHBLMusic) {
					logPrint("Using HBL music\n");
					stream_start_source = fopen(std::string(TFN_HBL_START_SOUND_BG).c_str(), "rb");
					loopableMusic = true;
				} else if (use3DSMusic) {
					logPrint("Using 3DS menu music\n");
				} else {
					logPrint("Using DSi menu music\n");
					useBetterDSiMusic = (access(std::string(TFN_BETTER_DEFAULT_SOUND_BG).c_str(), F_OK) == 0);
					if (useBetterDSiMusic) {
						logPrint("Better version detected\n");
					}
				}
				stream_source = fopen(std::string(useHBLMusic ? TFN_HBL_LOOP_SOUND_BG : (use3DSMusic ? TFN_DEFAULT_SOUND_BG_3D : (useBetterDSiMusic ? TFN_BETTER_DEFAULT_SOUND_BG : TFN_DEFAULT_SOUND_BG))).c_str(), "rb");

				if (!musicKind(stream_source, stream)) noMusic(stream_source);   // a missing file, or a broken one: no music

				seekPos = 0x2C;
				break; }
		}
	}

	logPrint("\n");

	// A music file that was not found leaves the menu silent: beginStream()
	// already skips a missing stream. A missing start part plays the loop alone.
	if (loopableMusic && !stream_start_source) loopableMusic = false;
	if (!stream_source) {
		if (loopableMusic) fclose(stream_start_source); // opened by this call
		stream_start_source = NULL;
		logPrint("Menu music not found\n");
		return;
	}

	fseek(stream_source, seekPos, SEEK_SET);

	stream.buffer_length = 0x1000; // Preserve existing preview queue latency.
	stream.callback = on_stream_request;    
	stream.timer = MM_TIMER0;	    	   // use timer0
	// Manual mode measures elapsed TIMER0 ticks. The automatic mode counts
	// serviced IRQs, losing playback phase when several IRQs coalesce.
	stream.manual = true;

	loopingPoint = !loopableMusic;
	if (loopableMusic) fseek(stream_start_source, seekPos, SEEK_SET);
	firstAt = 0;
	if (quiet) {   // nothing to read: both buffers silent, and the mixer leaves zeros behind it, so they stay so
		toncset((void*)play_stream_buf, 0, STREAMING_BUF_LENGTH*sizeof(s16));
		toncset((void*)fill_stream_buf, 0, STREAMING_BUF_LENGTH*sizeof(s16));
		firstAt = FirstAll;
	}
	if (inSteps && !quiet) toncset((void*)play_stream_buf, 0, STREAMING_BUF_LENGTH*sizeof(s16));   // it may begin before all of this is read
	if (!due && !inSteps) firstPiece(FirstAll);
}

// The music's first piece, `most` samples more of it: both buffers one after the other, the start part and then the loop.
void SoundControl::firstPiece(s32 most) {
	static_assert(FirstAll == 2 * STREAMING_BUF_LENGTH);
	// While it plays already the mixer goes through the first buffer and lays the second behind it, dot by dot (streamingaudio.c): a place it has
	// passed waits for the next lap in the first one.
	constexpr s32 Beside = 4096;
	const bool plays = stream_is_playing || streaming_buf_ptr;
	const std::unique_ptr<s16[]> beside(plays ? new (std::nothrow) s16[Beside] : nullptr);
	if (plays && !beside) return;
	for (bool empty = false; most > 0 && firstAt < FirstAll;) {
		const s32 at = firstAt % STREAMING_BUF_LENGTH, n = std::min<s32>({most, STREAMING_BUF_LENGTH - at, plays ? Beside : most});
		s16 *const to = plays ? beside.get() : (s16 *)(firstAt < STREAMING_BUF_LENGTH ? play_stream_buf : fill_stream_buf) + at;
		s32 got = fread(to, sizeof(s16), n, loopingPoint ? stream_source : stream_start_source);
		if (got < n) {                                   // its end: from here on the loop, from its beginning
			if (loopingPoint) fseek(stream_source, seekPos, SEEK_SET);
			loopingPoint = true;
			if (!got && empty) { memset(to, 0, n * sizeof(s16)); got = n; }   // nothing in it, or the card does not answer
			empty = !got;
		}
		if (plays) {
			const int irq = enterCriticalSection();
			const s32 passed = std::clamp<s32>(streaming_buf_ptr - at, 0, got);
			if (firstAt < STREAMING_BUF_LENGTH) memcpy((s16 *)play_stream_buf + at + passed, to + passed, (got - passed) * sizeof(s16));   // what comes too late is not heard
			else {
				memcpy((s16 *)play_stream_buf + at, to, passed * sizeof(s16));
				memcpy((s16 *)fill_stream_buf + at + passed, to + passed, (got - passed) * sizeof(s16));
			}
			leaveCriticalSection(irq);
		}
		firstAt += got;
		most -= got;
	}
}

#ifndef HOME_GUEST
// ---- Behind the first picture ------------------------------------------------
// A way back into the menu shows its first picture before it reads what is only heard. While the page fades in and its tiles
// fall this reads as much as fits into the rest of each refresh, 4 KB at a time: the theme's effects, the menu's own, the music.
// `spare`: the lines of the refresh that stay for the caller's own work. One piece is read in any case.
void SoundControl::loadOn(int spare) {
	int lines = 0, from = REG_VCOUNT;
	while (due && (!lines || 263 - (from - 192 + 263) % 263 > spare + lines * 3 / 2)) {
		int which = 0;
		while (which < Banks && !banks[which].room) ++which;
		if (which < Banks && (firstAt == FirstAll || !musicFirst())) {
			if (banks[which].file) bankRead(banks[which], 4096);
			else {
				if (which == ThemeBank) loadSfxData(); else bankLoad(which);
				if (which == ThemeBank) navLogNote("sounds: the theme's are read"); else if (which == ThingBank) navLogNote("sounds: all are read");
				// Not from a file that was refused: maxmod does not run without the theme's, and a bank's places are empty then.
				if (sfxDataLoaded && SOUNDBANK[owed.effect.id] && owed.effect.rate && owed.bank == which && vblankCount - owed.at <= 6) mmEffectEx(&owed.effect);
			}
		} else if (firstAt < FirstAll) {
			firstPiece(2048);
			if (firstAt == FirstAll) navLogNote("sounds: the music is read");
		} else {
			due = false;
			if (shows) menuShows();
		}
		if (due && firstAt == FirstAll && musicFirst()) menuShows();
		const int now = REG_VCOUNT;
		lines = std::max({lines, (now - from + 263) % 263, 1});
		from = now;
	}
}
// A sound that is asked for before its bank is there: the last one is played if the bank comes within six refreshes.
mm_sfxhand SoundControl::owe(int bank, int id, int rate, int panning, int volume) {
	if (due) owed = {{{(mm_word)id}, (mm_hword)rate, 0, (mm_byte)volume, (mm_byte)panning}, bank, vblankCount};
	return (mm_sfxhand)NULL;
}
void SoundControl::dropMusic() {
	shows = false;
	if (firstAt == FirstAll || stream_is_playing) return;    // one that plays goes on being read (updateStream) until it is unloaded
	firstAt = FirstAll;
	if (stream_start_source) fclose(stream_start_source);
	fclose(stream_source);
	stream_source = stream_start_source = NULL;             // whoever wants it again loads it (loadStream)
}
void SoundControl::banksNow() {
	if (!due) return;
	if (banks[ThemeBank].room) loadSfxData();
	for (int which = ReplyBank; which < Banks; ++which) if (banks[which].room) bankLoad(which);
}
#endif

// ---- A theme's start-up sound: the one place that says when it is heard --------------------------------------------
// PowerOn: only at the console's start, and not in one with the start's scene, which has a sound of its own. Every way back into the
// menu (Settings, a game, the manual) begins with the music. Always: whenever the menu appears. Never: as it says.
// Where it is not heard nothing waits for it.
enum class StartupSound { Never, PowerOn, Always };
static constexpr StartupSound StartupSoundIs = StartupSound::PowerOn;
static bool startupSoundDue() {
#if defined(START_PICTURE) && !defined(HOME_GUEST)
	extern bool startPictureCame;
	const bool scene = startPictureCame;
#else
	constexpr bool scene = false;
#endif
	if (ms().dsiMusic != 4 && !(ms().dsiMusic == 3 && tc().playStartupJingle())) return false;
	return StartupSoundIs == StartupSound::Always || (StartupSoundIs == StartupSound::PowerOn && homeSwitchAtPowerOn() && !scene);
}

// The menu is on the screen and waits for its music: that is read before the menu's own effects, which are heard later, and
// begins without them. The theme's effects are always first: maxmod does not run without them.
bool SoundControl::musicFirst() const { return shows && sfxDataLoaded; }

// The menu is on the screen: its start-up sound and its music, as soon as they are there.
void SoundControl::menuShows() {
	shows = due;
	if (due && !(firstAt == FirstAll && musicFirst())) return;
	shows = false;
	// Music off: loadStream() has opened none, or in Porchlight a silent one for the titles' own sound; no start-up sound is due then.
	// The stream takes sound channel 0 for itself and stops what plays there, and the first sound after a start always gets
	// that one: played before the stream opens, the start-up sound was cut off at once and its whole length was silence. So
	// the stream goes first, with that silence, and the sound right behind it.
	const bool startup = sfxDataLoaded && startupSoundDue();   // a refused file has none to wait for
	if (startup) setStreamDelay(getStartupSoundLength() - tc().startupJingleDelayAdjust());
	beginStream();
	if (startup) playStartup();
}

static char *leavingData = nullptr;
static u32 leavingBytes = 0;
u32 SoundControl::sfxDataLeaving() const { return leavingBytes; }
void SoundControl::sfxDataLeft() {
	delete[] leavingData;
	leavingData = nullptr;
	leavingBytes = 0;
}

// The new bank on its way: the file, its memory and how much of it is read.
static struct { FILE *file = nullptr; char *data = nullptr; size_t bytes = 0, got = 0; } sfxComing;
void SoundControl::sfxDataDrop() {
	if (sfxComing.file) fclose(sfxComing.file);
	delete[] sfxComing.data;
	sfxComing = {};
}
void SoundControl::reloadSfxData(bool oldPlaysOut) {
	sfxDataDrop();
	while (!sfxDataStep(~0u, oldPlaysOut));
}
bool SoundControl::sfxDataStep(u32 bytes, bool oldPlaysOut) {
	if (!sfxComing.file) { sfxDataOpen(); return !sfxComing.file; }
	const size_t n = std::min<size_t>(bytes, sfxComing.bytes - sfxComing.got), got = fread(sfxComing.data + sfxComing.got, 1, n, sfxComing.file);
	sfxComing.got += got;
	if (got == n && sfxComing.got < sfxComing.bytes) return false;
	if (got == n) {
		char *const data = sfxComing.data;
		sfxComing.data = nullptr;
		sfxDataCame(data, sfxComing.bytes, oldPlaysOut);
	}
	sfxDataDrop();
	return true;
}
void SoundControl::sfxDataOpen() {
	banksNow();                                // a start may still be reading the last ones
	FILE* soundbank_file;

	if (ms().theme == TWLSettings::EThemeSaturn) {
		soundbank_file = fopen(std::string(TFN_SATURN_SOUND_EFFECTBANK).c_str(), "rb");
	} else {
		switch(ms().dsiMusic) {
			case 0:   // the music is off, not the theme's effects
			case 3:
				soundbank_file = fopen(std::string(TFN_SOUND_EFFECTBANK).c_str(), "rb");
				if (soundbank_file) break; // fallthrough if soundbank_file fails.
			case 1:
			case 2:
			default:
				soundbank_file = fopen(std::string(TFN_DEFAULT_SOUND_EFFECTBANK).c_str(), "rb");
				break;
		}
	}

	if (soundbank_file == NULL) { // fallback fopen failed: keep the live bank
		return;
	}

	// Read the new bank into a temp buffer and validate it fully BEFORE
	// freeing/replacing the live one, so a bad new bank leaves SFX_DATA and
	// SOUNDBANK[] intact (and sfxDataLoaded true).
	fseek(soundbank_file, 0, SEEK_END);
	size_t sfxDataSize = ftell(soundbank_file);
	fseek(soundbank_file, 0, SEEK_SET);
	if (sfxDataSize <= 0 || sfxDataSize > 0x01000000) {
		fclose(soundbank_file);
		return;
	}
	char *const newData = new (std::nothrow) char[sfxDataSize];
	if (!newData) {   // refused: the sounds that are there stay
		fclose(soundbank_file);
		return;
	}
	sfxComing.file = soundbank_file; sfxComing.data = newData; sfxComing.bytes = sfxDataSize; sfxComing.got = 0;
}
// All of it is there.
void SoundControl::sfxDataCame(char *newData, size_t sfxDataSize, bool oldPlaysOut) {
	if (!populateSfxBankTable(newData, sfxDataSize)) {
		delete[] newData; // keep the old, still-valid bank
		return;
	}
	// The table names the new bank now, but a sound that was begun is read from the old one to its end by the other processor.
	sfxDataLeft();
	if (oldPlaysOut) {
		leavingData = (char *)SFX_DATA;
		leavingBytes = liveBytes;
	} else
		delete[] SFX_DATA; // now safe: SFX_DATA is null or the live buffer
	SFX_DATA = newData;
	liveBytes = sfxDataSize;

	snd_launch = {
	    {SFX_LAUNCH},	    // id
	    (int)(1.0f * (1 << 10)), // rate
	    0,			     // handle
	    255,		     // volume
	    128,		     // panning
	};
	snd_select = {
	    {SFX_SELECT},	    // id
	    (int)(1.0f * (1 << 10)), // rate
	    0,			     // handle
	    255,		     // volume
	    128,		     // panning
	};
	snd_stop = {
	    {SFX_STOP},		     // id
	    (int)(1.0f * (1 << 10)), // rate
	    0,			     // handle
	    255,		     // volume
	    128,		     // panning
	};
	snd_wrong = {
	    {SFX_WRONG},	     // id
	    (int)(1.0f * (1 << 10)), // rate
	    0,			     // handle
	    255,		     // volume
	    128,		     // panning
	};
	snd_back = {
	    {SFX_BACK},		     // id
	    (int)(1.0f * (1 << 10)), // rate
	    0,			     // handle
	    255,		     // volume
	    128,		     // panning
	};
	snd_switch = {
	    {SFX_SWITCH},	    // id
	    (int)(1.0f * (1 << 10)), // rate
	    0,			     // handle
	    255,		     // volume
	    128,		     // panning
	};
	mus_startup = {
	    {SFX_STARTUP},	   // id
	    (int)(1.0f * (1 << 10)), // rate
	    0,			     // handle
	    255,		     // volume
	    128,		     // panning
	};

	sfxDataLoaded = true;
}

void SoundControl::unloadSfxData() {
	banksNow();
	if (!sfxDataLoaded) return;
	sfxDataLoaded = false;

	mmUnloadEffect(SFX_LAUNCH);
	mmUnloadEffect(SFX_SELECT);
	mmUnloadEffect(SFX_STOP);
	mmUnloadEffect(SFX_WRONG);
	mmUnloadEffect(SFX_BACK);
	mmUnloadEffect(SFX_SWITCH);
	mmUnloadEffect(SFX_STARTUP);
	// mmUnloadEffect(SFX_MENU);

	fifoSendValue32(FIFO_USER_02, 0x4F444E53); // 'SNDO': Turn off all sound channels in case sound effects are still playing

	// Clear + flush the bank table before freeing the buffer, so ARM7 (which
	// derefs SOUNDBANK live) can never read a pointer into the freed region.
	launchOwn = 0;
	for (u16 i = 0; i < MSL_NSAMPS; i++) {
		SOUNDBANK[i] = 0;
	}
	armDCacheFlush(SOUNDBANK, sizeof(SOUNDBANK));

	delete[] SFX_DATA;
	SFX_DATA = (char*)NULL; // null after delete: a later reload must not double-free
}

// The theme's launch sound rings on while the boot helper and the loader's first program run: the sound hardware plays by itself as long as
// nobody stops the channel or writes over the samples. So they are played from the end of the menu's free memory (launchVoice.h), and the
// loader's second program clears it as the first thing it does, which also ends every channel.
static char *launchHeapEnd = nullptr;          // the heap's end as it was
#if defined(LAUNCH_CARD) && !defined(HOME_GUEST)
constexpr u32 LaunchSpare = 0x4000, LaunchHead = sizeof(LaunchVoice::Sample);
static bool launchFits(u32 keep, u32 end) { return end <= LaunchVoice::RoomTo && keep >= LaunchVoice::RoomFrom && keep >= (u32)sbrk(0) + LaunchSpare; }
static void launchFrom(u32 keep, u32 end) {   // it lies there whole, its head before it
	DC_FlushRange((void *)keep, end - keep);
	SOUNDBANK[SFX_LAUNCH] = keep;
	armDCacheFlush(SOUNDBANK, sizeof(SOUNDBANK));
	launchKeepsMemory(keep & ~31, end);
	fifoSendValue32(FIFO_USER_01, 3);                                // the menu's ARM7 leaves the channel on when it goes
}
#endif
bool SoundControl::launchStays(bool stays) {
#if defined(LAUNCH_CARD) && !defined(HOME_GUEST)
	if (!stays) {
		if (launchOwn && sfxDataLoaded) { SOUNDBANK[SFX_LAUNCH] = launchOwn; armDCacheFlush(SOUNDBANK, sizeof(SOUNDBANK)); }
		launchOwn = 0;
		if (launchRingsAlone) { launchRingsAlone = false; mmEffectCancelAll(); swiWaitForVBlank(); swiWaitForVBlank(); }   // the menu shows after all: its memory is the menu's again
		if (launchHeapEnd) { fake_heap_end = launchHeapEnd; launchHeapEnd = nullptr; }
		launchKeepsMemory(0, 0);
		return false;
	}
	if (launchOwn) return true;
	banksNow();
	if (!sfxDataLoaded || !isDSiMode() || !SOUNDBANK[SFX_LAUNCH]) return false;
	const u8 *const from = (const u8 *)(0x02000000 | (SOUNDBANK[SFX_LAUNCH] & 0xFFFFFF));
	LaunchVoice::Sample s; memcpy(&s, from, LaunchHead);
	bool cut;
	const u32 bytes = LaunchVoice::kept(s, cut), room = (LaunchHead + bytes + 31) & ~31, end = (u32)fake_heap_end & ~31, keep = end - room;
	if (!bytes || !launchFits(keep, end)) return false;
	launchHeapEnd = fake_heap_end; fake_heap_end = (char *)keep;     // the heap does not grow into it
	u8 *const to = (u8 *)keep;
	memcpy(to, &s, LaunchHead); memcpy(to + LaunchHead, from + LaunchHead, bytes);
	if (cut) LaunchVoice::fall(to + LaunchHead, s);
	launchOwn = SOUNDBANK[SFX_LAUNCH];
	launchFrom(keep, end);
	return true;
#else
	(void)stays;
	return false;
#endif
}

FILE *launchVoiceOpen(LaunchVoice::Sample &s) {
	FILE *const f = themeBank();
	if (!f) return nullptr;
	setvbuf(f, nullptr, _IONBF, 0);            // whole sectors, straight to where they stay
	u32 head[3 + MSL_NSAMPS];
	if (fread(head, 4, 3 + MSL_NSAMPS, f) == 3 + MSL_NSAMPS && head[0] == MSL_NSAMPS && !(head[3 + SFX_LAUNCH] & 3) && fseek(f, head[3 + SFX_LAUNCH], SEEK_SET) == 0
		&& fread(&s, 1, sizeof(s), f) == sizeof(s)) return f;
	fclose(f);
	return nullptr;
}

#ifndef HOME_GUEST
// A start whose menu nobody sees (homeSwitch.cpp): of all the sounds this one alone, from the card to where it rings, and it begins.
void SoundControl::launchAlone() {
#ifdef LAUNCH_CARD
	if (sfxDataLoaded || launchHeapEnd || !isDSiMode() || ms().theme == TWLSettings::EThemeSaturn || ms().theme == TWLSettings::EThemeHBL) return;
	LaunchVoice::Sample s;
	FILE *const f = launchVoiceOpen(s);
	if (!f) return;
	bool cut;
	const u32 bytes = LaunchVoice::kept(s, cut), end = (u32)fake_heap_end & ~31;
	const u32 data = ((end - bytes - 31) & ~31) + (ftell(f) & 31), keep = data - LaunchHead;   // the card's sectors on cache lines
	bool there = bytes && launchFits(keep, end);
	if (there) {
		launchHeapEnd = fake_heap_end; fake_heap_end = (char *)(keep & ~31);
		memcpy((void *)keep, &s, LaunchHead);
		there = fread((void *)data, 1, bytes, f) == bytes;
		if (!there) { fake_heap_end = launchHeapEnd; launchHeapEnd = nullptr; }
	}
	fclose(f);
	if (!there) return;
	if (cut) LaunchVoice::fall((void *)data, s);
	mmOnce();
	launchFrom(keep, end);
	mm_sound_effect effect = {{SFX_LAUNCH}, 1024, 0, 255, 128};
	mmEffectEx(&effect);
	launchRingsAlone = true;
#endif
}
#endif

bool SoundControl::launchStaying() const { return launchOwn != 0; }
mm_sfxhand SoundControl::playLaunch(u8 panning)  { if (!sfxDataLoaded) return owe(ThemeBank, SFX_LAUNCH, 1024, panning); snd_launch.panning = panning;  return mmEffectEx(&snd_launch); }
mm_sfxhand SoundControl::playSelect(u8 panning)  { HOME_CUE(5); if (!sfxDataLoaded) return owe(ThemeBank, SFX_SELECT, 1024, panning); snd_select.panning = panning;  return mmEffectEx(&snd_select); }
mm_sfxhand SoundControl::playBack(u8 panning)    { HOME_CUE(6); if (!sfxDataLoaded) return owe(ThemeBank, SFX_BACK, 1024, panning); snd_back.panning = panning;    return mmEffectEx(&snd_back); }
mm_sfxhand SoundControl::playSwitch(u8 panning)  { HOME_CUE(4); if (!sfxDataLoaded) return owe(ThemeBank, SFX_SWITCH, 1024, panning); snd_switch.panning = panning;  return mmEffectEx(&snd_switch); }
mm_sfxhand SoundControl::playStartup(u8 panning) { if (!sfxDataLoaded) return (mm_sfxhand)NULL; mus_startup.panning = panning; return mmEffectEx(&mus_startup); }
mm_sfxhand SoundControl::playStop(u8 panning)    { HOME_CUE(3); if (!sfxDataLoaded) return owe(ThemeBank, SFX_STOP, 1024, panning); snd_stop.panning = panning;    return mmEffectEx(&snd_stop); }
mm_sfxhand SoundControl::playRowEnd() {
	if (!sfxDataLoaded) return owe(ThemeBank, SFX_STOP, 640, 128, 170);
	mm_sound_effect low = snd_stop;
	low.rate = low.rate * 5 / 8; low.volume = 170;
	return mmEffectEx(&low);
}
mm_sfxhand SoundControl::playWrong(u8 panning)   { HOME_CUE(1); navFxNo(); if (!sfxDataLoaded) return owe(ThemeBank, SFX_WRONG, 1024, panning); snd_wrong.panning = panning;   return mmEffectEx(&snd_wrong); }

void SoundControl::beginStream(bool early) {
	if (!stream_source || stream_is_playing) return;
	if (!early) firstPiece(FirstAll);   // what is still missing of it

	// open the stream
	stream_is_playing = true;
	themeAudioTrace = navTrace();
	themeAudioStats.lastTick = 0; // A deliberate stop/resume is not callback starvation.
	mmStreamOpen(&stream);
	themeStreamReady = true;
	SetYtrigger(0);
}

void SoundControl::stopStream() {
	dropMusic();
	if (!stream_source || !stream_is_playing) return;

	// Covers the paths that never go through the browse loop's release (the
	// launches). The lid no longer comes here: it holds the stream instead
	// (pauseStreamForLid), so nothing is released or restarted by a sleep.
	gamePreviewRelease();
	gameSfxUnload();   // The clip rides this stream; it cannot outlive it.
	themeStreamReady = false;
	stream_is_playing = false;
	mmStreamClose();
}

// ---- The lid -----------------------------------------------------------------
// customSleep() used to stopStream() here, which released the title preview and
// the clip (so both restarted from nothing on wake) and cut the music mid-wave.
// Now the stream stays open and the mixer holds it: see streamingaudio.c.
// maxmod keeps asking for samples through the sleep and gets silence, which
// costs one short loop a frame and allocates nothing.
static u32 streamLidLatencyVblanks() {
	// The last sample mixed before the hold is heard once the stream buffer has
	// played out; one vblank more because the mixer runs once a vblank.
	return gameSfxLatencyVblanks() + 1;
}

// The sound timer divisor N the LINKED maxmod programs for this stream, and so the
// rate the speaker really plays at (16756991/N): mmStreamOpen (libmm9.a mm_stream.o,
// +0x80..0x8c, literal 0x00FFB0FF at +0x2a8) computes N = (16756991 + rate/2) / rate.
// It ROUNDS - calico's soundTimerFromHz. gameSfxSoundTimer() truncates (0x1000000 /
// rate, the pre-calico library's arithmetic), which at 16 kHz is 1048 against the
// 1047 this build runs at: 0.1%, found on the emulator as a picture 0.78 of a frame
// behind its sound after a 5 s lid. The lid counts its gap in samples and turns
// them into vblanks with this one.
u32 SoundControl::streamTimerN() {
	const u32 rate = stream.sampling_rate;
	return rate ? (16756991u + rate / 2) / rate : 0;
}

void SoundControl::pauseStreamForLid() {
	startAirLeave();
	if (!stream_source || !stream_is_playing) return;
	u32 ramp = (stream.sampling_rate * STREAM_LID_RAMP_MS) / 1000;
	if (ramp < 1) ramp = 1;
	s32 step = (s32)(STREAM_LID_GAIN_ONE / ramp);
	if (step < 1) step = 1;
	const int irq = enterCriticalSection();
	if (stream_lid_state == STREAM_LID_RUNNING || stream_lid_state == STREAM_LID_EASE_IN) {
		stream_lid_step = step;
		stream_lid_stereo8 = stream.format == MM_STREAM_8BIT_STEREO;
		stream_lid_timer_n = streamTimerN();        // 280095/N samples a vblank: the gap in vblanks
		stream_lid_hold_base = stream_lid_held_samples;
		if (stream_lid_state == STREAM_LID_RUNNING) stream_lid_gain = STREAM_LID_GAIN_ONE;
		stream_lid_state = STREAM_LID_EASE_OUT;   // an ease-in turns round where it is
	} else if (stream_lid_state == STREAM_LID_RESUME) {
		stream_lid_state = STREAM_LID_HELD;       // never picked up: still held
	}
	leaveCriticalSection(irq);
}

bool SoundControl::streamLidSilent() {
	if (!stream_source || !stream_is_playing) return true;
	const int irq = enterCriticalSection();
	const bool held = stream_lid_state == STREAM_LID_HELD;
	const u32 since = vblankCount - stream_lid_pause_vblank;
	leaveCriticalSection(irq);
	return held && since >= streamLidLatencyVblanks();
}

void SoundControl::resumeStreamFromLid() {
	if (!stream_source || !stream_is_playing) return;
	const int irq = enterCriticalSection();
	if (stream_lid_state == STREAM_LID_HELD) {
		stream_lid_state = STREAM_LID_RESUME;
		themeAudioStats.lastTick = 0;   // a held stream is not callback starvation
	} else if (stream_lid_state == STREAM_LID_EASE_OUT) {
		// Opened before the ease had finished: turn round where it is. Nothing
		// was held, so there is no pause to account for.
		stream_lid_resume_vblank = vblankCount;
		stream_lid_pause_duration = 0;
		stream_lid_state = STREAM_LID_EASE_IN;
	}
	leaveCriticalSection(irq);
}

u32 SoundControl::streamLidResumeVblank() { return stream_lid_resume_vblank; }
// 64 bits the mixer adds to in the VBlank interrupt: read in one piece.
u64 SoundControl::streamLidHeldSamples() {
	const int irq = enterCriticalSection();
	const u64 n = stream_lid_held_samples;
	leaveCriticalSection(irq);
	return n;
}
u32 SoundControl::streamLidPauseDuration() { return stream_lid_pause_duration; }
int SoundControl::streamLidState() { return stream_lid_state; }

bool SoundControl::streamLidHeard() {
	if (!stream_source || !stream_is_playing) return true;
	const int irq = enterCriticalSection();
	const int state = stream_lid_state;
	const u32 since = vblankCount - stream_lid_resume_vblank;
	leaveCriticalSection(irq);
	if (state == STREAM_LID_HELD || state == STREAM_LID_RESUME || state == STREAM_LID_EASE_OUT) return false;
	return since >= streamLidLatencyVblanks();
}

void SoundControl::unloadStream() {
	dropMusic();
	if (!stream_source || !stream_is_playing) return;

	// Reloading the music can change the stream's sample rate. Without this the
	// mixer would be re-entered with a stale ring, a stale gain and a resample
	// step computed for the old rate - leftover audio at the wrong pitch.
	// Nothing may be in flight into main RAM while the stream's buffers are freed and
	// reallocated underneath it. gamePreviewRelease() covers every path that goes through
	// the browse loop; this one does not.
	//
	// Order matters at the merge: quiesce the ARM7 engine BEFORE the log write, so the
	// libfat append below does not contend with a chunk still in flight on the card.
	cardRunShutdown();
	// This path does NOT go through gamePreviewRelease() either, so anything the
	// preview has composed but not yet written would go with it.
	gamePreviewFlushLog();
	gameSfxUnload();
	themeStreamReady = false;
	stream_is_playing = false;
	mmStreamClose();
	// updateStream() alone reads them, in this thread, and it stands down from here on.
	if (stream_start_source) fclose(stream_start_source);
	fclose(stream_source);
	stream_start_source = stream_source = NULL;
	firstAt = FirstAll;
	// With DSi features a refused launch comes back to the menu and loads the music again. Its two
	// buffers stay: freed here, small allocations of the launch land in their place and the reload finds
	// no two unbroken blocks (the menu came back silent). The hand-over itself takes nothing from the heap,
	// and loadStream() uses buffers it still holds.
	if (!dsiFeatures()) free_streaming_buf();
}

// Another theme comes: the music eases out while the pictures change, and the hold stays until unloadStream().
void SoundControl::easeOutStream(u32 ms) {
	if (!stream_source || !stream_is_playing) return;
	const s32 step = std::max<s32>(1, (s32)(STREAM_LID_GAIN_ONE / std::max<u32>(1, stream.sampling_rate / 100 * ms / 10)));
	const int irq = enterCriticalSection();   // the mixer sees both or neither
	pauseStreamForLid();
	stream_lid_step = step;
	leaveCriticalSection(irq);
}

void SoundControl::fadeOutStream() {
	startAirLeave();        // nothing of the menu's rings into a game
	startAirMusic(nullptr);
	dropMusic();
	// Every launch path fades the stream out first. Drop the clip's file handle
	// here so no card read is in flight when nds-bootstrap takes over, while
	// letting whatever is already buffered play out under the fade.
	//
	// It is also the last common point before the handoff, so it is where the
	// preview's pending log lines have to reach the card. A launch takes
	// seconds; one append costs nothing here.
	//
	// Same order as unloadStream(): quiesce the ARM7 engine BEFORE the log write, so the
	// libfat append does not contend with a chunk still in flight - and so that nothing of
	// ours can still be landing in main RAM when nds-bootstrap copies a loader over it.
	// Idempotent: cardRunShutdown() returns immediately when the engine is not armed, and
	// gamePreviewRelease() has usually already done it on the browse path.
	cardRunShutdown();
	gamePreviewFlushLog();
	gameSfxCloseSource();
	//fade_out = true; // Bugged
	if ((!launchCardOn() || launchStillOn()) && !launchRingsAlone) fifoSendValue32(FIFO_USER_01, 1); // Fade out on ARM7 side; a start by card does it after its click
}

void SoundControl::cancelFadeOutStream() {
	//fade_out = false;
	//fade_counter = FADE_STEPS;
}

void SoundControl::setStreamDelay(u32 delay) {
	sample_delay_count = delay;
}


// Samples remaining in the fill buffer.
#define SAMPLES_LEFT_TO_FILL (abs(STREAMING_BUF_LENGTH - filled_samples))

// Samples that were already streamed and need to be refilled into the buffer.
#define SAMPLES_TO_FILL (abs(streaming_buf_ptr - filled_samples))

// Updates the background music fill buffer
// Fill the amount of samples that were used up between the
// last fill request and this.

// Precondition Invariants:
// filled_samples <= STREAMING_BUF_LENGTH
// filled_samples <= streaming_buf_ptr

// Postcondition Invariants:
// filled_samples <= STREAMING_BUF_LENGTH
// filled_samples <= streaming_buf_ptr
// A bounded fill may leave fill_requested set for the next main-loop service.
struct ThemeServiceStats {
    u32 calls=0, readCalls=0, readSamples=0, shortReads=0, maxRead=0;
    u32 lastService=0, maxServiceGap=0, imeOff=0;
};
static ThemeServiceStats themeServiceStats;

bool SoundControl::streamCanWait() {
	// What was played is filled in again behind the place that plays; the whole memory lies ahead of it but for this much.
	s32 behind = streaming_buf_ptr - filled_samples;
	if (behind < 0) behind += STREAMING_BUF_LENGTH;
	return !stream_is_playing || behind < STREAMING_BUF_LENGTH / 3;
}
volatile void SoundControl::updateStream() {
	startAirTidy();
	
	if (!stream_is_playing) return;
	if (firstAt < FirstAll) {               // it began before all of its first piece was read
		firstPiece(streaming_buf_ptr > STREAMING_BUF_LENGTH / 4 * 3 ? FirstAll : 4096);
		return;
	}
	themeAudioTrace = navTrace();
	const u32 serviceAt = themeAudioTrace ? navTicks() : 0;
	if(themeAudioTrace) {
		++themeServiceStats.calls;
		if(themeServiceStats.lastService) themeServiceStats.maxServiceGap=std::max(themeServiceStats.maxServiceGap,serviceAt-themeServiceStats.lastService);
		themeServiceStats.lastService=serviceAt;
		if(!REG_IME) ++themeServiceStats.imeOff;
	}
	if (fill_requested && filled_samples < STREAMING_BUF_LENGTH) {
			
		// Reset the fill request
		fill_requested = false;
		int instance_filled = 0;

		// Either fill the max amount, or fill up the buffer as much as possible.
		const int available = std::min(SAMPLES_LEFT_TO_FILL, SAMPLES_TO_FILL);
		// Normally read at most 8KB; allow 16KB to catch up after a slow frame
		// or at higher theme rates. Never drain an entire 192KB buffer here.
		const int instance_to_fill = std::min(available, available > 8192 ? 8192 : 4096);
		const u32 readAt = themeAudioTrace ? navTicks() : 0;

		// If we don't read enough samples, loop from the beginning of the file.
		// Music off: nothing to read, the buffer is silent already.
		instance_filled = ms().dsiMusic == 0 ? instance_to_fill : fread((s16*)fill_stream_buf + filled_samples, sizeof(s16), instance_to_fill, loopingPoint ? stream_source : stream_start_source);
		if (instance_filled < instance_to_fill) {
			fseek(stream_source, seekPos, SEEK_SET);
			instance_filled += fread((s16*)fill_stream_buf + filled_samples + instance_filled,
				 sizeof(s16), (instance_to_fill - instance_filled), stream_source);
			loopingPoint = true;
		}

		#ifdef SOUND_DEBUG
		sprintf(debug_buf, "FC: SAMPLES_LEFT_TO_FILL: %li, SAMPLES_TO_FILL: %li, instance_filled: %i, filled_samples %li, to_fill: %i", SAMPLES_LEFT_TO_FILL, SAMPLES_TO_FILL, instance_filled, filled_samples, instance_to_fill);
    	nocashMessage(debug_buf);
		#endif

		// maintain invariant 0 < filled_samples <= STREAMING_BUF_LENGTH
		filled_samples = std::min<s32>(filled_samples + instance_filled, STREAMING_BUF_LENGTH);
		themeAudioStats.written += instance_filled;
		if(themeAudioTrace) {
			++themeServiceStats.readCalls; themeServiceStats.readSamples+=instance_filled;
			if(instance_filled<instance_to_fill) ++themeServiceStats.shortReads;
			themeServiceStats.maxRead=std::max(themeServiceStats.maxRead,navTicks()-readAt);
		}
		// Only set here: a callback during fread may also have requested work.
		if (instance_to_fill < available) fill_requested = true;

	
	} else if (fill_requested && filled_samples >= STREAMING_BUF_LENGTH) {
		// filled_samples == STREAMING_BUF_LENGTH is the only possible case
		// but we'll keep it at gte to be safe.
		filled_samples = 0;
		// fill_count = 0;
	}
}

// Called only by the main-thread log writer inside an already safe transaction.
// Aggregates bypass the bounded event queue and are never cleared by a report.
void themeAudioReport(FILE *file) noexcept {
    if (!file || !navTrace()) return;
    ThemeAudioStats snapshot;
    const int ime=enterCriticalSection();
    memcpy(&snapshot,(const void*)&themeAudioStats,sizeof(snapshot));
    const s32 cursor=streaming_buf_ptr, filled=filled_samples;
    const bool pending=fill_requested;
    leaveCriticalSection(ime);
    const auto &s=themeServiceStats;
    fprintf(file,"theme callback n=%lu samples=%lu gapMax=%luus runMax=%luus requestMax=%lu\r\n",
        (unsigned long)snapshot.callbacks,(unsigned long)snapshot.consumed,(unsigned long)navTicksToUs(snapshot.maxGap),
        (unsigned long)navTicksToUs(snapshot.maxDuration),(unsigned long)snapshot.maxRequest);
    fprintf(file,"theme supply written=%lu shortPromote=%lu ptr=%ld filled=%ld pending=%d\r\n",
        (unsigned long)snapshot.written,(unsigned long)snapshot.promotionShort,(long)cursor,(long)filled,pending);
    fprintf(file,"theme service n=%lu reads=%lu samples=%lu short=%lu gapMax=%luus readMax=%luus imeOff=%lu cap=8/16KB\r\n",
        (unsigned long)s.calls,(unsigned long)s.readCalls,(unsigned long)s.readSamples,(unsigned long)s.shortReads,
        (unsigned long)navTicksToUs(s.maxServiceGap),(unsigned long)navTicksToUs(s.maxRead),(unsigned long)s.imeOff);
}
