#pragma once
#include <stdint.h>
#include <string.h>

// The same profile deforms the authored tile and its authored focus frame.
// Only the top edge changes; material, lower edge and texture colours survive.
static inline int nav_folder_source_y(int x, int y, int band) {
    const int drop = x<25 ? 0 : (x>30 ? 6 : x-24);
    if (y>=band) return y;
    if (y<drop) return -1;
    return (y-drop)*band/(band-drop);
}
static inline unsigned nav_folder_read(const uint8_t *p, int stride, int x, int y) {
    const unsigned value=p[y*stride+x/2];
    return x&1 ? value>>4 : value&15;
}
static inline void nav_folder_write(uint8_t *p, int stride, int x, int y, unsigned c) {
    uint8_t *v=p+y*stride+x/2;
    if (x&1) *v=(*v&15)|(c<<4); else *v=(*v&240)|c;
}
static inline void nav_folder_from_tile(uint8_t out[2048], const uint8_t source[2048]) {
    memset(out,0,2048);
    for (int y=0;y<64;++y) for(int x=0;x<64;++x) {
        const int sy=nav_folder_source_y(x,y,20);
        if (sy>=0) nav_folder_write(out,32,x,y,nav_folder_read(source,32,x,sy));
    }
}
static inline void nav_folder_from_focus(uint8_t *out, const uint8_t *source, int height) {
    memset(out,0,32*height);
    for (int y=0;y<height;++y) for(int x=0;x<64;++x) {
        const int sy=nav_folder_source_y(x,y,24);
        if (sy>=0) nav_folder_write(out,32,x,y,nav_folder_read(source,16,x<32?x:63-x,sy));
    }
}
// Directional lighting belongs to the object, not its animated selection frame.
// Choose both shades from the authored material palette; never invent an accent.
static inline void nav_folder_depth(uint8_t pixels[2048], const uint16_t *palette, unsigned count) {
    uint8_t shape[2048]; memcpy(shape,pixels,sizeof shape);
    unsigned shade[2]={1,1};
    for (int k=0;k<2;++k) {
        unsigned best=~0u; const int target=k?18:5;
        for (unsigned i=1;i<count;++i) {
            const int r=(palette[i]&31)-target,g=((palette[i]>>5)&31)-target,b=((palette[i]>>10)&31)-target;
            const unsigned error=r*r+g*g+b*b;
            if(error<best) {best=error;shade[k]=i;}
        }
    }
    for(int y=0;y<64;++y) for(int x=0;x<64;++x) {
        if(nav_folder_read(shape,32,x,y)) {
            if((y==0 || !nav_folder_read(shape,32,x,y-1)) ||
               (x==0 || !nav_folder_read(shape,32,x-1,y)))
                nav_folder_write(pixels,32,x,y,shade[1]);
        } else if(x && y && nav_folder_read(shape,32,x-1,y-1))
            nav_folder_write(pixels,32,x,y,shade[0]);
    }
}
