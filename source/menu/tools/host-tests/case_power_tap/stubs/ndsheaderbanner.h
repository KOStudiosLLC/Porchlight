#pragma once
// Host stub (tools/host-tests/case_power_tap): the row facts gameCase.cpp reads.
#include "nds/ndstypes.h"
extern char gameTid[40][5];
inline u16 headerCRC[41];   // the row's own covers are asked for by it as well
extern bool isTwlm[40];
extern int bnrRomType[41];
extern bool isHomebrew[41];
extern bool isValid[40];
extern bool isDirectory[40];
struct sNDSBannerExt { u8 icon[512]; u16 palette[16]; };
inline sNDSBannerExt bnriconTile[41];
