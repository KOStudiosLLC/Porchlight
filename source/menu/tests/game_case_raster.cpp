#include <cassert>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <vector>
#include "../romsel_dsimenutheme/arm9/source/gameCaseRaster.h"
int main(int argc, char **argv) {
    using namespace GameCaseRaster;
    std::vector<uint16_t> texture(34816, rgb(25, 12, 20)), pixels(Pixels + 2, 0xBEEF);
    std::vector<uint8_t> alpha(Pixels + 2, 0xA5);
    if (argc > 1) { std::ifstream in(argv[1],std::ios::binary); in.seekg(32);in.read((char*)texture.data(),69632);assert(in.gcount()==69632); }
    for (int scale : {0, 8, 1024, 3072, 4096, 4352, 6144, 6528}) for (int degrees = -360; degrees <= 360; degrees += 4) {
        double angle = degrees * 3.141592653589793 / 180;
        Pose p{(int)(std::sin(angle)*4096),(int)(std::cos(angle)*4096),-666,4041,scale};
        render(p,texture.data(),texture.data()+16384,texture.data()+32768,pixels.data()+1,alpha.data()+1);
        assert(pixels.front()==0xBEEF && pixels.back()==0xBEEF && alpha.front()==0xA5 && alpha.back()==0xA5);
        int opaque=0;for(int i=1;i<=Pixels;++i){assert(alpha[i]<=31);opaque+=alpha[i]==31;}
        if(scale==0)assert(opaque==0);
        if(scale>=4096)assert(opaque>800);
        if(scale==4096 && (degrees==-24||degrees==156||degrees==72) && argc>2) {
            char name[512];snprintf(name,sizeof(name),"%s/case%d.ppm",argv[2],degrees);
            std::ofstream out(name,std::ios::binary);out<<"P6\n"<<Width<<" "<<Height<<"\n255\n";
            for(int i=1;i<=Pixels;i++) {const uint16_t c=pixels[i];int a=alpha[i];char rgb8[3];
                for(int k=0;k<3;k++)rgb8[k]=(((c>>(5*k)&31)*255/31)*a+(k==0?217:k==1?240:246)*(31-a))/31;
                out.write(rgb8,3);
            }
        }
    }
    puts("PASS: all angles, zero/full/overshoot scales, opacity bounds and guarded frame buffers");
}
