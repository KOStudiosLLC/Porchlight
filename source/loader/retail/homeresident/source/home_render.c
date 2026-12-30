#include "home_render.h"
#include <stddef.h>
#include <string.h>

/* Host-only work counters shared with the payload profile (never defined by the device build). */
#ifdef HOME_THEMED_PROFILE
extern unsigned long htProf[12];
#define HT_PROF(i, n) (htProf[i] += (unsigned long)(n))
#else
#define HT_PROF(i, n) ((void)0)
#endif

int hr_clip_y0, hr_clip_tail;
void hr_clip_rows(int y0, int y1) {
    hr_clip_y0 = y0 < 0 ? 0 : y0 > 192 ? 192 : y0;
    hr_clip_tail = 192 - (y1 > 192 ? 192 : y1 < hr_clip_y0 ? hr_clip_y0 : y1);
}

static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0]|((uint16_t)p[1]<<8)); }
static int surface_ok(hr_surface_t s) { return s.pixels && s.width && s.height && s.stride>=s.width; }
static int visible(hr_surface_t s,hr_rect_t r,int x,int y) {
    return x>=0 && y>=hr_clip_y0 && y<hr_clip_y1 && x<s.width && y<s.height && x>=r.x && y>=r.y
        && x<(int)r.x+r.width && y<(int)r.y+r.height;
}
static int image_ok(const thpk_section_t *a,unsigned format,unsigned prefix,unsigned row) {
    return a && a->data && a->format==format && a->width && a->height
        && a->stride>=row && (uint32_t)a->stride*a->height+prefix<=a->length;
}
void hr_fill_background(hr_surface_t s,const thpk_section_t *b,hr_rect_t clip) {
    if(!surface_ok(s) || !image_ok(b,THPK_FORMAT_RGB15,0,b?(unsigned)b->width*2:0)) return;
    /* Resident fast path: a clip covering whole rows of a same-width source is a
     * row copy (RGB15 words are little-endian in the package and in memory). */
    if(clip.x<=0 && (int)clip.x+clip.width>=(int)s.width && s.width==b->width && ((uintptr_t)b->data&1)==0) {
        int y0=clip.y<0?0:clip.y, y1=(int)clip.y+clip.height;
        if(y1>(int)s.height) y1=s.height; if(y1>(int)b->height) y1=b->height;
        if(y0<hr_clip_y0) y0=hr_clip_y0; if(y1>hr_clip_y1) y1=hr_clip_y1;
        for(int y=y0;y<y1;++y) memcpy(s.pixels+(size_t)y*s.stride,b->data+(size_t)y*b->stride,(size_t)s.width*2);
        return;
    }
    for(unsigned y=0;y<s.height && y<b->height;++y)
        for(unsigned x=0;x<s.width && x<b->width;++x)
            if(visible(s,clip,x,y)) s.pixels[(size_t)y*s.stride+x]=le16(b->data+(size_t)y*b->stride+2*x);
}
void hr_blit_sprite(hr_surface_t s,const thpk_section_t *a,hr_rect_t dst,uint16_t frame,uint16_t fw,uint16_t fh) {
    if(!surface_ok(s) || !image_ok(a,THPK_FORMAT_INDEX4,32,a?((unsigned)a->width+1)/2:0)
        || !fw || !fh || fw>a->width || fh>a->height) return;
    unsigned columns=a->width/fw,rows=a->height/fh;
    if(frame>=(uint32_t)columns*rows) return;
    unsigned ox=(frame%columns)*fw,oy=(frame/columns)*fh;
    for(unsigned y=0;y<fh && y<dst.height;++y) for(unsigned x=0;x<fw && x<dst.width;++x) {
        int dx=(int)dst.x+(int)x,dy=(int)dst.y+(int)y;
        if(dx<0 || dy<hr_clip_y0 || dy>=hr_clip_y1 || dx>=s.width || dy>=s.height) continue;
        unsigned sx=ox+x,sy=oy+y;
        unsigned index=(a->data[32+(size_t)sy*a->stride+sx/2]>>((sx&1)*4))&15;
        if(index || !(a->flags&THPK_FLAG_INDEX0_TRANSPARENT))
            s.pixels[(size_t)dy*s.stride+dx]=le16(a->data+index*2);
    }
}
typedef struct { const uint8_t *records; unsigned w,h,count,replacement,record; } Font;
static int font_open(const thpk_section_t *f,Font *v) {
    if(!f || !f->data || f->format!=THPK_FORMAT_NFTR_SUBSET || f->length<16) return 0;
    const uint8_t *p=f->data;
    unsigned tile=le16(p+2);v->w=p[0];v->h=p[1];v->count=le16(p+4);
    v->replacement=le16(p+6);v->record=le16(p+8);v->records=p+16;
    if(!v->w || !v->h || v->w>32 || v->h>32 || tile>128 || tile<(v->w*v->h+3)/4
        || !v->count || v->count>THPK_MAX_GLYPHS || v->replacement>=v->count
        || v->record!=8+tile || f->item_count!=v->count || 16+v->count*v->record!=f->length) return 0;
    for(unsigned i=0;i<v->count;++i) {
        const uint8_t *r=v->records+i*v->record;int left=(int8_t)r[2];
        if((i && le16(r)<=le16(r-v->record)) || left<-(int)v->w || left>(int)v->w
            || r[3]>v->w || r[4]>64 || r[5]) return 0;
    }
    return 1;
}
static const uint8_t *lookup(const Font *f,uint32_t cp) {
    unsigned lo=0,hi=f->count;
    while(lo<hi) { unsigned mid=lo+(hi-lo)/2; if(le16(f->records+mid*f->record)<cp)lo=mid+1;else hi=mid; }
    if(lo==f->count || le16(f->records+lo*f->record)!=cp)lo=f->replacement;
    return f->records+lo*f->record;
}
/* Invalid UTF-8 consumes exactly one byte; valid unsupported codepoints use replacement. */
static uint32_t decode(const char **text,unsigned *budget) {
    const uint8_t *s=(const uint8_t*)*text;uint32_t cp=s[0];unsigned n=1;
    unsigned want=cp>=0xC2 && cp<=0xDF?2:cp>=0xE0 && cp<=0xEF?3:cp>=0xF0 && cp<=0xF4?4:1;
    if(cp>=128) {
        cp=0xFFFD;
        if(want>1 && want<=*budget) {
            unsigned i=1;while(i<want && s[i] && (s[i]&0xC0)==0x80)++i;
            if(i==want) {
                uint32_t value=s[0]&((1u<<(7-want))-1);
                for(i=1;i<want;++i)value=(value<<6)|(s[i]&63);
                if(value>=(want==2?0x80u:want==3?0x800u:0x10000u)
                    && value<=0x10FFFF && !(value>=0xD800 && value<=0xDFFF)) {cp=value;n=want;}
            }
        }
    }
    *text+=n;*budget-=n;return cp;
}
static unsigned measure(const Font *f,const char *text,unsigned limit,int *overflow) {
    unsigned w=0,budget=HR_MAX_TEXT_BYTES;*overflow=0;
    while(budget && *text) {unsigned a=lookup(f,decode(&text,&budget))[4];if(a>limit-w){*overflow=1;break;}w+=a;}
    if(!budget && *text)*overflow=1;
    return w;
}
uint16_t hr_text_width(const thpk_section_t *f,const char *text,uint16_t limit) {
    Font v;int overflow;if(!text || !font_open(f,&v))return 0;
    return (uint16_t)measure(&v,text,limit,&overflow);
}
static unsigned draw(hr_surface_t s,const Font *f,int x,int y,const char *text,const uint16_t palette[4],hr_rect_t clip,unsigned limit) {
    unsigned used=0,budget=HR_MAX_TEXT_BYTES;
    if(!limit)return 0;
    while(budget && *text) {
        const uint8_t *r=lookup(f,decode(&text,&budget));unsigned advance=r[4];
        if(advance>limit-used)break;
        /* Same pixels, less work per pixel: the row's vertical clip is decided
         * once instead of inside visible() for every pixel, each 2-bit source
         * byte is read once instead of once per its four pixels, and a byte
         * that is entirely transparent skips its four pixels outright, which is
         * the common case in a font. */
        const int base=x+(int)used+(int8_t)r[2];
        const int xEnd=x+(int)limit;
        for(unsigned gy=0;gy<f->h;++gy) {
            const int dy=y+(int)gy;
            if(dy<hr_clip_y0 || dy>=hr_clip_y1 || dy>=(int)s.height || dy<clip.y || dy>=(int)clip.y+clip.height) continue;
            uint16_t *dst=s.pixels+(size_t)dy*s.stride;
            unsigned bit=gy*f->w;
            for(unsigned gx=0;gx<f->w;) {
                const unsigned byte=r[8+(bit>>2)];
                unsigned span=4-(bit&3); if(span>f->w-gx) span=f->w-gx;
                HT_PROF(4,1);
                if(!byte) { gx+=span; bit+=span; continue; }
                for(unsigned k=0;k<span;++k,++gx,++bit) {
                    const unsigned px=(byte>>(6-2*(bit&3)))&3;
                    HT_PROF(5,1);
                    if(!px) continue;
                    const int dx=base+(int)gx;
                    if(dx<xEnd && dx>=0 && dx<(int)s.width && dx>=clip.x && dx<(int)clip.x+clip.width) {
                        dst[dx]=palette[px]; HT_PROF(7,1);
                    }
                }
            }
        }
        used+=advance;
    }
    return used;
}
uint16_t hr_draw_text_palette(hr_surface_t s,const thpk_section_t *font,int16_t x,int16_t y,const char *text,const uint16_t palette[4],hr_rect_t clip,uint16_t limit) {
    Font f;if(!surface_ok(s)||!text||!palette||!font_open(font,&f))return 0;
    return (uint16_t)draw(s,&f,x,y,text,palette,clip,limit);
}
uint16_t hr_draw_text_ellipsis_palette(hr_surface_t s,const thpk_section_t *font,int16_t x,int16_t y,const char *text,const uint16_t palette[4],hr_rect_t clip,uint16_t limit) {
    Font f;int overflow;if(!surface_ok(s)||!text||!palette||!font_open(font,&f))return 0;
    measure(&f,text,limit,&overflow);
    if(!overflow)return (uint16_t)draw(s,&f,x,y,text,palette,clip,limit);
    unsigned dot=lookup(&f,'.')[4];if(!dot)return 0;
    unsigned dots=limit/dot;if(dots>3)dots=3;
    unsigned prefix=draw(s,&f,x,y,text,palette,clip,limit-dots*dot);
    const char *suffix=dots==3?"...":dots==2?"..":dots==1?".":"";
    return (uint16_t)(prefix+draw(s,&f,x+(int)prefix,y,suffix,palette,clip,dots*dot));
}
uint16_t hr_draw_text(hr_surface_t s,const thpk_section_t *f,int16_t x,int16_t y,const char *text,uint16_t color,hr_rect_t clip,uint16_t limit) {
    const uint16_t p[4]={0,color,color,color};return hr_draw_text_palette(s,f,x,y,text,p,clip,limit);
}
uint16_t hr_draw_text_ellipsis(hr_surface_t s,const thpk_section_t *f,int16_t x,int16_t y,const char *text,uint16_t color,hr_rect_t clip,uint16_t limit) {
    const uint16_t p[4]={0,color,color,color};return hr_draw_text_ellipsis_palette(s,f,x,y,text,p,clip,limit);
}
