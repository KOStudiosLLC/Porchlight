/*
    NitroHax -- Cheat tool for the Nintendo DS
    Copyright (C) 2008  Michael "Chishm" Chisholm

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#ifndef CARDENGINEI_ARM9_H
#define CARDENGINEI_ARM9_H

#include <nds/ndstypes.h>

/*#define is_aligned(POINTER, BYTE_COUNT) \
    (((uintptr_t)(const void *)(POINTER)) % (BYTE_COUNT) == 0)*/

void cardRead(u32* cacheStruct, u8* dst0, u32 src0, u32 len0);
void cardPullOut(void);

void cacheFlush(void);
void DC_FlushAll(void);

/* What each read of the card looks at, in one line of the data cache (4 KiB: 32 sets of four lines). A game may read hundreds of
 * small pieces in a picture and unpack them between, and each line used here takes a line of the game's out. */
typedef struct {
	volatile s32 busy; // homeGuestCardReadBusy (homeGuestHook.c)
	bool set, part, hooked, ready; // flagsSet, romPart, IPC_SYNC_hooked; initialize() was here
	u8 looked; // this and the last two: homeReadStart (homeGuestHook.c)
	u16 slot; // the block found last (getSlotForSector)
	u32 vector;
	u32 rights;
} ReadState;
extern ReadState readState;
/* Written for the way nearly every read goes: what is not USUAL is laid behind it, so that a read takes ten lines of the instruction
 * cache (8 KiB: 64 sets of four) and not 28. The game's own library takes some 200 of the 256 for each read. */
#define USUAL(x) __builtin_expect(!!(x), 1)
#define RARE(x) __builtin_expect(!!(x), 0)
#define homeGuestCardReadBusy readState.busy
#define flagsSet readState.set
#define romPart readState.part
#define IPC_SYNC_hooked readState.hooked

#endif // CARDENGINEI_ARM9_H
