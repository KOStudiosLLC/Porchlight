#pragma once
// navObjectLook.h - "Huh?": the object on the top screen looks toward the
// POWER button when POWER is tapped with nothing paused.
//
// The owner picked this reply on 2026-09-22 over an overlay window: "option two
// was much better ... there's already something on the screen behind the
// pop-up thing where the game should be ... it adds charm, personality, and it
// makes it more fun and quirky". So it is the OBJECT that answers, and it is
// ONE named motion that every top-screen object performs the same way:
//
//   folder, Back, app plaque   NavObject::State (navObjectMotion.h)
//   game case                  gameCase.cpp, on the closed case
//   card or manual             gameCase.cpp, on the piece held in Details
//
// This header holds the whole motion. Each renderer only decides whether its
// object may act this tick (it is at rest: not arriving, leaving, opening,
// turning in the player's hands, launching) and adds the two outputs to its
// own pose: `yaw` (angle units, 32768 a turn) and `liftQ8()` (Q8 px, up).
//
// The shape is a TARGET, never a timeline:
//   * a tap on an object at rest holds the look: the yaw target becomes Yaw,
//     toward the POWER button (on the DSi it sits below the lower screen on the
//     left, so the object turns its face toward screen left), and the object
//     perks up about 1.5 px;
//   * every further tap while it is looking re-arms the hold and adds a short
//     twitch the other way and a smaller perk - it never restarts;
//   * when the hold runs out the target is 0 again.
// The yaw follows its target on the SAME spring State::turn uses for the
// arrival settle (v += error/5 - v*2/3, the same snap), and the perk rides
// wobble(), the project's dip spring - so the look moves the way the family
// already moves, and both come exactly to rest (the host test checks
// bit-for-bit equality with an object that was never tapped).
//
// It never fights a transition. press() does nothing unless the renderer says
// its object may act (the reply layer then shows its "?" by itself), and the
// tick an object stops being able to act - the player moved on, pressed A, the
// lid began to close - the hold is dropped and both springs decay from where
// they are; nothing snaps. Where the player takes hold of the object itself
// (the case or the piece in hand turned, zoomed, opened or launched), the
// renderer calls absorbInto() first, so the object goes on from where it is on
// screen instead of turning back against the player's hands.
//
// Back is the one named exception: its arrow is a set of pre-rendered pictures
// (navBackArrowFrames.h), so it cannot be turned without new renders. It
// looks by PLACEMENT instead - the same whole-pixel re-placing Back's charge
// already uses - leaning up to BackLeanPx toward the button and taking the
// perk as a lift. Nothing is re-rendered and no picture is resampled.
//
// Included by navObjectMotion.h right after wobble(); include that header,
// not this one.
#include <algorithm>
#include <cstdlib>

namespace NavObject {

struct Look {
    // Toward the POWER button: about 16.5 degrees - a little more than the
    // arrival grace's turn (EntryTurn, about 10 degrees), so it reads as a
    // glance, not a spin. The owner approved this size in the option clip.
    static constexpr int Yaw = -1500;
    // A further tap: a quick double-take the other way, on top of the look.
    static constexpr int TwitchYaw = 420, TwitchTicks = 6;
    // The perk up as it notices (kicks on the dip spring; ~1.5 px, then ~0.7 px).
    static constexpr int PerkKick = 400, RepeatPerkKick = 190;
    // How long a look holds after the last tap. The first tap ever holds while
    // the thought cloud is up (navPowerReply.h decides which).
    static constexpr int HoldTicks = 30, FirstHoldTicks = 70;
    // Back's pre-rendered arrow leans by placement at most this far.
    static constexpr int BackLeanPx = 3;

    int yaw = 0, yawVel = 0;     // angle units; added to the object's yaw
    int perk = 0, perkVel = 0;   // Q8 px, down positive (wobble() convention)
    int hold = 0;                // ticks the look is still held
    int twitch = 0, twitchSign = 1;

    // A POWER tap has reached this object's renderer. `canAct` is the
    // renderer's own verdict for this tick; `holdTicks` comes from the reply
    // layer (HoldTicks, or FirstHoldTicks on the first tap ever).
    // Returns whether the object took it (false: busy, the "?" goes alone).
    bool press(bool canAct, int holdTicks) {
        if (!canAct) return false;
        if (hold == 0) {
            hold = holdTicks;
            perkVel -= PerkKick;
        } else {
            hold = std::max(hold, holdTicks);
            twitch = TwitchTicks;
            twitchSign = -twitchSign;
            perkVel -= RepeatPerkKick;
        }
        return true;
    }
    int target() const { return (hold > 0 ? Yaw : 0) + (twitch > 0 ? twitchSign * TwitchYaw : 0); }
    // One VBlank. `canAct` false drops the hold at once (the transition that
    // made the object busy owns it now); the springs still settle from where
    // they are, so nothing snaps.
    void tick(bool canAct) {
        if (!canAct) { hold = 0; twitch = 0; }
        const int goal = target();
        yawVel += (goal - yaw) / 5 - yawVel * 2 / 3;
        yaw = std::clamp(yaw + yawVel, -8192, 8192);
        if (std::abs(goal - yaw) < 12 && std::abs(yawVel) < 8) { yaw = goal; yawVel = 0; }
        wobble(perk, perkVel, 1024);
        if (hold > 0) --hold;
        if (twitch > 0) --twitch;
    }
    // The player (or a launch) takes the object while it is still looking: it
    // goes on from where it is on screen. The look's turn becomes the object's
    // own angle - nothing jumps, and nothing turns back against the player's
    // own turn - and the look lets go; its tiny perk simply settles.
    void absorbInto(int &angle) {
        angle += yaw;
        yaw = yawVel = 0; hold = twitch = 0;
    }
    // The lid went black (HUD spec 4.6: at black, every transient goes). Only
    // the hold and the twitch go: the springs keep where they are, so the frame
    // that comes back on wake is the frame that went dark, and the object
    // settles from there instead of jumping to rest in the dark.
    void release() { hold = 0; twitch = 0; }
    bool idle() const { return !hold && !twitch && !yaw && !yawVel && !perk && !perkVel; }
    bool looking() const { return hold > 0; }
    int liftQ8() const { return -perk; }
    // Back: whole pixels, never a resampled picture. Leaning toward the button
    // is to the left (negative x); the perk is up (negative y).
    static int roundDiv(int a, int b) { return (a < 0) == (b < 0) ? (a + b / 2) / b : (a - b / 2) / b; }
    int placeX() const { return -roundDiv(yaw * BackLeanPx, Yaw); }
    int placeY() const { return roundDiv(perk, 256); }
};

}  // namespace NavObject
