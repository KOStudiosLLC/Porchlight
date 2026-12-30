#pragma once
// WHAT THE NEXT GAME'S START READS FIRST, READ BEFORE IT IS WANTED: the theme's launch voice, while the row rests after a Close, and the
// loader's waiting scene, while the start's cartridge stands. In pieces and on the menu's own thread: the music calls the card in the middle
// of a read (homeSoundCardHook), and a second reader would come between.
#include <nds/ndstypes.h>
#include <string>
#include "launchVoice.h"
#ifdef HOME_GUEST_HW
#include "hgVoice7.h"
void homeAheadBegin(const char *loader, bool ring);   // a start is on its way; from here on homeAheadStep. No loader: the voice alone
bool homeAheadStep();                              // one piece. True: there is more to come. No memory, or a card that fails: false, and nothing is there
bool homeAheadRests();                             // the row rests: a piece of the voice, after a Close. True: the card was used
const u8 *homeAheadVoice(LaunchVoice::Sample &s, u32 &bytes);         // the theme's launch voice, whole; null: none
void homeAheadRing(int left);                      // Home rings the voice itself, once, if it is there; `left`: refreshes to the end of its scene
// A start that Home makes itself (homeStart.h) has the voice from the click on, as the menu: on the sound hardware, out of memory that nothing uses until
// the sound is over, whatever starts meanwhile.
void homeAheadHops();                  // the held game stays open: the loader rings the voice while it writes that one away
bool homeAheadHopping();
bool homeAheadGoes(unsigned click);                // at the click, instead of that cue. False: not here, or it is not there yet
bool homeAheadAtClick();                           // it is going to
u32 homeAheadKeeps(u32 &from);                     // the end of that memory, once it rings there; 0: it does not
bool homeSoundGoes(const HgChannel7 &voice, unsigned click);            // menuHome.cpp
void homeSoundStays();
bool homeSoundVoice(const u8 *pcm, u32 samples, u32 rate, u8 format);   // menuHome.cpp
void homeSoundVoiceStop();
bool homeAheadRings();                             // there is a voice for it to ring: the music makes way, as in the menu
int homeAheadLasts();                              // how many refreshes before the end of Home's scene it has to begin to be heard whole; 0: there is none
bool homeAheadRang();                              // it did: no later part of this start does
void homeAheadDrop();                              // that start does not come
void homeAheadGive();                              // its memory is wanted, all of it; the row's next rest reads the voice again
#else
inline bool homeAheadStep() { return false; }
inline bool homeAheadRests() { return false; }
inline void homeAheadGive() {}
inline void homeAheadHops() {}
inline bool homeAheadGoes(unsigned) { return false; }
inline bool homeAheadAtClick() { return false; }
inline void homeAheadRing(int) {}
inline bool homeAheadRang() { return false; }
inline bool homeAheadRings() { return false; }
inline int homeAheadLasts() { return 0; }
#endif
