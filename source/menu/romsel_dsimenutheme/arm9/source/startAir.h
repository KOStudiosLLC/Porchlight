// The porch's sound (Porchlight): one warm sound that comes out of nothing as the camera leaves and rings out over the menu. Between
// the click and the camera it is quiet. One recording, a hair slower on the left and faster on the right (porchAir.h).
#pragma once
#if defined(START_PICTURE) && !defined(HOME_GUEST)
void startAirTake(const void *samples);         // main thread, while boot.nds's piece is still there: a copy, and maxmod gets no hold of these channels
void startAirWait(void);                        // main thread, once the settings are read and before anybody can pull: a thread of its own does the rest
void startAirLeave(void);                       // a start, the lid: it fades out in half a second, from anywhere
void startAirTidy(void);                        // main thread, now and then: the memory back once it is silent, and what waited for the end of the scene
void startAirMusic(void (*begin)(void));        // main thread: the menu's music begins now, or when the scene is gone; nullptr: not at all any more
// startPicture.cpp:
void soundEarly(void);                          // sound.cpp
void soundLater(void);
bool startPictureCut(void);                     // over before its end: a key, an error page, no page came
#else
static inline void startAirLeave(void) {}
static inline void startAirTidy(void) {}
static inline void startAirMusic(void (*begin)(void)) { if (begin) begin(); }
#endif
