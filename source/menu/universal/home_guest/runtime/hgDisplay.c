// The Home display backend, top publisher (study sections 4b and 8; the seed
// of WP4), on ABI 2.1's present() (homeGuestAbi.h section 6).
//
// The guest composes whole 256x192 BGR555 frames in its own lent memory, as
// the menu already composes its top screen, and hands each one to the
// supervisor's present(): from the current VBlank (when called inside one) or
// the next, the frame is on the screen, copied into the display bank ahead of
// the beam, so there is no tearing and no dark frame. The first present() is
// the takeover; until then the paused game's own picture stays up, dimmed.
//
// ABI 2.3 adds present2() for the other screen (engine B's), the same way.
//
// Registers the guest touches here: MASTER_BRIGHT A and B only, for fades (B
// once present2() has taken that screen). Never a BG/OBJ/window/blend/mosaic
// register, DISPCNT, DISPCAPCNT, VRAMCNT, POWCNT or the 3D engine: the
// supervisor owns all of those.
#include <calico/types.h>
#include <calico/arm/cache.h>
#include <calico/nds/lcd.h>
#include "homeGuestAbi.h"
#include "homeGuestRuntime.h"

#define REG_MASTER_BRIGHT_A (*(vu16 *)HGA_MASTER_BRIGHT_A)

static u32 s_presented;

bool hgTopReady(void)
{
	const HomeGuestBoot *b = hgBoot();
	return b && b->present != 0 && b->fbBank <= 3;
}

volatile uint16_t *hgTopFramebuffer(void)
{
	const HomeGuestBoot *b = hgBoot();
	// valid only after the takeover: the guest's first present(), or the
	// supervisor's own first frame (ABI 2.2, firstFrameShown)
	if (!b || (!s_presented && !b->firstFrameShown) || b->fbAddress != HGA_VRAM_LCDC(b->fbBank))
		return NULL;
	return (volatile uint16_t *)(uintptr_t)b->fbAddress;
}

uint32_t hgTopPublish(const uint16_t *frame)
{
	const HomeGuestBoot *b = hgBoot();
	if (!hgTopReady() || ((uintptr_t)frame & 31))
		return 0;
	// The frame lives in cacheable lent memory. ABI 2.1 says present() copies
	// it with the CPU through the D-cache, so this clean is belt and braces
	// (it also keeps a 2.0 supervisor's DMA copy correct): 128 set/way
	// operations, cheaper than 3,072 by address.
	armDCacheFlushAll();
	uint32_t shown = ((HomeGuestPresent)(uintptr_t)b->present)(frame);
	s_presented++;
	hgNoteFrameShown();
	return shown;
}

// ABI 2.3 present2(): the other screen, from the same kind of frame; offered
// only when the supervisor keeps bank D for it and engine B is powered
// (HGA_DISP_PRESENT2).
bool hgOtherReady(void)
{
	const HomeGuestBoot *b = hgBoot();
	return b && b->abiMinor >= 3u && b->present2 != 0 && (b->displayFlags & HGA_DISP_PRESENT2);
}

uint32_t hgOtherPublish(const uint16_t *frame)
{
	const HomeGuestBoot *b = hgBoot();
	if (!hgOtherReady() || ((uintptr_t)frame & 31))
		return 0;
	armDCacheFlushAll();
	return ((HomeGuestPresent)(uintptr_t)b->present2)(frame);
}

// MASTER_BRIGHT takes effect from the line it is written on: written on a
// display line it splits that frame (a torn frame: EMULATOR, gate x13p, a
// profiling build whose loop reached the key check after line 262). So a
// change is written on a VBlank line only; on a display line it waits for the
// next VBlank.
static void onVBlankLine(void)
{
	while ((REG_VCOUNT & 0x1FF) < 192u) {}
}

static u16 brightness(int level)
{
	// MASTER_BRIGHT: bits 0-4 factor (0-16), bits 14-15 mode (1 = up to white,
	// 2 = down to black; HGA_BRIGHT_BLACK is 0x8010).
	u16 v = 0;
	if (level < 0)
		v = (u16)((2u << 14) | (u16)((-level > 16) ? 16 : -level));
	else if (level > 0)
		v = (u16)((1u << 14) | (u16)(level > 16 ? 16 : level));
	return v;
}

void hgOtherSetBrightness(int level)
{
	onVBlankLine();
	*(vu16 *)HGA_MASTER_BRIGHT_B = brightness(level);
}

void hgTopSetBrightness(int level)
{
	onVBlankLine();
	REG_MASTER_BRIGHT_A = brightness(level);
}
