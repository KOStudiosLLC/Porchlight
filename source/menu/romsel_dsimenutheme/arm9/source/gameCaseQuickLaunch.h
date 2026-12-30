#pragma once
#include <algorithm>
#include <cstdint>
namespace GameCaseQuickLaunch {
constexpr int End=16;
inline int ease(int age,int start,int end) {
    int q=std::clamp((age-start)*4096/(end-start),0,4096);
    return int(int64_t(q)*q/4096*(12288-2*q)/4096);
}
struct Motion {
    int frame=0;
    bool returning=false,withCase=false;
    void tick() {frame=std::clamp(frame+(returning?-1:1),0,End);}
    int hinge() const {return withCase?ease(frame,0,10):4096;}
    int extraction() const {return withCase?ease(frame,5,End):4096;}
    int presence() const {return withCase?4096:ease(frame,0,12);}
    bool settled() const {return frame==End;}
    bool restored() const {return returning&&frame==0;}
};
}
