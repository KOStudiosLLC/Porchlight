#pragma once
inline int folderClickLoud = 128; struct Played { int which, rate, loud; }; inline Played lastPlayed[64]; inline int plays64 = 0;
struct SoundStub { int played = 0; int playThing(int which, int rate = 1024, int loud = 255) { ++played; lastPlayed[plays64++ & 63] = {which, rate, loud}; return which + rate; } int playFolderClick() { return playThing(0); } };
inline SoundStub &snd() { static SoundStub s; return s; }
struct Thread {}; constexpr int MAIN_THREAD_PRIO = 8;
inline void threadWaitForVBlank() {} inline void threadPrepare(...) {} inline void threadAttachLocalStorage(...) {} inline void threadStart(...) {}
