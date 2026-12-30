#pragma once
#include <nds.h>
// The ARM9 has nothing to do while the boot helper's ARM7 reads the menu from the card: the helper leaves it in a loop that waits
// for the start. Here a routine of ours waits instead. It lives in the ARM9's own instruction memory, which the ARM7 cannot reach
// and nothing clears. Interrupts are off: it looks at the line counter itself.
//   - main memory is cleared by it, beside the reading, but for the places the menu is loaded to. The helper does that before it
//     reads, and the start waits for it.
//   - START_PICTURE: the scene of the start goes on, one step at every vertical blank; or both screens go over into the plain
//     colours the menu will come out of, and stay so. A picture that stands (the console's logo) goes over late: when so much of
//     the menu is loaded that it is just over with the last of it.
// helper: boot.nds's own copy of the menu tree's boot helper. header: the menu's. False: not the helper this was made for; nothing has been changed.
enum { START_HAND_NONE, START_HAND_SCENE, START_HAND_CALM };
enum { START_CALM_BLACK, START_CALM_THERE, START_CALM_PICTURE };
#define START_CALM_STEPS 8
bool startHandInto(u32 *helper, u32 bytes, const u8 *header, int scene = START_HAND_NONE, bool heard = false);
void startHandCalm(u16 upper, u16 lower, int from);	// after it, with what is on the screens: nothing, black; those two already; a picture
// START_PEN: with the scene, the pen while the menu is loaded. The helper's ARM7 leaves a word at START_PEN_WORD once a refresh
// (startPen.s): bit 31 written, bit 30 down, bits 12 to 23 y and 0 to 11 x as the touch controller gives them. handTick reads it
// right before the scene's step, into hand.pen: down, x, y in dots; x and y stay when the pen goes up.
#define START_PEN_WORD 0x02003F00		// not cleared on the way, and nobody else's
// The five words after it are a letter box for a sound, looked at in the same moment: go (channel + 1; 0: nothing, or taken),
// SOUNDxSAD, SOUNDxTMR and above it SOUNDxPNT, SOUNDxLEN in words, SOUNDxCNT without the start bit.
#define START_SOUND_BOX (START_PEN_WORD + 4)
bool startHandRoom(const u8 *header);	// the scene's place is not one of the menu's
