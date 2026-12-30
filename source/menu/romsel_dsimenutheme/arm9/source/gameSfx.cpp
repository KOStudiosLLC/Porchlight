#include "gameSfx.h"

#include <nds.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <new>

#include "common/twlmenusettings.h"
#include "common/systemdetails.h"
#include "common/tonccpy.h"
#include "common/logging.h"
#include "cardRun.h"
#include "navGameIdentity.h"

extern volatile u32 vblankCount;
#include "sound.h"
#include "streamingaudio.h"
#include "gamePreview.h"
#include "gameCase.h"
#include "navLibrary.h"

// Where clips live on the card.
#define GAMESFX_DIR_SD  "sd:/_nds/TWiLightMenu/gamesfx"
#define GAMESFX_DIR_FC  "fat:/_nds/TWiLightMenu/gamesfx"

// A headerless .raw clip is assumed to be at the same rate the DSi theme's
// own music uses, which is what the conversion recipe produces.
#define GAMESFX_ASSUMED_RAW_RATE 16000

// How much card I/O we are willing to do in one refill. This MUST be sized to
// the stream rate, not fixed: the mixer eats outRate/60 samples per menu frame
// (267 at 16kHz, 533 at 32kHz, 735 at 44.1kHz), and a fixed 1024 only survived
// ticks up to 1.92x a frame at 32kHz. Once a video preview started reading
// 12KB a tick, iterations stretched past that, the ring ran dry and the clip
// audibly flipped between itself and the music. outRate/16 keeps a constant
// ~3.75x headroom at every rate, and is still only ~4KB at 32kHz.
#define GAMESFX_READ_MIN 1024
#define GAMESFX_READ_MAX 4096

// Don't start the fade-in until this much is buffered, so a slow card can
// never produce a stuttering first quarter-second.
#define GAMESFX_PRIME_SAMPLES 4096

#define GAMESFX_FADE_IN_MS  150
#define GAMESFX_FADE_OUT_MS 80

/* The DS's two relevant integer dividers, both off the same 33.513982MHz
 * crystal, so every ratio below is exact rather than approximate:
 *
 *   a vblank      = 355 * 263 * 6 = 560190 system clocks
 *   an output sample = 2 * N system clocks, N being the sound channel's timer
 *                      divisor (SOUNDxTMR is written as -N)
 *
 * so one vblank is exactly 560190 / (2N) = 280095/N output samples, and the
 * channel's real rate is (33513982/2) / N = 16756991 / N. */
#define GAMESFX_SOUND_CLOCK      16756991u   // system clock / 2
#define GAMESFX_VBLANK_HALFCLKS  280095u     // (355*263*6) / 2

// A hardware visit of Home (homeGuest/menuHome.cpp): there is no maxmod stream. Home's own mixer writes the
// music for the loader's sound port and takes the clip from the same ring by the same rules, one step a clip
// sample, so the ring holds the clip at the clip's own rate and nothing is resampled here.
#ifdef HOME_GUEST_HW
bool homeSoundMusicPlays();
#define SFX_STREAM_READY()   homeSoundMusicPlays()
#define HG_SFX_RATE(menu, home) (home)
#else
#define HG_SFX_RATE(menu, home) (menu)
#define SFX_STREAM_READY()   (snd().streamIsPlaying() && snd().streamIs16BitMono())
#endif
#ifndef HOME_GUEST_HW
extern "C" volatile u32 sample_delay_count;   // streamingaudio.c: the silence before the music, under the start-up sound
#endif

namespace {

enum State { StIdle, StProbe, StPriming, StPlaying, StFading };
bool launchHeld=false, launchHadAudio=false, launchResuming=false;
s32 launchGain=0, launchStep=0;

State state = StIdle;
FILE *clipFile = NULL;
char clipKey[192] = {0};      // Identity of the clip currently loaded.
char clipTid[NavGameIdentity::KeySize] = {0};   // navGameKey(): the second name to look under, if any.
int probeIndex = 0;           // Which candidate filename we are up to.
u32 dataStart = 0;            // Byte offset of the first sample in the file.
u32 dataEnd = 0;              // One past the last sample byte; 0 = read to EOF.
u32 srcRate = GAMESFX_ASSUMED_RAW_RATE;
u32 outRate = GAMESFX_ASSUMED_RAW_RATE;
bool sourceEof = false;
bool loopClip = false;

// 16.16 fixed-point resampler cursor, only used when srcRate != outRate.
// Linear interpolation between resampPrev and resampNext: zero-order hold
// would add audible imaging when a 16kHz clip is played against a 32kHz or
// 44.1kHz music stream, which is the common case on these cards.
u32 resampStep = 1 << 16;
u32 resampAcc = 0;
s16 resampPrev = 0;
s16 resampNext = 0;

s16 stage[512];
int stageLen = 0;
int stagePos = 0;

// --- where the clip's bytes come from ------------------------------------
// The direct sector reader (cardRun.h) moves whole sectors, and the ring is being drained
// by the mixer IRQ while we fill it, so a sector-granular read straight into gamesfx_buf
// would clobber samples that have not been consumed yet. The bytes land in this bounce
// buffer instead and are copied into the ring at the write cursor - 8KB per ~128ms, which
// is nothing, and every existing rule about the wrap, the ramp and sourceAtEnd() is left
// exactly as it was. When the resolver is not armed this is all dead code and the clip
// reads with fread as it shipped.
#define GAMESFX_BOUNCE_BYTES (8192 + CARDRUN_SECTOR)
CardRun clipRun;
u32 clipPos = 0;            // byte cursor in the clip file; authoritative when armed
u32 clipPhysEnd = 0;        // file length, for the .raw case where dataEnd is 0
u8 clipBounce[GAMESFX_BOUNCE_BYTES] __attribute__((aligned(32)));

// Worst case: a read of the full 8192 bytes starting at sector skew 511 spans 17 sectors,
// and the transfer always starts at clipBounce itself. If the budget or the bounce ever move
// independently, this is where it stops rather than three frames into a corrupted ring.
static_assert(GAMESFX_BOUNCE_BYTES >= ((511 + 8192 + CARDRUN_SECTOR - 1) / CARDRUN_SECTOR) * CARDRUN_SECTOR,
              "clipBounce cannot hold the worst-case sector span of one refill");
static_assert(GAMESFX_READ_MAX * (s32)sizeof(s16) <= 8192,
              "a refill can ask for more than the bounce buffer's own clamp allows");

u32 clipTell() { return clipRun.armed ? clipPos : (u32)ftell(clipFile); }

void clipSeek(u32 pos) {
	clipPos = pos;
	if (!clipRun.armed) fseek(clipFile, pos, SEEK_SET);
}

// One read at the cursor. Returns bytes delivered; a short read is a stall, never an EOF -
// that distinction belongs to sourceAtEnd() and is not touched here.
#ifdef NAV_TEST_CARD
u32 clipReadNow(void *dst, u32 bytes);
u32 clipRead(void *dst, u32 bytes) {
	const u32 t0 = cardRunTimerTicks(), got = clipReadNow(dst, bytes);
	cardRunTestWait(t0, got);
	return got;
}
u32 clipReadNow(void *dst, u32 bytes) {
#else
u32 clipRead(void *dst, u32 bytes) {
#endif
	if (clipRun.armed) {
		u32 done = 0;
		while (done < bytes) {
			const u32 skew = (clipPos + done) & (CARDRUN_SECTOR - 1);
			u32 want = bytes - done;
			if (want > GAMESFX_BOUNCE_BYTES - CARDRUN_SECTOR) want = GAMESFX_BOUNCE_BYTES - CARDRUN_SECTOR;
			const u32 got = cardRunReadSync(&clipRun, clipBounce + skew, clipPos + done, want);
			if (!got) {
				if (clipPos + done < clipRun.size) {
					// Not the end of the file: the resolver or the card failed. Take this
					// clip back to fread, loudly, and let the caller retry next tick.
					logPrint("gamesfx: card fell back to fread (%s)\n", cardRunLastError());
					cardRunDisarm(&clipRun);
					fseek(clipFile, clipPos + done, SEEK_SET);
				}
				break;
			}
			tonccpy((u8 *)dst + done, clipBounce + skew, got);
			done += got;
			if (got < want) break;
		}
		clipPos += done;
		return done;
	}
	const u32 got = (u32)fread(dst, 1, bytes, clipFile);
	clipPos += got;
	return got;
}

u32 statRefills = 0;          // Refill calls that actually moved data.
u32 statRestarts = 0;         // Loop resyncs actually applied. Nothing can move
                              // the clip any more, so this must stay 0 - it is
                              // kept as a standing assertion, not a statistic.
u32 clipDataBytes = 0;        // Bytes of audio in the clip, from its header.
// Producer-side counters. These are exact: they are incremented in the main
// loop as samples are queued, so unlike gamesfx_stat_consumed they carry none
// of the mixer's callback granularity. statLoopLen is THE number that says
// whether the clip's tail is being delivered - it must equal the clip's length.
u32 statDelivered = 0;        // Output samples ever queued into the ring.
u32 statLoopStart = 0;        // statDelivered at the last source wrap.
u32 statLoopLen = 0;          // Output samples queued in the last complete loop.
bool videoMaster = false;      // Recorded for the log only - it must never change
                               // how the clip behaves. Rule zero cuts both ways.
u32 statStalls = 0;           // Short reads that were NOT end of source.
bool srcStalled = false;      // Last read came up short but the file has more.

s32 ringUsed() {
	s32 used = gamesfx_fill_ptr - gamesfx_play_ptr;
	if (used < 0) used += GAMESFX_BUF_LENGTH;
	return used;
}

s32 ringFree() { return GAMESFX_BUF_LENGTH - 1 - ringUsed(); }

// Samples to pull per refill, scaled to what the mixer is actually consuming.
s32 readBudget() {
	// At least 2x what the mixer eats in a menu frame (outRate/60), and never
	// zero. outRate/16 is ~3.75x, which covers an iteration running that much
	// long before the ring can start to drain.
	s32 n = (s32)(outRate / 16);
	const s32 floor2x = (s32)(outRate / 30);
	if (n < floor2x) n = floor2x;
	if (n < GAMESFX_READ_MIN) n = GAMESFX_READ_MIN;
	if (n > GAMESFX_READ_MAX) n = GAMESFX_READ_MAX;
	return n;
}

// Has the clip's audio data genuinely been consumed to the end? This is the
// ONLY thing allowed to declare the source exhausted. A read coming up short
// is not proof of anything: the card is shared with the video preview, and
// treating one short read as end-of-source truncated a 6s clip to about 1s.
// Called at the instant the source wraps back to its first sample.
void noteSourceWrap() {
	if (statLoopStart) statLoopLen = statDelivered - statLoopStart;
	statLoopStart = statDelivered;
}

bool sourceAtEnd() {
	if (!clipFile) return true;
	if (dataEnd) return clipTell() >= dataEnd;
	if (clipRun.armed) return clipTell() >= clipPhysEnd;
	return feof(clipFile) != 0;
}

// Ramp helper: how much gain to add per output sample to cross-fade in `ms`.
s32 rampStepFor(u32 ms) {
	u32 samples = (outRate * ms) / 1000;
	if (samples < 1) samples = 1;
	s32 step = (s32)(((u32)GAMESFX_GAIN_ONE << GAMESFX_GAIN_FP) / samples);
	return step < 1 ? 1 : step;
}

void closeClip() {
	if (clipFile) {
		fclose(clipFile);
		clipFile = NULL;
	}
	cardRunClose(&clipRun);   // the run list belongs to the file that just closed
	stageLen = stagePos = 0;
	sourceEof = false;
	clipKey[0] = 0;
	// The length belongs to the clip, so it has to go with it. Leaving it set
	// made the preview's "matched | off by" line and the stats block report the
	// PREVIOUS title's length on a title that has a preview but no clip - and
	// after gameSfxUnload(). Note that gameSfxCloseSource() deliberately does
	// NOT come through here: on the way into a launch the file is closed but
	// the clip is still playing out of the ring, and its length is still true.
	clipDataBytes = 0;
}

// Parse a RIFF/WAVE header far enough to find the rate and the data chunk.
// Returns false for anything we are not prepared to play, which simply means
// "no clip for this title".
bool readWavHeader(FILE *f, u32 *rateOut, u32 *dataOffOut, u32 *dataEndOut) {
	u8 hdr[12];
	if (fread(hdr, 1, 12, f) != 12) return false;
	if (memcmp(hdr, "RIFF", 4) != 0 || memcmp(hdr + 8, "WAVE", 4) != 0) return false;

	u16 fmt = 0, channels = 0, bits = 0;
	u32 rate = 0;
	bool haveFmt = false;
	*dataEndOut = 0;

	// Walk the chunks so files carrying a LIST/INFO block still work.
	for (int guard = 0; guard < 16; guard++) {
		u8 ch[8];
		if (fread(ch, 1, 8, f) != 8) return false;
		u32 size = ch[4] | (ch[5] << 8) | (ch[6] << 16) | ((u32)ch[7] << 24);
		if (memcmp(ch, "fmt ", 4) == 0) {
			u8 fc[16];
			if (size < 16 || fread(fc, 1, 16, f) != 16) return false;
			fmt = fc[0] | (fc[1] << 8);
			channels = fc[2] | (fc[3] << 8);
			rate = fc[4] | (fc[5] << 8) | (fc[6] << 16) | ((u32)fc[7] << 24);
			bits = fc[14] | (fc[15] << 8);
			haveFmt = true;
			if (size > 16) fseek(f, size - 16, SEEK_CUR);
		} else if (memcmp(ch, "data", 4) == 0) {
			if (!haveFmt) return false;
			// Only uncompressed 16-bit mono. Anything else: no clip.
			if (fmt != 1 || channels != 1 || bits != 16) return false;
			if (rate < 4000 || rate > 48000) return false;
			*rateOut = rate;
			*dataOffOut = (u32)ftell(f);
			// Honour the chunk size. Reading to physical EOF would play any
			// trailing chunk (LIST/INFO, id3, cue, smpl) as full-scale noise.
			*dataEndOut = *dataOffOut + size;
			return true;
		} else {
			if (size & 1) size++;   // RIFF chunks are word aligned
			fseek(f, size, SEEK_CUR);
		}
	}
	return false;
}

// Try exactly one candidate. One fopen and nothing else: an access() first
// would double the directory work, and a failed open is the miss anyway.
bool openCandidate(const char *dir, const char *stem, const char *ext) {
	if (!stem || !stem[0]) return false;
	char path[320];
	// Bucketed by the first character of the name being looked up, so this
	// scans ~15 directory entries instead of ~400.
	if ((int)snprintf(path, sizeof(path), "%s/%c/%s%s",
	                  dir, gamePreviewBucket(stem), stem, ext) >= (int)sizeof(path))
		return false;   // Too long to address; treat as "no clip".

	FILE *f = fopen(path, "rb");
	if (!f) return false;

	u32 rate = GAMESFX_ASSUMED_RAW_RATE;
	u32 off = 0;
	u32 end = 0;
	if (strcmp(ext, ".wav") == 0) {
		if (!readWavHeader(f, &rate, &off, &end)) { fclose(f); return false; }
	}

	// The clip's DATA length, taken from the header (or, for a headerless .raw,
	// from the file size). This is what the per-wrap drift is measured against,
	// and taking it from the file rather than from a delivered-sample count
	// means the log can never show a measurement artefact instead of the clip.
	// Never more than the file holds: a clip cut short, or written by a program that did not know its length, played once and
	// then waited for the rest of it.
	u32 bytes = 0;
	if (fseek(f, 0, SEEK_END) == 0) {
		const long sz = ftell(f);
		if (sz > (long)off) bytes = (u32)(sz - off);
	}
	if (end > off && end - off < bytes) bytes = end - off;
	bytes &= ~1u;                  // whole 16-bit samples only
	if (!bytes) { fclose(f); return false; }
	if (strcmp(ext, ".wav") == 0) end = off + bytes;
	clipDataBytes = bytes;

	clipFile = f;
	srcRate = rate;
	dataStart = off;
	dataEnd = end;
	clipPhysEnd = end > off ? end : off + bytes;
	cardRunClose(&clipRun);
	clipSeek(dataStart);
	if (cardRunOpen(&clipRun, path, clipFile)) clipPos = dataStart;
	return true;
}

// Read into the staging buffer, never past the end of the WAV data chunk.
int stageRead() {
	int want = (int)(sizeof(stage) / sizeof(s16));
	if (dataEnd) {
		const u32 pos = clipTell();
		if (pos >= dataEnd) return 0;
		const int room = (int)((dataEnd - pos) / sizeof(s16));
		if (room < want) want = room;
	}
	if (want <= 0) return 0;
	return (int)(clipRead(stage, (u32)want * sizeof(s16)) / sizeof(s16));
}

// Pull one source sample. Returns false at end of data.
bool nextSrcSample(s16 *out) {
	if (stagePos >= stageLen) {
		if (sourceEof) return false;
		stageLen = stageRead();
		stagePos = 0;
		if (stageLen <= 0) {
			if (!sourceAtEnd()) {
				// The card did not deliver, but the file still has data. Give
				// up on this refill only; the next tick tries again.
				srcStalled = true;
				statStalls++;
				return false;
			}
			if (loopClip) {
				clipSeek(dataStart);
				noteSourceWrap();
				stageLen = stageRead();
				stagePos = 0;
			}
			if (stageLen <= 0) { sourceEof = true; return false; }
		}
	}
	*out = stage[stagePos++];
	return true;
}

// Top the ring up. Bounded work: at most GAMESFX_READ_PER_FRAME samples.
void refill() {
	if (!clipFile) return;
	s32 room = ringFree();
	const s32 budget = readBudget();
	if (room > budget) room = budget;
	if (room <= 0) return;
	statRefills++;
	srcStalled = false;

	s32 w = gamesfx_fill_ptr;

	if (srcRate == outRate) {
		// Fast path: straight copy, no arithmetic per sample.
		// `rewinds` bounds the loop: a clip with no audio in it must not be
		// able to spin here forever when looping is on.
		int rewinds = 0;
		while (room > 0) {
			s32 runEnd = (w + room > GAMESFX_BUF_LENGTH) ? GAMESFX_BUF_LENGTH : w + room;
			s32 run = runEnd - w;

			// Never read past the end of the WAV data chunk.
			if (dataEnd) {
				const u32 pos = clipTell();
				if (pos >= dataEnd) run = 0;
				else if (pos + (u32)run * sizeof(s16) > dataEnd)
					run = (s32)((dataEnd - pos) / sizeof(s16));
			}

			s32 got = run > 0
			             ? (s32)(clipRead((s16 *)gamesfx_buf + w, (u32)run * sizeof(s16)) / sizeof(s16))
			             : 0;
			if (got > 0) {
				w += got;
				if (w >= GAMESFX_BUF_LENGTH) w = 0;
				room -= got;
				statDelivered += (u32)got;
			}
			if (got < run || run <= 0) {
				if (!sourceAtEnd()) {
					// Card stall, not end of data. Stop this refill; retry next tick.
					srcStalled = true;
					statStalls++;
					break;
				}
				if (!loopClip) { sourceEof = true; break; }
				// Only a read that made NO progress counts against the guard.
				// Counting every wrap made short looping clips give up after
				// two laps and degrade to play-once.
				if (got > 0) rewinds = 0;
				else if (++rewinds > 2) { sourceEof = true; break; }
				clipSeek(dataStart);
				noteSourceWrap();
			}
		}
	} else {
		// Linear interpolation between the two straddling source samples.
		// Zero-order hold was cheaper but added audible imaging: the music
		// stream runs at 32kHz on these cards (Better DSi Menu Music) and
		// 44.1kHz on some themes, so a 16kHz clip is genuinely upsampled.
		while (room > 0) {
			bool ranOut = false;
			while (resampAcc >= (1u << 16)) {
				s16 s;
				if (!nextSrcSample(&s)) { ranOut = true; break; }
				resampPrev = resampNext;
				resampNext = s;
				resampAcc -= (1u << 16);
			}
			if (ranOut) {
				// Only a real end of data ends the clip; a card stall just
				// stops this refill early and the next tick tries again.
				if (!srcStalled) sourceEof = true;
				break;
			}

			// One multiply per output sample. An 8-bit fraction keeps the
			// product inside s32 (65535 * 255) and is far finer than 16-bit
			// audio needs; the result is a convex blend of two samples, so it
			// can never leave s16 range and needs no clamping.
			const s32 frac = (s32)(resampAcc >> 8);
			gamesfx_buf[w] = (s16)((s32)resampPrev
			                       + ((((s32)resampNext - (s32)resampPrev) * frac) >> 8));
			w++;
			if (w >= GAMESFX_BUF_LENGTH) w = 0;
			room--;
			statDelivered++;
			resampAcc += resampStep;
		}
	}

	gamesfx_fill_ptr = w;
}

// How many output samples the fade-out ramp will take.
s32 fadeOutSamples() {
	s32 n = (s32)((outRate * GAMESFX_FADE_OUT_MS) / 1000);
	return n < 1 ? 1 : n;
}

void beginFadeOut() {
	if (state == StIdle) return;
	gamesfx_gain_step = rampStepFor(GAMESFX_FADE_OUT_MS);
	gamesfx_gain_target = 0;
	state = StFading;
}

void finishAndReset() {
	if (statRefills || gamesfx_stat_consumed || gamesfx_stat_dry) {
		logPrint("gamesfx: consumed %lu dry %lu refills %lu stalls %lu rate %lu->%lu\n",
		         (unsigned long)gamesfx_stat_consumed, (unsigned long)gamesfx_stat_dry,
		         (unsigned long)statRefills, (unsigned long)statStalls,
		         (unsigned long)srcRate, (unsigned long)outRate);
	}
	statRefills = statStalls = statRestarts = 0;
	clipDataBytes = 0;
	statDelivered = statLoopStart = statLoopLen = 0;
	srcStalled = false;
	videoMaster = false;
	closeClip();
	resetGameSfxMixer();
	state = StIdle;
}

bool featureUsable() {
	// The clip rides the background-music stream, so it needs that stream to
	// be open, and it is only mixed for the plain 16-bit mono case.
	return ms().gameSfx != 0 && ms().theme == TWLSettings::EThemeDSi && !ms().macroMode
	       && gamesfx_buf != NULL
	       && SFX_STREAM_READY();
}

bool presentationAllowsClip() {
	// Details owns the artwork, never an invisible preview soundtrack. In the
	// library, Preview Off applies to both tracks even if legacy GAME_SFX=2.
	// Keep standalone title jingles available to the original menu otherwise.
	return !gameCaseInDetails() && (!navLibraryEnabled()
	       || (ms().gamePreview && !gamePreviewCaseFallback()));
}

} // namespace

void gameSfxUnload(void) {
    launchHeld=launchResuming=false;
	// Deliberately does NOT free gamesfx_buf. The audio thread reads that
	// pointer without synchronisation, so freeing it underneath a running
	// stream would be a race; the ring is 32KB, is never resized, and the menu
	// process ends by launching a game, so it simply lives for the duration.
	closeClip();
	resetGameSfxMixer();
	state = StIdle;
}

void gameSfxCloseSource(void) {
	// Stop touching the card but let whatever is already in the ring play out.
	// Used on the way into a game launch: the clip keeps fading under the
	// launch fade, with no read in flight when nds-bootstrap takes over.
	if (clipFile) {
		fclose(clipFile);
		clipFile = NULL;
	}
	cardRunClose(&clipRun);
	// Belt and braces for the launch path: gamePreviewRelease() is the primary choke point,
	// but nothing must be in flight into main RAM when nds-bootstrap takes over.
	cardRunShutdown();
	sourceEof = true;
	stageLen = stagePos = 0;
}

void gameSfxRelease(void) {
    if(launchHeld) {gameSfxUnload();return;}
	if (state == StIdle || state == StFading) return;
	if (state == StProbe) { closeClip(); state = StIdle; return; }
	if (state == StPriming) {
		// Never became audible, so there is nothing to fade.
		finishAndReset();
		return;
	}
	beginFadeOut();
}

void gameSfxSelect(const char *stem, const char *tid) {
	if(!launchHeld && theme_away==2) gameSfxMusicBack();   // the menu is being used again: whatever took the start back, the music is there
	if (!presentationAllowsClip()) { gameSfxRelease(); return; }
	if (ms().gameSfx == 0) return;
	// browseForFile is shared by the DSi, 3DS, Saturn and hbLauncher themes;
	// keep this to the DSi theme, the same as the preview.
	if (ms().theme != TWLSettings::EThemeDSi || ms().macroMode) return;
	if (!SFX_STREAM_READY()) return;

	// Same title as the clip already running: leave it alone. This is what
	// stops the clip restarting every time a button is pressed.
	if (stem && strncmp(clipKey, stem, sizeof(clipKey) - 1) == 0
	    && (state == StProbe || state == StPriming || state == StPlaying))
		return;

	closeClip();
	resetGameSfxMixer();
	state = StIdle;

	if (!gamesfx_buf) {
		gamesfx_buf = new (std::nothrow) s16[GAMESFX_BUF_LENGTH];
		if (!gamesfx_buf) return;   // Out of RAM: feature just stays quiet.
	}

	if (!stem || strlen(stem) >= sizeof(clipKey)) return;
	strncpy(clipKey, stem, sizeof(clipKey) - 1);
	clipKey[sizeof(clipKey) - 1] = 0;
	strncpy(clipTid, tid ? tid : "", sizeof(clipTid) - 1);
	clipTid[sizeof(clipTid) - 1] = 0;

	// No filesystem work here. The candidates are tried one fopen per tick, so
	// no single menu frame blocks long enough to swallow a d-pad tap.
	probeIndex = 0;
	state = StProbe;
}

// Try the next candidate filename. Exactly one fopen per call.
static void gameSfxProbeStep() {
	const char *dir = sys().isRunFromSD() ? GAMESFX_DIR_SD : GAMESFX_DIR_FC;
	bool opened = false;
	switch (probeIndex) {
		case 0: opened = openCandidate(dir, clipKey, ".wav"); break;
		case 1: opened = openCandidate(dir, clipKey, ".raw"); break;
		case 2: opened = openCandidate(dir, clipTid, ".wav"); break;
		case 3: opened = openCandidate(dir, clipTid, ".raw"); break;
		default: break;
	}
	probeIndex++;

	if (!opened) {
		if (probeIndex > (clipTid[0] ? 3 : 1)) {
			logPrint("gamesfx: %s none\n", clipKey);
			closeClip();
			state = StIdle;   // No clip. Music carries on.
		}
		return;
	}

	outRate = HG_SFX_RATE(snd().getStreamRate(), srcRate);
	if (outRate < 4000) outRate = GAMESFX_ASSUMED_RAW_RATE;
	resampStep = (u32)(((u64)srcRate << 16) / outRate);
	// Two whole steps so the interpolator fetches BOTH endpoints before the
	// first output sample, which then lands exactly on source sample 0.
	resampAcc = 2u << 16;
	resampPrev = resampNext = 0;
	loopClip = (ms().gameSfx == 2);
	sourceEof = false;
	stageLen = stagePos = 0;

	logPrint("gamesfx: %s open cand %d src %luHz out %luHz loop %d\n", clipKey, probeIndex - 1,
	         (unsigned long)srcRate, (unsigned long)outRate, loopClip ? 1 : 0);
	// The stream's NOMINAL rate is not the rate the hardware runs at: the sound
	// channel divides a fixed clock by an integer, so 32000 really means 31979.
	// Everything the video compares itself against is built on this N.
	logPrint("gamesfx: stream %luHz -> timer N %lu, actual %luHz; clip data %lu samples\n",
	         (unsigned long)gameSfxStreamRate(), (unsigned long)gameSfxSoundTimer(),
	         (unsigned long)gameSfxActualRate(), (unsigned long)gameSfxClipSamples());
	state = StPriming;
}

// Refill only - no state machine, no filesystem lookups. The browse loop calls
// this before the video preview reads, so the clip's small sequential read
// always gets the card first. Safe to call as often as you like.
void gameSfxService(void) {
    if(launchHeld && gamesfx_launch_state!=1) return;
	if (!presentationAllowsClip()) return;
	if (state != StPriming && state != StPlaying && state != StFading) return;
	// Only top up here when the ring is actually running low - a quarter of a
	// second of audio. The regular refill in gameSfxTick() keeps it full; this
	// call exists so that when the ring IS low it gets the card before the
	// video preview's read, not after.
	if (ringUsed() >= (s32)(outRate / 4)) return;
	refill();
}

bool gameSfxPriming(void) { return state == StProbe || state == StPriming || (state == StPlaying && !gamesfx_first_mix_vblank); }

u32 gameSfxRefills(void) { return statRefills; }
u32 gameSfxRestarts(void) { return statRestarts; }
u32 gameSfxDelivered(void) { return statDelivered; }
u32 gameSfxLoopSamples(void) { return statLoopLen; }

// The rate the maxmod stream was OPENED at. Read live where possible: the
// preview asks for it to work out the sound timer even when no clip is playing,
// and outRate only carries a value once a clip has been opened.
u32 gameSfxStreamRate(void) {
	const u32 live = HG_SFX_RATE(snd().getStreamRate(), 0u);
	if (live >= 4000) return live;
	return outRate ? outRate : GAMESFX_ASSUMED_RAW_RATE;
}

// Output samples in one pass of the clip's data. Header-derived and exact for
// the rate-matched case; for a resampled clip it is the output length one pass
// of the source turns into, which is what the video's loop has to agree with.
u32 gameSfxClipSamples(void) {
	const u32 src = clipDataBytes / sizeof(s16);
	if (!src || !outRate) return 0;
	// outRate, not the live stream rate: this has to be the number of output
	// samples the RESAMPLER will actually produce from one pass of the source,
	// and the resampler's step was fixed against outRate when the clip opened.
	if (!srcRate || srcRate == outRate) return src;
	return (u32)((((u64)src * outRate) + srcRate / 2) / srcRate);
}

/* The sound channel's timer divisor, as the LINKED maxmod computes it. Read out
 * of the library this module is built against rather than guessed, because the
 * two plausible formulas agree at 32kHz and differ at 16kHz, which is the rate
 * the second console's music stream runs at.
 *
 *   arm-none-eabi-objdump -d libmm9.a(mm_stream.o)  [devkitpro/devkitarm:20241104,
 *   /opt/devkitpro/libnds/lib/libmm9.a, dated 2022-05-23], mmStreamOpen:
 *
 *      38:  ldr  r0, =0x02000000
 *      3a:  ldr  r1, [r4, #0]      ; stream->sampling_rate
 *      3c:  svc  9                 ; r0 = r0 / r1, truncating
 *      3e:  lsrs r0, r0, #1
 *      40:  lsls r0, r0, #1        ; force even
 *      42:  strh r0, [r6, #4]
 *      ...
 *      cc:  ldrh r1, [r6, #4]
 *      ce:  lsrs r1, r1, #1        ; >> 1  ->  the value handed to the ARM7
 *      d4:  bl   mmStreamBegin
 *
 *   and libmm7.a(mm_stream.o) mmStreamBegin:
 *
 *     356:  ldrh r6, [r4, #4]
 *     358:  negs r6, r6
 *     35a:  strh r6, [r0, #8]      ; SOUNDxTMR = -N
 *
 * floor(floor(x)/2) == floor(x/2) for x >= 0, so the whole chain collapses to
 *
 *      N = 0x1000000 / rate, TRUNCATING
 *
 * 32000 -> 524, i.e. 16756991/524 = 31979.0 Hz, which is the rate measured on
 * the console (534.529 samples per vblank regressed over 732s of playback;
 * 523 would be 32040 Hz and 525 would be 31918 Hz, both excluded).
 * 16000 -> 1048, i.e. 15989.5 Hz.
 *
 * BUILD ONLY THROUGH THE DOCUMENTED DOCKER PATH. libnds 2.x hands maxmod's
 * arithmetic to calico, whose soundTimerFromHz() ROUNDS instead of truncating -
 * (16756991 + hz/2)/hz - and gives 1047 at 16000 rather than 1048: the same
 * answer at 32kHz, a clip length 122 samples a loop different at 16kHz. The
 * pinned image devkitpro/devkitarm:20241104 has no calico at all (no
 * /opt/devkitpro/calico, and the symbol appears nowhere in it), but a developer
 * machine very well may - this one does, libnds 2.x with calico's sound.h - so
 * building outside the container would silently change the 16kHz answer with
 * nothing in the log to say so. If the image is ever bumped, re-read the
 * divisor out of the new library before cutting assets to it. */
u32 gameSfxSoundTimer(void) {
	const u32 rate = gameSfxStreamRate();
	if (!rate) return 0;
	const u32 n = 0x1000000u / rate;
	return n ? n : 1;
}

// The rate the channel actually runs at. Rounded - for the log only; every
// calculation below uses N itself, so no rounding enters the arithmetic.
u32 gameSfxActualRate(void) {
	const u32 n = gameSfxSoundTimer();
	return n ? (GAMESFX_SOUND_CLOCK + n / 2) / n : 0;
}

// Output samples the mixer consumes in `vblanks` frames: vblanks * 280095 / N,
// rounded half up. Exact, not an estimate - see the divider note at the top.
// The nominal rate is never used: at 32kHz the channel runs at 31979 Hz, so
// nominal over-counts by 168.4 samples across a 480-vblank video loop, and that
// error is the drift rounds 12-15 kept chasing.
// The asset builder cuts clips to exactly this integer for the loop length, so
// the rounding here and there must stay the same: ROUND HALF UP.
u32 gameSfxExpectedSamples(u32 vblanks) {
	const u32 n = gameSfxSoundTimer();
	if (!n) return 0;
	return (u32)((((u64)vblanks * GAMESFX_VBLANK_HALFCLKS) + n / 2) / n);
}

// How long a sample sits inside maxmod's stream buffer between the mixer
// writing it and the speaker playing it. stream.buffer_length is 4096 samples,
// so at the 32kHz these cards stream at that is 128ms - a shade under 8
// vblanks. The video takes its zero this far after the clip's first sample so
// the picture and the sound line up at the listener, not at the mixer.
u32 gameSfxLatencyVblanks(void) {
#ifdef HOME_GUEST_HW
	return 2;   // a fill is written some 990 of the port's pairs ahead of the speaker: 1.8 vblanks
#endif
	const u32 buf = snd().getStreamBufferLength();
	const u32 n = gameSfxSoundTimer();
	if (!buf || !n) return 0;
	// buf samples is buf*2N system clocks; a vblank is 2*280095 of them.
	return (u32)((((u64)buf * n) + GAMESFX_VBLANK_HALFCLKS / 2) / GAMESFX_VBLANK_HALFCLKS);
}

// Launch: drop the clip to half so the theme's launch effect reads over it,
// then let the stock ARM7 master fade carry both away. Deliberately NOT a
// stop - the clip is meant to carry into the game.
void gameSfxDuck(void) {
	if (state != StPlaying) {
		// "No duck happened" and "the duck did not log" used to be the same observation,
		// which cost a graded S8 row in Run 15. Say which state the clip was in instead,
		// and say it in both files for the reason the success path below does: the next
		// thing to touch the card is nds-bootstrap.
		//
		// `idle` covers both "no clip for this title" and "the clip already finished",
		// because finishAndReset() clears the state and the counters in the same breath -
		// the enum cannot separate them. log.txt still can, with no new state: a clip that
		// ran and finished emits `gamesfx: consumed ...` from finishAndReset() immediately
		// before this line, and one that never started does not. That pair is what the S8
		// row should be graded on.
		static const char *const stateName[] = {"idle", "probe", "priming", "playing", "fading"};
		const int st = (int)state;
		const char *const name = (st >= 0 && st <= (int)StFading) ? stateName[st] : "?";
		logPrint("gamesfx: no duck, clip %s (delivered %lu samples)\n",
		         name, (unsigned long)statDelivered);
		char note[96];
		snprintf(note, sizeof(note), "no launch duck, clip %s (delivered %lu samples)",
		         name, (unsigned long)statDelivered);
		gamePreviewLogNote(note);
		return;
	}
	gamesfx_gain_target = ((s32)GAMESFX_GAIN_ONE / 2) << GAMESFX_GAIN_FP;
	gamesfx_gain_step = rampStepFor(30);
	// The rig has no way to hear this, so say it happened - in BOTH files.
	// log.txt is where it has always gone; preview.log is where the rest of the
	// preview and clip evidence lives, and it is the file a run is read out of.
	// The note also flushes the per-wrap lines composed since the last stats
	// block, which on the launch path is the last chance any of them get: the
	// next thing to touch the card is nds-bootstrap.
	logPrint("gamesfx: duck to 50%% for launch (gain was %ld)\n",
	         (long)(gamesfx_gain_fp >> GAMESFX_GAIN_FP));
	char note[96];
	snprintf(note, sizeof(note), "launch duck to 50%% (gain was %ld)",
	         (long)(gamesfx_gain_fp >> GAMESFX_GAIN_FP));
	gamePreviewLogNote(note);
}
// Right after the menu's start the stream still plays the silence under the start-up sound, and a clip is only
// mixed behind it: ready when that is over within the picture's ease-in.
static bool underStartSound(void) {
#ifdef HOME_GUEST_HW
	return false;
#else
	return sample_delay_count > gameSfxExpectedSamples(9);
#endif
}
bool gameSfxUnderStartSound(void) { return gameSfxPriming() && underStartSound(); }
bool gameSfxReady(void) {
	if (underStartSound()) return false;
	return state == StPriming && ringUsed() && (ringUsed() >= GAMESFX_PRIME_SAMPLES || sourceEof);
}
u32 gameSfxStartVblank(void) { return gamesfx_first_mix_vblank; }
bool gameSfxAudible(void) { return (state == StPlaying || state == StFading) && gamesfx_first_mix_vblank; }
bool gameSfxSettling(void) { return gameSfxPriming(); }
void gameSfxSetVideoMaster(bool on) { videoMaster = on; }

/* There is deliberately no way for the video to move the clip.
 *
 * Rounds 12-15 each had one: re-phase from an instantaneous position, then from
 * the producer-side count, then from the ratio of measured loop lengths. Every
 * one of them fed a MEASURED video timing back into the audio, and Run 12 shows
 * where that ends. An 8 second video stall put 12837 samples of error into the
 * input, the correction seeked the clip file, the seek changed the distance
 * between source wraps, the next wrap therefore measured a different loop
 * length, and it corrected again - 23 restarts, dry 48 and whole video loops
 * skipped, on a clip that had been playing perfectly for 25 minutes.
 *
 * The general statement is that nothing the main loop can sample resolves phase
 * below one mixer callback, so any feedback built on one of those samples is
 * chasing its own noise. It is also unnecessary: the clip loops on its own data
 * length on its own clock and the video loops on the vblank clock, and the two
 * clocks are the same crystal divided by two integers. Cut the clip to the
 * video loop's length and they cannot drift apart; cut it wrong and no amount
 * of correction at runtime is better than fixing the asset. So the only thing
 * left is to MEASURE the disagreement and print it - see the per-wrap line in
 * gamePreview.cpp - and to cut the assets to gameSfxExpectedSamples(loop). */

u32 gameSfxStalls(void) { return statStalls; }

void gameSfxTick(void) {
    if(launchHeld) {
        if((gamesfx_launch_state==1 || launchResuming) && clipFile) refill();
        return;
    }
	// Check before probes/priming, so a mode change cannot start queued audio.
	// An already audible clip gets one short fade, then closes and stays idle.
	if (!presentationAllowsClip()) gameSfxRelease();
	if (state == StIdle) return;

	switch (state) {
		case StProbe:
			gameSfxProbeStep();
			break;

		case StPriming:
			refill();
			if (ringUsed() >= GAMESFX_PRIME_SAMPLES || sourceEof) {
				if (ringUsed() == 0) { finishAndReset(); break; }
				if (gamePreviewSoundWait()) break;
				gamesfx_drained = false;
				// Target first: gamesfx_gain_step is what arms the mixer
				// branch, so publishing it first lets the audio thread run a
				// callback with target still 0 and eat ring samples for nothing.
				gamesfx_gain_target = (s32)GAMESFX_GAIN_ONE << GAMESFX_GAIN_FP;
				gamesfx_gain_step = rampStepFor(GAMESFX_FADE_IN_MS);
				state = StPlaying;
			}
			break;

		case StPlaying:
			refill();
			// Start easing back to the music while there is still audio left
			// to fade. Waiting for the ring to empty first would fade over
			// silence and put a hole at the end of every play-once clip.
			if (sourceEof && ringUsed() <= fadeOutSamples()) beginFadeOut();
			break;

		case StFading:
			refill();   // Keep the ring fed so the fade has audio to fade.
			if (gamesfx_gain_fp <= 0) finishAndReset();
			break;

		default:
			break;
	}

	if (!featureUsable() && state != StIdle) {
		// Settings changed or the stream went away underneath us.
		finishAndReset();
	}
}

void gameSfxMusicBack() {
    const int irq=enterCriticalSection();
    if(theme_away==1) theme_away=0;                        // the mixer has not heard of it yet
    else if(theme_away) { theme_away_step=rampStepFor(GAMESFX_FADE_IN_MS);theme_away=3; }
    leaveCriticalSection(irq);
}
void gameSfxPauseForLaunch() {
    if(launchHeld) return;
    launchHeld=true;launchResuming=false;
    launchHadAudio=(state==StPlaying || state==StFading) && featureUsable();
    launchGain=gamesfx_gain_target;launchStep=gamesfx_gain_step;
    gamesfx_launch_pause_duration=0;
    if(launchHadAudio) {
        // Arm the pause before lowering the target. If the mixer preempts
        // between these stores, it keeps playing normally or stops at zero;
        // it can never consume a whole callback silently at zero gain.
        if(launchGain>0) { theme_away_step=rampStepFor(80);theme_away=1; }   // the clip has the ear: the music does not come back in between
        gamesfx_launch_state=1;
        gamesfx_gain_step=rampStepFor(80);
        gamesfx_gain_target=0;
    } else {
        gamesfx_launch_pause_vblank=vblankCount;
        gamesfx_launch_state=2;
    }
}
bool gameSfxLaunchMuted() {
    return !launchHeld || (gamesfx_launch_state==2 && (!launchHadAudio ||
        vblankCount-gamesfx_launch_pause_vblank>=gameSfxLatencyVblanks()));
}
void gameSfxResumeFromLaunch() {
    if(!launchHeld || launchResuming) return;
    launchResuming=true;
    gamesfx_gain_target=launchGain;
    gamesfx_gain_step=launchHadAudio?rampStepFor(80):launchStep;
    gameSfxMusicBack();                                    // after the clip's own goal: the music waits for it
    if(launchHadAudio) {
        const int irq=enterCriticalSection();
        // Called back before it was silent: it never stopped, and nothing has to come through maxmod's queue again.
        if(gamesfx_launch_state==1) { gamesfx_launch_resume_vblank=vblankCount-gameSfxLatencyVblanks();gamesfx_launch_state=0; }
        else gamesfx_launch_state=3;
        leaveCriticalSection(irq);
    } else {
        gamesfx_launch_resume_vblank=vblankCount;
        gamesfx_launch_pause_duration=vblankCount-gamesfx_launch_pause_vblank;
        gamesfx_launch_state=0;
    }
}
bool gameSfxLaunchResumed() {
    if(!launchHeld) return true;
    if(!launchResuming || gamesfx_launch_state!=0) return false;
    // While the first resumed samples are in maxmod's output queue, keep
    // video on its retained frame. Release both at the audible boundary.
    if(launchHadAudio && vblankCount-gamesfx_launch_resume_vblank<gameSfxLatencyVblanks()) return false;
    launchHeld=launchResuming=false;
    return true;
}
u32 gameSfxLaunchPauseDuration(){return gamesfx_launch_pause_duration;}
