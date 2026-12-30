#pragma once
/* The hand-over itself (homeStart.h), apart from all the rest of Home: this file alone writes where a held game's things lie, and the
 * image check (tools/home-guest/guest_image_check.py) lets only it. It may be called by the supervisor and by nobody else: then the
 * Switch is taken, the held game is closed for good and the ARM7 has let go of it. */
#include <nds.h>
#include "home_switch.h"
#include "waitscene.h"
struct HomeStart {
	WaitBlock block;
	const void *player, *sound; u32 playerBytes;
	u32 *helper; u32 helperBytes;       // the menu's boot helper with its words and arguments
	HomeStartFile *file; u32 fileBytes;
	u16 paper[2]; bool papers;
	const u8 *voice; u32 voiceBytes, voiceAt, ring[4];   // the theme's launch voice (launchVoice.h), where it rings from, and the four words of its channel
	bool consoleKnown; u8 console[0x100];       // the console's settings, as the loader read them before the game
};
extern HomeStart homeStartIts;
__attribute__((noreturn)) void homeStartGo();
u32 homeStartRoom(u32 bytes, u32 under);   // the end of the place these bytes go to at the hand-over (no higher than `under`), 0: none. It only reckons, and Home calls it while it runs
