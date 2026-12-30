#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "hgHomeMotion.h"

static uint16_t base[HC_W*HC_H], actual[HC_W*HC_H], expected[HC_W*HC_H];
static uint16_t tail[HC_W*MO_HOME_SNAP_LOWER], paused[HC_W*HC_H];

static void lower(int *oldDy, int p) {
    hgHomeLowerMove(actual, tail, oldDy, p, 0x8123);
    hc_lower_compose(expected, base, p, 0x8123, 0);
    assert(!memcmp(actual, expected, sizeof actual));
}

int main(void) {
    for (int i=0;i<HC_W*HC_H;++i) {
        base[i]=(uint16_t)(i*37+11);
        paused[i]=(uint16_t)(i*19+3);
    }
    memcpy(tail,base+HC_W*(HC_H-MO_HOME_SNAP_LOWER),sizeof tail);
    // Every quantized starting pose, interruption and opposite endpoint.
    // The compact in-place lower picture must equal the reference renderer.
    for(int start=0;start<=MO_Q;++start) {
        memcpy(actual,base,sizeof actual);int dy=0;
        lower(&dy,start);
        for(int p=start;p<MO_Q;) { p=mo_snap_toward(p,MO_Q);lower(&dy,p); }
        for(int p=MO_Q;p>0;) { p=mo_snap_toward(p,0);lower(&dy,p); }
        lower(&dy,MO_Q);
    }
    HgHomeMotion m;hgHomeMotionBegin(&m);
    for(int i=0;i<8;++i) {
        const int previous=m.progress;
        assert(hgHomeMotionPrepare(&m)==MO_HOME_SNAP[i]);
        assert(!hgHomeMotionShown(&m,0) && m.progress==previous);
        assert(hgHomeMotionShown(&m,1) && m.progress==MO_HOME_SNAP[i]);
    }
    assert(!m.active && m.progress==MO_Q);
    for(int reverse=0;reverse<=MO_Q;++reverse) {
        hgHomeMotionBegin(&m);m.progress=reverse;
        hgHomeMotionReturn(&m);assert(m.active);
        do {
            const int old=m.progress, next=hgHomeMotionPrepare(&m);
            assert(next<=old && next>=0);
            assert(!hgHomeMotionShown(&m,1) && m.progress==old);
            assert(hgHomeMotionShown(&m,0));
        } while(m.active);
        assert(m.progress==0);
    }
    // The return endpoint is the exact paused picture, including border rows
    // and bit15. Card shadow/edge/badge must not contaminate that endpoint.
    hc_card_compose(actual,base,paused,0);
    assert(!memcmp(actual,paused,sizeof actual));
    puts("PASS: D1 reference poses; paired publication; reversal at every progress; in-place lower matches full-frame reference; exact game endpoint");
}
