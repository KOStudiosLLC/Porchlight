/*-----------------------------------------------------------------
 Copyright (C) 2005 - 2010
	Michael "Chishm" Chisholm
	Dave "WinterMute" Murphy

 This program is free software; you can redistribute it and/or
 modify it under the terms of the GNU General Public License
 as published by the Free Software Foundation; either version 2
 of the License, or (at your option) any later version.

 This program is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with this program; if not, write to the Free Software
 Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.

------------------------------------------------------------------*/

#ifndef NDS_LOADER_ARM9_H
#define NDS_LOADER_ARM9_H

#include <nds/ndstypes.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LOAD_DEFAULT_NDS 0

int runNds (const void* loader, u32 loaderSize, u32 cluster, bool initDisc, bool dldiPatchNds, bool loadFromRam, const char* filename, int argc, const char** argv, bool clearMasterBright, bool dsModeSwitch, bool lockScfg, bool boostCpu, bool boostVram, bool tscTgds, int language);

int runNdsFile (const char* filename, int argc, const char** argv, bool isRunFromSD, bool dldiPatchNds, bool clearMasterBright, bool dsModeSwitch, bool boostCpu, bool boostVram, bool tscTgds, int language);

bool installBootStub(const bool havedsiSD, const bool isRunFromSD, const bool dsModeSwitch);

// A scene that begins as the next runNdsFile() ends and stays on while the
// program is brought in (waitscene.h, WaitPlayer.host): its player, flushed out
// of the cache, whole words. For that one start; nothing else may follow it.
// sound: the scene's (voice.h), whole and flushed likewise, or NULL: it comes to
// its place (VOICE_AT) with the scene, and the boot helper keeps it on.
void launchWithScene(const void* player, u32 bytes, const void* sound);
// The boot helper leaves this main memory as it is, and a sound played from it goes on. For a start with a scene only. 0, 0: nothing.
void launchKeepsMemory(u32 from, u32 to);
void launchLeavesMemory(bool so);	// this start: the boot helper leaves the lowest 2.5 MB as they are, a game that waits comes over them (graphics/launchStill.cpp)

// Waits (at most 3 s) until no button is held, so a key held when the menu hands
// the console over never reaches the next program's own start-up keys. Call it
// last, right before the hand-off (runNds() and the reboots already do).
void launchWaitForKeysUp(void);

#ifdef __cplusplus
}
#endif

#endif // NDS_LOADER_ARM7_H
