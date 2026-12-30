/*
    dsclip-record: plays one DS game file without a window and hands its pictures and sound to dsclip.py.
    Needs only the game file: melonDS brings a free start-up program and makes the console's settings itself.

    dsclip-record GAME.nds BUFFER    commands on stdin, one a line; short answers on stdout; pictures and sound in the file BUFFER,
                                     which is written again from its start by every run (all numbers little-endian)
      run KEYS X Y FRAMES EVERY   KEYS: hex, a set bit is a held key (A B SELECT START RIGHT LEFT UP DOWN R L X Y);
                                  X -1: pen up. In BUFFER, for each EVERYth frame: for the top and then the bottom screen
                                  24 bytes, one bit for each of the 192 lines that changed since the picture before, and
                                  those lines (256 u16, red in the low five bits); then 64 bytes, see Info below. After the
                                  last picture the stereo s16 samples at 48000 Hz. Answer: u32 bytes in BUFFER, u32 samples.
      save N | load N             keep or restore the whole console in slot N (0 to 63). Answer: one byte, 1 = done.
      quit
    Licensed GPL-3.0-or-later, like the melonDS core it links against.
*/
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#include <shellapi.h>
#endif
#include "platform_headless.h"
#include "Args.h"
#include "GPU.h"
#include "NDS.h"
#include "NDSCart.h"
#include "RTC.h"
#include "SPU.h"
#include "Savestate.h"
using namespace melonDS;

// What the console was drawing: 3D shapes, sprites that are switched on, and how far each background is scrolled.
struct Info { u16 polygons, sprites[2], power; u32 display[2]; u16 scroll[2][8]; u32 spritesum, spare[3]; };
static_assert(sizeof(Info) == 64);
static Info look(NDS& n)
{
    Info v{}; v.polygons = (u16)n.GPU.GPU3D.RenderNumPolygons; v.power = n.PowerControl9; v.spritesum = 2166136261u;
    const GPU2D::Unit* u[2] = {&n.GPU.GPU2D_A, &n.GPU.GPU2D_B};
    for (int e = 0; e < 2; e++)
    {
        v.display[e] = u[e]->DispCnt;
        for (int b = 0; b < 4; b++) { v.scroll[e][b * 2] = u[e]->BGXPos[b]; v.scroll[e][b * 2 + 1] = u[e]->BGYPos[b]; }
        for (int i = 0; i < 128; i++)
        {
            const u16* a = (const u16*)&n.GPU.OAM[e * 1024 + i * 8];
            if ((a[0] & 0x300) == 0x200 || (a[0] & 255) == 192) continue;      // switched off, or parked under the screen
            v.sprites[e]++; for (int k = 0; k < 3; k++) v.spritesum = (v.spritesum ^ a[k]) * 16777619u;
        }
    }
    return v;
}
struct Hooks : emurig::PlatformHooks
{
    void OnStop(int) override {}
    void WriteNDSSave(const u8*, u32) override {}                 // the game's own save stays in memory: nothing is written
    void WriteFirmware(const u8*, u32, u32, u32) override {}
};
static int fail(const std::string& s) { fprintf(stderr, "dsclip-record: %s\n", s.c_str()); return 1; }
static bool put(const void* p, size_t n) { return fwrite(p, 1, n, stdout) == n; }

// Windows hands a program its file names in the old local alphabet; the wide ones hold every name.
static FILE* open_arg(int n, char** argv, const char* mode)
{
#ifdef _WIN32
    int c = 0; wchar_t** w = CommandLineToArgvW(GetCommandLineW(), &c); if (!w || n >= c) return nullptr;
    FILE* f = _wfopen(w[n], mode[0] == 'r' ? L"rb" : L"wb"); LocalFree(w); return f;
#else
    return fopen(argv[n], mode);
#endif
}

int main(int argc, char** argv)
{
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY); _setmode(_fileno(stdout), _O_BINARY);      // the answers are numbers, not text
#endif
    if (argc != 3) return fail("usage: dsclip-record GAME.nds BUFFER");
    FILE* out = open_arg(2, argv, "wb");
    if (!out) return fail(std::string("cannot write ") + argv[2]);
    FILE* f = open_arg(1, argv, "rb");
    if (!f) return fail(std::string("cannot open ") + argv[1]);
    fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
    if (len < 0x200 || len > 512L * 1024 * 1024) { fclose(f); return fail("not a DS game file"); }
    auto rom = std::make_unique<u8[]>(len);
    bool whole = fread(rom.get(), 1, len, f) == (size_t)len; fclose(f);
    if (!whole) return fail("could not read the whole game file");

    Hooks hooks; emurig::g_hooks = &hooks; emurig::g_logLevel = 3;
    NDSArgs args; args.JIT = std::nullopt; args.OutputSampleRate = 48000;
    auto nds = std::make_unique<NDS>(std::move(args), &hooks);
    auto cart = NDSCart::ParseROM(std::move(rom), (u32)len, &hooks, NDSCart::NDSCartArgs{std::nullopt, nullptr, 0});
    if (!cart) return fail("not a DS game file");
    nds->SetNDSCart(std::move(cart));
    nds->Reset();
    nds->SetupDirectBoot(std::string("game.nds"));
    nds->RTC.SetDateTime(2026, 9, 22, 12, 0, 0);                  // fixed clock: the same commands give the same clip
    nds->Start();

    std::vector<u8> slot[64]; std::vector<u16> pic(256 * 192 * 2), last(256 * 192 * 2, 0xFFFF); std::vector<u8> all; std::vector<s16> snd, buf; char line[256];
    while (fgets(line, sizeof line, stdin))
    {
        unsigned keys; int x, y, frames, every, n;
        if (sscanf(line, "run %x %d %d %d %d", &keys, &x, &y, &frames, &every) == 5)
        {
            if (frames < 1 || frames > 36000 || every < 1 || x > 255 || (x >= 0 && (y < 0 || y > 191))) return fail(std::string("bad command: ") + line);
            snd.clear(); all.clear();
            for (int i = 0; i < frames; i++)
            {
                nds->SetKeyMask(~keys & 0xFFF);
                if (x >= 0) nds->TouchScreen((u16)x, (u16)y); else nds->ReleaseScreen();
                nds->RunFrame(); emurig::g_frame++;
                int have = nds->SPU.GetOutputSize();
                if (have > 0)
                {
                    buf.resize((size_t)have * 2); int got = nds->SPU.ReadOutput(buf.data(), have);
                    snd.insert(snd.end(), buf.begin(), buf.begin() + (size_t)got * 2);
                }
                if (i % every) continue;
                for (int s = 0; s < 2; s++)
                {
                    const u32* p = nds->GPU.Framebuffer[nds->GPU.FrontBuffer][s].get();
                    for (int k = 0; k < 256 * 192; k++)
                        pic[(size_t)s * 256 * 192 + k] = (u16)((p[k] >> 19 & 31) | (p[k] >> 11 & 31) << 5 | (p[k] >> 3 & 31) << 10);
                }
                Info v = look(*nds);
                for (int s = 0; s < 2; s++)
                {
                    size_t m = all.size(); all.resize(m + 24, 0);
                    for (int y = 0; y < 192; y++)
                    {
                        const u16* a = &pic[((size_t)s * 192 + y) * 256]; u16* b = &last[((size_t)s * 192 + y) * 256];
                        if (!memcmp(a, b, 512)) continue;
                        all[m + y / 8] |= 1 << (y & 7); memcpy(b, a, 512); all.insert(all.end(), (const u8*)a, (const u8*)a + 512);
                    }
                }
                all.insert(all.end(), (const u8*)&v, (const u8*)&v + sizeof v);
            }
            all.insert(all.end(), (const u8*)snd.data(), (const u8*)(snd.data() + snd.size()));
            rewind(out);
            if (fwrite(all.data(), 1, all.size(), out) != all.size() || fflush(out)) return fail(std::string("cannot write ") + argv[2]);
            u32 answer[2] = {(u32)all.size(), (u32)(snd.size() / 2)};
            if (!put(answer, 8)) return fail("output closed");
        }
        else if (sscanf(line, "save %d", &n) == 1 && n >= 0 && n < 64)
        {
            Savestate st; u8 ok = nds->DoSavestate(&st) && !st.Error;
            if (ok) { slot[n].assign((u8*)st.Buffer(), (u8*)st.Buffer() + st.Length()); }
            put(&ok, 1);
        }
        else if (sscanf(line, "load %d", &n) == 1 && n >= 0 && n < 64)
        {
            u8 ok = 0;
            if (!slot[n].empty()) { Savestate st(slot[n].data(), (u32)slot[n].size(), false); ok = nds->DoSavestate(&st) && !st.Error; }
            put(&ok, 1);
        }
        else if (!strncmp(line, "quit", 4)) break;
        else return fail(std::string("bad command: ") + line);
        fflush(stdout);
    }
    fflush(stdout);
    return 0;
}
