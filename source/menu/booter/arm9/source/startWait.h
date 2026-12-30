#pragma once
// The porch while the card is at work, drawn from the vertical blank: the ARM9 only waits for the card, the ARM7 has it (START_PICTURE).
#ifdef START_PICTURE
#define START_A "\x01"			// the round A and B among the letters
#define START_B "\x02"
void startWaitSoon(void);		// by itself, once the start takes longer than a start does
void startWaitBegin(void);		// now, if it is not there yet: a start that takes its time. The dark word breathes, nothing is said
void startWaitUpdate(const char *words, bool fetched);	// files are put in: a line on the railing; fetched: the word is lit but for its last letter
void startWaitThrough(bool in);		// they are in: the rest of the word lights, the line goes. false: nothing was put in, only the line goes
void startWaitPage(const char *head, const char *first, const char *second, const char *key);	// something is wrong: what, on the railing; what to do, beneath it (216 dots a line). It stays
void startWaitGoOn(void);		// the page goes, the porch stays
bool startWaitRuns(void);
int startWaitNumber(void);		// which scene it is
void startWaitStop(void);		// somebody else goes on with the scene
void startWaitEnd(void);		// out into black: something else comes
#endif
