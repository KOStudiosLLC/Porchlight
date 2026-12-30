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

#ifdef HOME_GUEST_HW
// A hardware guest (stage 1b, homeGuestAbi.h section 6c) draws on the console's own two 2D engines: video
// memory, palettes, sprite tables and the display words are the real ones for the length of the visit, so
// nothing of them is renamed here. Only the block-transfer helpers stay plain copies (at this file's end):
// a hardware guest writes no block-transfer word at all.
#ifdef __cplusplus
extern "C" {
#endif
#include <nds/ndstypes.h>
#include <nds/dma.h>
#include <nds/debug.h>
// A text line for an emulator's debug window is a store to a port outside the header's lists (0x04FFFA10).
#define nocashMessage(text) ((void)(text))
void hgCopy32(const void *src, void *dst, u32 bytes);
void hgCopy16(const void *src, void *dst, u32 bytes);
void hgFill32(u32 value, void *dst, u32 bytes);
void hgFill16(u16 value, void *dst, u32 bytes);
// The hidden visit before the game (HGA_BOOT_STANDS, homeGuestAbi.h section 6e): the loader's picture is on the screens,
// so the words that would change it are ordinary memory for that visit. hgStartup.c points them.
// With the page at once (HGA_BOOT_PAGE, section 6f) it is the main engine's display word and block B's: the picture of the
// page stands in that block until the page itself is complete (hgScreenPageOver).
#include <nds/arm9/video.h>
#include <nds/system.h>
#include <calico/nds/arm9/vram.h>
#include <calico/nds/pm.h>
typedef struct HgScreenWords {
	volatile u32 *dispcnt, *dispcntSub;
	volatile u16 *plainSub;           // entry 0 of the second engine's layer palette
	volatile u8 *vramcntB;
	volatile u16 *exchange;           // bit 15: the main engine's screen is the upper one
	u32 stands;
	u32 page;                         // the picture of the page stands on the main engine's screen
} HgScreenWords;
extern HgScreenWords hgScreenWords;
void hgScreenPageOver(void);          // both words are the real ones again, with what has been put into them meanwhile
#ifdef __cplusplus
}
#endif
#undef REG_DISPCNT
#undef REG_DISPCNT_SUB
#undef REG_VRAMCNT_B
#define REG_DISPCNT           (*hgScreenWords.dispcnt)
#define REG_DISPCNT_SUB       (*hgScreenWords.dispcntSub)
#define REG_VRAMCNT_B         (*hgScreenWords.vramcntB)
#define videoSetMode(mode)    ((void)(*hgScreenWords.dispcnt = (u32)(mode)))
#define videoSetModeSub(mode) ((void)(*hgScreenWords.dispcntSub = (u32)(mode)))
#define vramSetBankB(b)       ((void)(*hgScreenWords.vramcntB = (u8)(0x80 | (b))))
#define lcdMainOnBottom()     ((void)(*hgScreenWords.exchange &= 0x7FFF))
#else // the painted guest: the display hardware is RAM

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
#include "hgGl2d.h"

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
#define HG_BG_MAIN_BYTES 0x38000u     // banks D (0x06000000) and B (0x06020000): bitmap BG3 and BG2's two 8-bit text
                                      // pages, the second 0x28000-0x37FFF (graphics/navSheetText.cpp); B's last 32 KiB
                                      // hold only its scroll latch, a RAM word in a guest
#define HG_BG_SUB_BYTES  0x20000u     // bank C (0x06200000)
#define HG_OBJ_BYTES     0x8000u      // banks G (main OBJ) and I (sub OBJ) are 16 KiB each; room to spare

// CPU copies for the DMA helpers: a guest may start DMA only on channels the
// boot block lends, and the menu's copies are memory to memory now anyway.
void hgCopy32(const void *src, void *dst, u32 bytes);
void hgCopy16(const void *src, void *dst, u32 bytes);
void hgFill32(u32 value, void *dst, u32 bytes);
void hgFill16(u16 value, void *dst, u32 bytes);
u16 *hgBgGfxPtr(int id);          // bgGetGfxPtr() on the virtual engines

// What the Home presenter (hgVideo.c) needs to know to compose a screen only
// when it changed: the BG and OBJ VRAM windows are too big to compare every
// frame, so every name the menu reaches them by (below, and bgGetGfxPtr) marks
// its engine touched. A plain byte store per use: a write through a pointer
// taken earlier is covered by the presenter composing a touched engine twice.
// The presenter reads and clears these with interrupts off.
enum { HG_TOUCH_BG_MAIN, HG_TOUCH_BG_SUB, HG_TOUCH_OBJ_MAIN, HG_TOUCH_OBJ_SUB, HG_TOUCH_COUNT };
extern u8 __hg_touch[HG_TOUCH_COUNT];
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
#define BG_GFX              (__hg_touch[HG_TOUCH_BG_MAIN] = 1, (u16*)__hg_bg_main)
#define BG_GFX_SUB          (__hg_touch[HG_TOUCH_BG_SUB] = 1, (u16*)__hg_bg_sub)
#define SPRITE_GFX          (__hg_touch[HG_TOUCH_OBJ_MAIN] = 1, (u16*)__hg_obj_main)
#define SPRITE_GFX_SUB      (__hg_touch[HG_TOUCH_OBJ_SUB] = 1, (u16*)__hg_obj_sub)
#define BG_BMP_RAM(base)    (__hg_touch[HG_TOUCH_BG_MAIN] = 1, (u16*)__hg_bg_main + (base) * 0x2000)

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
#define bgSetPriority(id, prio)          hgBgSetPriority((id), (prio))
#define bgGetGfxPtr(id)                  hgBgGfxPtr(id)
static inline void hgBgSetPriority(int id, unsigned int prio)
{
	volatile u16 *cnt = id < 4 ? &__hg_vv.bgcnt[id & 3] : &__hg_vv.bgcntSub[id & 3];
	*cnt = (u16)((*cnt & ~3u) | (prio & 3u));
}

// The 3D engine's registers: the virtual ones of the software gl2d
// (hgGl2d.h), which draws the 3D layer. The engine is the paused game's (wall
// W1). These are object-like names from <nds/arm9/video.h>, read above; the
// inline videoGL setters (glColor, glClearColor, glEnable, glFlush, ...) are
// defined later, in <nds/arm9/videoGL.h>, with these names in their bodies, so
// they write the virtual registers. (videoGL.h itself is not included here:
// it declares a global `rgb` type, and function-like macros ahead of it would
// break its own definitions.) The non-inline libnds 3D calls are the software
// gl2d's (homeGuest/guestVideoStubs.cpp names them).
#undef GFX_CONTROL
#undef GFX_RDLINES_COUNT
#undef GFX_FIFO
#undef GFX_STATUS
#undef GFX_COLOR
#undef GFX_VERTEX10
#undef GFX_VERTEX_XY
#undef GFX_VERTEX_XZ
#undef GFX_VERTEX_YZ
#undef GFX_VERTEX_DIFF
#undef GFX_VERTEX16
#undef GFX_TEX_COORD
#undef GFX_TEX_FORMAT
#undef GFX_PAL_FORMAT
#undef GFX_CLEAR_COLOR
#undef GFX_CLEAR_DEPTH
#undef GFX_CLRIMAGE_OFFSET
#undef GFX_LIGHT_VECTOR
#undef GFX_LIGHT_COLOR
#undef GFX_NORMAL
#undef GFX_DIFFUSE_AMBIENT
#undef GFX_SPECULAR_EMISSION
#undef GFX_SHININESS
#undef GFX_POLY_FORMAT
#undef GFX_ALPHA_TEST
#undef GFX_BEGIN
#undef GFX_END
#undef GFX_FLUSH
#undef GFX_VIEWPORT
#undef GFX_TOON_TABLE
#undef GFX_EDGE_TABLE
#undef GFX_FOG_COLOR
#undef GFX_FOG_OFFSET
#undef GFX_FOG_TABLE
#undef GFX_BOX_TEST
#undef GFX_POS_TEST
#undef GFX_POS_RESULT
#undef GFX_VEC_TEST
#undef GFX_VEC_RESULT
#undef GFX_VERTEX_RAM_USAGE
#undef GFX_POLYGON_RAM_USAGE
#undef GFX_CUTOFF_DEPTH
#undef MATRIX_CONTROL
#undef MATRIX_PUSH
#undef MATRIX_POP
#undef MATRIX_SCALE
#undef MATRIX_TRANSLATE
#undef MATRIX_RESTORE
#undef MATRIX_STORE
#undef MATRIX_IDENTITY
#undef MATRIX_LOAD4x4
#undef MATRIX_LOAD4x3
#undef MATRIX_MULT4x4
#undef MATRIX_MULT4x3
#undef MATRIX_MULT3x3
#undef MATRIX_READ_CLIP
#undef MATRIX_READ_VECTOR
#undef POINT_RESULT
#undef VECTOR_RESULT
#define GFX_CONTROL            (__hg_3d.disp3dcnt)
#define GFX_RDLINES_COUNT      (__hg_3d.sink)
#define GFX_FIFO               (__hg_3d.sink)
#define GFX_STATUS             (__hg_3d.status)
#define GFX_COLOR              (__hg_3d.color)
#define GFX_VERTEX10           (__hg_3d.sink)
#define GFX_VERTEX_XY          (__hg_3d.sink)
#define GFX_VERTEX_XZ          (__hg_3d.sink)
#define GFX_VERTEX_YZ          (__hg_3d.sink)
#define GFX_VERTEX_DIFF        (__hg_3d.sink)
#define GFX_VERTEX16           (__hg_3d.sink)
#define GFX_TEX_COORD          (__hg_3d.sink)
#define GFX_TEX_FORMAT         (__hg_3d.texFormat)
#define GFX_PAL_FORMAT         (__hg_3d.palFormat)
#define GFX_CLEAR_COLOR        (__hg_3d.clearColor)
#define GFX_CLEAR_DEPTH        (__hg_3d.clearDepth)
#define GFX_CLRIMAGE_OFFSET    (__hg_3d.clrImageOffset)
#define GFX_LIGHT_VECTOR       (__hg_3d.sink)
#define GFX_LIGHT_COLOR        (__hg_3d.sink)
#define GFX_NORMAL             (__hg_3d.sink)
#define GFX_DIFFUSE_AMBIENT    (__hg_3d.sink)
#define GFX_SPECULAR_EMISSION  (__hg_3d.sink)
#define GFX_SHININESS          (__hg_3d.sink)
#define GFX_POLY_FORMAT        (__hg_3d.polyFormat)
#define GFX_ALPHA_TEST         (__hg_3d.alphaTest)
#define GFX_BEGIN              (__hg_3d.sink)
#define GFX_END                (__hg_3d.sink)
#define GFX_FLUSH              (__hg_3d.flush)
#define GFX_VIEWPORT           (__hg_3d.viewport)
#define GFX_TOON_TABLE         ((vu16 *)__hg_3d.toonTable)
#define GFX_EDGE_TABLE         ((vu16 *)__hg_3d.edgeTable)
#define GFX_FOG_COLOR          (__hg_3d.sink)
#define GFX_FOG_OFFSET         (__hg_3d.sink)
#define GFX_FOG_TABLE          ((vu8 *)__hg_3d.fogTable)
#define GFX_BOX_TEST           (__hg_3d.sinkS32)
#define GFX_POS_TEST           (__hg_3d.sink)
#define GFX_POS_RESULT         ((vs32 *)__hg_3d.posResult)
#define GFX_VEC_TEST           (__hg_3d.sink)
#define GFX_VEC_RESULT         ((vs16 *)__hg_3d.vecResult)
#define GFX_VERTEX_RAM_USAGE   (__hg_3d.sink16)
#define GFX_POLYGON_RAM_USAGE  (__hg_3d.sink16)
#define GFX_CUTOFF_DEPTH       (__hg_3d.sink16)
#define MATRIX_CONTROL         (__hg_3d.sink)
#define MATRIX_PUSH            (__hg_3d.sink)
#define MATRIX_POP             (__hg_3d.sink)
#define MATRIX_SCALE           (__hg_3d.sinkS32)
#define MATRIX_TRANSLATE       (__hg_3d.sinkS32)
#define MATRIX_RESTORE         (__hg_3d.sink)
#define MATRIX_STORE           (__hg_3d.sink)
#define MATRIX_IDENTITY        (__hg_3d.sink)
#define MATRIX_LOAD4x4         (__hg_3d.sinkS32)
#define MATRIX_LOAD4x3         (__hg_3d.sinkS32)
#define MATRIX_MULT4x4         (__hg_3d.sinkS32)
#define MATRIX_MULT4x3         (__hg_3d.sinkS32)
#define MATRIX_MULT3x3         (__hg_3d.sinkS32)
#define MATRIX_READ_CLIP       ((vs32 *)__hg_3d.clipRead)
#define MATRIX_READ_VECTOR     ((vs32 *)__hg_3d.vecRead)
#define POINT_RESULT           ((vs32 *)__hg_3d.posResult)
#define VECTOR_RESULT          ((vu16 *)__hg_3d.vecResult)
#endif // HOME_GUEST_HW, else the painted guest

#define dmaCopyWords(ch, src, dst, size)            ((void)(ch), hgCopy32((src), (dst), (size)))
#define dmaCopyHalfWords(ch, src, dst, size)        ((void)(ch), hgCopy16((src), (dst), (size)))
#define dmaCopy(src, dst, size)                     hgCopy16((src), (dst), (size))
#define dmaCopyWordsAsynch(ch, src, dst, size)      ((void)(ch), hgCopy32((src), (dst), (size)))
#define dmaCopyHalfWordsAsynch(ch, src, dst, size)  ((void)(ch), hgCopy16((src), (dst), (size)))
#define dmaCopyAsynch(src, dst, size)               hgCopy16((src), (dst), (size))
#define dmaFillWords(value, dst, size)              hgFill32((u32)(value), (dst), (size))
#define dmaFillHalfWords(value, dst, size)          hgFill16((u16)(value), (dst), (size))

#endif
