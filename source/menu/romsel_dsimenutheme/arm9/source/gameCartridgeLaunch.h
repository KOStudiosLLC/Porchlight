#pragma once
#include <algorithm>
#include <cstdint>

// Display-clock choreography. Preparation can wait indefinitely at its poised
// pose; only a successful preflight permits the cartridge to enter the slot.
namespace GameCartridgeLaunch {
constexpr int Align = 14, Seat = 38, Settle = 43, End = 48, SlotY = 148;
inline int ease(int frame, int first, int last) {
    const int t = std::clamp((frame-first)*4096/(last-first),0,4096);
    return int(int64_t(t)*t/4096*(12288-2*t)/4096);
}
struct Motion {
    enum Phase { Idle, Preparing, Inserting, Returning, Finished } phase = Idle;
    int frame = 0, yaw = 0, zoom = 4096;
    bool click = false;
    int inHand = 0;                          // not for the slot: only square to the player, at this size, its case gone
    int alignedAge=0, minimumAlignment=0;
    void begin(int angle, int magnification, int alignmentFrames=0) {
        phase=Preparing; frame=0; yaw=((angle+16384)&32767)-16384;
        zoom=magnification; click=false;inHand=0;alignedAge=0;minimumAlignment=std::max(0,alignmentFrames);
    }
    void ready() { if(phase==Preparing) phase=Inserting; }
    bool cancel() {
        if(phase==Preparing || (phase==Inserting && frame<Seat)) {
            phase=Returning; return true;
        }
        return phase==Returning;
    }
    void tick() {
        if(phase==Preparing) {
            if(frame<Align)++frame;else ++alignedAge;
        }
        if(phase==Inserting) {
            if(frame==Align && alignedAge<minimumAlignment) {++alignedAge;return;}
            ++frame;
            if(frame==Seat) click=true;
            if(frame>=End) {frame=End;phase=Finished;}
        }
        if(phase==Returning) {frame=std::max(0,frame-2);if(!frame)phase=Idle;}
    }
    bool active() const {return phase!=Idle;}
    bool takeClick() {const bool result=click;click=false;return result;}
    int angle() const {return yaw*(4096-ease(frame,0,Align))/4096;}
    int size(int initial) const {return initial+((inHand?inHand:6144)-initial)*ease(frame,0,Align)/4096;}
    int travel() const {
        if(inHand) return 0;
        // Guide into the slot, press through the latch, then release onto its
        // spring stop. The card's exposed edge makes the return visible.
        return 20*256*ease(frame,0,Align)/4096 + 70*256*ease(frame,Align,31)/4096
             + 15*256*ease(frame,31,Seat)/4096 - 4*256*ease(frame,Seat,Settle)/4096;
    }
    int stageOffset() const {return inHand?0:18*ease(frame,0,Align)/4096;}
    int casePresence() const {return 4096-ease(frame,0,Align);}
    int seatedPresence() const {return 4096-ease(frame,Settle,End);}
    int slotPresence() const {return inHand?0:ease(frame,8,Align)*seatedPresence()/4096;}
};
}
