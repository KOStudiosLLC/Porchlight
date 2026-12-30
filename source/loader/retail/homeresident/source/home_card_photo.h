#ifndef HOME_CARD_PHOTO_H
#define HOME_CARD_PHOTO_H
#include <stdint.h>
/* Twelve32px tiles, packed eight across into the atlas's final64 rows. */
static unsigned cpAtlas(unsigned x,unsigned y) {
    unsigned tile=(y/32)*4+x/32;
    return (tile/8*32+y%32)*256+tile%8*32+x%32;
}
static uint16_t cpAverage(const uint16_t *p) {
    uint32_t a=p[0],b=p[1],c=p[256],d=p[257];
    /* Red and blue are 10 bits apart; even 4*31+2 cannot carry across.
     * Average both lanes together, with the same per-channel rounding. */
    uint32_t rb=(a&0x7c1fu)+(b&0x7c1fu)+(c&0x7c1fu)+(d&0x7c1fu)+0x0802u;
    uint32_t g=(a&0x03e0u)+(b&0x03e0u)+(c&0x03e0u)+(d&0x03e0u)+0x0040u;
    return (uint16_t)(0x8000u|((rb>>2)&0x7c1fu)|((g>>2)&0x03e0u));
}
static uint16_t cpShade(uint16_t p,unsigned amount) {
    return (uint16_t)(0x8000u|((((p&0x7c1fu)*amount)>>4)&0x7c1fu)|((((p&0x03e0u)*amount)>>4)&0x03e0u));
}
static void cpBackdrop(uint16_t *atlas,const uint16_t *full) {
    for(unsigned y=0;y<96;y++)for(unsigned x=0;x<128;x++) {
        uint16_t p=cpAverage(full+y*512+x*2);
        /* A soft two-step shadow and a2px rim sit outside the128x96 card. */
        if(x>=32&&x<100&&y>=20&&y<73)p=cpShade(p,(x==99||y==72)?14:12);
        if(x>=31&&x<97&&y>=19&&y<69)p=0xf39c;
        atlas[cpAtlas(x,y)]=p;
    }
}
static void cpRestImage(uint16_t *out,const uint16_t *sharp) {
    for(unsigned y=0;y<96;y++)for(unsigned x=0;x<128;x++) {
        uint16_t p=cpAverage(sharp+y*512+x*2);
        unsigned i=y*512+x*2;out[i]=out[i+1]=out[i+256]=out[i+257]=p;
    }
}
#endif
