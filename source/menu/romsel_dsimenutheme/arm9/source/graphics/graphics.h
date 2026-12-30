/*-----------------------------------------------------------------
 Copyright (C) 2015
	Matthew Scholefield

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
#pragma once
#define REFRESH_EVERY_VBLANKS 60

#include <nds.h>

// Changes after a completed lid wake; consumers must rearm stopped media.
u32 menuWakeGeneration();

bool screenFadedIn(void);
bool screenFadedOut(void);
bool dropDownLanded(int tile);
void SetBrightness(u8 screen, s8 bright);

void drawCurrentDate();
void drawCurrentTime();
// restoreTopScreen() only: stamp the clock into the top-screen composite that is
// about to replace a preview. Deliberately NOT gated on the preview owning the
// screen - that composite is exactly what takes the screen back - and never
// written to VRAM, which may still be the preview's 8-bit page.
void drawCurrentDateInComposite();
void drawCurrentTimeInComposite();

// Reordering's two "no"s (fileBrowse.cpp; shapes in navFolderOrder.h): the
// carried tile leans toward the row end it ran into, and the Back tile shakes
// when someone tries to lift it. Drawn by the VBlank handler until at rest.
void navCarryNudge(int dir);
void navBackTileShake(int slot = 0, unsigned delay = 0);
// The stop sound the VBlank handler decided on, played from the main thread
// (bgOperations, every pump and right after its VBlank wait). Sound effects go
// to the ARM7 under Calico's PXI send mutex, which an interrupt must never take.
void navPlayStopSoundIfDue();
// The bottom background the current state wants, drawn by the main thread
// (bgOperations, every pump); the VBlank handler only commits the shadow.
void navBottomBgService();
// The carry's touch-down (navCarryMotion.h): the carried tile glides down from
// `height` px into its seat and the row, already at its resting spacing, closes
// up around it. Still: the last frame of it has been drawn. End: the raised copy
// is gone (called with movingApp = -1, in one step for the VBlank handler).
// `into`: it comes down into the tile at CURPOS, open to receive it, rather than
// into its own seat (navFolderOrder.h CarryDwell): it sinks behind that tile.
void navCarryLand(int height, bool into = false);
bool navCarryLandStill();
void navCarryLandEnd();
// The carry's lift, its mirror: started with movingApp in one step, the row
// still at its resting spacing; the tile glides up `height` px and the row
// parts under it. Still: it is up and the row is in the carry's layout. End:
// the row has been handed the carry's spacing (one step for the VBlank handler).
void navCarryLift(int height);
bool navCarryLiftStill();
void navCarryLiftEnd();
// While a dropped entry's page is renumbered (fileBrowse.cpp, the drop), the
// bottom row keeps its last picture and icon uploads wait, so the old order and
// the new are never drawn mixed.
void navCarryRowHold(bool held);
// The row is held (above): nothing of it is drawn and no icon goes up, so the
// page's refill has no frame to wait for between its icons (getFileInfo).
bool navCarryRowHeld();
// The tile (a listing index) the carried entry is held over opens to receive
// it; -1: it shuts; -2: gone at once (the row it was in is being replaced).
void navCarryTarget(int index);
// The listing was renumbered under the open tile: its new index.
void navCarryTargetMoved(int index);

bool loadPhotoList(bool behind = false);
void reloadPhoto();
void clearBoxArt();
void graphicsInit();
void graphicsTexturesRest();   // the handler draws nothing until graphicsTexturesReady()
void graphicsThemeCame();        // the lower screen's own things
void graphicsThemeTop();         // and the upper one's
// Every texture the VBlank handler draws with or uploads into now exists
// (main.cpp and homeGuest/menuHome.cpp call it after their iconManagerInit()).
// Until then the handler does no GL work: it fades and commits, but does not draw.
void graphicsTexturesReady();
extern u16* colorTable;

template<typename T> inline const T abs(T const & x)
{
	return ( x < 0) ? -x : x;
}
