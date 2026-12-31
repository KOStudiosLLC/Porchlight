#pragma once
#include <stdio.h>
#include <nds/ndstypes.h>
#ifdef __cplusplus
extern "C" {
#endif
/* The scene during the loading (../waitscene/waitscene.h), with the icon the menu left, or else the one in the game's banner. */
void waitSceneStart(void);
void waitSceneGame(FILE* ndsFile, const char* patchOffsetCachePath, bool dsiMode, bool home);	// which game it is: how long will it take? home: Home is expected to get ready before it
void waitSceneFiles(void);	// this program's own files can be read now: a scene that the menu asked for and did not start itself begins here
void waitSceneNext(const void* its);	// before that: what the menu would have left lies in a file (home_next.h)
void waitSceneLook(const u32 look[3]);	// the level pill's colours over it (home_hud.h HudLook), where the scene begins in this program
void waitSceneIcon(const void* header, const void* banner);	// a real card's, before there is a file of it (slot1/slot1Take.c)
void waitSceneHomebrew(u32 bytes);	// the same for a homebrew program, whose programs take so many bytes
bool waitScenePaper(const char* game, u16 two[2]);	// the plain colours of a game's scene, upper and lower; false: it has none
u32 waitSceneFile(void);		// where this start's numbers are to go on the card (waitscene.h), 0: nowhere
u32 waitSceneWanted(void);	// POWER so far: BIT(4) of valueBits4, Home is wanted; BIT(5), it was held
void waitSceneAsks(bool now);	// the player is asked something (brewPage.c): the icon gets laid out, and stands until this comes with false
void waitSceneHandOver(bool home);	// this program is done, the second one starts
bool waitSceneBlack(void);	// the leap ends in black, not in white; false: there is no scene
bool waitSceneOn(void);
void waitSceneStop(void);		// back to the plain white screens (black ones after waitSceneBlack), for whoever has something to say on them
#ifdef __cplusplus
}
#endif
