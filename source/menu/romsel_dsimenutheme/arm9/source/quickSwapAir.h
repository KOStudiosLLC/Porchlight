// One cursor, always at the recorded speed. The picture opens and covers
// the slot. Only its last 24 settled refreshes lead into another pull.
volatile unsigned pressure;
void pipePose(int frame, int read, bool holding, bool repeat) {
    static constexpr u8 rise[] = {38,38,39,39,40,41,42,43,44,46,47,48,49,50,51,51,52,52,52,53,55,57,59,61,63};
    static constexpr u8 draw[] = {63,65,67,68,68,68,67,66,64,62,60,58,56,54,52,50,48,47,46,46,46,47,48,48,49,50,50,51,53,56,59,61,62,62,62,61,60,60,59,57,56,55,54,52,51,49};
    static constexpr u8 join[] = {0,0,2,4,6,10,13,17,21,25,29,33,36,40,42,44,46,46};
    static_assert(PullEnds < int(sizeof(draw)));
    if (!holding && !(repeat && frame >= 0 && frame < 20)) pressure = 0;
    else if (frame < 0) {
        if (pressure) pressure = rise[std::clamp(read - (Rules::ReadFrames - 24), 0, 24)];
    } else if (!repeat && frame < 24) pressure = join[std::max(0, frame - 7)];
    else pressure = draw[frame];
}
// Audio runs on even if a picture misses a refresh. Fade the new attack
// into the held intake. Leave an isolated pull and the final snap intact.
void pullLevel(u32 now, bool leave) {
    if (!pullPlaying) return;
    const u32 age = now - pullStart;
    if (leave || age > 30) { pullPlaying = false; return; }
    static constexpr u8 in[] = {9,12,19,30,44,61,81,101,122,143,163,183,200,214,225,232,235};
    static constexpr u8 out[] = {255,250,238,221,201,181,164,152,147,118,65};
    if (age >= 20 && age <= 23 && all->rules.holding) pullTaper = true;
    const int peak = pullAgain ? 235 : 255;
    const int level = pullAgain && age < sizeof(in) ? in[age] :
        age >= 20 && pullTaper ? (peak * out[age - 20] + 127) / 255 : peak;
#if QUICK_SWAP_MENU
    if (pullVoice) mmEffectVolume(pullVoice, level);
#else
    homeSoundPullLevel(NavEnding::PullIn, level);
#endif
}
void pipeService(bool leave = false) {
    static int gain;
    static u32 last;
    const u32 now = __hg_vblank_count;
    if (!leave && last == now) return;
    last = now;
    pullLevel(now, leave);
    const int target = leave ? 0 : int(pressure);
    if (!target && !gain) return;
    // Follow the joins, easing through the return to idle and a release.
    const int diff = target - gain;
    gain += target ? std::clamp(diff, -std::max(1, -diff / 3), 5) : -std::min(gain, (gain + 3) / 4 + 1);
    if (leave) gain = 0;
#if QUICK_SWAP_MENU
    static mm_sfxhand voice;
    if (!gain) { if (voice) mmEffectCancel(voice); voice = 0; }
    else if (!voice) voice = snd().playSwap(9, 1024, gain);
    else mmEffectVolume(voice, gain);
#else
    homeSoundPipe(1024, gain);
#endif
}
