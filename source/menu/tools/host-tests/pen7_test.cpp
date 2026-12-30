// hgPen7.c, the pen's reader for the second processor, before a chip with both faces. pen7_test.py puts the shipped routine in its place below.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
static uint32_t word; static unsigned line = 200, extkey = 0x40;
static struct Chip {
    bool dsi = true, dead = false, noise = false; int x = 0, y = 0; bool down = false;            // the pen, as the chip gives it (12 bits)
    unsigned cnt = 0x8002, data = 0, pos = 0, index = 0, page = 0, left = 0, asked = 0, wrong = 0;
    uint8_t get(unsigned p, unsigned r) const {
        if (!r) return uint8_t(p);
        if (p == 3) return r == 9 ? (down ? 0x80 : 0x40) : r == 14 ? (down ? 0xAC : 0xAD) : 0;
        if (p == 0xFC && r <= 20) { const int v = down ? (r <= 10 ? x : y) : 0x7000; return uint8_t(r & 1 ? v >> 8 : v); }
        return 0;
    }
    void write(unsigned v) {
        if (dead) { cnt |= 0x80; return; }
        if ((cnt & 0x8300) != 0x8200) { ++wrong; return; }
        if (dsi) {
            if (!pos) { index = v; if (noise) data = unsigned(std::rand()) & 0xFF; }                // (else the last answer once more)
            else { if (index & 1) data = get(page, index >> 1); else if (index >> 1) ++wrong; else page = v; index += 2; }      // no register but the page is ever written
            ++pos; if (!(cnt & 0x800)) pos = 0;
        } else {
            data = pos == 1 ? left >> 5 & 0xFF : pos == 2 ? left << 3 & 0xFF : 0;
            if (v & 0x80) { pos = 1; ++asked; left = (v & 0x70) == 0x10 ? unsigned(y) : (v & 0x70) == 0x50 ? unsigned(x) : 0xFFF; } else ++pos;
            if (!(cnt & 0x800)) pos = 0;
        }
    }
} chip;
struct Reg { uint32_t a;
    operator uint16_t() const { return uint16_t(a == 0x040001C0 ? chip.cnt : a == 0x040001C2 ? chip.data : a == 0x04000006 ? line : extkey); }
    const Reg &operator=(uint16_t v) const { if (a == 0x040001C0) chip.cnt = v; else if (a == 0x040001C2) chip.write(v); else ++chip.wrong; return *this; } };
@ROUTINE@
static int bad;
static uint32_t look(bool down, int x, int y) {      // one picture: its first half, then the pen is read
    chip.down = down; chip.x = x; chip.y = y; extkey = down && !chip.dsi ? 0 : 0x40; line = 10; hgPen7(0); line = 140; hgPen7(0); const uint32_t w = word; hgPen7(0);
    if (word != w) { ++bad; std::printf("WRONG: read twice in one picture\n"); }
    return w;
}
#define NEED(what) do { if (!(what)) { ++bad; std::printf("WRONG (%s, line %d): %s, word %08X\n", name, __LINE__, #what, unsigned(word)); } } while (0)
static bool at(uint32_t w, int x, int y) { return w & HGA_PEN_DOWN && std::abs(int(w & 0xFFF) - x) < 2 && std::abs(int(w >> 12 & 0xFFF) - y) < 2; }
static void face(const char *name, bool dsi, bool noise, unsigned page, unsigned left) {
    chip = Chip(); chip.dsi = dsi; chip.noise = noise; chip.page = page; chip.left = left; word = 0;
    for (int n = 0; n < 3; ++n) { const uint32_t w = look(false, 0, 0); NEED(!(w & (HGA_PEN_DOWN | 3))); }
    for (int n = 0; n < 40; ++n) { const int x = 200 + n * 90, y = 3800 - n * 85; NEED(at(look(true, x, y), x, y)); }
    { const uint32_t w = look(false, 0, 0); NEED(!(w & (HGA_PEN_DOWN | 3))); }
    NEED(chip.cnt == 0x8002 && !chip.wrong && (!dsi || (chip.page == page && !chip.asked)));       // the bus and the page as they were
}
int main() {
    for (unsigned page : {0u, 1u, 3u, 0xFCu, 4u, 0xFFu}) { face("DSi, the last answer again", true, false, page, 0); face("DSi, noise", true, true, page, 0); }
    for (unsigned left : {0u, 0xFFFu, 0x20u, 0x60u, 0x7Fu, 0x3Fu}) face("older", false, false, 0, left);
    { const char *name = "bus open"; chip = Chip(); chip.cnt = 0x8A00; word = 0; NEED((look(true, 900, 900) & 0x40000003) == HGA_PEN_NO_BUS); NEED(chip.cnt == 0x8A00 && !chip.pos); }
    { const char *name = "dead bus"; chip = Chip(); chip.dead = true; word = 0; NEED((look(true, 900, 900) & 0x40000003) == HGA_PEN_NO_FACE); }
    std::printf("the pen's reader: %d wrong\n", bad); return bad != 0;
}
