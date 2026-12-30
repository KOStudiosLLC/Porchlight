// What the pen has done so far, from boot.nds to the menu, behind PorchHand (porchPlace.h). TOUCH_WORD: another one for every change here, in tug.h or in moth.h.
#pragma once
#include "tug.h"
#include "moth.h"
#define TOUCH_WORD 0x31475554u          // 'TUG1'
typedef struct PorchTouch_ { Tug hand; Moth bug; int pull, lastX; s16 pen[3], knobX, knobY; u8 penOn, penOwn, waited, alone, rim, peeks, inHand; } PorchTouch;
