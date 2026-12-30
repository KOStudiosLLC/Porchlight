#if defined(START_PICTURE) && !defined(HOME_GUEST)
#include "startAir.h"
#include "start_picture.h"
#include "startPicture.h"
#include "porchAir.h"
#include "sound.h"
#include "common/tonccpy.h"
#include "common/twlmenusettings.h"
#include <malloc.h>
#include <nds.h>

enum { Left = 11, Right = 12, LeaveFades = 30 };
static const u16 fade[AirFades + 1] = { AirFade };
static u8 *samples;
static volatile bool leave, silent;

void startAirTake(const void *from) {
	samples = (u8 *)memalign(32, AirBytes);
	if (!samples) return;
	tonccpy(samples, from, AirBytes);
	DC_FlushRange(samples, AirBytes);
	soundEarly();                                   // before the first sound: it stops every channel
}

static int air(void *) {
	for (;; threadWaitForVBlank()) {                // the click, then quiet until the camera leaves
		if (startPictureCut() || leave) { silent = true; return 0; }      // asked first: a key ends the scene in the very refresh in which the camera would leave
		if (porchFlown() >= 0) break;
	}
	if (ms().dsiMusic == 0) { silent = true; return 0; }      // the menu has no music either
	soundInit();
	soundPowerOn();
	soundSetMixerVolume(127);
	for (int c = Left; c <= Right; c++)
		soundPreparePcm(c, AirVolume, c == Left ? 0 : 127, c == Left ? AirTimerLeft : AirTimerRight, SoundMode_OneShot, SoundFmt_ImaAdpcm, samples, 0, AirWords);
	soundStart(1 << Left | 1 << Right);
	for (int on = 0, off = -1; on < AirRings && off < LeaveFades; on++) {
		threadWaitForVBlank();
		if (off >= 0) off++;
		else if (leave || startPictureCut()) off = 0;
		if (off >= 0) for (int c = Left; c <= Right; c++) soundChSetVolume(c, AirVolume * fade[off * AirFades / LeaveFades] / 2048);
	}
	soundStop(1 << Left | 1 << Right);
	threadWaitForVBlank();
	threadWaitForVBlank();                          // the other processor has read its last
	silent = true;
	return 0;
}

void startAirWait(void) {
	static Thread one;
	static u8 stack[2048] ALIGN(8);
	if (!samples) return;
	threadPrepare(&one, air, nullptr, &stack[sizeof stack], MAIN_THREAD_PRIO - 1);
	threadStart(&one);
}

void startAirLeave(void) { leave = true; }

static void (*waits)(void);
void startAirMusic(void (*begin)(void)) {
	waits = startPictureUp ? begin : nullptr;
	if (begin && !startPictureUp) begin();
}

void startAirTidy(void) {
	if (waits && !startPictureUp) {
		void (*const begin)(void) = waits;
		waits = nullptr;
		begin();
	}
	if (!silent) return;
	silent = false;
	free(samples);
	samples = nullptr;
	soundLater();
}
#endif
