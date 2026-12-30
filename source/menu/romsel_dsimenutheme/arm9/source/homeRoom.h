#pragma once
// Home only: one room for those that never need it at once, a clip's working buffers (gamePreview.cpp), the tray of the
// open case (gameCase.cpp), the stage as it was while a picture becomes a box (graphics/clipFade.cpp) and, where it stands already, the manual that is read (gameCover.cpp). A clip keeps it between visits until a page or Quick Swap needs the memory
// and the clip is idle. In a library without clips it goes back each time. 32 bytes aligned: the ARM7 writes a clip's reads
// into it and the DMA sends its pictures from it.
#ifdef HOME_GUEST
#include <cstddef>
#include <cstdlib>
#include <malloc.h>

namespace HomeRoom {
enum Of { Nobody, Clip, Case, Page, Reader, Stage };
constexpr size_t Bytes = 245 * 1024;
inline void *room = nullptr; inline Of holder = Nobody; inline bool kept = false;

// Null: the other one has it, or there is no memory for it.
inline void *take(Of who) {
	if (holder != Nobody && holder != who) return nullptr;
	if (!room && !(room = memalign(32, Bytes))) return nullptr;
	holder = who;
	return room;
}
inline void give(Of who) {
	if (holder != who) return;
	holder = Nobody;
	if (!kept) { free(room); room = nullptr; }
}
inline void keep() { kept = true; }
inline void trimIdle() {
	if (holder != Nobody || !room) return;
	free(room); room = nullptr; kept = false;
}
}
#endif
