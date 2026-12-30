// Where the scene of boot.nds stands in main memory, and what it leaves there for the menu. The menu clears the whole place once it has it.
#pragma once
#include "porch.h"
#include "porchTouch.h"
#define PORCH_PLACE 0x02F00000u
#define PORCH_PLACE_BYTES 0x40000u       // one cached region
#define PORCH_AIR (PORCH_PLACE + PORCH_PLACE_BYTES)      // behind it, not cached: the scene's sound (porchAir.h), for the menu to take
#define PORCH_AIR_BYTES 0x10600u         // in pieces of 512
#define PORCH_ALL_BYTES (PORCH_PLACE_BYTES + PORCH_AIR_BYTES)
#define PORCH_WORD  0x34435250u          // 'PRC4': another one for every change of what stands there
typedef struct { u32 word; void (*begin)(u32 number); void (*step)(void); void (*keep)(void); const s16 *click; void (*pen)(int down, int x, int y); int (*says)(u32 *registers);
	void (*beginAt)(u32 number, int at); int (*waits)(int how, int at); void (*light)(int columns, int at); void (*line)(const u32 *dots, int until); } PorchHead;      // the second row: boot.nds alone knows it, for something that takes its time (porch.h).
//      // click: porchClick.h; pen before step (porch.h), says after it (boot.nds's blob.c)
typedef struct { u32 word, check, number, theme, length; PorchHand h; u32 touchWord; PorchTouch touch; } PorchLeft;      // theme, length: of the last start (start_direct.h). touchWord: TOUCH_WORD, or the pen was not read there
#define PORCH_HEAD ((const PorchHead *)PORCH_PLACE)
#define PORCH_HAND ((PorchLeft *)(PORCH_PLACE + PORCH_PLACE_BYTES - 0x800))
typedef char porchHandFits[sizeof(PorchLeft) <= 0x800 ? 1 : -1];
