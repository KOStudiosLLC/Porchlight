#!/usr/bin/env python3
"""Compile the actual Power IRQ/frame/entry functions with fake hardware."""
from pathlib import Path
import subprocess, sys
root=Path(__file__).resolve().parents[1]
out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=False)
s=(root/'retail/cardenginei/arm7/source/homeGuestService.c').read_text()
c=(root/'retail/cardenginei/arm7/source/cardengine.c').read_text()
power=s[s.index('bool homeGuestPowerInterrupt('):s.index('static void statusServe(')]
# The flag register clears where a 1 is written.
assert power.count('*(volatile u32*)0x0400021C = 1u << 6;')==1 and power.count('*if2 = 1u << 6;')==1
power=power.replace('*(volatile u32*)0x0400021C = 1u << 6;','fakeIf2 &= ~(1u << 6);').replace('*if2 = 1u << 6;','*if2 &= ~(1u << 6);').replace('(volatile u32*)0x0400021C','&fakeIf2')
timer_start=s.index('#define HGS_SEND_WAIT_FRAMES')
timer=s[timer_start:s.index('\n#endif\n\n#if HOME_TIMER_PHASE\n#define HTP_NOT_NOW',timer_start)]+'\n#define HTP_NOT_NOW(L) htpNotNow(L)\n'
entry=timer+s[s.index('bool homeGuestArm7('):s.rindex('\n#endif')]
entry=entry.replace('bool homeGuestArm7(', 'bool homeGuestArm7Raw(')
in_use=s[s.index('#ifdef KPR_PART\n/* A byte under way'):];in_use=in_use[:in_use.index('#endif\n')+7]
power=in_use+power
start=c.index('void i2cIRQHandler(void) {');end=c.index('\n}\n#endif',start)+2
reboot=c.index('static void __attribute__((noinline)) powerTapReboot(void) {')
irq=c[reboot:c.index('\n}\n',reboot)+3]+c[start:end]
prefix=r'''
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include "home_supervisor.h"
#include "homeGuestInput.h"
typedef uint32_t u32; typedef uint16_t u16; typedef uint8_t u8; typedef volatile uint16_t vu16;
static HsvLink link;
#undef HSV_LINK_BASE
#define HSV_LINK_BASE ((uintptr_t)&link)
#define HOME_GUEST 1
#define HOME_TIMER_PHASE 1
#define REG_VCOUNT 192
static u16 keySample(void){return 0;}
static void htpMeasure(volatile HsvA7Private*p){(void)p;}
static int notNow;
static bool htpNotNow(volatile HsvLink*l){(void)l;return notNow;} /* timer 0 about to overflow */
int homeGuestIpcSession(bool readBusy,int*saveMutex,u32 seq);
int homeGuestIpcOnStack(bool r,int*m,u32 q){return homeGuestIpcSession(r,m,q);} /* the assembly's stack change */
#define HGS_I2CCNT fakeI2cCnt
#define I2C_PM 0x4a
#define I2C_GPIO 0x48
#define I2CREGPM_PWRIF 0x10
#define PM_CONTROL_REG 0
#define PM_SYSTEM_PWR 1
#define REG_MASTER_VOLUME fakeVolume
static unsigned fakeI2cCnt, fakeIf2, mode, flags, reads, writes, locks, serves, pauses, restores, reboots, offs;
static int readFail, writeFail, lockOk, saveTimer, consoleModel, fakeVolume;
static unsigned answer;
static uint32_t sharedAddr[8];
static jmp_buf powerOffJump;
#define CHECK(x) do { if(!(x)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);exit(1);} } while(0)
static int hgsPmRead(u8 reg){++reads;if(readFail)return -1;if(reg==0x12)return mode;unsigned v=flags;flags=0;return (int)v;}
static bool hgsPmWrite(u8 reg,u8 value){CHECK(reg==0x12);++writes;if(writeFail)return false;mode=value;return true;}
static void homeGuestPowerOff(void){++offs;longjmp(powerOffJump,1);}
static void swiDelay(int n){(void)n;}
static int tryLockMutex(int *m){(void)m;++locks;return lockOk;}
static int unlockMutex(int *m){(void)m;return 0;}
static void pauseGameArm7(volatile HsvLink*l,bool locked){(void)l;(void)locked;++pauses;}
static unsigned waitAnswer(volatile HsvLink*l,unsigned seq){(void)l;(void)seq;return answer;}
static void timersBackNow(volatile HsvA7Private*p){(void)p;++restores;}
static void serve(volatile HsvLink*l,bool locked){CHECK(locked);++serves;l->a7p.pending=0;l->a7p.hotkeyArmed=0;l->a7p.powerPending=0;l->a7p.powerCooldown=12;}
static unsigned i2cReadRegister(unsigned dev,unsigned reg){if(dev==I2C_GPIO)return 0;return (unsigned)hgsPmRead(reg);}
static int enterCriticalSection(void){return 0;}
static void leaveCriticalSection(int x){(void)x;}
static void IPC_SendSync(int x){(void)x;}
static void waitFrames(int x){(void)x;}
static void rebootConsole(void){++reboots;}
static void writePowerManagement(int r,int v){(void)r;(void)v;++offs;}
static void fresh(unsigned initialMode){memset(&link,0,sizeof(link));link.a7.magic=HSV_LINK_MAGIC;mode=initialMode;flags=fakeIf2=fakeI2cCnt=reads=writes=locks=serves=pauses=restores=reboots=offs=0;readFail=writeFail=saveTimer=0;lockOk=1;consoleModel=0;answer=HSV_ANS_COMMITTED;}
'''
wrapper=r'''
/* Model the ARM9 rendezvous, but execute the actual ARM7 send and IPC gates. */
static bool homeGuestArm7(bool hotkey,bool readBusy,int*mutex){
 bool result=homeGuestArm7Raw(hotkey,readBusy,mutex);
 if(link.a7p.pending&&link.a7.phase==HSV_A7_REQUEST){
  link.a9x.pauseSeq=link.a7.seq;
  CHECK(homeGuestIpc(readBusy,mutex)==1);
  link.a9.seq=link.a7.seq;link.a9.answer=answer;
 }
 return result;
}
'''
main=r'''
int main(void){
 int mutex=0;
 /* No installed guest: no chip changes and upstream short-press handling. */
 fresh(0);link.a7.magic=0;homeGuestPowerFrame(1,1,1);CHECK(!reads&&!writes);flags=1;i2cIRQHandler();CHECK(reboots==1);
 for(unsigned initial=0;initial<2;++initial){
  fresh(initial|0x20);homeGuestPowerFrame(1,1,1);CHECK(mode==0x21&&link.a7p.powerArmed&&link.a7p.powerGameMode==0x20); /* the launch may have set interrupt mode: the chip's own goes back */
  unsigned before=reads;homeGuestPowerFrame(1,1,1);CHECK(reads==before); /* idle frame does no I2C */
  flags=1;i2cIRQHandler();CHECK(!reboots&&link.a7p.powerPending&&!serves&&!pauses);
  CHECK(homeGuestArm7(false,false,&mutex));CHECK(serves==1&&pauses==1&&locks==1&&!link.a7p.powerPending);
  CHECK(!homeGuestArm7(false,false,&mutex));CHECK(serves==1);
  /* The opening event cannot turn into an immediate Resume; fresh event after cooldown works. */
  flags=1;i2cIRQHandler();CHECK(!link.a7p.powerPending);
  for(unsigned n=0;n<12;++n)homeGuestPowerFrame(1,1,1);
  flags=1;fakeIf2=1u<<6;homeGuestPowerFrame(1,1,1);fakeIf2=0;CHECK(link.a7p.powerPending);
  CHECK(homeGuestArm7(false,false,&mutex));CHECK(serves==2&&!reboots);
  homeGuestPowerFrame(1,0,1);CHECK(!link.a7p.powerArmed&&mode==0x20);
  homeGuestPowerFrame(1,1,1);CHECK(link.a7p.powerArmed&&mode==0x21&&!link.a7p.powerPending);
 }
 /* A queued tap goes through the existing deferred/card-read/save-lock gate. */
 fresh(0);homeGuestPowerFrame(1,1,1);flags=1;i2cIRQHandler();answer=HSV_ANS_DEFERRED;
 CHECK(homeGuestArm7(false,true,&mutex));CHECK(!locks&&!serves&&link.a7p.pending);
 answer=HSV_ANS_COMMITTED;CHECK(homeGuestArm7(false,false,&mutex));CHECK(locks==1&&serves==1&&!link.a7p.pending);
 fresh(1);homeGuestPowerFrame(1,1,1);flags=1;i2cIRQHandler();lockOk=0;answer=HSV_ANS_DEFERRED;
 CHECK(homeGuestArm7(false,false,&mutex));CHECK(!serves&&link.a7p.pending);
 lockOk=1;answer=HSV_ANS_COMMITTED;CHECK(homeGuestArm7(false,false,&mutex));CHECK(serves==1);
 /* A refused press stays, is asked again a quarter of a second later, not every frame, and never becomes a reboot. */
 fresh(1);homeGuestPowerFrame(1,1,1);flags=1;i2cIRQHandler();answer=HSV_ANS_REFUSED;
 CHECK(homeGuestArm7(false,false,&mutex));CHECK(!serves&&!reboots&&link.a7p.pending);
 {const unsigned asked=link.a7.seq;for(int n=0;n<15;++n)CHECK(homeGuestArm7(false,false,&mutex));CHECK(link.a7.seq==asked&&!serves);}
 answer=HSV_ANS_COMMITTED;CHECK(homeGuestArm7(false,false,&mutex));CHECK(serves==1&&!reboots&&!link.a7p.pending);
 /* Timer 0 about to overflow: nothing pauses, the press goes out again at the next VBlank. */
 fresh(1);homeGuestPowerFrame(1,1,1);flags=1;i2cIRQHandler();notNow=1;answer=HSV_ANS_DEFERRED;
 CHECK(homeGuestArm7(false,false,&mutex));CHECK(!pauses&&!serves&&link.a7p.pending);
 notNow=0;answer=HSV_ANS_COMMITTED;CHECK(homeGuestArm7(false,false,&mutex));CHECK(serves==1);
 /* Wi-Fi/lid gating drops entry, while holds still win over taps. */
 fresh(1);homeGuestPowerFrame(1,1,0);flags=1;i2cIRQHandler();CHECK(!link.a7p.powerPending&&!reboots);
 flags=3;if(!setjmp(powerOffJump)){i2cIRQHandler();CHECK(0);}CHECK(offs==1&&!reboots);
 fresh(1);homeGuestPowerFrame(1,1,1);flags=0xff;i2cIRQHandler();CHECK(!offs&&!reboots&&!link.a7p.powerPending);
 /* Failed bus arming is bounded; missing/unsupported sessions never claim the chip. */
 fresh(0);writeFail=1;for(unsigned i=0;i<10;++i)homeGuestPowerFrame(1,1,1);CHECK(!link.a7p.powerArmed&&writes==3);
 fresh(0);homeGuestPowerFrame(0,1,1);CHECK(!reads&&!writes&&!link.a7p.powerArmed);
 /* Existing chord needs a release edge and keeps working without a Power event. */
 fresh(1);CHECK(!homeGuestArm7(true,false,&mutex));CHECK(!homeGuestArm7(false,false,&mutex));CHECK(homeGuestArm7(true,false,&mutex));CHECK(serves==1);
 puts("PASS actual Power IRQ/frame/entry: PM modes, one-shot/repeat, poll/IRQ, save/read deferral, refusal, lid/Wi-Fi, hold priority, bad reads, bounded arming, chord");
}
'''
# The same functions as the resident part has them (KPR_PART: a DSi-mode program, homebrew). Its own interrupt mode is 1, and so is a tap: the mode that was
# given back to the chip for a shut lid was read as one when the lid was open again, and Home opened by itself (26 Dec 2026, Pokemon Black and X-Scape).
kept_prefix='''#define KPR_PART 1
typedef struct HsvHud HsvHud;
#define HSV_HUD_OFFSET 0
#define hsvSoundPress(hud,allowed,cause) ((void)(hud),(void)(allowed),(void)(cause))
static bool later;static bool homeGuestPowerLater_(void){return later;}
#define homeGuestPowerLater homeGuestPowerLater_
'''
kept_main=r'''
int homeGuestIpcSession(bool r,int*m,u32 q){(void)r;(void)m;(void)q;return 0;}
int main(void){
 for(unsigned launch=0;launch<2;++launch){
  fresh(1);link.a7p.powerGameMode=launch?HSV_LAUNCH_TAP:0;                  /* what the bootloader leaves: nothing, or a tap */
  homeGuestPowerFrame(1,1,1);CHECK(link.a7p.powerArmed&&mode==1&&link.a7p.powerPending==launch);link.a7p.powerPending=0;
  for(int lid=0;lid<3;++lid){
   homeGuestPowerFrame(1,0,1);CHECK(!link.a7p.powerArmed&&mode==1);homeGuestPowerFrame(1,0,1);
   for(int n=0;n<4;++n){homeGuestPowerFrame(1,1,1);CHECK(link.a7p.powerArmed&&mode==1&&!link.a7p.powerPending);}   /* open again: the program goes on */
  }
  flags=1;fakeIf2=1u<<6;homeGuestPowerFrame(1,1,1);CHECK(link.a7p.powerPending&&!offs);                                /* and a tap is a tap */
 }
 fresh(1);link.a7p.powerGameMode=HSV_LAUNCH_TAP;homeGuestPowerFrame(1,0,1);CHECK(!link.a7p.powerArmed);
 homeGuestPowerFrame(1,1,1);CHECK(link.a7p.powerPending);                                                              /* the lid shut during the launch keeps the launch's tap */
 puts("PASS the resident part's Power entry: a lid that was shut opens nothing by itself, a tap of the launch and one after the lid still do");
}
'''
kept_power='extern bool homeGuestPowerLater(void);';assert power.count(kept_power)==1
back='				P->powerGameMode = 0;';assert power.count(back)==1
for name,body in [('kept',power),('kept-lid-is-a-tap',power.replace(back,''))]:
 f=out/(name+'.c');f.write_text(prefix.replace('#include "home_supervisor.h"',kept_prefix+'#include "home_supervisor.h"',1)+body.replace(kept_power,'')+kept_main);exe=out/name
 subprocess.run(['cc','-std=c11','-O1','-g','-Wall','-Wextra','-Werror','-Wno-unused-function','-Wno-unused-variable','-fsanitize=address,undefined','-fno-sanitize-recover=all','-I'+str(root/'retail/common/include'),str(f),'-o',str(exe)],check=True)
 r=subprocess.run([str(exe)],capture_output=True,text=True);(out/(name+'.log')).write_text(r.stdout+r.stderr)
 if name=='kept':assert r.returncode==0,r.stderr
 else:assert r.returncode!=0 and 'FAIL ' in r.stderr,(name,r.stdout,r.stderr)
 print(name,r.returncode,(r.stdout+r.stderr).strip())
for name,body in [('real',power+entry+irq),('no-entry',power+entry.replace(' || powerEdge',' || (powerEdge && false)')+irq),('stock-reboot',power+entry+irq.replace('if (homeGuestPowerInterrupt(powerCause)) return;','if (homeGuestPowerInterrupt(powerCause) && false) return;'))]:
 f=out/(name+'.c');f.write_text(prefix+body+wrapper+main);exe=out/name
 subprocess.run(['cc','-std=c11','-O1','-g','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-sanitize-recover=all','-I'+str(root/'retail/common/include'),str(f),'-o',str(exe)],check=True)
 r=subprocess.run([str(exe)],capture_output=True,text=True);(out/(name+'.log')).write_text(r.stdout+r.stderr)
 if name=='real':assert r.returncode==0,r.stderr
 else:assert r.returncode!=0 and 'FAIL ' in r.stderr,(name,r.stdout,r.stderr)
 print(name,r.returncode,(r.stdout+r.stderr).strip())
