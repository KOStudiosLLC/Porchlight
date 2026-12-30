#pragma once
// Builds with START_PICTURE only (arm9/Makefile), and there part of every <nds.h> (start-picture/nds.h).
// The scene of the start (start_picture.h) goes on while the menu sets itself up behind it. What the menu writes to the display's
// own memory and registers meanwhile goes into copies; when the menu wants to be seen (the first SetBrightness() that is not all
// white or black) and the scene has ended in the menu's own ground, they go in at once.
#include <nds.h>
#ifdef __cplusplus
extern "C" {
#endif
extern bool startPictureUp, startPictureBase;
extern bool startPictureCame;                           // this start has or had the scene, however it ended
extern u16 *startPalettes, *startOam, *startTop;        // the real ones, or the copies
extern vu8 *startIo[2];                                 // the registers of the first engine and of the second
void startPictureStop(void);                    // right before the library clears the display's registers
bool startPictureBack(void);                    // right after that
bool startPictureVram(void);                    // main(): all other video memory cleared
void startPictureShow(void);                    // every vertical blank, first
void startPictureNext(void);                    // and last
bool startPictureHasPen(void);                  // the pen on the lower screen still belongs to the scene
unsigned startPictureMash(unsigned keys);       // the pad less what somebody hurried through the scene with, until it has been up for a while
unsigned startPictureHurried(void);             // those buttons
bool startPictureStays(int screen, int bright); // SetBrightness(): false: it has gone, the menu's own is on
void startPictureAfter(void);                   // main thread, once the menu takes keys
void startPictureOnWay(int step);               // how far the menu is
enum { StartPull, StartFly };                   // the lamp's chain may be pulled; the menu is nearly there: the camera may set out
void startPictureOff(void);                     // an error page: the scene ends where it stands, both screens empty. From anywhere
void startPictureOver(void);                    // the same for a page on the menu's own screens. Main thread, the theme is there
void startPictureLearnt(u16 *theme, u16 *waits);        // for the next start with this theme: how long the pull and the camera have to wait
#ifdef __cplusplus
}
#endif
#undef BG_PALETTE
#define BG_PALETTE (startPalettes)
#undef SPRITE_PALETTE
#define SPRITE_PALETTE (startPalettes + 256)
#undef BG_PALETTE_SUB
#define BG_PALETTE_SUB (startPalettes + 512)
#undef SPRITE_PALETTE_SUB
#define SPRITE_PALETTE_SUB (startPalettes + 768)
#undef OAM
#define OAM (startOam)
#undef OAM_SUB
#define OAM_SUB (startOam + 512)
#undef BG_GFX_SUB
#define BG_GFX_SUB (startTop)
#define START_IO(type, e, at) (*(volatile type *)(startIo[e] + (at)))
#undef REG_DISPCNT
#define REG_DISPCNT START_IO(u32, 0, 0)
#undef BGCTRL
#define BGCTRL ((vu16 *)(startIo[0] + 8))
#undef REG_BG0CNT
#define REG_BG0CNT START_IO(u16, 0, 0x08)
#undef REG_BG0HOFS
#define REG_BG0HOFS START_IO(u16, 0, 0x10)
#undef REG_BG0VOFS
#define REG_BG0VOFS START_IO(u16, 0, 0x12)
#undef REG_BG1CNT
#define REG_BG1CNT START_IO(u16, 0, 0x0A)
#undef REG_BG1HOFS
#define REG_BG1HOFS START_IO(u16, 0, 0x14)
#undef REG_BG1VOFS
#define REG_BG1VOFS START_IO(u16, 0, 0x16)
#undef REG_BG2CNT
#define REG_BG2CNT START_IO(u16, 0, 0x0C)
#undef REG_BG2HOFS
#define REG_BG2HOFS START_IO(u16, 0, 0x18)
#undef REG_BG2VOFS
#define REG_BG2VOFS START_IO(u16, 0, 0x1A)
#undef REG_BG3CNT
#define REG_BG3CNT START_IO(u16, 0, 0x0E)
#undef REG_BG3HOFS
#define REG_BG3HOFS START_IO(u16, 0, 0x1C)
#undef REG_BG3VOFS
#define REG_BG3VOFS START_IO(u16, 0, 0x1E)
#undef REG_BG2PA
#define REG_BG2PA START_IO(s16, 0, 0x20)
#undef REG_BG2PB
#define REG_BG2PB START_IO(s16, 0, 0x22)
#undef REG_BG2PC
#define REG_BG2PC START_IO(s16, 0, 0x24)
#undef REG_BG2PD
#define REG_BG2PD START_IO(s16, 0, 0x26)
#undef REG_BG2X
#define REG_BG2X START_IO(s32, 0, 0x28)
#undef REG_BG2Y
#define REG_BG2Y START_IO(s32, 0, 0x2C)
#undef REG_BG3PA
#define REG_BG3PA START_IO(s16, 0, 0x30)
#undef REG_BG3PB
#define REG_BG3PB START_IO(s16, 0, 0x32)
#undef REG_BG3PC
#define REG_BG3PC START_IO(s16, 0, 0x34)
#undef REG_BG3PD
#define REG_BG3PD START_IO(s16, 0, 0x36)
#undef REG_BG3X
#define REG_BG3X START_IO(s32, 0, 0x38)
#undef REG_BG3Y
#define REG_BG3Y START_IO(s32, 0, 0x3C)
#undef WIN0_X0
#define WIN0_X0 START_IO(u8, 0, 0x41)
#undef WIN0_X1
#define WIN0_X1 START_IO(u8, 0, 0x40)
#undef WIN0_Y0
#define WIN0_Y0 START_IO(u8, 0, 0x45)
#undef WIN0_Y1
#define WIN0_Y1 START_IO(u8, 0, 0x44)
#undef WIN1_X0
#define WIN1_X0 START_IO(u8, 0, 0x43)
#undef WIN1_X1
#define WIN1_X1 START_IO(u8, 0, 0x42)
#undef WIN1_Y0
#define WIN1_Y0 START_IO(u8, 0, 0x47)
#undef WIN1_Y1
#define WIN1_Y1 START_IO(u8, 0, 0x46)
#undef WIN_IN
#define WIN_IN START_IO(u16, 0, 0x48)
#undef WIN_OUT
#define WIN_OUT START_IO(u16, 0, 0x4A)
#undef REG_BLDCNT
#define REG_BLDCNT START_IO(u16, 0, 0x50)
#undef REG_BLDALPHA
#define REG_BLDALPHA START_IO(u16, 0, 0x52)
#undef REG_BLDY
#define REG_BLDY START_IO(u16, 0, 0x54)
#undef REG_DISPCNT_SUB
#define REG_DISPCNT_SUB START_IO(u32, 1, 0)
#undef BGCTRL_SUB
#define BGCTRL_SUB ((vu16 *)(startIo[1] + 8))
#undef REG_BG0CNT_SUB
#define REG_BG0CNT_SUB START_IO(u16, 1, 0x08)
#undef REG_BG0HOFS_SUB
#define REG_BG0HOFS_SUB START_IO(u16, 1, 0x10)
#undef REG_BG0VOFS_SUB
#define REG_BG0VOFS_SUB START_IO(u16, 1, 0x12)
#undef REG_BG1CNT_SUB
#define REG_BG1CNT_SUB START_IO(u16, 1, 0x0A)
#undef REG_BG1HOFS_SUB
#define REG_BG1HOFS_SUB START_IO(u16, 1, 0x14)
#undef REG_BG1VOFS_SUB
#define REG_BG1VOFS_SUB START_IO(u16, 1, 0x16)
#undef REG_BG2CNT_SUB
#define REG_BG2CNT_SUB START_IO(u16, 1, 0x0C)
#undef REG_BG2HOFS_SUB
#define REG_BG2HOFS_SUB START_IO(u16, 1, 0x18)
#undef REG_BG2VOFS_SUB
#define REG_BG2VOFS_SUB START_IO(u16, 1, 0x1A)
#undef REG_BG3CNT_SUB
#define REG_BG3CNT_SUB START_IO(u16, 1, 0x0E)
#undef REG_BG3HOFS_SUB
#define REG_BG3HOFS_SUB START_IO(u16, 1, 0x1C)
#undef REG_BG3VOFS_SUB
#define REG_BG3VOFS_SUB START_IO(u16, 1, 0x1E)
#undef REG_BG2PA_SUB
#define REG_BG2PA_SUB START_IO(s16, 1, 0x20)
#undef REG_BG2PB_SUB
#define REG_BG2PB_SUB START_IO(s16, 1, 0x22)
#undef REG_BG2PC_SUB
#define REG_BG2PC_SUB START_IO(s16, 1, 0x24)
#undef REG_BG2PD_SUB
#define REG_BG2PD_SUB START_IO(s16, 1, 0x26)
#undef REG_BG2X_SUB
#define REG_BG2X_SUB START_IO(s32, 1, 0x28)
#undef REG_BG2Y_SUB
#define REG_BG2Y_SUB START_IO(s32, 1, 0x2C)
#undef REG_BG3PA_SUB
#define REG_BG3PA_SUB START_IO(s16, 1, 0x30)
#undef REG_BG3PB_SUB
#define REG_BG3PB_SUB START_IO(s16, 1, 0x32)
#undef REG_BG3PC_SUB
#define REG_BG3PC_SUB START_IO(s16, 1, 0x34)
#undef REG_BG3PD_SUB
#define REG_BG3PD_SUB START_IO(s16, 1, 0x36)
#undef REG_BG3X_SUB
#define REG_BG3X_SUB START_IO(s32, 1, 0x38)
#undef REG_BG3Y_SUB
#define REG_BG3Y_SUB START_IO(s32, 1, 0x3C)
#undef SUB_WIN0_X0
#define SUB_WIN0_X0 START_IO(u8, 1, 0x41)
#undef SUB_WIN0_X1
#define SUB_WIN0_X1 START_IO(u8, 1, 0x40)
#undef SUB_WIN0_Y0
#define SUB_WIN0_Y0 START_IO(u8, 1, 0x45)
#undef SUB_WIN0_Y1
#define SUB_WIN0_Y1 START_IO(u8, 1, 0x44)
#undef SUB_WIN1_X0
#define SUB_WIN1_X0 START_IO(u8, 1, 0x43)
#undef SUB_WIN1_X1
#define SUB_WIN1_X1 START_IO(u8, 1, 0x42)
#undef SUB_WIN1_Y0
#define SUB_WIN1_Y0 START_IO(u8, 1, 0x47)
#undef SUB_WIN1_Y1
#define SUB_WIN1_Y1 START_IO(u8, 1, 0x46)
#undef SUB_WIN_IN
#define SUB_WIN_IN START_IO(u16, 1, 0x48)
#undef SUB_WIN_OUT
#define SUB_WIN_OUT START_IO(u16, 1, 0x4A)
#undef REG_BLDCNT_SUB
#define REG_BLDCNT_SUB START_IO(u16, 1, 0x50)
#undef REG_BLDALPHA_SUB
#define REG_BLDALPHA_SUB START_IO(u16, 1, 0x52)
#undef REG_BLDY_SUB
#define REG_BLDY_SUB START_IO(u16, 1, 0x54)
#define videoSetMode(m)    (REG_DISPCNT = (m))
#define videoSetModeSub(m) (REG_DISPCNT_SUB = (m))
