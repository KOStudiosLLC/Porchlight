#include "navObjectMotion.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
using namespace GameCaseRaster;
int main() {
#if NAV_SHARED_CAMERA
    static_assert(sizeof(Pose)==7*sizeof(int), "off retains the shipping pose ABI");
    static_assert(StageCamera::same(StageCamera::profile(StageCamera::Kind::Folder),StageCamera::Today), "off uses today's camera");
#else
    // The selected combination is a product contract, including B for folder.
    static_assert(StageCamera::same(StageCamera::profile(StageCamera::Kind::Case),StageCamera::make(1536,96,80,0)));
    static_assert(StageCamera::same(StageCamera::profile(StageCamera::Kind::Folder),StageCamera::make(1280,76,80,14)));
    static_assert(StageCamera::same(StageCamera::profile(StageCamera::Kind::App),StageCamera::make(1280,78,80,6)));
    static_assert(StageCamera::same(StageCamera::profile(StageCamera::Kind::Back),StageCamera::make(1536,90,80,6)));
    static_assert(StageCamera::same(StageCamera::profile(StageCamera::Kind::Card),StageCamera::make(1536,90,80,4)));
    static_assert(StageCamera::same(StageCamera::profile(StageCamera::Kind::Manual),StageCamera::make(1536,90,80,4)));
    unsigned checks=0;
    for(int kind=0;kind<6;++kind)for(int yaw=-5000;yaw<=5000;yaw+=1000)for(int lift=0;lift<=4096;lift+=1024) {
        const double a=yaw*6.283185307179586/32768;
        Pose p{int(std::sin(a)*4096),int(std::cos(a)*4096),-600,4052,6144,lift,4096};
        p.camera=StageCamera::profile(StageCamera::Kind(kind));
        for(int x=-60;x<=60;x+=20)for(int y=-50;y<=50;y+=20)for(int z=-8;z<=8;z+=8) {
            auto q=GameCaseInteriorRaster::surfacePoint({x,y,z},p,0,0);
            // Independent view-basis projection, in ordinary world units.
            const double wx=(x*p.cosYaw+z*p.sinYaw)/4096.0;
            const double zz=(-x*p.sinYaw+z*p.cosYaw)/4096.0;
            const double wy=y*p.cosTilt/4096.0-zz*p.sinTilt/4096.0-lift/256.0;
            const double wz=y*p.sinTilt/4096.0+zz*p.cosTilt/4096.0;
            const double vy=(wy*p.camera.cosPitch-wz*p.camera.sinPitch)/4096.0;
            const double vz=(wy*p.camera.sinPitch+wz*p.camera.cosPitch)/4096.0;
            const double lens=p.scale/4096.0*p.camera.projectionScale*16;
            const double ex=p.camera.axisXQ8/256.0+wx*lens/(p.camera.distance+vz);
            const double ey=p.camera.eyeRowQ8/256.0+vy*lens/(p.camera.distance+vz);
            if(std::abs(q.x/256.0-ex)>.012 || std::abs(q.y/256.0-ey)>.012) {std::puts("FAIL camera projection differs from independent basis");return 1;}
            auto s=NavObject::projectS({x*16,y*16,z*16},p,0,0);
            if(s.x!=q.x||s.y!=q.y) {std::puts("FAIL fractional/whole vertex seam");return 1;}
            ++checks;
        }
    }
    auto a=StageCamera::profile(StageCamera::Kind::Case), b=StageCamera::profile(StageCamera::Kind::Manual);
    if(!StageCamera::same(StageCamera::blend(a,b,0),a)||!StageCamera::same(StageCamera::blend(a,b,4096),b))return 1;
    std::printf("PASS %u independent projected vertices and whole/subunit seams; extraction camera endpoints\n",checks);
#endif
    std::puts("PASS chosen/shared camera configuration");
}
