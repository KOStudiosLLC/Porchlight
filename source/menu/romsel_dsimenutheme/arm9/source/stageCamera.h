#pragma once
#include <cstdint>
// Chosen per-kind cameras are the default. Set NAV_SHARED_CAMERA=1 only
// to diagnose against Today's original shared camera.
#ifndef NAV_SHARED_CAMERA
#define NAV_SHARED_CAMERA 0
#endif
static_assert(NAV_SHARED_CAMERA == 0 || NAV_SHARED_CAMERA == 1, "shared-camera fallback is 0 or 1");
namespace StageCamera {
struct Camera {
    int distance, projectionScale, axisXQ8, eyeRowQ8;
    int sinPitch = 0, cosPitch = 4096; // Q12, positive looks down from above
};
inline constexpr Camera Today{1024,64,96*256,80*256};
enum class Kind { Case, Folder, App, Back, Card, Manual };
constexpr double sine(double x) { double t=x,s=x; for(int n=1;n<=12;++n){t*=-x*x/((2*n)*(2*n+1));s+=t;}return s; }
constexpr double cosine(double x) { double t=1,s=1; for(int n=1;n<=12;++n){t*=-x*x/((2*n-1)*(2*n));s+=t;}return s; }
constexpr Camera make(int distance,int lens,int row,int degrees) {
    const double p=degrees*3.141592653589793/180.0;
    return {distance,lens,96*256,row*256,int(sine(p)*4096+0.5),int(cosine(p)*4096+0.5)};
}
// Lead's delegated selection: A for every kind except the folder (B).
constexpr Camera profile(Kind kind) {
#if NAV_SHARED_CAMERA
    (void)kind;
    return Today;
#else
    switch(kind) {
    case Kind::Case:return make(1536,96,80,0);
    case Kind::Folder:return make(1280,76,80,14);
    case Kind::App:return make(1280,78,80,6);
    case Kind::Back:return make(1536,90,80,6);
    case Kind::Card:return make(1536,90,80,4);
    case Kind::Manual:return make(1536,90,80,4);
    }
    return Today;
#endif
}
constexpr bool same(const Camera&a,const Camera&b) { return a.distance==b.distance && a.projectionScale==b.projectionScale && a.axisXQ8==b.axisXQ8 && a.eyeRowQ8==b.eyeRowQ8 && a.sinPitch==b.sinPitch && a.cosPitch==b.cosPitch; }
constexpr int lerp(int a,int b,int t) {return a+int(int64_t(b-a)*t/4096);}
constexpr Camera blend(Camera a,Camera b,int t) {
    return {lerp(a.distance,b.distance,t),lerp(a.projectionScale,b.projectionScale,t),lerp(a.axisXQ8,b.axisXQ8,t),lerp(a.eyeRowQ8,b.eyeRowQ8,t),lerp(a.sinPitch,b.sinPitch,t),lerp(a.cosPitch,b.cosPitch,t)};
}
// World Y is down. Rotate the view, after the object's own yaw/tilt. The
// camera orbits its aim point: eye height is distance*sinPitch/4096.
inline void view(int64_t &y,int64_t &z,const Camera&c) {
    const int64_t yy=(y*c.cosPitch-z*c.sinPitch)>>12;
    z=(y*c.sinPitch+z*c.cosPitch)>>12; y=yy;
}
}
