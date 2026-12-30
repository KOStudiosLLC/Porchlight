#include <cassert>
#include <cstdio>
#include <initializer_list>
#include "navArbiterWiring.h"
static bool enabled = true, selectPressed = false;
static bool navSelectViewEnabled() { return enabled; }
#include "sample_fixture.inc"
int main() {
    using namespace NavArb;
    for (unsigned ctx=0; ctx<CtxCount; ++ctx) {
        for (bool on : {false,true}) {
            enabled=on;
            navSelectViewSample(ctx,KSelect);
            assert(selectPressed==(on&&(ctx==CtxBrowse||ctx==CtxRecent)));
            navSelectViewSample(ctx,0); assert(!selectPressed);
        }
    }
    enabled=true;
    // Sample feedback alongside the real arbiter. It must neither consume
    // a clean tap nor commit the brightness chord, long hold or stale key.
    for (int mode=0; mode<4; ++mode) {
        NavArbiterWiring w; w.init(0,0);
        w.own(CtxBrowse,mode==3?KSelect:0,1);
        w.conditions(FLibrary|FDsiBrightness,1);
        int opened=0;
        for (unsigned tick=2; tick<50; ++tick) {
            const unsigned held=tick<(mode==2?40u:6u)?KSelect:0;
            w.step(held,mode==1&&tick==4?EVolUp:0,tick,[](unsigned){return false;});
            navSelectViewSample(w.arb.context(),held);
            assert(selectPressed==bool(held));
            Intent it; while(w.arb.take(it)) if(it.action==ActSelectMenu) {
                ++opened; assert(tick==6+Arbiter::TapGrace);
            }
        }
        assert(opened==(mode==0?1:0));
    }
    std::puts("PASS actual physical SELECT sampler: contexts, release, tap, brightness, long hold and stale key");
}
