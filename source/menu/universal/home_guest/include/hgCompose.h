// One DS 2D engine composed into a 256x192 BGR555 frame, as the hardware's
// 2D engine composes it (the rig's melonDS GPU2D_Soft.cpp is the model; the
// parity ROM in tools/home-guest/display-parity checks it against the real
// engine's display capture, source A, before master brightness).
//
// The Home display backend (hgVideo.c) composes the menu's two engines from
// their RAM copies (homeGuestVideo.h); the parity ROM composes a snapshot of
// the real engine A. Both use this file as it is.
//
// Layers, for what the menu's engines use:
//   - BG0 as the 3D layer (engine A, DISPCNT bit 3; hgGl2d.h draws it);
//   - BG2 and BG3 as extended bitmaps (modes 3-5, BGxCNT bit 7): 16-bit
//     direct colour (bit 2 set; bit 15 = opaque) or 8-bit through the BG
//     palette (index 0 transparent), with the affine reference point and
//     matrix, wrap or transparent outside;
//   - OBJ: normal (not affine) sprites, 4 or 8 bits per pixel, 1D mapping,
//     normal and semi-transparent (as today's backend: affine, bitmap and
//     window sprites are not drawn);
//   - by priority: BGxCNT bits 0-1 and OBJ attr2 bits 10-11, OBJ over a BG
//     of equal priority, the lower BG number over the higher among equal
//     priorities, the lower OAM index over the higher among sprites of one
//     priority, the backdrop (BG palette 0) last;
//   - colour effects (BLDCNT, BLDALPHA, BLDY): alpha blending (mode 1),
//     brightness increase and decrease (modes 2 and 3) on first-target
//     layers, semi-transparent sprites, and the 3D layer's own alpha over a
//     second target, in the engine's 6-bit arithmetic.
// Not composed (the menu uses none of them on these engines): text and
// tiled affine BGs, BG1, windows, mosaic, extended palettes, master
// brightness (the presented frame is the engine's picture before it).
#pragma once
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct HgEngineView {
	uint32_t dispcnt;
	uint16_t bgcnt[4];
	int16_t bgpa[2], bgpb[2], bgpc[2], bgpd[2];   // BG2, BG3 affine matrix (8.8)
	int32_t bgx[2], bgy[2];                        // BG2, BG3 reference point (20.8, sign-extended)
	uint16_t bldcnt, bldalpha, bldy;
	const uint8_t *bgVram;                         // the engine's BG VRAM from its start (0x06000000 / 0x06200000)
	uint32_t bgVramBytes;                          // bytes there (reads beyond are 0)
	const uint8_t *objVram;
	uint32_t objVramBytes;
	const uint16_t *oam;                           // 128 entries, 4 halfwords each
	const uint16_t *bgPal;                         // 256 colours; [0] is the backdrop
	const uint16_t *objPal;                        // 256 colours
	bool engineA;                                  // BG0 may be the 3D layer (hgGl3dLine)
} HgEngineView;

// Composes the whole frame into out (256x192, every pixel with bit 15 set).
void hgComposeFrame(const HgEngineView *e, uint16_t *out);
void hgComposeRefresh(const HgEngineView *e, uint16_t *out, bool glOnly, int rows);

// Which path the last frame took (for the parity ROM's report and the speed
// measurements): 1 = the painter path (no second-target blending), 2 = the
// general path.
extern uint32_t hgComposeLastPath;

#ifdef __cplusplus
}
#endif
