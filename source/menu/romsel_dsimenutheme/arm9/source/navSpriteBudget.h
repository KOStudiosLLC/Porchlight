#pragma once
/* navSpriteBudget.h - the top screen's sprite layer, divided once for everyone
 * who draws on it (HUD-SYSTEM-SPEC.md 4.9). C and C++.
 *
 * The top screen is the sub engine. Its sprites have one memory, VRAM bank I
 * (16 KB; bank D is the main engine's background), 128 OAM entries and 16
 * standard OBJ palettes (no extended palettes). OBJ tile and bitmap numbers
 * count 128-byte units (SpriteMapping_Bmp_1D_128). The HUD layer
 * (navHudLayer.h) owns bank I, OAM 0-7, the display-sprite flag and the
 * VBlank commit: it maps bank I as sprite memory once, at videoSetup(), for
 * the menu's whole life (nothing uses bank I's other job, OBJ extended
 * palettes: the menu has no 256-colour sprites), and back to extended-palette
 * memory at the launch quiesce, so the next program finds it as before.
 *
 * Every user takes its place from here, and the checks at the end fail the
 * build if two places overlap in memory, OAM or palette. The layout is the
 * lead's pick (2026-09-22, with the HUD core lane's numbers):
 *
 *   bank I   0   2          5            8        12      13       16 KB
 *   before   | status piece (16-bit)     | volume | reply | free   |
 *   step 2   |status| notice |  free     | volume | reply | free   |
 *   OAM      0-3 status (2-3 kept hidden), 4 volume, 5-7 notice, 8-12 reply, 13+ free
 *   palettes 15 notice, 14 reply, 13 status, 0-12 free
 *
 *   STATUS  kept for a status piece over a preview (navHudPlace.h); nothing
 *           draws it. Two 64x32 16-colour tile sprites, 2 KB, OBJ palette 13,
 *           OAM 0-1 (the layer keeps 2-3 hidden). Before HUD step 2 it was two 16-bit bitmaps,
 *           8 KB; NAV_SPRITE_HUD_STEP2 0 still describes that division for the
 *           checks, but the menu's code needs step 2.
 *   NOTICE  the HUD notice lane (spec 4.5/4.9): 188x32 16-colour tiles, 3 KB,
 *           OAM 5-7, palette 15, at 2-5 KB (it exists only with
 *           NAV_SPRITE_HUD_STEP2).
 *   VOLUME  the volume pill: one 32x64 16-bit bitmap (VolHudGfx, VolHudOam)
 *   REPLY   the POWER-tap reply's frames and marks, 4bpp tiles
 *           (navPowerReply.cpp; at most 896 + 128 bytes at once)
 */

#ifndef NAV_SPRITE_HUD_STEP2
#define NAV_SPRITE_HUD_STEP2 1
#endif

#define NAV_SPRITE_BANK_BYTES   (16 * 1024)
#define NAV_SPRITE_UNIT         128
#define NAV_SPRITE_OAM_COUNT    128
#define NAV_SPRITE_PALETTES     16
#define NAV_SPRITE_NO_PALETTE   (-1)

#define NAV_SPRITE_STATUS_BYTE    0
#if NAV_SPRITE_HUD_STEP2
#define NAV_SPRITE_STATUS_BYTES   (2 * 1024)
#else
#define NAV_SPRITE_STATUS_BYTES   (8 * 1024)
#endif
#define NAV_SPRITE_STATUS_OAM     0
#define NAV_SPRITE_STATUS_OAMS    4
#if NAV_SPRITE_HUD_STEP2
#define NAV_SPRITE_STATUS_PALETTE 13
#else
#define NAV_SPRITE_STATUS_PALETTE NAV_SPRITE_NO_PALETTE
#endif

#define NAV_SPRITE_NOTICE_BYTE    (2 * 1024)
#define NAV_SPRITE_NOTICE_BYTES   (3 * 1024)
#define NAV_SPRITE_NOTICE_OAM     5
#define NAV_SPRITE_NOTICE_OAMS    3
#define NAV_SPRITE_NOTICE_PALETTE 15

#define NAV_SPRITE_VOLUME_BYTE    (8 * 1024)
#define NAV_SPRITE_VOLUME_BYTES   (4 * 1024)
#define NAV_SPRITE_VOLUME_OAM     4
#define NAV_SPRITE_VOLUME_OAMS    1
#define NAV_SPRITE_VOLUME_PALETTE NAV_SPRITE_NO_PALETTE

#define NAV_SPRITE_REPLY_BYTE     (12 * 1024)
#define NAV_SPRITE_REPLY_BYTES    1024
#define NAV_SPRITE_REPLY_OAM      8
#define NAV_SPRITE_REPLY_OAMS     5
#define NAV_SPRITE_REPLY_PALETTE  14

// Kept for a hook's own items at the status bar (common/navHooks.h); nothing here draws in it.
#define NAV_SPRITE_BAR_BYTE (5 * 1024)
#define NAV_SPRITE_BAR_BYTES (3 * 1024)
#define NAV_SPRITE_BAR_OAM 13
#define NAV_SPRITE_BAR_OAMS 14
#define NAV_SPRITE_BAR_PALETTE 0
/* BOTTOM SCREEN (main engine). Since the bottom screen is drawn without the
 * 3D chip (graphics/draw2d.h) everything on it but the text and the dialog
 * panel is a sprite, and the sprite number decides who is in front within one
 * priority (lower wins) and who a full line drops first (higher goes first):
 *
 *   OAM   0-11    the base picture: twelve 64x64 bitmap sprites, priority 3
 *         12-67   drawn pieces under the dialog panel, priority 2
 *         68-75   the carry FX (priority 1 or 2), palette 0
 *         76-79   the footer (priority 2), palette 1
 *         80-103  SELECT (priority 1), palettes 2..7
 *         104-127 drawn pieces over the dialog panel, priority 1
 *
 * so a piece is over the footer and under SELECT, as the 3D layer was.
 * Sprite memory is 256 KiB: 16-colour art of the three clients below in the
 * first 16 KiB (1D 128-byte mapping, 16-colour palettes 0..7 as before), the
 * drawn pieces' cuts up to 128 KiB, the base picture's blocks from 128 KiB.
 * The drawn pieces are 256-colour sprites on the extended palettes (bank F). */
#define NAV_SPRITE_MAIN_BASE_OAM   0
#define NAV_SPRITE_MAIN_BASE_OAMS  12
#define NAV_SPRITE_MAIN_UNDER_OAM  12
#define NAV_SPRITE_MAIN_UNDER_OAMS 56
#define NAV_SPRITE_MAIN_LEGACY_OAM   68
#define NAV_SPRITE_MAIN_LEGACY_OAMS  36
#define NAV_SPRITE_MAIN_LEGACY_BYTES (16 * 1024)
#define NAV_SPRITE_MAIN_OVER_OAM   104
#define NAV_SPRITE_MAIN_OVER_OAMS  24
#define NAV_SPRITE_MAIN_FX_BYTE    0
#define NAV_SPRITE_MAIN_FX_BYTES   (4 * 1024)
#define NAV_SPRITE_MAIN_FX_OAM     68
#define NAV_SPRITE_MAIN_FX_OAMS    8
#define NAV_SPRITE_MAIN_FX_PALETTE 0
/* The footer on the bottom bar (graphics/navFooter.cpp): four 64x32 16-colour
 * tile sprites a page, two pages so a new strip is never seen half written;
 * OAM 76-79, palette 1. */
#define NAV_SPRITE_MAIN_FOOTER_BYTE    (4 * 1024)
#define NAV_SPRITE_MAIN_FOOTER_BYTES   (8 * 1024)
#define NAV_SPRITE_MAIN_FOOTER_OAM     76
#define NAV_SPRITE_MAIN_FOOTER_OAMS    4
#define NAV_SPRITE_MAIN_FOOTER_PALETTE 1

/* Opt-in SELECT: the last 4 KiB of the first 16. Theme icons use palettes
 * 3..7; the travelling band/ring uses 2. No remapping, no DMA channel. */
#if NAV_SELECT_SHEET
#define NAV_SPRITE_MAIN_SELECT_BYTE (12 * 1024)
#define NAV_SPRITE_MAIN_SELECT_BYTES (4 * 1024)
#define NAV_SPRITE_MAIN_SELECT_OAM 80
#define NAV_SPRITE_MAIN_SELECT_OAMS 24
#define NAV_SPRITE_MAIN_SELECT_PALETTE 2
#endif

/* ---------------------------------------------------------------- the checks */
#ifdef __cplusplus
#define NAV_SPRITE_ASSERT(cond, why) static_assert(cond, why)
#else
#define NAV_SPRITE_ASSERT(cond, why) _Static_assert(cond, why)
#endif
#define NAV_SPRITE_APART(a0, an, b0, bn) ((a0) + (an) <= (b0) || (b0) + (bn) <= (a0))
#define NAV_SPRITE_INSIDE(X) \
    NAV_SPRITE_ASSERT(NAV_SPRITE_##X##_BYTE >= 0 && NAV_SPRITE_##X##_BYTES > 0 \
        && NAV_SPRITE_##X##_BYTE + NAV_SPRITE_##X##_BYTES <= NAV_SPRITE_BANK_BYTES, #X " is outside bank I"); \
    NAV_SPRITE_ASSERT(NAV_SPRITE_##X##_BYTE % NAV_SPRITE_UNIT == 0, #X " does not start on a 128-byte unit"); \
    NAV_SPRITE_ASSERT(NAV_SPRITE_##X##_OAM >= 0 && NAV_SPRITE_##X##_OAMS > 0 \
        && NAV_SPRITE_##X##_OAM + NAV_SPRITE_##X##_OAMS <= NAV_SPRITE_OAM_COUNT, #X " is outside OAM"); \
    NAV_SPRITE_ASSERT(NAV_SPRITE_##X##_PALETTE == NAV_SPRITE_NO_PALETTE \
        || (NAV_SPRITE_##X##_PALETTE >= 0 && NAV_SPRITE_##X##_PALETTE < NAV_SPRITE_PALETTES), #X " has no such OBJ palette")
#define NAV_SPRITE_PAIR(A, B) \
    NAV_SPRITE_ASSERT(NAV_SPRITE_APART(NAV_SPRITE_##A##_BYTE, NAV_SPRITE_##A##_BYTES, NAV_SPRITE_##B##_BYTE, NAV_SPRITE_##B##_BYTES), \
        #A " and " #B " share sprite memory"); \
    NAV_SPRITE_ASSERT(NAV_SPRITE_APART(NAV_SPRITE_##A##_OAM, NAV_SPRITE_##A##_OAMS, NAV_SPRITE_##B##_OAM, NAV_SPRITE_##B##_OAMS), \
        #A " and " #B " share OAM entries"); \
    NAV_SPRITE_ASSERT(NAV_SPRITE_##A##_PALETTE == NAV_SPRITE_NO_PALETTE || NAV_SPRITE_##A##_PALETTE != NAV_SPRITE_##B##_PALETTE, \
        #A " and " #B " share an OBJ palette")

NAV_SPRITE_INSIDE(STATUS);
NAV_SPRITE_INSIDE(VOLUME);
NAV_SPRITE_INSIDE(REPLY);
NAV_SPRITE_INSIDE(NOTICE);
NAV_SPRITE_PAIR(STATUS, VOLUME);
NAV_SPRITE_PAIR(STATUS, REPLY);
NAV_SPRITE_PAIR(VOLUME, REPLY);
/* The notice's OAM and palette are its own today; its memory is real once step 2 frees it. */
NAV_SPRITE_PAIR(NOTICE, VOLUME);
NAV_SPRITE_PAIR(NOTICE, REPLY);
#if NAV_SPRITE_HUD_STEP2
NAV_SPRITE_PAIR(STATUS, NOTICE);
#else
NAV_SPRITE_ASSERT(NAV_SPRITE_APART(NAV_SPRITE_STATUS_OAM, NAV_SPRITE_STATUS_OAMS, NAV_SPRITE_NOTICE_OAM, NAV_SPRITE_NOTICE_OAMS),
    "STATUS and NOTICE share OAM entries");
#endif
/* Every user is in a pair above: a new region adds one line per existing one. */
/* The bottom screen's bank G (same size, unit, OAM count and palettes as bank I). */
NAV_SPRITE_INSIDE(MAIN_FX);
NAV_SPRITE_INSIDE(MAIN_FOOTER);
NAV_SPRITE_PAIR(MAIN_FX, MAIN_FOOTER);
#if NAV_SELECT_SHEET
NAV_SPRITE_INSIDE(MAIN_SELECT);
NAV_SPRITE_PAIR(MAIN_SELECT, MAIN_FX);
NAV_SPRITE_PAIR(MAIN_SELECT, MAIN_FOOTER);
NAV_SPRITE_ASSERT(NAV_SPRITE_MAIN_SELECT_PALETTE + 5 < 16, "SELECT icon palettes fit");
#endif

// The character client, like notices, is enabled by the step-2 layout.
#if NAV_SPRITE_HUD_STEP2
NAV_SPRITE_INSIDE(BAR);
NAV_SPRITE_PAIR(BAR, STATUS);
NAV_SPRITE_PAIR(BAR, NOTICE);
NAV_SPRITE_PAIR(BAR, VOLUME);
NAV_SPRITE_PAIR(BAR, REPLY);
NAV_SPRITE_ASSERT(4 < NAV_SPRITE_STATUS_PALETTE, "bar palettes 0-4 stay below all other clients");
#endif
NAV_SPRITE_ASSERT(NAV_SPRITE_MAIN_FX_BYTE % 128 == 0 && NAV_SPRITE_MAIN_FX_BYTE + NAV_SPRITE_MAIN_FX_BYTES <= 16 * 1024, "FX is outside bank G");
NAV_SPRITE_ASSERT(NAV_SPRITE_MAIN_FX_OAM + NAV_SPRITE_MAIN_FX_OAMS <= 128, "FX is outside main OAM");
NAV_SPRITE_ASSERT(NAV_SPRITE_MAIN_FX_PALETTE < 16, "FX is outside main OBJ palettes");
/* The three clients sit inside the span the drawn pieces leave them, in memory and in OAM. */
NAV_SPRITE_ASSERT(NAV_SPRITE_MAIN_FX_OAM >= NAV_SPRITE_MAIN_LEGACY_OAM && NAV_SPRITE_MAIN_FOOTER_OAM >= NAV_SPRITE_MAIN_LEGACY_OAM, "a client is under the pieces' OAM");
NAV_SPRITE_ASSERT(NAV_SPRITE_MAIN_FX_OAM + NAV_SPRITE_MAIN_FX_OAMS <= NAV_SPRITE_MAIN_LEGACY_OAM + NAV_SPRITE_MAIN_LEGACY_OAMS
    && NAV_SPRITE_MAIN_FOOTER_OAM + NAV_SPRITE_MAIN_FOOTER_OAMS <= NAV_SPRITE_MAIN_LEGACY_OAM + NAV_SPRITE_MAIN_LEGACY_OAMS, "a client is over the pieces' OAM");
#if NAV_SELECT_SHEET
NAV_SPRITE_ASSERT(NAV_SPRITE_MAIN_SELECT_OAM >= NAV_SPRITE_MAIN_LEGACY_OAM
    && NAV_SPRITE_MAIN_SELECT_OAM + NAV_SPRITE_MAIN_SELECT_OAMS <= NAV_SPRITE_MAIN_LEGACY_OAM + NAV_SPRITE_MAIN_LEGACY_OAMS, "SELECT is outside the clients' OAM");
#endif
NAV_SPRITE_ASSERT(NAV_SPRITE_MAIN_BASE_OAM + NAV_SPRITE_MAIN_BASE_OAMS <= NAV_SPRITE_MAIN_UNDER_OAM
    && NAV_SPRITE_MAIN_UNDER_OAM + NAV_SPRITE_MAIN_UNDER_OAMS <= NAV_SPRITE_MAIN_LEGACY_OAM
    && NAV_SPRITE_MAIN_LEGACY_OAM + NAV_SPRITE_MAIN_LEGACY_OAMS <= NAV_SPRITE_MAIN_OVER_OAM
    && NAV_SPRITE_MAIN_OVER_OAM + NAV_SPRITE_MAIN_OVER_OAMS <= 128, "the bottom screen's OAM spans are out of order");
