#!/usr/bin/env python3
"""Execute actual guest request/record routines with a reply mailbox mock."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib,subprocess,sys,tempfile
tmp=tempfile.TemporaryDirectory()   # a folder as argument keeps the files
r=pathlib.Path(__file__).resolve().parents[2];out=pathlib.Path(sys.argv[1] if len(sys.argv)>1 else tmp.name);s=(r/'universal/home_guest/runtime/hgSd.c').read_text()
def fun(name):
 import re
 m=re.search(r'^(?:static )?(?:bool |void |uint32_t |const uint8_t \*)'+name+r'\([^\n]*\)\s*\{',s,re.M);assert m,name
 i=s.index('{',m.start())+1;n=1
 while n:n+=(s[i]=='{')-(s[i]=='}');i+=1
 return s[m.start():i]
# Home's own counters, as its header has them: the enum and hgPeak().
head=(r/'universal/home_guest/include/homeGuestRuntime.h').read_text()
i=head.index('extern volatile uint32_t hgVisit[');peak=head.index('hgPeak(',i);COUNTERS=head[i:head.index('\n}',peak)+3].replace('extern volatile','static volatile',1)
code=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include "homeGuestAbi.h"
#include "common/homeSettingsStoreFormat.h"
typedef uint8_t u8;typedef uint32_t u32;
static HomeGuestSd box;static HomeGuestBoot boot;static bool present=true;
static u32 reply,resumable,s_seq,s_busy,s_settingsUnsafe;
static volatile u32 s_posted;static u32 s_postedAt,s_postedSectors;static volatile struct{u32 number;int32_t end;}s_ends[8];
static u32 armIrqLockByPsr(void){return 0;}static void armIrqUnlockByPsr(u32 s){(void)s;}
static bool postedIn(void);
#define HG_SD_BOUNCE_SECTORS 32u
static u8 s_bounce[HG_SD_BOUNCE_SECTORS*512];
static bool shortReply;
u32 __hg_sd_requests,__hg_sd_sectors,__hg_sd_bounced,__hg_sd_errors,__hg_sd_lastStatus,__hg_sd_lines;
#define REG_VCOUNT 0
static u32 __hg_vblank_count;
@COUNTERS@
static volatile HomeGuestSd*mailbox(void){return present?&box:NULL;}
static const HomeGuestBoot*hgBoot(void){return &boot;}
static void armDCacheFlush(void*p,unsigned n){(void)p;(void)n;box.rep.seq=box.req.seq;box.rep.status=reply;box.rep.sectors=shortReply?0:box.req.count;}
static void armDCacheInvalidate(void*p,unsigned n){(void)p;(void)n;}
bool hgSdBusy(void);
static void hgLeaveIfSafe(void){if(!hgSdBusy())resumable++;}
'''+ '\n'.join(fun(n) for n in ['hgSdBusy','postedIn','hgSdFinish','requestOp','hgSettingsRecord','hgSettingsRead'])+r'''
int main(void){
 u8 data[512]={0};boot.settingsRecords=256;present=false;assert(hgSettingsRecord(HGS_SD_COMMIT,0,data)==HGA_SD_IO_ERROR);assert(!resumable);
 present=true;reply=HGS_SD_UNCERTAIN;assert(hgSettingsRecord(HGS_SD_COMMIT,0,data)==reply);assert(hgSdBusy()&&!resumable);
 reply=HGA_SD_IO_ERROR;assert(hgSettingsRecord(HGS_SD_READ,0,data)==reply);assert(hgSdBusy()&&!resumable);
 reply=HGA_SD_OK;assert(requestOp(HGA_SD_READ,0,1,data));assert(hgSdBusy()&&!resumable);
 assert(hgSettingsRecord(HGS_SD_READ,0,data)==HGA_SD_OK);assert(!hgSdBusy()&&resumable==1);
 reply=HGS_SD_UNCERTAIN;assert(hgSettingsRecord(HGS_SD_READ,0,data)==reply);assert(hgSdBusy()&&resumable==1);
 reply=HGA_SD_OK;assert(hgSettingsRead(480,32)==s_bounce);assert(box.req.sector==480 && box.req.count==32);
 unsigned before=__hg_sd_requests;
 assert(!hgSettingsRead(0,0)&&!hgSettingsRead(0,33)&&!hgSettingsRead(511,2)&&!hgSettingsRead(512,1)&&!hgSettingsRead(UINT32_MAX,2));
 assert(__hg_sd_requests==before);
 shortReply=true;assert(!hgSettingsRead(0,32)&&hgSdBusy());shortReply=false;
 assert(hgSettingsRead(0,32)==s_bounce&&!hgSdBusy());
 boot.settingsRecords=0;assert(!hgSettingsRead(0,1));
 puts("PASS actual guest mailbox routines: absent mailbox fails, uncertain writes/reads latch busy, ordinary reads cannot release Resume, verified settings read clears latch");
}
'''
code=code.replace('@COUNTERS@',COUNTERS)
def build(name,text):
 p=out/(name+'.c');p.write_text(text);subprocess.run(['clang','-std=c11','-fsanitize=address,undefined','-I',str(r/'universal/include'),'-I',str(r/'universal/home_guest/include'),str(p),'-o',str(out/name)],check=True);return str(out/name)
subprocess.run([build('runtime-test',code)],check=True)
# Two breaks of the source, each must be caught.
for name,old,new in [('an uncertain settings write does not latch','s_settingsUnsafe = 1','s_settingsUnsafe = 0'),('a short settings reply passes','sd->rep.sectors != count','0')]:
 assert code.count(old)==1,(name,code.count(old))
 z=subprocess.run([build('runtime-control',code.replace(old,new))],capture_output=True);assert z.returncode,'NOT caught: '+name
 print('control:',name,'-> caught')
