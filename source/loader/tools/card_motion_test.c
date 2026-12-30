#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "home_card_motion.h"
static void reference(double *x,double *v,double target,double w,double z) {
 double q=w/60,e=exp(-z*q),a,b,c,d;
 if(z==1){a=e*(1+q);b=e;c=-q*q*e;d=e*(1-q);}
 else{double k=q*sqrt(1-z*z);b=e*sin(k)/k;a=e*cos(k)+z*q*b;c=-q*q*b;d=e*cos(k)-z*q*b;}
 double off=*x-target,old=*v;*x=target+a*off+b*old;*v=c*off+d*old;
}
int main(void) {
 const cmMatrix *out[]={&cmOutScale,&cmOutPosition,&cmOutRotation};
 const cmMatrix *in[]={&cmInScale,&cmInPosition,&cmInRotation};
 double w[]={15,16,20},z[]={1,.62,.45},fast[]={52,50,48};
 for(int kind=0;kind<3;kind++)for(int interrupt=1;interrupt<=34;interrupt++) {
  cmSpring s={kind==0?65536:0,kind==1?-251221:kind==2?76459:0};
  double x=s.x/65536.,v=s.v/65536.;
  for(int frame=0;frame<60;frame++) {
   double target=kind==0?(frame<interrupt?.5:1):0;
   cmStep(&s,(int32_t)(target*65536),frame<interrupt?out[kind]:in[kind]);
   reference(&x,&v,target,frame<interrupt?w[kind]:fast[kind],frame<interrupt?z[kind]:1);
   assert(fabs(x-s.x/65536.)<.002);
   assert(fabs(v-s.v/65536.)<.002);
   if(kind==0)assert(s.x>=32768 && s.x<=65537);
  }
 }
 for(unsigned y=0;y<3;y++)for(unsigned x=0;x<4;x++) {
  cmPose p=cmTile(65536,0,0,0,x,y);
  assert(p.x==(int)x*64-32 && p.y==(int)y*64-32);
  assert(p.pa==256 && p.pd==256 && p.pb==0 && p.pc==0);
  p=cmTile(32768,0,-8*65536,0,x,y);
  assert(p.x==(int)x*32+16 && p.y==(int)y*32-8);
  assert(p.pa==512 && p.pd==512 && p.pb==0 && p.pc==0);
 }
 puts("PASS: Q16 study springs within 0.002 units; all 34 interruption phases retain velocity and settle");
}
