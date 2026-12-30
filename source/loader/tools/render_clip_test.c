/* The transition may redraw a band; pixels outside it must stay untouched. */
#include "home_render.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint16_t pixels[16];
static void reset(void) { for (int i=0;i<16;i++) pixels[i]=0x1234; }
static void check(void) {
    int changed=0;
    for (int i=0;i<16;i++) {
        if (i/4!=2) assert(pixels[i]==0x1234);
        else changed+=pixels[i]!=0x1234;
    }
    assert(changed>0);
}
int main(void) {
    const hr_surface_t s={pixels,4,4,4}; const hr_rect_t full={0,0,4,4};
    uint16_t bg[16]; for(int i=0;i<16;i++) bg[i]=0x8abc;
    thpk_section_t b={.format=THPK_FORMAT_RGB15,.width=4,.height=4,.stride=8,.length=32,.data=(const uint8_t*)bg};
    hr_clip_rows(2,3);
    reset();hr_fill_background(s,&b,full);check();
    reset();hr_fill_background(s,&b,(hr_rect_t){1,0,2,4});check();
    uint8_t sprite[40]={0};sprite[2]=0xbc;sprite[3]=0x8a;memset(sprite+32,0x11,8);
    thpk_section_t a={.format=THPK_FORMAT_INDEX4,.width=4,.height=4,.stride=2,.length=40,.data=sprite};
    reset();hr_blit_sprite(s,&a,full,0,4,4);check();
    const uint8_t glyph[]={4,4,4,0,1,0,0,0,12,0,0,0,0,0,0,0,65,0,0,4,4,0,0,0,0x55,0x55,0x55,0x55};
    thpk_section_t f={.format=THPK_FORMAT_NFTR_SUBSET,.item_count=1,.length=sizeof(glyph),.data=glyph};
    reset();hr_draw_text(s,&f,0,0,"A",0x8abc,full,4);check();
    hr_clip_rows(0,192);reset();hr_fill_background(s,&b,full);
    for(int i=0;i<16;i++) assert(pixels[i]==0x8abc);
    puts("PASS: band background, sprite and glyph preserve every outside row; full rendering restored");
}
