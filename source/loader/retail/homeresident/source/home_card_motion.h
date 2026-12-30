#ifndef HOME_CARD_MOTION_H
#define HOME_CARD_MOTION_H
#include <stdint.h>
/* Closed-form study springs at 60 Hz. Values and velocity-per-frame are Q16. */
typedef struct {int32_t x,v;} cmSpring;
typedef struct {int32_t a,b,c,d;} cmMatrix;
static const cmMatrix cmOutScale={63799,51039,-3190,38280};
static const cmMatrix cmOutPosition={63455,55145,-3921,45220};
static const cmMatrix cmOutRotation={62263,55578,-6175,45590};
static const cmMatrix cmInScale={51423,27548,-20692,3673};
static const cmMatrix cmInPosition={52217,28482,-19779,4747};
static const cmMatrix cmInRotation={53005,29447,-18846,5889};
static void cmStep(cmSpring *s,int32_t target,const cmMatrix *m) {
    int32_t x=s->x-target,v=s->v;
    s->x=target+(int32_t)(((int64_t)m->a*x+(int64_t)m->b*v)/65536);
    s->v=(int32_t)(((int64_t)m->c*x+(int64_t)m->d*v)/65536);
}
/* Retargeting changes only the destination/matrix: x and v remain continuous. */
/* Small-angle polynomial covers the study's <3 degree swing. All products
 * stay signed64-bit; exact identity and half-size generate exact matrices. */
typedef struct {int x,y;int16_t pa,pb,pc,pd;} cmPose;
static int32_t cmMul(int32_t a,int32_t b){return (int32_t)((int64_t)a*b/65536);}
static int cmRound(int32_t a){return a>=0?(a+32768)/65536:-((-a+32768)/65536);}
/* Per-piece placement: kept for the whole-picture raster benchmark and its
 * host tools; the live card uses cmGrid below. */
__attribute__((unused)) static cmPose cmTile(int32_t scale,int32_t dx,int32_t dy,int32_t degrees,unsigned col,unsigned row) {
    int32_t rad=(int32_t)((int64_t)degrees*1144/65536);
    int32_t r2=cmMul(rad,rad),sn=rad-cmMul(rad,r2)/6,cs=65536-r2/2;
    int lx=(int)col*64-96,ly=(int)row*64-64;
    int32_t xx=cmMul(scale,lx*cs-ly*sn)+dx;
    int32_t yy=cmMul(scale,lx*sn+ly*cs)+dy;
    int32_t pa=(int32_t)((int64_t)cs*256/scale),pb=(int32_t)((int64_t)sn*256/scale);
    cmPose p={128+cmRound(xx)-64,96+cmRound(yy)-64,(int16_t)pa,(int16_t)pb,(int16_t)-pb,(int16_t)pa};
    return p;
}

/* ---- Whole-picture card layout --------------------------------------------
 * cmTile above places each 64px piece by rounding its own transformed centre.
 * An OBJ box sits on whole pixels and its affine origin is the box centre, so
 * each piece lands up to half a pixel off the shared transform and neighbours
 * leave one-pixel gaps or sample twice: the white seams, which are the rim and
 * theme OBJs behind showing through (native-card-seams-20260919, and
 * tools/card_seam_test.c: 508 of 880 poses). A rotated picture cannot be split
 * into whole-pixel pieces without that, so the card has no rotation.
 *
 * Instead the pose is laid out once, on whole pixels. The picture's outer edges
 * and inner piece boundaries are rounded from the ONE shared scale and
 * position, and each piece's box and matrix come from its own whole-pixel span
 * n. A centred affine box with step P covers the pixels t with
 * -8192 <= P*t < 8192, and its centre pixel samples texel 32 exactly:
 *   n = 32 or 64:     P = 16384/n, exactly n pixels;
 *   other odd n:      P = ceil(16384/n) still covers exactly n pixels, and its
 *                     end pixels sample texels 0 and 63;
 *   other even n:     P = floor(16384/n) covers n+1 from texel 0; the extra
 *                     pixel is the next piece's first, which is drawn in front
 *                     of it;
 *   the last column and row are kept odd or exact (their inner boundary moves
 *   one pixel when needed), so the outer edges are exactly the rounded edges.
 * Every pixel inside the picture then shows one texel of the piece that owns
 * it, each piece starts at its texel 0, and across a boundary the picture
 * advances by one or two texels like everywhere else, at every scale from 0.5
 * to 1. Identity and half size are exact. */
#define CM_WHOLE_PICTURE 1
typedef struct {int x,y;uint16_t pa,pd;} cmPiece;   /* box top-left, 64x64 box */
static int cmRoundQ16(int32_t v){return (int)((v+32768)>>16);}   /* floor(v+0.5) */
static unsigned cmSpanStep(int n) {
    return (unsigned)((n&1)?(16384+n-1)/n:16384/n);
}
static void cmBounds(int32_t lo,int32_t step,unsigned count,int *b) {
    for(unsigned i=0;i<=count;i++)b[i]=cmRoundQ16(lo+(int32_t)i*step);
    const int last=b[count]-b[count-1];
    if(!(last&1)&&last!=32&&last!=64) {   /* take the other side of the rounding */
        const int32_t ideal=lo+(int32_t)(count-1)*step;
        b[count-1]+=((int32_t)((uint32_t)b[count-1]<<16)<=ideal)?1:-1;
    }
}
/* scale Q16 in [0.5,1], dx/dy Q16: the picture centre relative to (128,96).
 * Fourteen small divisions per frame; no rotation, no 64-bit products. */
static void cmGrid(int32_t scale,int32_t dx,int32_t dy,cmPiece piece[12]) {
    if(scale<32768)scale=32768;
    if(scale>65536)scale=65536;
    int bx[5],by[4],cx[4],cy[3];
    unsigned pa[4],pd[3];
    cmBounds((128<<16)+dx-128*scale,64*scale,4,bx);
    cmBounds((96<<16)+dy-96*scale,64*scale,3,by);
    for(unsigned i=0;i<4;i++){pa[i]=cmSpanStep(bx[i+1]-bx[i]);cx[i]=bx[i]+(int)(8192/pa[i])-32;}
    for(unsigned i=0;i<3;i++){pd[i]=cmSpanStep(by[i+1]-by[i]);cy[i]=by[i]+(int)(8192/pd[i])-32;}
    for(unsigned row=0;row<3;row++)for(unsigned col=0;col<4;col++) {
        cmPiece *p=&piece[row*4+col];
        p->x=cx[col];p->y=cy[row];p->pa=(uint16_t)pa[col];p->pd=(uint16_t)pd[row];
    }
}
#endif
