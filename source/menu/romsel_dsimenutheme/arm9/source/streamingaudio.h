#pragma once
#ifndef __TWILIGHTMENU_SOUND_STREAM__
#define __TWILIGHTMENU_SOUND_STREAM__
#include <maxmod9.h>
#include <mm_types.h>
#include <nds.h>
#include <stdio.h>

// #define SOUND_DEBUG

#define FADE_STEPS 7                                           // Number of fill requests to fade out across when fade out is requested.
#define STREAMING_BUF_LENGTH 96000                             // Size in samples (16 bits) => 96000 samples = 192KB * 2 buffers = 384KB RAM total.
#define FILL_FACTOR 4                                          // The higher the fill factor the more frequent the fills will be requested.
#define SAMPLES_PER_FILL (STREAMING_BUF_LENGTH >> FILL_FACTOR) // Samples to load into the fill buffer per fill.
#define TOTAL_FILLS (1 << FILL_FACTOR)                         // Fills before we stop accepting new data into the fill buffer

/* ---- Per-title sound ("gamesfx") -------------------------------------------
 * A small second ring buffer that is cross-faded over the background music
 * inside on_stream_request(). It deliberately rides the *existing* maxmod
 * stream instead of opening a second one: maxmod only supports one stream,
 * and mixing here means the clip automatically inherits the stream's sample
 * rate, the theme's volume and the ARM7 master-volume fade.
 *
 * The background-music read pointer keeps advancing while a clip plays, so
 * when the clip stops the music resumes exactly where it would have been -
 * no gap, no restart, no pop.
 *
 * All of this is inert unless gamesfx_buf is non-NULL AND the gain is non-zero,
 * so with the feature off on_stream_request() runs its original loop verbatim.
 */
#define GAMESFX_BUF_LENGTH 16384         // Samples (32KB). ~1.02s at 16kHz.
#define GAMESFX_GAIN_ONE   256           // Gain is 0..256, applied as (x*g)>>8.
#define GAMESFX_GAIN_FP    8             // Extra fractional bits used for ramping.

/* Single-producer/single-consumer ring: the mixer owns gamesfx_play_ptr, the
 * refill owns gamesfx_fill_ptr. Neither ever writes the other's cursor, and
 * gamesfx_fill_ptr is published by a single store after the data is written,
 * so no atomics are needed for the two to stay consistent.
 *
 * The pinned devkitarm:20241104 maxmod invokes the automatic stream callback
 * from IRQ_TIMER0. It can interrupt the main producer; it must not do file IO. */
extern volatile s16 *volatile gamesfx_buf; // Ring buffer, NULL when unused. The
                                         // pointer itself is volatile: the audio
                                         // thread re-reads it, it is not cached.
extern volatile s32 gamesfx_play_ptr;    // Read cursor, written only by the mixer.
extern volatile s32 gamesfx_fill_ptr;    // Write cursor, written only by the ARM9 refill.
extern volatile s32 gamesfx_gain_fp;     // Current cross-fade gain, 0..(256<<8).
extern volatile s32 gamesfx_gain_target; // Where the gain is heading, 0..(256<<8).
extern volatile s32 gamesfx_gain_step;   // Per-sample ramp increment (always positive).
extern volatile bool gamesfx_drained;    // Set by the mixer when the ring ran dry.

// Starvation instrumentation. Cheap enough to leave always-on (two increments
// per mixed sample, and only while a clip is actually audible); reported to
// log.txt when the clip ends, if LOGGING is enabled.
extern volatile u32 gamesfx_stat_consumed;  // Clip samples actually mixed.
extern volatile u32 gamesfx_stat_dry;       // Samples where the ring was empty.
extern volatile u32 gamesfx_stat_loud;      // Samples mixed at more than 25% gain.
extern volatile s32 gamesfx_stat_gain_min;  // Lowest gain seen while active.


#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    u32 callbacks, consumed, written, promotionShort;
    u32 lastTick, maxGap, maxDuration, maxRequest;
} ThemeAudioStats;
extern volatile ThemeAudioStats themeAudioStats;
extern volatile bool themeAudioTrace;
u32 themeAudioTicks(void); // NAV_TRACE clock bridge; called only when enabled.

bool alloc_streaming_buf(void);
void free_streaming_buf(void);
void resetStreamSettings();
mm_word on_stream_request(mm_word length, mm_addr dest, mm_stream_formats format);

// Defined in streamingaudio.c, called from gameSfx.cpp - needs C linkage.
void resetGameSfxMixer(void);

#ifdef __cplusplus
}
#endif
#endif
// Timestamp of the first clip sample actually submitted to maxmod.
extern volatile u32 gamesfx_first_mix_vblank;

// Launch transport handshake: mixer is the sole owner of pause/resume stamps.
// 0 running, 1 fade to pause, 2 paused, 3 resume requested.
extern volatile int gamesfx_launch_state;
extern volatile u32 gamesfx_launch_pause_vblank, gamesfx_launch_resume_vblank;
extern volatile u32 gamesfx_launch_pause_duration;

// A start chosen while a title's own clip is heard: the theme's music, which had made room for the clip, stays away. It used
// to come back for a second, and three sounds stood on each other. 0 as ever, 1 asked for, 2 away, 3 coming back.
extern volatile int theme_away;
extern volatile s32 theme_away_step;        // per sample, like gamesfx_gain_step
extern s32 theme_weight_fp;
// The music's share of a sample. `full`: what the clip leaves it. Away it goes from the share it has just now to none; called
// back it waits for the clip to stand again, or for none to be there, and then comes up to its share. Never in a step.
// (Home's own mixer has it too, homeGuest/menuHome.cpp.)
static inline s32 theme_part(s32 bgm, s32 full) {
    if (!theme_away) return bgm * full;
    if (theme_away == 1) { theme_weight_fp = full << GAMESFX_GAIN_FP; theme_away = 2; }
    const s32 goal = theme_away == 3 && gamesfx_gain_fp == gamesfx_gain_target ? full << GAMESFX_GAIN_FP : 0;
    if (theme_weight_fp > goal) { theme_weight_fp -= theme_away_step; if (theme_weight_fp < goal) theme_weight_fp = goal; }
    else { theme_weight_fp += theme_away_step; if (theme_weight_fp > goal) theme_weight_fp = goal; }
    if (theme_away == 3 && theme_weight_fp == goal && gamesfx_gain_fp == gamesfx_gain_target) theme_away = 0;
    return bgm * (theme_weight_fp >> GAMESFX_GAIN_FP);
}

// Lid transport (streamingaudio.c, driven by SoundControl's *Lid calls): the
// WHOLE stream - music and clip - eases out, holds its place, eases back in.
// The mixer owns the stamps and the transitions out of EASE_OUT, RESUME and
// EASE_IN; the main thread owns the requests (inside a critical section).
#define STREAM_LID_RUNNING  0
#define STREAM_LID_EASE_OUT 1   // lid closing: ramping to silence, still consuming
#define STREAM_LID_HELD     2   // silent; neither ring moves
#define STREAM_LID_RESUME   3   // lid open: the next callback stamps and eases in
#define STREAM_LID_EASE_IN  4
#define STREAM_LID_GAIN_BITS 15
#define STREAM_LID_GAIN_ONE (1 << STREAM_LID_GAIN_BITS)
#define STREAM_LID_RAMP_MS 12   // each edge; short enough to read as instant, long enough never to click
extern volatile int stream_lid_state;
extern volatile s32 stream_lid_gain, stream_lid_step;
extern volatile bool stream_lid_stereo8;
extern volatile u32 stream_lid_pause_vblank, stream_lid_resume_vblank, stream_lid_pause_duration;
// Every silent sample handed to maxmod in place of the mix (a running count;
// read it with interrupts off - the mixer adds to it in the VBlank interrupt),
// the count when the current hold began, and the sound timer's divisor N (the
// speaker plays 280095/N samples a vblank).
extern volatile u64 stream_lid_held_samples, stream_lid_hold_base;
extern volatile u32 stream_lid_timer_n;
