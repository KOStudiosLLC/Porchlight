#include "homeStartGo.h"
#if defined(HOME_GUEST) && defined(HOME_GUEST_HW)
#include <algorithm>
#include <cstring>
#include "common/resetCompat.h"
#include "launchVoice.h"

extern "C" const u32 homeStartArm7[], homeStartRing7[], homeStartArm7End[];   // homeStart7.s
constexpr u32 HelperAt = 0x8000, HelperRoom = 0x18000;       // in bank C, as runNds has it

// Where the paused game put this processor's own fast memory (16 KB; a DSi-enhanced game has it at 0x02FE0000). It is still on at the
// hand-over: what is written there never reaches the main memory, which is all that the sound hardware reads.
__attribute__((noinline, target("arm"))) static u32 fastMemory() {
	u32 region;
	asm volatile("mrc p15, 0, %0, c9, c1, 0" : "=r"(region));
	return region;
}

// The launch voice's place, in the memory the helper leaves alone: not there, nor where something lies that is copied after it, the scene and
// its sound.
u32 homeStartRoom(u32 bytes, u32 under) {
	const auto &its = homeStartIts;
	const u32 fast = fastMemory();
	const struct { u32 at, bytes; } taken[] = {{(u32)its.player, its.playerBytes}, {(u32)its.sound, its.sound ? ((const u32 *)its.sound)[1] : 0},
		{fast & ~0xFFF, 512u << (fast >> 1 & 31)}};
	bytes = (bytes + 31) & ~31;
	u32 end = std::min(under & ~31, LaunchVoice::RoomTo);
	for (int i = 0; i < 3; ++i) for (const auto &t : taken) if (t.at < end && t.at + t.bytes > end - bytes) end = t.at & ~31;
	return end < LaunchVoice::RoomFrom + bytes ? 0 : end;
}

// Called by the supervisor once the ARM7 has let go of the game: interrupts off, all of the memory open, both screens one colour each.
void homeStartGo() {
	const auto &its = homeStartIts;
	REG_IME = 0; REG_IE = 0;
	while (REG_VCOUNT != 192) { }
	const bool below = !(REG_POWCNT & BIT(15));             // the first engine is above from here on
	const u16 a = BG_PALETTE[0], b = BG_PALETTE_SUB[0];
	REG_DISPCNT = REG_DISPCNT_SUB = 0x10000;
	BG_PALETTE[0] = its.papers ? its.paper[0] : below ? b : a;
	BG_PALETTE_SUB[0] = its.papers ? its.paper[1] : below ? a : b;
	REG_POWCNT |= BIT(15);
	REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = 0;
	for (int i = 0; i < 4; ++i) { DMA_CR(i) = 0; TIMER_CR(i) = 0; }

	// This processor's side of the DSi open again; the last game had it as a DS has it. The sound processor that played Home's music rests, and
	// then it and the camera get no clock: a DS game needs neither, and would not switch them off.
	REG_SCFG_EXT = 0x8307F100;
	*(vu16 *)0x04004006 = 0;
	REG_SCFG_CLK = 0x80 | (REG_SCFG_CLK & 1);

	// The start of the memory, which the helper leaves alone: the console's settings, the scene's block, this start's file.
	memset((void *)0x02000000, 0, 0x4000);
	if (its.consoleKnown) memcpy((void *)0x02000400, its.console, sizeof(its.console));      // (else the program reads them from the console's own memory again)
	*(vu32 *)0x02FFFDFC = 0x02000400;
	memcpy((void *)WAIT_BLOCK, &its.block, sizeof(its.block));
	memcpy((void *)HOME_START_AT, its.file, its.fileBytes);

	VRAM_C_CR = VRAM_ENABLE | VRAM_C_LCD;
	vu32 *const bank = (vu32 *)0x06840000;
	for (u32 i = 0; i < (HelperAt + HelperRoom) / 4; ++i) bank[i] = 0;
	for (u32 i = 0; &homeStartArm7[i] < homeStartArm7End; ++i) bank[i] = homeStartArm7[i];
	for (u32 i = 0; i < its.helperBytes / 4; ++i) bank[HelperAt / 4 + i] = its.helper[i];
	for (u32 i = 0; i < 4; ++i) bank[homeStartRing7 - homeStartArm7 + i] = its.ring[i];
	VRAM_C_CR = VRAM_ENABLE | VRAM_C_ARM7_0x06000000;
	memmove((void *)its.voiceAt, its.voice, its.voiceBytes);  // over what is there no more: all that is still to be copied lies elsewhere (homeStart.cpp)

	REG_EXMEMCNT |= ARM7_OWNS_ROM | ARM7_OWNS_CARD;
	*(vu32 *)0x02FFFFFC = 0;
	*(vu32 *)0x02FFFE04 = 0xE59FF018;
	*(vu32 *)0x02FFFE24 = 0x02FFFE04;
	DC_FlushAll();
	*(vu32 *)HOME_SWITCH_GO_AT = HOME_SWITCH_GO7;            // the ARM7 goes on
	DC_FlushAll();
	sceneSoftReset(its.player, its.playerBytes, its.sound);
	for (;;) { }
}
#endif
