#include <cassert>
#include <cstdio>
#include <cstring>
#include <random>
#include "navFx.h"
using namespace NavFx;
int main(int argc, char **argv) {
    if (argc > 1 && !std::strcmp(argv[1], "tiles")) {
        std::fwrite(NavFxArt::Tiles,1,NavFxArt::TileBytes,stdout); return 0;
    }
    if (argc > 1 && !std::strcmp(argv[1], "trace")) {
        for (int b = 0; b <= int(Beat::BackRefuse); ++b) for (int dir : {-1, 1}) {
            Scene s; s.fire(Beat(b), 128, 148, dir);
            for (int t = 0; t < 48; ++t) {
                s.tick(); Oam out[MaxOam]; const int n = s.oam(out);
                std::printf("%d %d %d %d %d", b, dir, t, int(s.takeSound()), n);
                for (int i = 0; i < n; ++i) std::printf(" %u %u %u", out[i].attr0, out[i].attr1, out[i].attr2);
                std::puts("");
            }
        }
        return 0;
    }
    static_assert(NavFxArt::TileBytes == 2560, "P tile cost");
    for (const auto &s : NavFxScript::Scripts) assert(s.frames >= 4 && s.frames <= 18);
    for (const auto &p : NavFxArt::Pieces) assert(p.unit * 128 + p.objWidth * p.objHeight / 2 <= NavFxArt::TileBytes);
    // Frequent view changes reuse the approved step drawing, with no new sound.
    for (int dir : {-1, 1}) {
        Scene quiet, step; quiet.fire(Beat::QuietMove,128,148,dir); step.fire(Beat::Step,128,148,dir);
        for(int t=0;t<40;++t) {
            quiet.tick(); step.tick(); Oam a[MaxOam], b[MaxOam];
            assert(quiet.oam(a)==step.oam(b));
            for(int j=0;j<MaxOam;++j) assert(a[j].attr0==b[j].attr0 && a[j].attr1==b[j].attr1 && a[j].attr2==b[j].attr2);
            assert(quiet.takeSound()==None);
        }
    }
    Scene s;
    Oam out[MaxOam];
    assert(s.oam(out) == 0 && s.takeSound() == None);
    s.fire(Beat::Saved); s.cancel();
    for (int i=0;i<60;++i) { s.tick(); assert(!s.oam(out)); assert(s.takeSound()==None); }
    // Repeated input never exceeds the budgets, writes an invalid tile, or
    // queues an audio burst. Cross the clock wrap while effects are alive.
    std::mt19937 rng(20260925);
    s.clock = 0xfffffff0u;
    bool heard=false; uint32_t last=0;
    for (int i=0;i<30000;++i) {
        if (rng()%2) s.fire(Beat(rng()%14),128,148,rng()%2?1:-1,rng()%4);
        if (rng()%97==0) s.cancel();
        s.tick();
        int active=0;
        for (const auto &e:s.live) active += e.script!=NavFxScript::Count;
        assert(active<=3);
        int n=s.oam(out); assert(n<=5);
        for (int j=0;j<n;++j) { assert((out[j].attr2&1023)<20); assert(((out[j].attr2>>10)&3)==1 || ((out[j].attr2>>10)&3)==2); }
        if (s.takeSound()!=None) { if(heard) assert(s.clock-last>=8); last=s.clock; heard=true; }
    }
    for (int i=0;i<64;++i) { s.tick(); s.takeSound(); }
    assert(s.oam(out)==0 && s.pending==None); // all one-shots end
    uint16_t bg[256*192]={}, pal[16];
    palette(bg,pal); assert(pal[1]==PowerReply::rgb(1,1,5)); assert(pal[2]==0x7fff);
    assert(pal[3]==PowerReply::rgb(25,25,30));
    for(int i=4;i<16;++i) assert(pal[i]==0);
    for(auto &c:bg) c=0xffff;
    palette(bg,pal); assert(pal[1]==PowerReply::rgb(9,9,12));
    // Rows below 171 and unsampled pixels cannot affect the palette.
    uint16_t before[16]; std::memcpy(before,pal,sizeof(pal));
    for(int y=0;y<192;++y) for(int x=0;x<256;++x) if(y>=172 || y%2 || x%2) bg[y*256+x]=0;
    palette(bg,pal); assert(!std::memcmp(before,pal,sizeof(pal)));
    std::puts("PASS nav_fx: budgets, lifetimes, empty/cancel, 30000 rapid inputs, wrapping clock, sound gate, palette");
}
