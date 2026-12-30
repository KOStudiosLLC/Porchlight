#include <stdio.h>
#include "home_card_motion.h"
static void out(int reverse,unsigned f,cmSpring s,cmSpring x,cmSpring y,cmSpring a){
 printf("%d %u %d %d %d %d",reverse,f,s.x,x.x,y.x,a.x);
 for(unsigned row=0;row<3;row++)for(unsigned col=0;col<4;col++) {cmPose p=cmTile(s.x,x.x,y.x,a.x,col,row);printf(" %d %d %d %d %d %d",p.x+32,p.y+32,p.pa,p.pb,p.pc,p.pd);}puts("");
}
int main(void){for(int reverse=0;reverse<=33;reverse++){
 cmSpring s={65536,0},x={0,0},y={0,0},a={0,0};
 out(reverse,0,s,x,y,a);
 for(unsigned f=1;f<=50;f++){
  if(reverse && f>reverse){cmStep(&s,65536,&cmInScale);cmStep(&x,0,&cmInPosition);cmStep(&y,0,&cmInPosition);cmStep(&a,0,&cmInRotation);
   int sx=s.x-65536;if(sx>-263&&sx<263&&x.x>-22938&&x.x<22938&&y.x>-22938&&y.x<22938&&a.x>-7865&&a.x<7865){s=(cmSpring){65536,0};x=y=a=(cmSpring){0,0};out(reverse,f,s,x,y,a);break;}
  }else{if(f==1)y.v=-2*65536;if(f==3){x.v-=251221;a.v+=76459;}
   cmStep(&s,f>=3?32768:65536,&cmOutScale);cmStep(&x,0,&cmOutPosition);cmStep(&y,-8*65536,&cmOutPosition);cmStep(&a,0,&cmOutRotation);
   if(f>=33){s=(cmSpring){32768,0};x=(cmSpring){0,0};y=(cmSpring){-8*65536,0};a=(cmSpring){0,0};}
  }out(reverse,f,s,x,y,a);if(!reverse&&f==33)break;
 }
}}
