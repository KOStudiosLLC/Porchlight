#ifndef HOME_FAT_MIRROR_H
#define HOME_FAT_MIRROR_H
#include <stdint.h>
#include <string.h>

/* The pinned libfat only updates its active FAT. This front-end adapter keeps
 * mirrored FAT16/32 volumes consistent while bootstrap creates files, before
 * the loader seals its settings map. It is never part of the paused service.
 * Every program with that libfat (an icon's starter that makes a save, most
 * homebrew) leaves the second copy behind the first. The first is the one that
 * all of them read; a sector that is written here goes into both, as any
 * computer does it. */
typedef int (*HfmRead)(uint32_t, uint32_t, void *);
typedef int (*HfmWrite)(uint32_t, uint32_t, const void *);
typedef struct HfmVolume {
    uint32_t first, sectors;
    int failed;
    /* The owning driver keeps this in main RAM. Its ARM9 stack is DTCM,
     * invisible to the ARM7 FIFO medium; cache alignment alone is insufficient. */
    uint8_t scratch[2][512] __attribute__((aligned(32)));
} HfmVolume;
static uint32_t hfm16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }
static uint32_t hfm32(const uint8_t *p) { return hfm16(p) | hfm16(p+2) << 16; }

static int hfmInit(HfmVolume *v, HfmRead read) {
    uint8_t *b=v->scratch[0];
    uint32_t start=0, length=0;
    memset(v,0,sizeof(*v));
    if (!read(0,1,b)) return 0;
    if (hfm16(b+510)!=0xAA55) return 1; /* unsupported: ordinary reads still work */
    if (memcmp(b+0x36,"FAT",3) && memcmp(b+0x52,"FAT",3)) {
        int chosen=-1;
        for(int i=0;i<4;i++) if(b[0x1BE + i*16]==0x80){chosen=i;break;}
        if(chosen<0) for(int i=0;i<4;i++) if(b[0x1BE + i*16+4]){chosen=i;break;}
        if(chosen<0) return 1;
        start=hfm32(b+0x1BE + chosen*16+8);length=hfm32(b+0x1BE + chosen*16+12);
        if(!start||!length||start>UINT32_MAX-length) return 1;
        if(!read(start,1,b)) return 0;
    }
    uint32_t reserved=hfm16(b+14), fats=b[16], spc=b[13];
    uint32_t total=hfm16(b+19)?hfm16(b+19):hfm32(b+32);
    uint32_t size=hfm16(b+22)?hfm16(b+22):hfm32(b+36);
    uint32_t roots=(hfm16(b+17)*32+511)/512;
    if(hfm16(b+510)!=0xAA55||hfm16(b+11)!=512||!reserved||!size||fats!=2||
       !spc||(spc&(spc-1))||spc>128||!total||(length&&total>length)||
       start>UINT32_MAX-total||(uint64_t)reserved+2ull*size+roots>=total) return 1;
    uint32_t clusters=(total-reserved-2*size-roots)/spc;
    if(clusters<4085||clusters>0x0FFFFFF5) return 1;
    if(clusters>=65525) {
        if(hfm16(b+22)||hfm16(b+17)||hfm32(b+44)<2||(hfm16(b+40)&0x80)||
           (uint64_t)size*128<clusters+2) return 1;
    } else if(!hfm16(b+22)||!hfm16(b+17)||(uint64_t)size*256<clusters+2) return 1;
    v->first=start+reserved;v->sectors=size;return 1;
}

static int hfmWrite(HfmVolume *v, HfmRead read, HfmWrite write,
                    uint32_t sector,uint32_t count,const void *buffer) {
    const uint8_t *src=buffer;
    uint8_t *old=v->scratch[0], *other=v->scratch[1];
    if(v->failed||!count||sector>UINT32_MAX-count||count>UINT32_MAX/512) return 0;
    if(!v->sectors) return write(sector,count,buffer);
    while(count) {
        if(sector>=v->first&&sector-v->first<v->sectors) {
            uint32_t mirror=sector+v->sectors;
            if(!write(sector,1,src)||!write(mirror,1,src)||
               !read(sector,1,old)||!read(mirror,1,other)||
               memcmp(old,src,512)||memcmp(other,src,512)) {v->failed=1;return 0;}
            ++sector;--count;src+=512;
        } else {
            /* A cache page may extend into the secondary FAT. What it holds of
             * it is as old as the page: the second copy is written with the
             * first and never on its own. */
            uint32_t secondary=v->first+v->sectors, end=secondary+v->sectors;
            if(sector>=secondary&&sector<end){
                ++sector;--count;src+=512;continue;
            }
            uint32_t n=count;
            if(sector<v->first&&n>v->first-sector)n=v->first-sector;
            if(!write(sector,n,src)){v->failed=1;return 0;}
            sector+=n;count-=n;src+=n*512;
        }
    }
    return 1;
}
#endif
