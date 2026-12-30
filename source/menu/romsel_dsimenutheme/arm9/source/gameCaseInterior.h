#pragma once
#include <algorithm>
#include <cstdint>
#include "caseSwitch.h"
#if CASE_BODY
#include "caseLid.h"
#endif

// Reversible targets: repeated buttons never queue an animation or launch a ROM.
namespace GameCaseInterior {
enum class View { Closed, Open, Item };
// One snapshot per open cycle; reversing a closing hinge keeps the same origin.
struct Origin {
    bool captured=false, automatic=false;
    int yaw=0,tilt=0,lift=0,zoom=4096;
    uint32_t motionAge=0;
    void capture(int y,int t,int l,int z,bool a,uint32_t age) {
        if(captured)return;
        captured=true;yaw=y;tilt=t;lift=l;zoom=z;automatic=a;motionAge=age;
    }
    void clear(){captured=false;}
    int yawAt(int hinge) const {
        const int from=((yaw+16384)&32767)-16384;
        const int delta=((512-from+16384)&32767)-16384;
        return from+delta*hinge/4096;
    }
    // The tilt up to "look across the raised tray" eases in: it comes mostly
    // after the lid has passed square-on to the viewer. Tilted up early, the lid
    // - pointing at the viewer at that moment - swung down to within one row of
    // its shadow, and from some turntable yaws six rows into it (host sweep of
    // 32 opening yaws, lane/shadow-floor). The end pose is unchanged.
    static int tiltEase(int hinge) {return int(int64_t(hinge)*hinge/4096);}
    int tiltAt(int hinge) const {return tilt+(1638-tilt)*tiltEase(hinge)/4096;}
};
struct Motion {
    View view = View::Closed;
    int selected = -1; // manual left, Game Card right; -1 means no usable item
    unsigned available = 0;
    int hinge = 0, extraction = 0;
    int hingeVelocity = 0, itemVelocity = 0;
#if CASE_BODY
    // The lid has weight (caseLid.h). Once it lies there is a rest in which one sees what is in it, then the choices come; a key
    // pressed before that counts in its own refresh: the lid hurries, and the rest is left out.
    static constexpr int Rest = 15, Quiet = 8;                // refreshes from landing to the choices: watched, and after a key
    CaseBody::Lid lid; bool landed = false, cut = false, told = false; int since = 0; float quiet = 0;   // quiet: 1, the case stands quite still
    bool away = false;                                        // its back is to you: the lid waits until it has come round
    int pause() const { return cut ? Quiet : Rest; }
    bool waits() const { return view == View::Open && !(landed && since >= pause()); }
    bool stays() const { return view == View::Open && away && !hinge && lid.a == 0; }   // pressed, and the lid has not begun: the case comes round first
    void early() { if (view != View::Closed && since < Rest) { cut = true; if (!landed) lid.hurry = true; } }
    void lidTick() {
        if (hinge != turned()) { lid = {}; lid.a = hinge * 180 / 4096.f; lid.open = hinge > 0; landed = hinge == 4096; }   // something else moved it (a start from the case)
        if (away && !hinge && lid.a == 0) return;
        lid.set(view != View::Closed || extraction); lid.tick();
        if (lid.knock > 0 && !landed) landed = told = true;
        if (lid.knock < 0) told = true;
        if (!lid.open) { landed = cut = false; since = 0; } else if (landed) ++since;
        const float x = std::clamp(float(since - 1) / (pause() - 2), 0.f, 1.f);
        quiet = landed ? std::max(quiet, x * x * (3 - 2 * x)) : quiet < .02f ? 0 : quiet * .8f;
        hinge = turned();
    }
    // A on a piece of the case that lies there at rest. For Press refreshes it is only pressed into its bed (extraction 1) while the
    // page below is written; then it rises without a stop, starts as softly as by the spring alone and is there no later.
    static constexpr int Press = 2;
    int pressed = 0; bool swift = false;
    void press() { swift = true; pressed = Press; }
    int turned() const { return lid.a >= 180 ? 4096 : int(lid.a * (4096 / 180.f)); }
#endif
    void reset() { *this = Motion{}; }
    bool active() const { return view != View::Closed || hinge || extraction; }
    bool selectable(int item) const { return item>=0 && item<2 && (available&(1u<<item)); }
    void setAvailable(unsigned mask) {
        // Never replace an extracted object with a different one in midair.
        if(view==View::Item || extraction)return;
        available=mask&3;
        if(!selectable(selected))selected=available&1?0:available&2?1:-1;
    }
    bool take() {
        if (view == View::Closed) view = View::Open;
        else if (view == View::Open && selectable(selected)) {
            view = View::Item;
#if CASE_BODY
            early();
#endif
        }
        else if (view == View::Open) return false;
        else return selected == 0 && extraction >= 4080;
        return false;
    }
    bool back() {
        if (view == View::Item) { view = View::Open; return true; }
        if (view == View::Open) { view = View::Closed; return true; }
        return active();
    }
    bool choose(int item) {
        if (view != View::Open || extraction || !selectable(item)) return false;
#if CASE_BODY
        early();
#endif
        selected = item; return true;
    }
    static void spring(int &position, int &velocity, int target) {
        velocity += (target - position) / 6 - velocity * 2 / 3;
        position = std::clamp(position + velocity, 0, 4096);
        if (std::abs(target - position) < 12 && std::abs(velocity) < 8) { position = target; velocity = 0; }
    }
    // Card and manual land by the spring, whose last small steps hide the change from the carried to the seated one; only the
    // start is held back: 53 % of the way lay in the first picture of three steps, now 14.
    static void softSpring(int &position, int &velocity, int target) { softly(position, velocity, target, (target - position) / 6 - velocity * 2 / 3); }
    // Catches up Press refreshes on the way, and comes to rest as gently: of the last 4 % a third at each refresh. Without that it stopped dead.
    static void swiftSpring(int &position, int &velocity, int target) {
        const int rest = target - position;
        if (rest < 160 && velocity > rest / 3) { velocity = rest < 18 ? 0 : rest / 3; position = velocity ? position + velocity : target; }
        else softly(position, velocity, target, rest / 8 - velocity / 2);
    }
    static void softly(int &position, int &velocity, int target, const int push) {
        constexpr int Push = 100;
        velocity += int64_t(push) * velocity >= 0 ? std::clamp(push, -Push, Push) : push;
        position = std::clamp(position + velocity, 0, 4096);
        if (std::abs(target - position) < 12 && std::abs(velocity) < 8) { position = target; velocity = 0; }
    }
    void tick() {
#if CASE_BODY
        if (view != View::Item || !landed) swift = false;
        if (swift && pressed) { --pressed; extraction = 1; itemVelocity = 0; }
        else if (swift) swiftSpring(extraction, itemVelocity, 4096);
        else softSpring(extraction, itemVelocity, view == View::Item && landed ? 4096 : 0);
        lidTick(); return;
#endif
        // Put the object in its recess before closing the lid; interrupted
        // opening/extraction changes targets from the current physical pose.
        softSpring(extraction, itemVelocity, view == View::Item && hinge > 4050 ? 4096 : 0);
        spring(hinge, hingeVelocity, view != View::Closed || extraction ? 4096 : 0);
    }
};
}
