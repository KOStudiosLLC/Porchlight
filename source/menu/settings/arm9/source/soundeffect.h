#include "common/singleton.h"
#include <maxmod9.h>
// Sound fade requests go to the ARM7 on FIFO_USER_01 (0 none, 1 out, 2 in).
// They used to be written to 0x02003004, which on Calico is inside this
// program's own code (the ARM9 image starts at 0x02001000).
#include "common/legacyFifoCompat.h"

#include "soundbank.h"
#include "soundbank_bin.h"

#pragma once
#ifndef _DSIMENUPP_SOUNDEFFECT_H_
#define _DSIMENUPP_SOUNDEFFECT_H_

class SoundEffect
{
  public:
    SoundEffect(): music(false) {
        music = false;
    }
    ~SoundEffect() {}

    void init()
    {
        mmInitDefaultMem((mm_addr)soundbank_bin);

        mmLoadEffect(SFX_LAUNCH);
        mmLoadEffect(SFX_SELECT);
        mmLoadEffect(SFX_WRONG);
        mmLoadEffect(SFX_BACK);
        mmLoadEffect(SFX_SWITCH);

        snd_launch = {
            {SFX_LAUNCH},            // id
            (int)(1.0f * (1 << 10)), // rate
            0,                       // handle
            255,                     // volume
            128,                     // panning
        };
        snd_saturn_launch = {
            {SFX_LAUNCH},        // id
            (int)(1.0f * (1 << 10)), // rate
            0,                       // handle
            255,                     // volume
            128,                     // panning
        };
        snd_select = {
            {SFX_SELECT},            // id
            (int)(1.0f * (1 << 10)), // rate
            0,                       // handle
            255,                     // volume
            128,                     // panning
        };
        snd_saturn_select = {
            {SFX_SELECT},       // id
            (int)(1.0f * (1 << 10)), // rate
            0,                       // handle
            255,                     // volume
            128,                     // panning
        };
        snd_wrong = {
            {SFX_WRONG},             // id
            (int)(1.0f * (1 << 10)), // rate
            0,                       // handle
            255,                     // volume
            128,                     // panning
        };
        snd_back = {
            {SFX_BACK},              // id
            (int)(1.0f * (1 << 10)), // rate
            0,                       // handle
            255,                     // volume
            128,                     // panning
        };
        snd_saturn_back = {
            {SFX_BACK},         // id
            (int)(1.0f * (1 << 10)), // rate
            0,                       // handle
            255,                     // volume
            128,                     // panning
        };
        snd_switch = {
            {SFX_SWITCH},            // id
            (int)(1.0f * (1 << 10)), // rate
            0,                       // handle
            255,                     // volume
            128,                     // panning
        };
    }

    // This release has no music of its own for the Settings.
    void playBgMusic(int) { music = true; }

    void stopBgMusic()
    {
        if (!mmActive()) return;

		fifoSendValue32(FIFO_USER_01, 1); // Fade out sound
		for (int i = 0; i < 25; i++)
			swiWaitForVBlank();
		mmStop();
		fifoSendValue32(FIFO_USER_01, 0); // Cancel sound fade out
    }

    mm_sound_effect snd_launch;
    mm_sound_effect snd_saturn_launch;
    mm_sound_effect snd_select;
    mm_sound_effect snd_saturn_select;
    mm_sound_effect snd_stop;
    mm_sound_effect snd_wrong;
    mm_sound_effect snd_back;
    mm_sound_effect snd_saturn_back;
    mm_sound_effect snd_switch;

  private:
    bool music;
};

typedef singleton<SoundEffect>
    soundEffect_s;
inline SoundEffect &snd() { return soundEffect_s::instance(); }

#endif
