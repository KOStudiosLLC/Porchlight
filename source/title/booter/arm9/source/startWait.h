#pragma once
// The porch while the card is at work, drawn from the vertical blank: the ARM9 only waits for the card, the ARM7 has it (START_PICTURE).
#ifdef START_PICTURE
void startWaitBegin(void);		// now, if it is not there yet
bool startWaitRuns(void);
int startWaitNumber(void);		// which scene it is
void startWaitStop(void);		// the last picture stands: somebody else goes on with the scene
void startWaitEnd(void);		// out into black: something else comes
#endif
