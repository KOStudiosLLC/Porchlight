#pragma once
// How a small sign on the top screen comes and goes, and where the name in the status bar has room.
// Pure: no hardware, tested on the computer.
#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace NavReveal {
struct Motion {
    int position=0, from=0, target=0;
    uint32_t began=0;
    int tick(unsigned visible, uint32_t now) {
        const int t=10-int(std::min<uint32_t>(10,now-began));
        position=from+(target-from)*(1000-t*t*t)/1000;
        const int wanted=visible ? 256 : 0;
        if(wanted!=target){from=position;target=wanted;began=now;}
        return position;
    }
};
// Over a preview a sign shows only after a change: 10 frames in, 90 held, 10 out (about 1.8 s).
struct VisibilityPolicy {
    unsigned previous=~0u;
    uint32_t previousGesture=0;
    uint32_t until=0;
    bool eventActive=false;
    bool wantsVisible(unsigned status,bool overPreview,uint32_t now,uint32_t gesture=0) {
        const bool changed=status!=previous || gesture!=previousGesture;
        previousGesture=gesture;
        previous=status;
        if(!overPreview) {eventActive=false;return status!=0;}
        if(!status) {eventActive=false;return false;}
        if(changed) {until=now+100;eventActive=true;}
        return eventActive && int32_t(now-until)<0;
    }
};
struct Rect {int x,y,w,h;};
inline bool overlaps(Rect a,Rect b){return a.x<b.x+b.w && b.x<a.x+a.w && a.y<b.y+b.h && b.y<a.y+a.h;}
// The room for the name: from its left edge to the next thing in the bar, less 4 pixels. Everything else is protected.
inline Rect slot(Rect profile,const Rect *occupants,int count,int barHeight) {
    int right=256;
    if(profile.x<0 || profile.x>=256 || profile.y<0 || profile.h<0 || profile.h>24 || barHeight<0 || barHeight>24 || profile.y>barHeight-profile.h) return {0,0,0,0};
    Rect band{profile.x,0,256-profile.x,barHeight};
    for(int i=0;i<count;++i) {
        const Rect r=occupants[i];
        if(r.x<0 || r.y<0 || r.w<0 || r.w>256 || r.h<0 || r.h>barHeight || r.x>256-r.w || r.y>barHeight-r.h) return {0,0,0,0};
        if(overlaps(band,r)) {
            if(r.x<profile.x+4) return {0,0,0,0};
            right=std::min(right,r.x-4);
        }
    }
    return {profile.x,0,std::max(0,right-profile.x),barHeight};
}
// The form callers should use: the count is the array's own, so it cannot drift from the list.
template<std::size_t N>
inline Rect slot(Rect profile,const Rect (&occupants)[N],int barHeight) {
    return slot(profile,occupants,int(N),barHeight);
}
}
