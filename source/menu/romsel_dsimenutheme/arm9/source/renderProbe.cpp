// Frame-time probe for the emulator rig (lane/renderer-speed). Only in a build
// made with `make RENDER_PROBE=1`; the normal menu compiles this file to nothing.
//
// It changes nothing the menu does. It times every frame the way the Stage 0c
// probe does (source/stage0/frameProbe.cpp): from the VBlank interrupt that
// starts a frame to the moment the menu next waits for VBlank, whichever loop
// it is in (Browse, Details, the carry, a transition), the VBlank handler's
// own work included. Over 16,715 us means that frame missed its slot.
//
// Unlike Stage 0c it presses no keys and writes no file: the rig drives the
// input (ds/emurig scripts) and reads the table below out of a savestate
// (the symbol renderProbe, from the .arm9.elf). One entry per VBlank, indexed
// by the probe's own VBlank count modulo Slots:
//   busy4us[i] the frame that started at that VBlank: its work in 4 us units,
//              0 when no frame started there (the one before was still busy)
//   tag[i]     what was on show when that frame's work ended (Tag bits)
// The tick is Calico's system tick (33,513,982 / 64 Hz, 1.91 us).
#if RENDER_PROBE
#include <nds.h>
#include <calico.h>
#include "gameCase.h"
#include "gamePreview.h"
#include "navObjectScene.h"
#include "navTransition.h"
#include "renderProbe.h"

extern "C" {
void __real_irqSet(IrqMask mask, IrqHandler handler);
u32 __real_threadIrqWait(bool next_irq, IrqMask mask);
}
extern int movingApp;

namespace {
enum Tag : u8 { TagDetails = 1, TagObject = 2, TagPreview = 4, TagTransition = 8, TagCarry = 16 };
IrqHandler menuVblank = nullptr;
volatile u64 frameStart = 0;
volatile u32 frameVb = 0;
volatile bool frameOpen = false, waited = true;
inline u64 now() { return tickGetCount(); }
inline u32 toUs(u64 t) { return (u32)((t * 1000000ull) / TICK_FREQ); }
}

extern "C" {
// 6,144 VBlanks (102 s) a ring: the views pass (6,000 frames) without a wrap,
// in 18 KB. The menu's DS-mode memory (3.5 MB, BSS included) has about 25 KB
// to spare after the v59e41 merges, so a frame's time is kept in units of
// 4 us in 16 bits (up to 262 ms; longer reads as 262): 'RPR4' tells
// probe_read.py. (Before: 8,192 entries of whole microseconds, 41 KB.)
constexpr u32 ProbeSlots = 6144;
struct RenderProbe {
	u32 magic;        // 'RPR4': busy4us holds microseconds / 4
	u32 slots;        // entries in each table
	volatile u32 vblanks;   // VBlanks the probe has seen
	volatile u32 frames;    // frames recorded
	u16 busy4us[ProbeSlots];
	u8 tag[ProbeSlots];
};
RenderProbe renderProbe = {0x34525052u, ProbeSlots, 0, 0, {}, {}};

static void probeVblank() {
	const u64 t = now();
	const u32 vb = ++renderProbe.vblanks;
	if (waited || !frameOpen) { frameStart = t; frameVb = vb; frameOpen = true; waited = false; }
	if (menuVblank) menuVblank();
}

void __wrap_irqSet(IrqMask mask, IrqHandler handler) {
	if (mask == IRQ_VBLANK) { menuVblank = handler; __real_irqSet(mask, probeVblank); return; }
	__real_irqSet(mask, handler);
}

void renderProbeFrameDone(void) {
	if (!frameOpen || waited) return;
	const u32 us = toUs(now() - frameStart);
	const u32 i = frameVb % ProbeSlots;
	const u32 q = (us + 3) / 4;   // whole 4 us units, a started frame never 0
	renderProbe.busy4us[i] = u16(q ? (q > 0xFFFF ? 0xFFFF : q) : 1);
	renderProbe.tag[i] = (gameCaseInDetails() ? TagDetails : 0) | (navObjectOnStage() ? TagObject : 0)
		| (gamePreviewOwnsTopScreen() ? TagPreview : 0) | (navTransitionActive() ? TagTransition : 0)
		| (movingApp != -1 ? TagCarry : 0);
	++renderProbe.frames;
	waited = true;
}

u32 __wrap_threadIrqWait(bool next_irq, IrqMask mask) {
	if (mask & IRQ_VBLANK) renderProbeFrameDone();
	return __real_threadIrqWait(next_irq, mask);
}
}
#endif
