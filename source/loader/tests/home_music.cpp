// Compile against the harness's copy of Teakra and run (from dsi/, E = the emulator build's folder):
//   clang++ -std=c++20 -O1 -I$E/src/src/teakra/include -I$E/src/src product/loader/tests/home_music.cpp \
//     $E/src/src/Savestate.cpp $E/build/melon/src/teakra/src/libteakra.a -o <new folder>/home_music && <new folder>/home_music
// Exercises the exact program embedded in the supervisor (player r): its start (16 words of zero before the ring),
// every ring sample once on both outputs and in order, each cleared after it was played, and silence once the
// producer stops. Teakra has no stop after 65,551 words and takes any port start: the console proof of this
// program is Sound Probe 4 (dsi/sound/DESIGN.md section 14), not this test.
#include <teakra/teakra.h>
#include <teakra/disassembler.h>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include "Platform.h"
void melonDS::Platform::Log(melonDS::Platform::LogLevel, char const* msg, ...) { fputs(msg,stderr); }
#include "../retail/homesupervisor/source/sv_music_program.h"
static uint16_t mem[0x40000];
static void fail(const char *what, unsigned i, unsigned a, unsigned b) {
    printf("FAIL %s at output pair %u: %04x, expected %04x\n", what, i, a, b);
    exit(1);
}
int main(int argc, char **) {
    Teakra::Teakra dsp;
    dsp.SetSharedMemoryCallback({[](uint32_t a) {
        if (!(a < 2*sizeof(musicProgram) || (a>=0x40000 && a<0x44000))) fail("read outside the program and the ring", 0, a, 0);
        return mem[a/2];
    }, [](uint32_t a,uint16_t v) {
        if (!(a < 2*sizeof(musicProgram) || (a>=0x40000 && a<0x44000))) fail("write outside the program and the ring", 0, a, v);
        mem[a/2]=v;
    }});
    dsp.Reset();
    for(unsigned i=0;i<std::size(musicProgram);i++) dsp.ProgramWrite(i,musicProgram[i]);
    if (argc > 1) for(unsigned i=0;i<std::size(musicProgram);i++) {
        auto op=musicProgram[i];
        printf("%3d %s\n",i,Teakra::Disassembler::Do(op,i+1<std::size(musicProgram) ? musicProgram[i+1] : 0).c_str());
        i+=Teakra::Disassembler::NeedExpansion(op);
    }
    auto expected=[](unsigned i) {return uint16_t(i*379+73);};
    for(unsigned i=0;i<8192;i++) dsp.DataWrite(i,expected(i));
    // The start: pairs until the first ring sample. The player writes 16 words of zero first (8 pairs).
    unsigned lead=0;
    int16_t sample[2];
    for(;;) {
        dsp.Run(256); dsp.SampleClock(sample,0);
        if (uint16_t(sample[0])==expected(0) && uint16_t(sample[1])==expected(0)) break;
        if (sample[0] || sample[1]) fail("a start pair is not silence", lead, uint16_t(sample[0]), 0);
        if (++lead>4096) fail("the ring never started", lead, 0, expected(0));
    }
    if (lead<8) fail("fewer than the 16 words of zero before the ring", lead, lead, 8);
    // Three rounds of the ring in order, the producer two rounds behind the player's clearing; then silence.
    for(unsigned i=0;i<8192*4;i++){
        if (i) { dsp.Run(256); dsp.SampleClock(sample,0); }
        // The player's start writes its 16 words of zero while stepping through the ring's last 16 cells, which
        // clears them: a ring filled before the start plays silence there in its first round. (The supervisor
        // clears the ring before the start and the feeder begins behind the play position, so nothing is lost.)
        const uint16_t want = (i>=8176 && i<8192) || i>=8192*3 ? 0 : expected(i);
        for(int j=0;j<2;j++) if (uint16_t(sample[j]) != want) fail(j ? "right" : "left", i, uint16_t(sample[j]), want);
        // The player takes 8 samples at a time and clears each as it takes it: when the last pair of a block of
        // 8 has come out, the whole block is clear in the ring. The producer then writes the round after next.
        if ((i%8)==7) for (unsigned k=i-7;k<=i;k++) {
            if (dsp.DataRead(k%8192)!=0) fail("a played sample was not cleared", k, dsp.DataRead(k%8192), 0);
            if (i<8192*2) dsp.DataWrite(k%8192,expected(k+8192));
        }
    }
    printf("PASS start of %u silent pairs, 24560 ring samples in order on both outputs (the 16 cells the start clears play as silence), each cleared after playing, "
           "8192 silent pairs after the producer stopped\n", lead);
    return 0;
}
