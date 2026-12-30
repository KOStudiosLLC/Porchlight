"""Exercise the supervisor's sound policy with simulated registers and no kit."""
from pathlib import Path
import subprocess
import tempfile

source = Path(__file__).resolve().parents[1] / 'retail/homesupervisor/source'
code = (source / 'sv_music.h').read_text()
# Stand in for address remapping, WRAM and the DSP. Keep admission, startup,
# timeout, cursor check and unwind code from the actual supervisor.
body = code[code.index('// Observation is unconditional'):]
trace = code[code.index('enum { MT_CODE_FOUND'):]; trace = trace[:trace.index('musicTest[MT_COUNT];')] + 'musicTest[MT_COUNT];\n'
theirs = code[code.index('#ifdef HSV_KEPT\n#define MUSIC_THEIRS'):]; theirs = theirs[:theirs.index('#endif\n') + 7]
body = '#define HW_ONCE\n' + theirs + trace + body
prefix = r'''
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
typedef struct {uint32_t scfgClk, cp15Game[15], clockFlags, lastSeq;} HsvState;
typedef struct {uint32_t flags, reserved[5];} HomeGuestBoot;
typedef struct {struct {uint32_t pad[4],phase,seq;} a7,a9,romAns;} HsvLink;
static HsvLink shared;
static HsvLink *hsvLink(void) {return &shared;}
#define UNCACHED(x) ((uintptr_t)&shared)
#define HGA_BOOT_CLOCK_133 1
#define HSV_A7_SERVING 2
#define HGA_BOOT_MUSIC 4
#define R_SCFG_CLK 4
#define R_SCFG_EXT 8
#define R_IF 12
#define R_VCOUNT 16
#define MUSIC_IRQ (1u<<24)
static uint32_t regs[32];
#define REG32(a) regs[((a)&127)/4]
#define REG16(a) REG32(a)
static unsigned linesSince(unsigned start) {return ++REG16(R_VCOUNT)-start;}
static uint16_t MUSIC_RESET, MUSIC_B, MUSIC_C, port[64];
#define MUSIC_PORT(x) port[x]
static struct {uint32_t ext,pending,reset;} musicBackup;
static int saved, writes, freeze, hits, drop, noack;
static uint16_t requested[5];
static int forgets;   /* the memory does not read back as written */
static bool musicMemory(bool save) { assert(save!=saved); saved=save; return !(save && forgets); }
static uint32_t musicWrite(int a,void *b,int c) { return freeze ? 23 : ++hits; }
static void hsvDcCleanLine(void *p) {
    if(shared.a9.pad[0]&&!noack) {
        shared.romAns.pad[2]=shared.a9.pad[0];
        shared.romAns.pad[3]=1;
    }
}
#if HOME_DSP_CLOCK
static void clockSet(uint16_t word) {
    assert(!saved && writes<4);
    requested[writes++]=word;
    if (writes!=drop) REG16(R_SCFG_CLK)=word;
}
#endif
'''
tests = r'''
static HsvState s;
static HomeGuestBoot b;
static void setup(void) {
    memset(&s,0,sizeof s); memset(&b,0,sizeof b); memset(&shared,0,sizeof shared);
    memset(requested,0,sizeof requested);
    assert(!saved);
    freeze=hits=drop=writes=noack=0;
    s.scfgClk=REG16(R_SCFG_CLK)=0x81; REG32(R_SCFG_EXT)=0x8301c000;
    REG32(0x44)=REG32(0x4c)=0x9094989c; REG32(0x48)=REG32(0x50)=0x8084888c;
    REG32(0x58)=0x07c03740; REG32(0x5c)=0x07403700; REG32(0x60)=15;
    MUSIC_RESET=0; s.cp15Game[0]=1u<<18; s.cp15Game[14]=0x027e000a;
    s.clockFlags=HGA_BOOT_CLOCK_133;
    shared.romAns.pad[0]=shared.a7.seq=s.lastSeq=42;
    shared.a7.phase=HSV_A7_SERVING;
}
static bool start(void) { musicMeasure(&s); return musicOpen(&s,&b); }
static void quiet(void) {
    assert(!start() && !b.flags && !saved && !writes && !hits);
}
int main(void) {
    for (int i=0;i<6;i++) {
        setup(); REG32(0x44+i*4+(i>=4?4:0))^=1; quiet();
        assert(musicLog[MC_GATES]==(4u|(32u<<i)));
    }
    setup(); REG32(R_SCFG_EXT)&=~0x80000000u; quiet();
    setup(); REG32(R_SCFG_EXT)|=1<<18; quiet();
    setup(); REG32(0x60)|=0x100; quiet();
    setup(); REG32(0x60)|=0x10000; quiet();
    setup(); MUSIC_RESET=1; quiet();
    setup(); s.cp15Game[14]=0x0370000a; quiet();
    setup(); shared.romAns.pad[0]=41; quiet();
    setup(); s.cp15Game[0]=0; quiet();
    setup(); s.clockFlags=0; quiet();
    setup(); REG16(R_SCFG_CLK)=0x187; forgets=1; assert(!start() && !b.flags && !saved && !hits); forgets=0;
    setup(); shared.a7.seq=41; quiet();
    setup(); shared.a7.phase=0; quiet();
    setup(); REG16(R_SCFG_CLK)=0x187; assert(start() && b.flags); musicClose();
    assert(!writes && !saved && REG16(R_SCFG_CLK)==0x187);
    // The core reset hold observes and never refuses: a flag that clears at
    // once records nothing, a flag that never clears is recorded and Home
    // still gets its writer.
    assert(!musicResetLog && port[8]==1);
    setup(); REG16(R_SCFG_CLK)=0x187; port[12]=4; assert(start() && b.flags);
    assert((musicResetLog&MUSIC_RESET_STILL_SET) && !(musicResetLog&MUSIC_RESET_NO_HOLD));
    assert((musicResetLog>>16)==4 && (musicResetLog&0xfffu)>=50);
    musicClose(); port[12]=0;
    assert(!writes && !saved && REG16(R_SCFG_CLK)==0x187);
#if HOME_DSP_CLOCK
    for (int i=0;i<5;i++) {
        setup(); drop=i==1?1:i==2?2:0; freeze=i==3; noack=i==4;
        bool open=start();
        assert(open==(i==0||i==2));
        if(open) {
            assert(b.flags && REG16(R_SCFG_CLK)==0x83 && hits>=2);
            musicClose();
        } else assert(!b.flags);
        assert(writes==(i==2?3:2) && requested[0]==0x83 && requested[1]==0x81);
        assert(!saved && musicLog[MC_AFTER]==0x81 && REG16(R_SCFG_CLK)==0x81);
        assert(REG32(R_SCFG_EXT)==0x8301c000 && !shared.a9.pad[0]);
    }
#else
    setup(); quiet(); assert(musicStatus==8);
#endif
    printf("PASS simulated registers, clock policy %d\n",HOME_DSP_CLOCK);
}
'''
with tempfile.TemporaryDirectory() as temp:
    exe = Path(temp) / 'policy'
    for mode in [0, 1]:
        flags = ['-DHOME_DSP_CLOCK=1'] if mode else []
        subprocess.run(['clang','-x','c','-std=c11','-Wall','-Werror','-Wno-pointer-to-int-cast',
                        '-fsanitize=address,undefined',*flags,'-','-o',exe],
                       input=(prefix+body+tests).encode(),check=True)
        subprocess.run([exe], check=True)
