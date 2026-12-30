#include "streamingaudio.h"
#include "common/tonccpy.h"

/* Not a actual pointer, but the index to the current location of the 
 * buffers that are being streamed.
 */
volatile s32 streaming_buf_ptr = 0;

/**
 * Number of samples filled so far
 */
volatile s32 filled_samples = 0;

// Pointers to the stream buffers.
volatile s16* play_stream_buf = NULL;
volatile s16* fill_stream_buf = NULL;


// Toggle this to true to trigger a fill as soon as possible.
volatile bool fill_requested = false;

volatile u16 fade_counter = FADE_STEPS;
volatile bool fade_out = false;

volatile u32 sample_delay_count = 0;
volatile ThemeAudioStats themeAudioStats = {0};
volatile bool themeAudioTrace = false;

// ---- Per-title sound ("gamesfx") mixer state. See streamingaudio.h. --------
volatile s16 *volatile gamesfx_buf = NULL;
volatile s32 gamesfx_play_ptr = 0;
volatile s32 gamesfx_fill_ptr = 0;
volatile s32 gamesfx_gain_fp = 0;
volatile s32 gamesfx_gain_target = 0;
volatile s32 gamesfx_gain_step = 0;
volatile bool gamesfx_drained = false;
volatile u32 gamesfx_stat_consumed = 0;
volatile u32 gamesfx_first_mix_vblank = 0;
extern volatile u32 vblankCount;
volatile u32 gamesfx_stat_dry = 0;
volatile u32 gamesfx_stat_loud = 0;
volatile s32 gamesfx_stat_gain_min = 0x7FFFFFFF;

volatile int gamesfx_launch_state = 0;
volatile u32 gamesfx_launch_pause_vblank = 0, gamesfx_launch_resume_vblank = 0;
volatile u32 gamesfx_launch_pause_duration = 0;
volatile int theme_away = 0;
volatile s32 theme_away_step = 1;
s32 theme_weight_fp;

void resetGameSfxMixer(void) {
    gamesfx_launch_state = 0;
    gamesfx_launch_pause_vblank = gamesfx_launch_resume_vblank = gamesfx_launch_pause_duration = 0;
	gamesfx_stat_consumed = 0;
	gamesfx_first_mix_vblank = 0;
	gamesfx_stat_dry = 0;
	gamesfx_stat_loud = 0;
	gamesfx_stat_gain_min = 0x7FFFFFFF;
	gamesfx_gain_fp = 0;
	gamesfx_gain_target = 0;
	gamesfx_gain_step = 0;
	gamesfx_play_ptr = 0;
	gamesfx_fill_ptr = 0;
	gamesfx_drained = false;
}

#ifdef SOUND_DEBUG
char debug_buf[256] = {0};
#endif

// Both buffers or neither: a caller that gets false leaves the menu without music instead of reading
// a file into a buffer it does not have. Buffers still held from an earlier load are used again.
bool alloc_streaming_buf(void) {
	if (!play_stream_buf) play_stream_buf = malloc(STREAMING_BUF_LENGTH*sizeof(s16));
	if (!fill_stream_buf) fill_stream_buf = malloc(STREAMING_BUF_LENGTH*sizeof(s16));
	if (play_stream_buf && fill_stream_buf) return true;
	free_streaming_buf();
	return false;
}

void free_streaming_buf(void) {
	free((void*)play_stream_buf);
	free((void*)fill_stream_buf);
	play_stream_buf = NULL;
	fill_stream_buf = NULL;
}

void resetStreamSettings() {
    ThemeAudioStats empty = {0};
    themeAudioStats = empty;
	streaming_buf_ptr = 0;
	filled_samples = 0;


	fill_requested = false;

	fade_counter = FADE_STEPS;
	fade_out = false;

	sample_delay_count = 0;

	// A stream (re)loaded here is never held by a lid it did not see.
	stream_lid_state = STREAM_LID_RUNNING;
	stream_lid_gain = STREAM_LID_GAIN_ONE;
}

/* ---- The lid (customSleep, main.cpp) ----------------------------------------
 * Closing the lid holds the whole stream where it is: the music and the title
 * clip ease to silence TOGETHER over a short ramp, and from the sample the gain
 * reaches zero the callback hands maxmod silence without moving anything - not
 * the music's cursor, not the clip's, not the clip's own gain ramp. Opening the
 * lid eases the same mix back in from the very next sample. Nothing is dropped,
 * repeated or restarted, and neither edge can click: the output never steps by
 * more than one ramp increment of the signal.
 *
 * The ramp is applied to what the mix produces, so the mix itself (the loops in
 * stream_mix below) is exactly the code that runs when the lid is open. */
volatile int stream_lid_state = STREAM_LID_RUNNING;
volatile s32 stream_lid_gain = STREAM_LID_GAIN_ONE;
volatile s32 stream_lid_step = STREAM_LID_GAIN_ONE;
volatile bool stream_lid_stereo8 = false;
volatile u32 stream_lid_pause_vblank = 0, stream_lid_resume_vblank = 0, stream_lid_pause_duration = 0;
// The gap the listener hears, exactly: every silent sample handed to maxmod in
// place of the mix, ever (a running count; a reader takes differences). The
// speaker plays 280095/N samples a vblank, so this is the sleep in the SOUND's
// own time - which is not a whole number of vblanks, and a clock kept in whole
// vblanks must carry the remainder or drift a little with every lid. 64 bits:
// in 32 a single hold wraps after 2^32 samples, 37 hours at 32 kHz - a console
// left shut on its charger over a weekend.
volatile u64 stream_lid_held_samples = 0;
volatile u32 stream_lid_timer_n = 0;   // the sound timer's divisor N, set with each hold
volatile u64 stream_lid_hold_base = 0; // stream_lid_held_samples when this hold began

// One output sample at `gain` (0..STREAM_LID_GAIN_ONE). 16-bit mono is one s16;
// MM_STREAM_8BIT_STEREO packs a signed 8-bit left and right into each s16, and
// each byte is scaled on its own - multiplying the pair as one number would
// carry one channel into the other.
static inline s16 stream_lid_scale(s16 v, s32 gain) {
    if (!stream_lid_stereo8) return (s16)(((s32)v * gain) >> STREAM_LID_GAIN_BITS);
    const s32 left = (s8)((u16)v & 0xFF), right = (s8)((u16)v >> 8);
    const s32 l = (left * gain) >> STREAM_LID_GAIN_BITS, r = (right * gain) >> STREAM_LID_GAIN_BITS;
    return (s16)(u16)((l & 0xFF) | ((r & 0xFF) << 8));
}

/*
 * The maxmod stream request handler. 
 * 
 * This method is called automatically by maxmod at random times.
 * 
 * While streaming from RAM is a trivial matter, streaming from
 * a file is a bit more involved because SD access is much slower.
 * 
 * We can't fread in the stream request handler, or it will take
 * too long and the DS will crash. We can load it after as soon as
 * possible, but there is no guarantee that it will be finished 
 * before we need to stream again. Waiting until we've run out
 * of things to stream and then loading new samples is too slow.
 * We need it to be "just-in-time".
 * 
 * The buffers that play_stream_buf and fill_stream_buf must be
 * completely filled with audio data before the first call to
 * this method. This is set up by sound.cpp.
 * 
 * Samples are then streamed from play_stream_buf. Once a 
 * sample has been compied to dest (and thus streamed), it
 * is replaced by a sample from the same location at 
 * fill_stream_buf. Hence there is always new data at
 * play_stream_buf.
 * 
 * Every SAMPLES_PER_FILL, a fill request is made. This is
 * handled by sound.cpp, and copies enough data to replace
 * the number of samples that were streamed since the last
 * fill request into the fill_stream_buf. This ensures that 
 * there is always new data in the fill_stream_buf, and that
 * data is only overwritten once it has been copied into
 * play_stream_buf.
 * 
 * streaming_buf_ptr keeps track of where in the buffers
 * data will be read from. This is reset after STREAMING_BUF_LENGTH
 * samples have been streamed.
 * 
 * In combination, this creates two looping buffers that ensure
 * that new data is ready just in time.
 *
 * stream_mix() is that mix; on_stream_request() below wraps it in the lid's
 * ease and hold.
 */
static mm_word stream_mix(mm_word length, mm_addr dest) {
    const u32 started = themeAudioTrace ? themeAudioTicks() : 0;
    const u32 used = length - (sample_delay_count < length ? sample_delay_count : length);
    if (themeAudioTrace) {
        if (themeAudioStats.callbacks && themeAudioStats.lastTick) {
            const u32 gap = started - themeAudioStats.lastTick;
            if (gap > themeAudioStats.maxGap) themeAudioStats.maxGap = gap;
        }
        themeAudioStats.lastTick = started;
        if (length > themeAudioStats.maxRequest) themeAudioStats.maxRequest = length;
        // Completed producer supply, not a claim that every short slot was
        // zero: an ARM7 read may still be finishing while this IRQ executes.
        const s32 available = (s32)(STREAMING_BUF_LENGTH + themeAudioStats.written - themeAudioStats.consumed);
        if (available < (s32)used)
            themeAudioStats.promotionShort += available > 0 ? used - available : used;
    }
    themeAudioStats.callbacks++;
    themeAudioStats.consumed += used;
   
    // Debug stuff
    // if (fill_requested) {
    //     nocashMessage("missed fill");
    // }

    int len = length;
	s16 *target = dest;
   
    // fill delay with silence
    for (; sample_delay_count && len; len--, sample_delay_count--) {
        *target++ = 0;
    }

    // Per-title sound: only taken while a clip is audible or ramping. When the
    // feature is off (or idle) this is a single predictable branch and the
    // original loop below runs exactly as it always did.
    if (gamesfx_launch_state == 3) {
        gamesfx_launch_resume_vblank = vblankCount;
        gamesfx_launch_pause_duration = vblankCount - gamesfx_launch_pause_vblank;
        if (gamesfx_stat_consumed) gamesfx_first_mix_vblank += gamesfx_launch_pause_duration;
        gamesfx_launch_state = 0;
    }
    if (gamesfx_buf && (gamesfx_gain_fp > 0 || gamesfx_gain_step > 0 || gamesfx_launch_state || theme_away)) {
        for (; len; len--) {
            if (streaming_buf_ptr >= STREAMING_BUF_LENGTH) {
                streaming_buf_ptr = 0;
            }

            // The background music keeps advancing underneath the clip, so
            // when the clip ends the music is exactly where it would have been.
            s32 bgm = (s32)(*(play_stream_buf + streaming_buf_ptr) >> (FADE_STEPS - fade_counter));
            *(play_stream_buf + streaming_buf_ptr) = *(fill_stream_buf + streaming_buf_ptr);
            *(fill_stream_buf + streaming_buf_ptr) = 0;
            streaming_buf_ptr++;

            if (gamesfx_launch_state == 2) {
                *target++ = (s16)(theme_part(bgm, GAMESFX_GAIN_ONE) >> 8);
                continue; // Keep clip cursor, ring, decoder and source position.
            }
            // Sample-accurate gain ramp (no zipper noise, no clicks).
            if (gamesfx_gain_fp < gamesfx_gain_target) {
                gamesfx_gain_fp += gamesfx_gain_step;
                if (gamesfx_gain_fp > gamesfx_gain_target) gamesfx_gain_fp = gamesfx_gain_target;
            } else if (gamesfx_gain_fp > gamesfx_gain_target) {
                gamesfx_gain_fp -= gamesfx_gain_step;
                if (gamesfx_gain_fp < gamesfx_gain_target) gamesfx_gain_fp = gamesfx_gain_target;
            }

            if (gamesfx_launch_state == 1 && gamesfx_gain_fp == 0) {
                gamesfx_launch_pause_vblank = vblankCount;
                gamesfx_launch_state = 2;
                *target++ = (s16)(theme_part(bgm, GAMESFX_GAIN_ONE) >> 8);
                continue;
            }
            if (theme_away && !gamesfx_gain_fp && !gamesfx_gain_target) {   // the start has begun: no clip any more, only the music that is away
                *target++ = (s16)(theme_part(bgm, GAMESFX_GAIN_ONE) >> 8);
                continue;
            }
            if (gamesfx_play_ptr == gamesfx_fill_ptr) {
                // Ring is dry - the clip ended, or the main thread could not
                // keep it fed. Pass the music through UNTOUCHED. Mixing in a
                // zero clip sample here would multiply the music by (256 - g),
                // which at full gain is silence: a dry ring would mute the
                // whole stream, not just the clip.
                gamesfx_drained = true;
                gamesfx_stat_dry++;
                *target++ = (s16)(theme_part(bgm, GAMESFX_GAIN_ONE) >> 8);
                continue;
            }

            if (!gamesfx_stat_consumed) gamesfx_first_mix_vblank = vblankCount;
            gamesfx_stat_consumed++;
            s32 clip = (s32)(*(gamesfx_buf + gamesfx_play_ptr));
            s32 next = gamesfx_play_ptr + 1;
            gamesfx_play_ptr = (next >= GAMESFX_BUF_LENGTH) ? 0 : next;

            s32 g = gamesfx_gain_fp >> GAMESFX_GAIN_FP;
            // "consumed" alone cannot tell playing from consuming-at-zero-gain,
            // so track how quiet it got and how much was actually audible.
            if (gamesfx_gain_fp < gamesfx_stat_gain_min) gamesfx_stat_gain_min = gamesfx_gain_fp;
            if (g > (GAMESFX_GAIN_ONE / 4)) gamesfx_stat_loud++;
            *target++ = (s16)((theme_part(bgm, GAMESFX_GAIN_ONE - g) + (clip * g)) >> 8);
        }
    } else {
    for (; len; len--) {
            // Loop the streaming_buf_ptr
            if (streaming_buf_ptr >= STREAMING_BUF_LENGTH) {
                streaming_buf_ptr = 0;
            }

            // Stream the next sample
			*target++ = (*(play_stream_buf + streaming_buf_ptr) >> (FADE_STEPS - fade_counter));

            // Copy the next sample that will be played the next time
            // the streaming_buf_ptr is at this location from
            // fill_stream_buf
            *(play_stream_buf + streaming_buf_ptr) = *(fill_stream_buf + streaming_buf_ptr);

            // Zero out fill_stream_buf at this location, preventing
            // glitched sound if fills don't keep up.
            *(fill_stream_buf + streaming_buf_ptr) = 0;

            // Increment the streaming buf pointer.
            streaming_buf_ptr++;
            
        }
    }

    /*if (!sample_delay_count && fade_out && (fade_counter > 0)) {
	    // sprintf(debug_buf, "Fade i: %i", fade_counter);
        // nocashMessage(debug_buf);
        fade_counter--;
    }*/

    
    #ifdef SOUND_DEBUG
	sprintf(debug_buf, "Stream filled, pointer at %li, samples filed %li", streaming_buf_ptr, filled_samples);
    nocashMessage(debug_buf);
    #endif
    // Request a new fill from sound.cpp, refreshing the fill buffer.
    // Ensure that fills are requested only if the streaming buf ptr is more than
    // the filled samples.
    if (!fill_requested && abs(streaming_buf_ptr - filled_samples) >= SAMPLES_PER_FILL) {
        #ifdef SOUND_DEBUG
        nocashMessage("Fill requested!");
        #endif
        fill_requested = true;
    } 
    if (themeAudioTrace) {
        const u32 duration = themeAudioTicks() - started;
        if (duration > themeAudioStats.maxDuration) themeAudioStats.maxDuration = duration;
    }
    return length;
}

mm_word on_stream_request(mm_word length, mm_addr dest, mm_stream_formats format) {
    (void)format;
    s16 *const out = dest;
    // Held: silence, and nothing moves.
    if (stream_lid_state == STREAM_LID_HELD) {
        for (mm_word i = 0; i < length; i++) out[i] = 0;
        stream_lid_held_samples += length;
        return length;
    }
    if (stream_lid_state == STREAM_LID_RESUME) {
        // The first callback after the lid opened: the mix picks up again here.
        // The clip's audible zero moves by the gap the listener heard, in
        // vblanks, rounded - the video preview anchors to it if it has not yet
        // (the launch transport's rule, below). A clip the launch transport had
        // already parked (2) is accounted for by that pause, which spans this.
        const u32 n = stream_lid_timer_n;
        stream_lid_resume_vblank = vblankCount;
        stream_lid_pause_duration = n ? (u32)(((stream_lid_held_samples - stream_lid_hold_base) * n + 280095u / 2) / 280095u)
                                      : vblankCount - stream_lid_pause_vblank;
        if (gamesfx_stat_consumed && gamesfx_launch_state != 2)
            gamesfx_first_mix_vblank += stream_lid_pause_duration;
        stream_lid_gain = 0;
        stream_lid_state = STREAM_LID_EASE_IN;
    }
    int mixed = (int)length;
    if (stream_lid_state == STREAM_LID_EASE_OUT) {
        // Take exactly the samples the ramp still has a non-zero gain for, so
        // the last one consumed is the last one heard and the resume starts on
        // the one after it.
        const s32 left = (stream_lid_gain + stream_lid_step - 1) / stream_lid_step;
        if (left < mixed) mixed = (int)left;
    }
    if (mixed > 0) stream_mix((mm_word)mixed, out);
    if (stream_lid_state == STREAM_LID_EASE_OUT) {
        s32 gain = stream_lid_gain;
        for (int i = 0; i < mixed; i++) { out[i] = stream_lid_scale(out[i], gain); gain -= stream_lid_step; }
        if (gain <= 0) {
            stream_lid_gain = 0;
            stream_lid_pause_vblank = vblankCount;
            stream_lid_held_samples += length - (mm_word)mixed;   // the silence after the last sample heard
            stream_lid_state = STREAM_LID_HELD;
        } else {
            stream_lid_gain = gain;
        }
    } else if (stream_lid_state == STREAM_LID_EASE_IN) {
        s32 gain = stream_lid_gain;
        for (int i = 0; i < mixed && gain < STREAM_LID_GAIN_ONE; i++) {
            gain += stream_lid_step;
            if (gain > STREAM_LID_GAIN_ONE) gain = STREAM_LID_GAIN_ONE;
            out[i] = stream_lid_scale(out[i], gain);
        }
        stream_lid_gain = gain;
        if (gain >= STREAM_LID_GAIN_ONE) stream_lid_state = STREAM_LID_RUNNING;
    }
    for (int i = mixed; i < (int)length; i++) out[i] = 0;
    return length;
}
