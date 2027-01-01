"""The real HUD layer on the host, for the tests of its clients.

navHudLayer.cpp and navHudTick.itcm.cpp (romsel_dsimenutheme/arm9/source) are
pasted whole into a test program, behind a recorder for the only hardware they
touch: the top screen's display control, VRAM bank I's mapping, OAM, sprite
memory and the OBJ palettes. Nothing of the layer is re-implemented, so a test
that places, shows or hides a pill through it checks the code the menu runs.

The program that includes layer_source() must itself provide, before it:
  ms() with .macroMode, sys() with .i2cBricked(), dsiFeatures(),
  `volatile u32 vblankCount`, navConsoleEventTake(NavConsoleEvent &) and the
  clients' hooks hudStatusVBlank() and hudVolumeVBlank() (navHudLayer.h);
and it can then read what is on screen with the helpers in SHIM below.
"""
import pathlib
import re
import sys

sys.dont_write_bytecode = True   # no __pycache__ in the tree

ROOT = pathlib.Path(__file__).resolve().parents[2]
SRC = ROOT / "romsel_dsimenutheme/arm9/source"
INCLUDE_DIRS = [ROOT / "romsel_dsimenutheme/arm9/source", ROOT / "romsel_dsimenutheme/arm9/include", ROOT / "universal/include"]

SHIM = r'''
// ---- hud_layer_host.py: the top screen's sprite hardware, recorded ----------
#include <cstdint>
#include <cstring>
#include "navConsoleEvents.h"
// Bottom FX lifecycle is a separate client, tested by nav_fx_platform_test.
int hostFxSuspends = 0;
void navFxSuspend() { ++hostFxSuspends; }
void navFxResume() {}
// The bottom screen's drawing (graphics/draw2d.h) is a separate client too. The
// layer asks it for one thing: when the layer is suspended the effect, footer
// and SELECT sprites are hidden one by one and the bottom's sprite plane stays
// on, because the bottom screen's picture is sprites as well.
extern uint32_t REG_DISPCNT;
#ifndef HUD_LAYER_HOST_HAS_MAIN_DISPCNT   // a rig that records the main engine defines the word itself
uint32_t REG_DISPCNT = 0;
#endif
int hostLegacySpriteHides = 0;
inline void d2LegacySpritesHide() { ++hostLegacySpriteHides; }
uint32_t REG_DISPCNT_SUB = 0;
uint16_t hostOam[128 * 4];              // OAM (sub): 128 entries of 4 halfwords
uint16_t hostSpriteGfx[8192];           // bank I as sprite memory: 16 KB
uint16_t hostSpritePalette[256];        // the 16 standard OBJ palettes
int hostBankI = 0;
#define OAM_SUB hostOam
#define SPRITE_GFX_SUB hostSpriteGfx
#define SPRITE_PALETTE_SUB hostSpritePalette
enum { VRAM_I_SUB_SPRITE = 2, VRAM_I_SUB_SPRITE_EXT_PALETTE = 3 };
inline void vramSetBankI(int bank) { hostBankI = bank; }
#define DISPLAY_SPR_ACTIVE (1u << 12)
#define DISPLAY_SPRITE_ATTR_MASK ((7u << 4) | (7u << 20) | (1u << 31))
#define SpriteMapping_Bmp_1D_128 ((1u << 4) | (2u << 20) | (4u << 4) | (0u << 22) | (5u << 28) | 2u)
#ifndef HUD_LAYER_HOST_HAS_CRITICAL   // a rig with its own interrupt model defines these itself
inline int enterCriticalSection() { return 1; }
inline void leaveCriticalSection(int) {}
#endif
bool navConsoleEventTake(NavConsoleEvent &out);
int hudStatusVBlank();
bool hudVolumeVBlank();
#include "common/navHooks.h"
#include "navHudNotice.h"
#ifndef HUD_HOST_NOTICE_CLIENT
void hudNoticePrepare(uint16_t,uint16_t) {}
void hudNoticeVBlank(const HudLaneFrame &) {}
volatile bool hudNoticeAsking = false;
#endif
// What an OAM entry puts on screen (attributes as GBATEK describes them).
struct HostSprite { bool shown; int x, y, w, h, tile, palette; bool bitmap; };
inline HostSprite hostSprite(int i) {
    const uint16_t a0 = hostOam[i * 4], a1 = hostOam[i * 4 + 1], a2 = hostOam[i * 4 + 2];
    HostSprite s{};
    s.shown = !(a0 & (1u << 9)) && !(a0 & (1u << 8)) && (REG_DISPCNT_SUB & DISPLAY_SPR_ACTIVE) && hostBankI == VRAM_I_SUB_SPRITE;
    s.y = a0 & 0xFF; if (s.y >= 192) s.y -= 256;
    s.x = a1 & 0x1FF; if (s.x & 0x100) s.x -= 512;
    static const int W[3][4] = {{8, 16, 32, 64}, {16, 32, 32, 64}, {8, 8, 16, 32}}, H[3][4] = {{8, 16, 32, 64}, {8, 8, 16, 32}, {16, 32, 32, 64}};
    const int shape = a0 >> 14, size = a1 >> 14;
    s.w = shape < 3 ? W[shape][size] : 0; s.h = shape < 3 ? H[shape][size] : 0;
    s.bitmap = ((a0 >> 10) & 3) == 3;
    s.tile = a2 & 0x3FF; s.palette = a2 >> 12;
    return s;
}
// One pixel of a shown sprite (1D mapping, 128-byte units), 16-bit with bit 15
// set, or 0 where it is clear or outside the sprite.
inline uint16_t hostSpritePixel(const HostSprite &s, int px, int py) {
    if (!s.shown || px < 0 || py < 0 || px >= s.w || py >= s.h) return 0;
    if (s.bitmap) { const uint16_t c = hostSpriteGfx[s.tile * 64 + py * s.w + px]; return (c & 0x8000) ? c : 0; }
    const int tile = (py / 8) * (s.w / 8) + px / 8, row = py % 8, col = px % 8;
    const uint8_t *bytes = (const uint8_t *)hostSpriteGfx + s.tile * 128 + tile * 32 + row * 4;
    const int index = (bytes[col / 2] >> ((col & 1) * 4)) & 15;
    return index ? uint16_t(hostSpritePalette[s.palette * 16 + index] | 0x8000) : 0;
}
// The top screen's sprite layer at (x, y): the lowest OAM entry that has a pixel there.
inline uint16_t hostScreenSprite(int x, int y) {
    for (int i = 0; i < 128; ++i) {
        const HostSprite s = hostSprite(i);
        if (!s.shown) continue;
        const int px = x - s.x, py = ((y - s.y) % 256 + 256) % 256;
        if (const uint16_t c = hostSpritePixel(s, px, py)) return c;
    }
    return 0;
}
'''

# Hardware and settings headers the harness replaces; the layer's own headers
# (navHudLayerState.h, navHudPlace.h, navSpriteBudget.h, hudCore.h, navHudLayer.h,
# navConsoleEvents.h) are the real ones.
HOST_INCLUDES = {'<nds.h>', '"common/twlmenusettings.h"', '"common/systemdetails.h"', '"myDSiMode.h"', '"navInput.h"',
                 '"common/powerTapReply.h"', '"graphics/draw2d.h"'}


def layer_source():
    parts = [SHIM]
    for name in ("navHudLayer.cpp", "navHudTick.itcm.cpp"):
        text = (SRC / name).read_text()
        kept = []
        for line in text.splitlines():
            m = re.match(r"\s*#include\s+(\S+)", line)
            if m and m.group(1) in HOST_INCLUDES:
                continue
            if line.startswith("#pragma GCC target"):
                continue
            kept.append(line)
        text = "\n".join(kept)
        parts.append(f"// ---- {name} (the real file)\n{text}")
    return "\n".join(parts)


def include_flags():
    return sum((["-I", str(d)] for d in INCLUDE_DIRS), [])
