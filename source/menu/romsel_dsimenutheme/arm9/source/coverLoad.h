#pragma once
#include <nds/ndstypes.h>
#include <stddef.h>
#include <stdlib.h>
#include <memory>

// One cover picture brought in without stopping the menu.
//
// Until the third kit a cover was read and decoded in one call from the browse
// loop: the whole file, then the whole PNG, 15 to 17 frames on a console in
// which no step was taken, no held key repeated and nothing on the top screen
// moved (console, second kit: a held key stepped three times a second instead
// of ten, quick presses came out in clumps).
//
// Here the file is read by the caller's own passes, one bounded piece a pass,
// and the PNG is decoded on a thread of lower priority than the menu's: it runs
// only while the menu waits for the next frame, and the menu takes the processor
// back the moment that frame comes. The thread touches memory only - never the
// card, the screens or the sound.

// A decoded picture as the decoder made it (RGBA, 4 bytes a pixel). Not a vector: that was a second copy of the same size, and
// a refused request for it ended the menu.
struct CoverPixels {
	struct Free { void operator()(unsigned char *p) const { free(p); } };
	std::unique_ptr<unsigned char, Free> at;
	size_t bytes = 0;
	unsigned char *data() const { return at.get(); }
	size_t size() const { return bytes; }
	unsigned char &operator[](size_t i) const { return at.get()[i]; }
	void clear() { at.reset(); bytes = 0; }
};

enum class CoverLoad { Idle, Busy, Ready, Failed };

// Begin with this file. `resident`: the file's bytes already in memory (not
// copied, they must stay where they are until the load ends), else it is read
// from `path`. Whatever was in flight is dropped first.
void coverLoadStart(const char *path, const unsigned char *resident, size_t residentBytes);
// Another number with every start: whoever began one and finds the same has not been dropped for somebody else's.
unsigned coverLoadTurn();

// One bounded piece of work on the caller's thread: at most one card call.
CoverLoad coverLoadStep();

// on: nothing on the screen moves meanwhile (Home's hidden start). The file is
// read in one piece and decoded in the step after, on the caller's thread.
void coverLoadAtOnce(bool on);

// Ready: hand the picture over and go back to Idle.
bool coverLoadTake(CoverPixels &image, unsigned &width, unsigned &height);

// Drop whatever is in flight. A decode that has started ends by itself in the
// menu's spare time and its picture is thrown away; the next one waits for it.
void coverLoadCancel();
bool coverLoadBusy();   // a picture is being decoded: the time the menu waits is that thread's (porchlight/porchUpdates.cpp)
