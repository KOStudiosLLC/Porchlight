#pragma once
// settingsPowerTap.h - the Settings app's answer to a POWER tap it has been
// posted (HUD spec 4.8, "The POWER button": Settings, after the port, answers
// a tap like the menu and never by leaving).
//
// The path: the Settings ARM7 (settings/arm7/source/main.c, ported from the
// menu's own block) keeps Calico's begin handler from requesting a reset and
// counts the chip's tap event, posting the count on PxiChannel_User5 through
// the shared common/powerTapReply.h. The Settings ARM9 takes the count once
// per frame in its main loop and answers it here:
//
//   one batch of taps = one notice: "No game paused", the "wrong" sound,
//     cleared after NoticeFrames (~2 s) or on the next key (the loop's own
//     redraw);
//   a tap with the lid shut is ignored and forgotten - it never pops late
//     after the lid opens (the loop also forgets across a customSleep cycle);
//   the hold is never the Settings app's business: the chip's shutdown
//   handler is Calico's own, untouched, and powers off exactly as before.
//
// Host-compilable on purpose: tools/host-tests/settings_power_tap_test.cpp
// runs these exact functions frame by frame against a model of the mailbox,
// the lid and the key, and the negative control shows that a build whose
// ARM7 still exits on begin (today's default) fails the same test.
#include <stdint.h>

namespace SettingsPowerTap {

// ~2 s at the Settings loop's one VBlank per pass.
constexpr uint32_t NoticeFrames = 120;

class Reply {
public:
    // Once per frame of the Settings main loop.
    //   taps:    powerTapArm9Take() - taps posted since the last call
    //   lidShut: the lid is closed (keysHeld() & KEY_LID)
    //   frame:   a counter that advances by one per frame
    // True on exactly the frame a notice starts: one notice per batch, so
    // taps that piled up while Settings could not answer are one notice.
    bool service(uint32_t taps, bool lidShut, uint32_t frame) {
        if (lidShut) {
            clear();            // ignored and forgotten, now and later
            return false;
        }
        if (taps) {
            showing_ = true;
            since_ = frame;
            return true;
        }
        if (showing_ && frame - since_ >= NoticeFrames) showing_ = false;
        return false;
    }
    // Whether the line is on screen (the caller clears it by redrawing).
    bool showing() const { return showing_; }
    // The next key, or a lid cycle: the line is gone and nothing that
    // waited is answered late.
    void clear(void) { showing_ = false; }

private:
    bool showing_ = false;
    uint32_t since_ = 0;
};

} // namespace SettingsPowerTap
