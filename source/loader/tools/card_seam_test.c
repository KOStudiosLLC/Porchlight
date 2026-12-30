/* Seam test for the paused-game card: every pose the real motion code
 * produces, rendered through the DS affine OBJ equations, checked for holes
 * and for duplicated or missing texels.
 *
 * The motion is not re-implemented here: home_card.inc is compiled against a
 * memory-mapped mock (as tools/card_test.c does) and cardEnter / cardAdvance /
 * cardDelayResume write the OAM exactly as they do on the console. Each pose is
 * then rasterised from those OAM bytes and the atlas bytes with the equations
 * of melonDS GPU2D_Soft.cpp (ds/rig-responsive/melonDS-source/src):
 *   DrawSprites 1588-1711   priority 3..0, OAM 127..0, later opaque wins
 *   DrawSprite_Rotscale 1713-1828   box centre origin, rotX/rotY walk,
 *                           (u32)rotX < width<<8 bounds, 2D 256-wide bitmap
 *                           address ((tile&0x1F)<<4)+((tile&0x3E0)<<7)
 *
 * Runs: pure shrink to rest; resume after every frame 1..33 (frame 33 is the
 * settled rest, so that run is resume-from-rest). Checks at every pose:
 *   holes      a pixel whose ideal texel lies >= 2 texels inside the picture
 *              is not drawn by any picture piece (what shows instead is the
 *              card-rest rim or theme behind: the white seam)
 *   steps      between neighbouring picture pixels the sampled texel moves by
 *              less than one texel away from the ideal step (a duplicated or
 *              skipped band, or a tear between pieces, breaks this)
 *   exact      identity and resting poses sample exactly (x-dx,y-dy) and
 *              (2(x-64),2(y-40))
 * Mutants (negative controls, must FAIL): --mutant pa1 adds one to every
 * picture piece's horizontal and vertical step; --mutant shift moves one inner
 * piece one pixel right.
 *
 * With the whole-picture layout it also checks every span the layout can make
 * and, with --sweep STEP, every Q16 scale STEP apart from 0.5 to 1 at sixteen
 * centre offsets (poses a retuned motion could reach).
 *
 * Usage: card_seam_test [--mutant pa1|shift] [--json out.json] [--sweep STEP]
 *                       [--picture pic.rgb555] [--dump REV:FRAME:out.rgb555]
 * Exit 0 only when every pose passes. */
#define HOME_THEMED_HOST_TEST 1
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <assert.h>
#include "home_pack.h"

static uint8_t regs[0x10000],vram[4*131072],oam[2048],scratch[263168],topFrame[98304];
static uint8_t palette[2048];
static uint16_t vcount=200;
static void *map(uint32_t a) {
 if(a==0x04000006)return &vcount;
 if(a>=0x04000000 && a<0x04010000)return regs+(a-0x04000000);
 if(a>=0x06800000 && a<0x06880000)return vram+(a-0x06800000);
 if(a>=0x05000000 && a<0x05000800)return palette+(a-0x05000000);
 if(a>=0x07000000 && a<0x07000800)return oam+(a-0x07000000);
 if(a>=0x02ab0000 && a<0x02af0400)return scratch+(a-0x02ab0000);
 if(a>=0x02a80000 && a<0x02a98000)return topFrame+(a-0x02a80000);
 fprintf(stderr,"unmapped access %08x\n",a);abort();
}
#define HT_PTR(t,a) ((t*)map(a))
static struct {int haveLaunch;HomeLaunchRecord *launch;struct {const uint8_t *data;unsigned stride;} bgBottom;} T;
static uint16_t le16(const uint8_t *p){return (uint16_t)(p[0]|((uint16_t)p[1]<<8));}
static void cardBackdropBase(uint16_t *pixels){(void)pixels;}
#include "home_card.inc"

#define THEME_BG 0xd9cau   /* a mid blue theme background, so the rim reads as what it is */
#define RIM 0xf39cu        /* home_card_photo.h cpBackdrop: the card-rest rim */

/* ---- DS OBJ raster (main engine, bitmap OBJs, 2D 256-wide mapping) -------- */
typedef struct { int16_t spr; uint8_t pic; uint16_t color; int16_t gx, gy; } Px;
static Px comp[192][256];   /* everything the OBJ layer shows */
static Px pic[192][256];    /* the frontmost picture piece only */
static unsigned lineCycles[192];
static const int sprW[16]={8,16,8,8,16,32,8,8,32,32,16,8,64,64,32,8};
static const int sprH[16]={8,8,16,8,16,8,32,8,32,16,32,8,64,32,64,8};

static void raster(void) {
 const uint16_t *o=(const uint16_t *)oam;          /* main OAM */
 const uint32_t disp=*(uint32_t *)(regs+0);
 assert(((disp>>16)&3)==1 && (disp&0x1000) && (disp&0x20) && !(disp&0x40)); /* graphics, OBJ on, 2D 256-wide */
 const uint8_t *objv=vram+cardMain*131072u;           /* the bank cardEnter maps as main OBJ (0x82) */
 for(int y=0;y<192;y++){lineCycles[y]=0;for(int x=0;x<256;x++){comp[y][x]=(Px){-1,0,0,0,0};pic[y][x]=(Px){-1,0,0,0,0};}}
 for(int y=0;y<192;y++)
 for(int bg=0x0C00;bg>=0;bg-=0x0400)
 for(int n=127;n>=0;n--) {
  const uint16_t *at=o+n*4;
  if((at[2]&0x0C00)!=bg)continue;
  assert(((at[0]>>10)&3)==3 || (at[0]&0x300)==0x200); /* the card only uses bitmap OBJs */
  if(!(at[0]&0x0100)&&(at[0]&0x0200))continue;      /* disabled */
  int size=(at[0]>>14)|((at[1]&0xC000)>>12),w=sprW[size],h=sprH[size],bw=w,bh=h;
  int affine=at[0]&0x0100;
  if(affine&&(at[0]&0x0200)){bw<<=1;bh<<=1;}
  int ypos=at[0]&0xFF;
  if(((y-ypos)&0xFF)>=bh)continue;
  int row=(y-ypos)&0xFF;
  int xpos=(int32_t)((uint32_t)at[1]<<23)>>23;
  if(xpos<=-bw)continue;
  lineCycles[y]+=affine?(unsigned)(10+2*bw):(unsigned)w;
  unsigned alpha=at[2]>>12;if(!alpha)continue;
  unsigned tile=at[2]&0x3FF;
  uint32_t base=((tile&0x01F)<<4)+((tile&0x3E0)<<7);
  int isPic=((tile&0x3E0)>>5)<24;                    /* atlas rows 0..191: the captured picture */
  int32_t ra=256,rb=0,rc=0,rd=256,cx=bw>>1,cy=bh>>1;
  if(affine){const uint16_t *rp=o+((at[1]>>9)&0x1F)*16+3;ra=(int16_t)rp[0];rb=(int16_t)rp[4];rc=(int16_t)rp[8];rd=(int16_t)rp[12];}
  int xoff=0,xp=xpos,bound=bw;
  if(xp>=0){if(xp+bound>256)bound=256-xp;}else{xoff=-xp;xp=0;}
  int32_t rx,ry;
  if(affine){rx=(xoff-cx)*ra+(row-cy)*rb+(w<<7);ry=(xoff-cx)*rc+(row-cy)*rd+(h<<7);}
  else{rx=xoff<<8;ry=row<<8;}                         /* DrawSprite_Normal: plain walk */
  for(;xoff<bound;xoff++,xp++,rx+=ra,ry+=rc) {
   if(!((uint32_t)rx<(uint32_t)(w<<8)&&(uint32_t)ry<(uint32_t)(h<<8)))continue;
   uint32_t addr=(base+(uint32_t)(ry>>8)*512u+(uint32_t)(rx>>8)*2u)&0x1FFFFu;
   uint16_t c=(uint16_t)(objv[addr]|(objv[addr+1]<<8));
   if(!(c&0x8000))continue;
   Px p={(int16_t)n,(uint8_t)isPic,c,(int16_t)((addr/2)%256),(int16_t)((addr/2)/256)};
   comp[y][xp]=p;
   if(isPic)pic[y][xp]=p;
  }
 }
}

/* ---- the ideal whole-picture transform, from the live motion state -------- */
static double poseS,poseDx,poseDy,poseDeg;
static void idealTexel(int x,int y,double *u,double *v) {
 double r=poseDeg*1144.0/65536.0,s=poseS,cs=cos(r),sn=sin(r);
 double ox=x-(128+poseDx),oy=y-(96+poseDy);
 *u=(ox*cs+oy*sn)/s+128;*v=(-ox*sn+oy*cs)/s+96;
}

/* ---- checks ---------------------------------------------------------------- */
typedef struct { int rev,frame,motion;double s,dx,dy,deg;unsigned holes,rimHoles,badSteps,exactBad,maxCycles; } Row;
static Row rows[4096];static unsigned nrows;
static int sweeping;static unsigned long sweepPoses,sweepBad;static Row sweepWorst;
static int mutant; /* 0 none, 1 pa1, 2 shift */
static int dumpRev=-2,dumpFrame=-1;static const char *dumpPath;
static FILE *json;

static void mutate(void) {
 uint16_t *o=(uint16_t *)oam;
 if(mutant==1) { /* every picture matrix: step +1, i.e. one less covered pixel per piece */
  unsigned seen=0;
  for(int n=0;n<128;n++){uint16_t *at=o+n*4;
   if(!(at[0]&0x0100)||((at[2]&0x3E0)>>5)>=24)continue;
   unsigned m=(at[1]>>9)&0x1F;if(seen&(1u<<m))continue;seen|=1u<<m;
   o[m*16+3]++;o[m*16+15]++;}
 } else if(mutant==2) { /* the piece at column1,row1 lands one pixel right */
  for(int n=0;n<128;n++){uint16_t *at=o+n*4;
   if(!(at[0]&0x0100)||(at[2]&0x3FF)!=(1*256+1*8))continue;
   at[1]=(uint16_t)((at[1]&~511u)|((at[1]+1)&511u));}
 }
}

static void evaluate(int rev,int frame) {
 poseS=cardScale.x/65536.0;poseDx=cardX.x/65536.0;poseDy=cardY.x/65536.0;
#ifdef CM_WHOLE_PICTURE
 poseDeg=0;
#else
 poseDeg=cardAngle.x/65536.0;
#endif
 if(poseS>1)poseS=1; /* the Q16 spring may sit one unit above 1 */
 mutate();
 raster();
 Row R={rev,frame,(int)cardMotion,poseS,poseDx,poseDy,poseDeg,0,0,0,0,0};
 for(int y=0;y<192;y++)if(lineCycles[y]>R.maxCycles)R.maxCycles=lineCycles[y];
 double r=poseDeg*1144.0/65536.0;
 const double hx=cos(r)/poseS,hy=-sin(r)/poseS,vx=sin(r)/poseS,vy=cos(r)/poseS; /* ideal texel step per pixel */
 for(int y=0;y<192;y++)for(int x=0;x<256;x++) {
  double u,v;idealTexel(x,y,&u,&v);
  int inside=u>=2&&u<254&&v>=2&&v<190;
  if(inside&&pic[y][x].spr<0){
   ++R.holes;
   if(comp[y][x].color==RIM)++R.rimHoles;
  }
  if(pic[y][x].spr<0)continue;
  if(x+1<256&&pic[y][x+1].spr>=0){
   double eu=pic[y][x+1].gx-pic[y][x].gx-hx,ev=pic[y][x+1].gy-pic[y][x].gy-hy;
   if(fabs(eu)>=1-1e-9||fabs(ev)>=1-1e-9)++R.badSteps;
  }
  if(y+1<192&&pic[y+1][x].spr>=0){
   double eu=pic[y+1][x].gx-pic[y][x].gx-vx,ev=pic[y+1][x].gy-pic[y][x].gy-vy;
   if(fabs(eu)>=1-1e-9||fabs(ev)>=1-1e-9)++R.badSteps;
  }
 }
 /* Exact poses: identity with whole-pixel offset, and the resting half size. */
 int identity=cardScale.x==65536&&!(cardX.x&0xFFFF)&&!(cardY.x&0xFFFF)&&poseDeg==0;
 int rest=cardScale.x==32768&&cardX.x==0&&cardY.x==-8*65536&&poseDeg==0;
 if(identity||rest)for(int y=0;y<192;y++)for(int x=0;x<256;x++) {
  int ex,ey,in;
  if(identity){ex=x-(cardX.x>>16);ey=y-(cardY.x>>16);in=ex>=0&&ex<256&&ey>=0&&ey<192;}
  else{ex=2*(x-64);ey=2*(y-40);in=x>=64&&x<192&&y>=40&&y<136;}
  if(in){if(pic[y][x].spr<0||pic[y][x].gx!=ex||pic[y][x].gy!=ey)++R.exactBad;}
  else if(pic[y][x].spr>=0)++R.exactBad;
 }
 if(sweeping){
  ++sweepPoses;
  if(R.holes||R.badSteps||R.exactBad){if(!sweepBad)sweepWorst=R;++sweepBad;}
  return;
 }
 rows[nrows++]=R;
 if(json)fprintf(json,"%s{\"reverse_at\":%d,\"frame\":%d,\"motion\":%d,\"scale\":%.6f,\"dx\":%.4f,\"dy\":%.4f,\"degrees\":%.4f,"
  "\"holes\":%u,\"rim_holes\":%u,\"bad_steps\":%u,\"exact_bad\":%u,\"max_obj_cycles\":%u}",
  nrows>1?",\n":"",rev,frame,R.motion,R.s,R.dx,R.dy,R.deg,R.holes,R.rimHoles,R.badSteps,R.exactBad,R.maxCycles);
 if(dumpPath&&rev==dumpRev&&frame==dumpFrame) {
  FILE *f=fopen(dumpPath,"wb");assert(f);
  for(int y=0;y<192;y++)for(int x=0;x<256;x++){uint16_t c=comp[y][x].spr<0?0:comp[y][x].color;fputc(c&255,f);fputc(c>>8,f);}
  /* then a class plane: 0 none, 1 picture, 2 other, 3 hole (ideal inside, no picture) */
  for(int y=0;y<192;y++)for(int x=0;x<256;x++){double u,v;idealTexel(x,y,&u,&v);int inside=u>=2&&u<254&&v>=2&&v<190;
   fputc(pic[y][x].spr>=0?1:inside?3:comp[y][x].spr>=0?2:0,f);}
  fclose(f);
 }
}

static uint16_t pictureAtlas[256*192] __attribute__((aligned(4)));
static void setup(void) {
 memset(regs,0,sizeof regs);memset(vram,0,sizeof vram);memset(oam,0,sizeof oam);memset(palette,0,sizeof palette);
 regs[0x240]=0x80;*(uint32_t *)(regs+0)=0x20000;
 cardMain=0;cardActive=0;cardBad=0;cardIoFailed=0;
 /* The picture hd_enter uploaded (rows 0..191) and the Home tiles cardBegin built. */
 memcpy(vram,pictureAtlas,sizeof pictureAtlas);
 static uint16_t theme[256*192];
 for(unsigned i=0;i<256*192;i++)theme[i]=THEME_BG;
 memset(cardHome,0,sizeof cardHome);
 cpBackdrop(cardHome,theme);
}

static void run(int rev) { /* rev: 0 shrink only; 1..33 resume after that frame (33 is the settled rest) */
 setup();
 HomeThemedContext c;memset(&c,0,sizeof c);c.keys=0x40000000u;
 cardEnter(&c);
 assert(cardActive);
 evaluate(rev,0);
 int resumed=0;
 for(int frame=1;frame<200;frame++) {
  vcount=200;cardAdvance();
  if(cardMotion==5)break;                /* identity already evaluated; handoff */
  evaluate(rev,frame);
  if(!resumed&&rev>=1&&frame==rev){assert(cardMotion==1||cardMotion==2);cardDelayResume(HOME_THEMED_RESUME);resumed=1;}
  else if(cardMotion==2){assert(rev==0);break;}
 }
 assert(rev==0?cardMotion==2:cardMotion==5);
}

#ifdef CM_WHOLE_PICTURE
/* Every whole-pixel span the layout can produce, straight from the hardware
 * coverage rule: starts on its first pixel at texel 0, ends on its last (odd,
 * 32, 64) or one past it (other even), and odd spans end at texel 63. */
static int spanCheck(void) {
 int bad=0;
 for(int n=32;n<=64;n++){
  const int32_t p=(int32_t)cmSpanStep(n),c=8192/p;
  int first=1<<30,last=-(1<<30);
  for(int t=-40;t<=40;t++){int32_t u=p*t+8192;if(u>=0&&u<16384){if(t<first)first=t;if(t>last)last=t;}}
  const int spill=!(n&1)&&n!=32&&n!=64;
  if(first!=-c||last-first+1!=n+spill||((p*first+8192)>>8)!=0)++bad;
  if((n&1)&&((p*last+8192)>>8)!=63)++bad;
  if(first<-32||last>31)++bad;                 /* inside the 64-pixel box */
 }
 return bad;
}
/* Poses the motion does not visit today: every Q16 scale step `step` apart
 * from 0.5 to 1, at sixteen sub-pixel and whole-pixel centre offsets. */
static void sweep(int step) {
 static const int32_t off[4]={-245760,-32768,16384,49152}; /* -3.75,-0.5,+0.25,+0.75 px */
 sweeping=1;
 setup();
 HomeThemedContext c;memset(&c,0,sizeof c);c.keys=0x40000000u;cardEnter(&c);
 for(int32_t sc=32768;sc<=65536;sc+=step)for(int i=0;i<4;i++)for(int j=0;j<4;j++){
  cardScale.x=sc;cardX.x=off[i];cardY.x=off[j]-4*65536;
  cardPose();cardPicture(sc,cardX.x,cardY.x);cardOam[24*4]=0x200;
  cardTo(0,0x07000000,cardOam,1024);
  evaluate(-1,(int)sweepPoses);
 }
 sweeping=0;
}
#endif

int main(int argc,char **argv) {
 const char *jsonPath=NULL,*picPath=NULL;int sweepStep=0;
 for(int i=1;i<argc;i++) {
  if(!strcmp(argv[i],"--mutant")&&i+1<argc){++i;mutant=!strcmp(argv[i],"pa1")?1:!strcmp(argv[i],"shift")?2:-1;assert(mutant>0);}
  else if(!strcmp(argv[i],"--json")&&i+1<argc)jsonPath=argv[++i];
  else if(!strcmp(argv[i],"--sweep")&&i+1<argc)sweepStep=atoi(argv[++i]);
  else if(!strcmp(argv[i],"--picture")&&i+1<argc)picPath=argv[++i];
  else if(!strcmp(argv[i],"--dump")&&i+1<argc){static char buf[1024];snprintf(buf,sizeof buf,"%s",argv[++i]);
   char *a=strtok(buf,":"),*b=strtok(NULL,":"),*p=strtok(NULL,"");assert(a&&b&&p);dumpRev=atoi(a);dumpFrame=atoi(b);dumpPath=p;}
  else{fprintf(stderr,"bad argument %s\n",argv[i]);return 2;}
 }
 if(picPath){ /* as cardBegin does: the uploaded picture is the box-filtered rest image */
  static uint16_t sharp[256*192];
  FILE *f=fopen(picPath,"rb");assert(f);assert(fread(sharp,2,256*192,f)==256*192);fclose(f);
  cpRestImage(pictureAtlas,sharp);}
 else for(unsigned i=0;i<256*192;i++){unsigned x=i%256,y=i/256;pictureAtlas[i]=(uint16_t)(0x8000|((x^y)&31)|(((x/8+y/8)&1)?0x3e0:0));}
 if(jsonPath){json=fopen(jsonPath,"w");assert(json);fprintf(json,"{\"rows\":[\n");}
 for(int rev=0;rev<=33;rev++)run(rev);
 if(json){fprintf(json,"\n]}\n");fclose(json);}
 unsigned holePoses=0,stepPoses=0,exactPoses=0,maxHoles=0,maxSteps=0,maxCycles=0,rim=0;const Row *worst=NULL;
 for(unsigned i=0;i<nrows;i++){const Row *r=&rows[i];
  holePoses+=r->holes>0;stepPoses+=r->badSteps>0;exactPoses+=r->exactBad>0;rim+=r->rimHoles;
  if(r->holes>maxHoles){maxHoles=r->holes;worst=r;}
  if(r->badSteps>maxSteps)maxSteps=r->badSteps;
  if(r->maxCycles>maxCycles)maxCycles=r->maxCycles;
 }
 printf("poses %u (34 runs: shrink to rest, and resume after each frame 1..33; 33 is at rest)\n",nrows);
 printf("poses with holes %u, max holes %u, hole pixels showing the rim colour %u\n",holePoses,maxHoles,rim);
 if(worst)printf("worst: resume_at %d frame %d scale %.5f dx %.3f dy %.3f degrees %.3f holes %u\n",worst->rev,worst->frame,worst->s,worst->dx,worst->dy,worst->deg,worst->holes);
 printf("poses with duplicated/skipped/torn texels %u, max %u\n",stepPoses,maxSteps);
 printf("exact-pose failures %u; max OBJ cycles on a line %u\n",exactPoses,maxCycles);
 int ok=!holePoses&&!stepPoses&&!exactPoses;
#ifdef CM_WHOLE_PICTURE
 const int spans=spanCheck();
 printf("span rule: %d of 33 whole-pixel spans (32..64) violate coverage/texel ends\n",spans);
 ok&=!spans;
 if(sweepStep>0){
  sweep(sweepStep);
  printf("sweep: %lu extra poses (scale step %d/65536, 16 centre offsets), %lu failing\n",sweepPoses,sweepStep,sweepBad);
  if(sweepBad)printf("first failing sweep pose: scale %.6f dx %.4f dy %.4f holes %u steps %u exact %u\n",sweepWorst.s,sweepWorst.dx,sweepWorst.dy,sweepWorst.holes,sweepWorst.badSteps,sweepWorst.exactBad);
  ok&=!sweepBad;
 }
#else
 if(sweepStep>0)puts("sweep: not available for the per-piece layout");
#endif
 puts(ok?"PASS: no hole, no duplicated or skipped texel, exact identity and rest, at every pose":"FAIL");
 return ok?0:1;
}
