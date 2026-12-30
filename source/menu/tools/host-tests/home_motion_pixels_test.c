// Compare the actual guest compositor against the unchanged portable oracle.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "hgHomePixels.h"
static uint16_t home[HC_W*HC_H], paused[HC_W*HC_H];
static uint16_t packed[HG_HOME_BASE_PIXELS];
static uint16_t expected[HC_W*HC_H], actual[HC_W*HC_H];
static uint32_t rng=0x17fa3261u;
static uint32_t next(void) { rng ^= rng<<13; rng ^= rng>>17; rng ^= rng<<5; return rng; }
int main(void) {
    for(int i=0;i<HC_W*HC_H;++i) { home[i]=(uint16_t)next(); paused[i]=(uint16_t)next(); }
    assert(HG_HOME_BASE_BYTES == 73728);
    hgHomeBackdropCapture(packed, home);
    // Every progress value includes exact endpoints, all edge/weight/scale
    // rounding transitions and all possible early-reversal starting poses.
    for(int p=0;p<=MO_Q;++p) {
        memset(actual,0xa7,sizeof(actual));
        hc_card_compose(expected,home,paused,p);
        const HcRect r = hc_card_rect(p);
        assert(r.x0 <= HG_HOME_BASE_X && r.x1 >= HC_W - HG_HOME_BASE_X &&
               r.y0 <= HG_HOME_BASE_TOP && r.y1 >= HG_HOME_BASE_BOTTOM);
        hgHomeCardCompose(actual,packed,paused,p);
        if(memcmp(actual,expected,sizeof(actual))) {
            for(int i=0;i<HC_W*HC_H;++i) if(actual[i]!=expected[i]) {
                fprintf(stderr,"p=%d x=%d y=%d expected=%04x actual=%04x\n",p,i%HC_W,i/HC_W,expected[i],actual[i]);break;
            }
            return 1;
        }
    }
    // A return may begin at any last-published entry pose. Reusing its
    // uncovered backdrop must produce the same complete frame as a fresh
    // composition, including the small poses whose old shadow protrudes.
    for(int oldP=1;oldP<=MO_Q;++oldP) {
        const int p=mo_snap_toward(oldP,0);
        hgHomeCardCompose(actual,packed,paused,oldP);
        hgHomeCardComposeFromPose(actual,packed,paused,oldP,p);
        hc_card_compose(expected,home,paused,p);
        if(memcmp(actual,expected,sizeof(actual))) {
            fprintf(stderr,"return oldP=%d p=%d differs\n",oldP,p);
            return 1;
        }
    }
    hgHomeCardCompose(actual,packed,paused,4096);
    hgHomeCardComposeFromPose(actual,packed,paused,4096,mo_snap_toward(4096,0));
    hc_card_compose(expected,home,paused,mo_snap_toward(4096,0));
    assert(!memcmp(actual,expected,sizeof(actual)));
    puts("PASS: all 4097 Q12 poses and every return start equal unchanged RGB555 reference");
    return 0;
}
