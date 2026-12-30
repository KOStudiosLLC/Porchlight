#pragma once
#ifndef __TWILIGHTMENU_SOUND__
#define __TWILIGHTMENU_SOUND__
#include <nds.h>
#include <mm_types.h>
#include <maxmod9.h>
#include "common/singleton.h"
#include <cstdio>

// Main-thread only, inside the existing safe log transaction.
void themeAudioReport(FILE *file) noexcept;
// IRQ-side mixer service; no allocation, file IO, or singleton construction.
void themeAudioVBlank() noexcept;

/*
 * Handles playing sound effects and the streaming background music control.
 * See streamingaudio.c for a technical overview of how streaming works.
 */
extern int folderClickLoud;                                       // navStepLoud.h, from the theme's step as it is read
class SoundControl {
    public:
        SoundControl();
		void loadSfxData();   // by the constructor, but not while Home's Switch keeps the menu hidden
		void reloadSfxData(bool oldPlaysOut = false);   // true: what still sounds of the old bank ends first; sfxDataLeft() lets it go
		u32 sfxDataLeaving() const;                      // the old bank's bytes until then
		void sfxDataLeft();
		bool sfxDataStep(u32 bytes, bool oldPlaysOut);   // the same a piece at a time, from sfxDataDrop() on: true when it is done
		void sfxDataDrop();
		void unloadSfxData();
        mm_sfxhand playLaunch(u8 panning = 128);
        mm_sfxhand playSelect(u8 panning = 128);
        mm_sfxhand playBack(u8 panning = 128);
        mm_sfxhand playSwitch(u8 panning = 128);
        mm_sfxhand playStartup(u8 panning = 128);
        mm_sfxhand playStop(u8 panning = 128);
        mm_sfxhand playWrong(u8 panning = 128);
        mm_sfxhand playRowEnd();   // the row pushed against its end (navRowLean.h): the settling sound, lower and softer
        // The POWER-tap reply's own sounds (nitro:/sound/replyfx.bin, beside
        // the theme's bank; PowerReply::Bank*): `rate` 1024 = as recorded.
        // MENU_POWER_TAP_REPLY builds only; 0 when the bank did not load.
        mm_sfxhand playReply(int which, int rate);
        mm_sfxhand playFx(int which); // pick P, bank slots after the theme and reply
        // What the things on the screen sound like (nitro:/sound/things.bin; navThings.h names them). `rate` 1024 =
        // as made. 0 when the bank did not load; stopFx takes what a play call returned. Main thread only.
        mm_sfxhand playThing(int which, int rate = 1024, int volume = 255);
#if QUICK_SWAP && !defined(HOME_GUEST)
        void closeBank();
        void swapBank();           // the page of the paused games comes: its sounds, including the held intake
        mm_sfxhand playSwap(int which, int rate = 1024, int volume = 255);
#endif
        void stopFx(mm_sfxhand handle);
        
        // Refill the stream buffers
        volatile void updateStream();
        bool streamCanWait();   // the music has at least two thirds of its memory still to play

        void loadStream(const bool prepMsg, const bool inSteps = false);   // in steps: streamStep() until it says true, then beginStream()
        bool streamStep(u32 bytes);
        bool streamEnough() const { return firstAt >= FirstAll || firstAt >= s32(stream.sampling_rate * 2 / 5); }   // it may begin: the rest is read while it plays
        bool musicFirst() const;
        bool reading() const { return due && !stream_is_playing; }   // the music is not there yet (loadOn)
        void menuShows();                // the first page is on the screen: start-up sound and music
#ifndef HOME_GUEST
        void loadOn(int spare = 0);                   // each refresh from then on: what of them is still to be read
#endif
        void beginStream(bool early = false);   // early: with what streamEnough() says; else all of its first piece is read before
        void stopStream();
        void unloadStream();
        bool launchStaying() const;      // it does
        bool launchStays(bool stays);   // the launch sound goes on into the loader (sound.cpp); false back: it cannot
#ifndef HOME_GUEST
        void launchAlone();             // it is read and begins, without all the others
#endif
        void fadeOutStream();
        void cancelFadeOutStream();

        // The lid (customSleep). The stream stays open and nothing is
        // released: music and title clip ease out together, hold their place,
        // and ease back in from the same sample (streamingaudio.c).
        void pauseStreamForLid();
        void easeOutStream(u32 ms);     // the same hold after a longer ease; unloadStream() ends it
        // The hold is in place AND its silence has reached the speaker - the
        // last sample heard has left maxmod's buffer. True with no stream.
        bool streamLidSilent();
        void resumeStreamFromLid();
        // After a resume: the vblank the mix picked up again, the vblanks it
        // was held for, and whether the resumed sound has reached the speaker.
        u32 streamLidResumeVblank();
        u32 streamLidPauseDuration();   // the listener's gap in whole vblanks, rounded
        // Every silent sample the lid has ever put in place of the mix: take a
        // difference for one hold's gap, exactly, in the sound's own time.
        // 64 bits: however long the lid stays shut, the gap is counted whole.
        u64 streamLidHeldSamples();
        // The timer divisor N the linked maxmod runs this stream at (the speaker
        // plays 280095/N samples a vblank). See sound.cpp: not gameSfxSoundTimer().
        u32 streamTimerN();
        bool streamLidHeard();
        int streamLidState();

        // Sets the number of samples of silence to
        // stream before continuing.
        void setStreamDelay(u32 stream_delay);
        
        u32 getStartupSoundLength() { return startup_sample_length; }

        // Needed by the per-title sound mixer (gameSfx.cpp): a clip has to be
        // resampled to whatever rate the background-music stream was opened at,
        // and is only mixed for the plain 16-bit mono case.
        u32 getStreamRate() { return stream.sampling_rate; }
        u32 getStreamBufferLength() { return stream.buffer_length; }
        bool streamIs16BitMono() { return stream.format == MM_STREAM_16BIT_MONO; }
        bool streamIsPlaying() { return stream_is_playing; }
      
    private:
        mm_sound_effect snd_launch;
        mm_sound_effect snd_select;
        mm_sound_effect snd_stop;
        mm_sound_effect snd_wrong;
        mm_sound_effect snd_back;
        mm_sound_effect snd_switch;
        mm_stream stream;
        // On a way back into the menu: read behind its first picture (loadOn()).
        bool due = false, shows = false; // something is; the menu is up and waits for its music
        static constexpr s32 FirstAll = 2 * 96000;   // two of STREAMING_BUF_LENGTH
        s32 firstAt = FirstAll;          // how much of the music's first piece is there
        void firstPiece(s32 most);
        void bankLoad(int which);
#ifndef HOME_GUEST
        struct { mm_sound_effect effect; int bank; u32 at; } owed = {};
        mm_sfxhand owe(int bank, int id, int rate = 1024, int panning = 128, int volume = 255);
        void dropMusic();
        void banksNow();
#else
        mm_sfxhand owe(int, int, int = 1024, int = 128, int = 255) { return (mm_sfxhand)NULL; }
        void dropMusic() {}
        void banksNow() {}
#endif
        bool sfxDataLoaded;
        bool stream_is_playing;
        bool loopingPoint;
        //mm_sound_effect snd_loading;
        mm_sound_effect mus_startup;
        FILE* stream_start_source = NULL;
        FILE* stream_source;
        void streamClose();
        void sfxDataOpen();
        void sfxDataCame(char *newData, size_t sfxDataSize, bool oldPlaysOut);
        u32 startup_sample_length;
        u32 seekPos;
};

typedef singleton<SoundControl> soundCtl_s;
inline SoundControl &snd() { return soundCtl_s::instance(); }

#endif
