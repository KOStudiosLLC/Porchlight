#ifndef VALUEBITS_H
#define VALUEBITS_H

#include <nds/ndstypes.h>

extern u8 valueBits;
extern u8 valueBits2;
extern u8 valueBits3;
extern u8 valueBits4;

#define cacheFatTable (valueBits & BIT(0))
#define boostVram (valueBits & BIT(1))
#define forceSleepPatch (valueBits & BIT(2))
#define volumeFix (valueBits & BIT(3))
#define preciseVolumeControl (valueBits & BIT(4))
#define apPatchIsCheat (valueBits & BIT(5))
#define macroMode (valueBits & BIT(6))
#define logging (valueBits & BIT(7))
#define isDSiWare (valueBits2 & BIT(0))
#define asyncCardRead (valueBits2 & BIT(1))
#define cardReadDMA (valueBits2 & BIT(2))
#define specialCard (valueBits2 & BIT(4))
#define dsiWramAccess (valueBits2 & BIT(5))
#define quitOnFlashcard (valueBits2 & BIT(6))
#define useRomRegion (valueBits2 & BIT(7))
#define boostCpu (valueBits3 & BIT(0))
#define memoryPit (valueBits3 & BIT(1))
#define sleepMode (valueBits3 & BIT(2))
#define twlSharedFont (valueBits3 & BIT(3))
#define chnSharedFont (valueBits3 & BIT(4))
#define korSharedFont (valueBits3 & BIT(5))
#define dsiWramMirrored (valueBits3 & BIT(6))
#define altReadMethod (valueBits3 & BIT(7))
#define dsiWareAsSlot1 (valueBits4 & BIT(0))
#define asyncCardReadMinimal (valueBits4 & BIT(1))
#define homeNoWatch (valueBits4 & BIT(3)) // the game's writes to the second engine's write-only words are not noted (sv_watch.h)
#define homeWanted (valueBits4 & BIT(4)) // POWER was pressed in the first program (arm9, waitSceneWanted)
#define homeHeldOff (valueBits4 & BIT(5)) // or held
#define homeNotEarly (valueBits4 & BIT(2)) // Home gets ready at the game's first blank, not before the game
#define homeGoesOn (valueBits4 & BIT(7)) // the game waits in a place of its own and goes on there (home_hop.h)
#define cardInSlot (valueBits4 & BIT(6)) // the game's own card is in the slot, and it reads that one itself (slot1_file.h)

#endif