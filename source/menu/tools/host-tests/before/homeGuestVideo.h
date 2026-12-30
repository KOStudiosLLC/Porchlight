// The Home guest's display hardware, in RAM (Stage 2: the whole menu as the
// guest; STUDY-A-MENU-AS-HOME.md sections 4b and 13, "one platform module").
//
// While a DS game is paused, its VRAM, palettes, OAM and display registers are
// the game's (study walls W1, W2): the guest may touch none of them except
// through the supervisor's present() (homeGuestAbi.h section 6). The menu's
// display code, built as the guest, draws exactly as it does outside Home,
// into these RAM copies instead: the libnds memory windows (BG_GFX, BG_PALETTE,
// OAM and the rest) and the display registers the menu's own code writes
// become RAM, and the libnds helpers that program the hardware (video modes,
// VRAM banks, BG priorities, the screen swap, DMA) become their RAM
// equivalents. The Home display backend (universal/home_guest/runtime/hgVideo.c)
// renders the virtual engines into whole frames and hands them to present().
//
// A guest build includes this in every file right after homeGuestFixed.h,
// before anything else (-include in the arm9 Makefile): the libnds headers are
// read here first, so their own definitions are the ones these replace, and
// their include guards keep them from coming back. The normal build never sees
// this file.
#pragma once
#if defined(HOME_GUEST) && !defined(HG_HOST_TEST)

#ifdef __cplusplus
extern "C" {
#endif
#include <nds/ndstypes.h>
#include <nds/arm9/video.h>
#include <nds/arm9/background.h>
#include <nds/dma.h>
#include <nds/system.h>
#include <calico/nds/arm9/vram.h>
#include <calico/nds/system.h>
#include <calico/nds/pm.h>

// The two engines' registers the menu's code writes (and the few it reads).
typedef struct HgVirtualVideo {
	u32 dispcnt, dispcntSub;          // DISPCNT A / B
	u32 dispcapcnt;
	u16 bgcnt[4], bgcntSub[4];
	s16 bg2pa, bg2pb, bg2pc, bg2pd, bg3pa, bg3pb, bg3pc, bg3pd;
	s16 bg3paSub, bg3pbSub, bg3pcSub, bg3pdSub;
	s32 bg2x, bg2y, bg3x, bg3y, bg3xSub, bg3ySub;
	u16 bldcnt, bldalpha, bldy, bldcntSub, bldalphaSub, bldySub;
	u16 masterBright, masterBrightSub;
	u8  vramcnt[9];
	u8  mainOnTop;                    // lcdMainOnTop()/lcdMainOnBottom(): the menu sets bottom
	u32 powcnt;
	u16 exmemcnt;
	u16 pad;
} HgVirtualVideo;

extern volatile HgVirtualVideo __hg_vv;
extern u16 __hg_palette[1024];        // BG A, OBJ A, BG B, OBJ B (the menu's palette RAM)
extern u16 __hg_oam[1024];            // OAM A, OAM B
extern u16 __hg_bg_main[];            // BG VRAM, engine A: HG_BG_MAIN_BYTES
extern u16 __hg_bg_sub[];             // BG VRAM, engine B: HG_BG_SUB_BYTES
extern u16 __hg_obj_main[];           // OBJ VRAM, engine A: HG_OBJ_BYTES
extern u16 __hg_obj_sub[];            // OBJ VRAM, engine B: HG_OBJ_BYTES
#define HG_BG_MAIN_BYTES 0x28000u     // the menu maps banks D (0x06000000) and B (0x06020000): bitmap BG3 + 8-bit BG2
#define HG_BG_SUB_BYTES  0x20000u     // bank C (0x06200000)
#define HG_OBJ_BYTES     0x8000u      // banks G (main OBJ) and I (sub OBJ) are 16 KiB each; room to spare

// CPU copies for the DMA helpers: a guest may start DMA only on channels the
// boot block lends, and the menu's copies are memory to memory now anyway.
void hgCopy32(const void *src, void *dst, u32 bytes);
void hgCopy16(const void *src, void *dst, u32 bytes);
void hgFill32(u32 value, void *dst, u32 bytes);
void hgFill16(u16 value, void *dst, u32 bytes);
u16 *hgBgGfxPtr(int id);          // bgGetGfxPtr() on the virtual engines
#ifdef __cplusplus
}
#endif

// Memory windows
#undef BG_PALETTE
#undef SPRITE_PALETTE
#undef BG_PALETTE_SUB
#undef SPRITE_PALETTE_SUB
#undef OAM
#undef OAM_SUB
#undef BG_GFX
#undef BG_GFX_SUB
#undef SPRITE_GFX
#undef SPRITE_GFX_SUB
#undef BG_BMP_RAM
#define BG_PALETTE          ((u16*)__hg_palette)
#define SPRITE_PALETTE      ((u16*)__hg_palette + 256)
#define BG_PALETTE_SUB      ((u16*)__hg_palette + 512)
#define SPRITE_PALETTE_SUB  ((u16*)__hg_palette + 768)
#define OAM                 ((u16*)__hg_oam)
#define OAM_SUB             ((u16*)__hg_oam + 512)
#define BG_GFX              ((u16*)__hg_bg_main)
#define BG_GFX_SUB          ((u16*)__hg_bg_sub)
#define SPRITE_GFX          ((u16*)__hg_obj_main)
#define SPRITE_GFX_SUB      ((u16*)__hg_obj_sub)
#define BG_BMP_RAM(base)    ((u16*)__hg_bg_main + (base) * 0x2000)

// Registers
#undef REG_DISPCNT
#undef REG_DISPCNT_SUB
#undef REG_DISPCAPCNT
#undef REG_BG2CNT
#undef REG_BG3CNT
#undef REG_BG3CNT_SUB
#undef REG_BG2X
#undef REG_BG2Y
#undef REG_BG3X
#undef REG_BG3Y
#undef REG_BG3X_SUB
#undef REG_BG3Y_SUB
#undef REG_BG3PA
#undef REG_BG3PB
#undef REG_BG3PC
#undef REG_BG3PD
#undef REG_BG3PA_SUB
#undef REG_BG3PB_SUB
#undef REG_BG3PC_SUB
#undef REG_BG3PD_SUB
#undef REG_BLDCNT
#undef REG_BLDALPHA
#undef REG_BLDY
#undef REG_BLDCNT_SUB
#undef REG_BLDALPHA_SUB
#undef REG_BLDY_SUB
#undef REG_MASTER_BRIGHT
#undef REG_MASTER_BRIGHT_SUB
#undef REG_VRAMCNT_B
#undef REG_VRAMCNT_G
#undef REG_POWERCNT
#undef REG_EXMEMCNT
#define REG_DISPCNT            (__hg_vv.dispcnt)
#define REG_DISPCNT_SUB        (__hg_vv.dispcntSub)
#define REG_DISPCAPCNT         (__hg_vv.dispcapcnt)
#define REG_BG2CNT             (__hg_vv.bgcnt[2])
#define REG_BG3CNT             (__hg_vv.bgcnt[3])
#define REG_BG3CNT_SUB         (__hg_vv.bgcntSub[3])
#define REG_BG2X               (__hg_vv.bg2x)
#define REG_BG2Y               (__hg_vv.bg2y)
#define REG_BG3X               (__hg_vv.bg3x)
#define REG_BG3Y               (__hg_vv.bg3y)
#define REG_BG3X_SUB           (__hg_vv.bg3xSub)
#define REG_BG3Y_SUB           (__hg_vv.bg3ySub)
#define REG_BG3PA              (__hg_vv.bg3pa)
#define REG_BG3PB              (__hg_vv.bg3pb)
#define REG_BG3PC              (__hg_vv.bg3pc)
#define REG_BG3PD              (__hg_vv.bg3pd)
#define REG_BG3PA_SUB          (__hg_vv.bg3paSub)
#define REG_BG3PB_SUB          (__hg_vv.bg3pbSub)
#define REG_BG3PC_SUB          (__hg_vv.bg3pcSub)
#define REG_BG3PD_SUB          (__hg_vv.bg3pdSub)
#define REG_BLDCNT             (__hg_vv.bldcnt)
#define REG_BLDALPHA           (__hg_vv.bldalpha)
#define REG_BLDY               (__hg_vv.bldy)
#define REG_BLDCNT_SUB         (__hg_vv.bldcntSub)
#define REG_BLDALPHA_SUB       (__hg_vv.bldalphaSub)
#define REG_BLDY_SUB           (__hg_vv.bldySub)
#define REG_MASTER_BRIGHT      (__hg_vv.masterBright)
#define REG_MASTER_BRIGHT_SUB  (__hg_vv.masterBrightSub)
#define REG_VRAMCNT_B          (__hg_vv.vramcnt[1])
#define REG_VRAMCNT_G          (__hg_vv.vramcnt[6])
#define REG_POWERCNT           (__hg_vv.powcnt)
#define REG_EXMEMCNT           (__hg_vv.exmemcnt)

// Helpers that program the hardware: their RAM equivalents. (Function-like
// macros: a call written after this point expands to them; the libnds inline
// bodies were read above and are never called.)
#define videoSetMode(mode)               ((void)(__hg_vv.dispcnt = (u32)(mode)))
#define videoSetModeSub(mode)            ((void)(__hg_vv.dispcntSub = (u32)(mode)))
#define vramSetBankA(a)                  ((void)(__hg_vv.vramcnt[0] = (u8)(0x80 | (a))))
#define vramSetBankB(b)                  ((void)(__hg_vv.vramcnt[1] = (u8)(0x80 | (b))))
#define vramSetBankC(c)                  ((void)(__hg_vv.vramcnt[2] = (u8)(0x80 | (c))))
#define vramSetBankD(d)                  ((void)(__hg_vv.vramcnt[3] = (u8)(0x80 | (d))))
#define vramSetBankE(e)                  ((void)(__hg_vv.vramcnt[4] = (u8)(0x80 | (e))))
#define vramSetBankF(f)                  ((void)(__hg_vv.vramcnt[5] = (u8)(0x80 | (f))))
#define vramSetBankG(g)                  ((void)(__hg_vv.vramcnt[6] = (u8)(0x80 | (g))))
#define vramSetBankH(h)                  ((void)(__hg_vv.vramcnt[7] = (u8)(0x80 | (h))))
#define vramSetBankI(i)                  ((void)(__hg_vv.vramcnt[8] = (u8)(0x80 | (i))))
#define lcdMainOnTop()                   ((void)(__hg_vv.mainOnTop = 1))
#define lcdMainOnBottom()                ((void)(__hg_vv.mainOnTop = 0))
#define lcdSwap()                        ((void)(__hg_vv.mainOnTop ^= 1))
#define bgSetPriority(id, prio)          ((void)(id), (void)(prio))
#define bgGetGfxPtr(id)                  hgBgGfxPtr(id)
// videoGL.h's inline 3D setters (glColor, glClearColor, glDisable, ...) are not
// redirected here: <nds/arm9/videoGL.h> declares a global `rgb` type that the
// menu's own `rgb` would collide with, and a macro defined before that header
// would break its definitions. The 3D engine is the paused game's (wall W1):
// a guest path never calls them (HG_NOT_IN_GUEST at their call sites), and the
// guest's non-inline libnds 3D calls are stubs (homeGuest/guestVideoStubs.cpp).
#define dmaCopyWords(ch, src, dst, size)            ((void)(ch), hgCopy32((src), (dst), (size)))
#define dmaCopyHalfWords(ch, src, dst, size)        ((void)(ch), hgCopy16((src), (dst), (size)))
#define dmaCopy(src, dst, size)                     hgCopy16((src), (dst), (size))
#define dmaCopyWordsAsynch(ch, src, dst, size)      ((void)(ch), hgCopy32((src), (dst), (size)))
#define dmaCopyHalfWordsAsynch(ch, src, dst, size)  ((void)(ch), hgCopy16((src), (dst), (size)))
#define dmaCopyAsynch(src, dst, size)               hgCopy16((src), (dst), (size))
#define dmaFillWords(value, dst, size)              hgFill32((u32)(value), (dst), (size))
#define dmaFillHalfWords(value, dst, size)          hgFill16((u16)(value), (dst), (size))

#endif
