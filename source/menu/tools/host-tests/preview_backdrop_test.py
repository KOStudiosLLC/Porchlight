#!/usr/bin/env python3
"""No magenta panel or strip when the top screen is repainted from its background.

A skin's photo background (top_photo) leaves its 208x156 photo window as an
unpainted key colour (stock: magenta 0xFC1F) for the photo to cover. The menu
repaints the top screen from that background in several places, and each one
published the key:
  - leaving a running game preview with B: restoreTopScreen() repainted the
    whole screen from it, a magenta panel for ~390 ms (V59r, stock theme);
  - every page-strip redraw copies rows 172-191 from it, and the window's last
    eight rows (172-179) sit in that band: the V59r2 strip, and the strip under
    "No photo." on a fresh card's first screen.

This builds the REAL functions from ThemeTextures.cpp - shadeTopBorder,
fillTopBorderPhotoWindow, loadTopBorderBuffer, photoChanged, objectTopBorder,
drawTopBg, drawOverBoxArt, pagerOwnsStrip and drawShoulders' strip-backdrop
block - with the real photoWindow.h and navigationShade.h, on the host with
only textures and hardware commits stubbed, and checks in both colour-deband
modes:
  1. photo_window_fill: the window is padding with the photo centred on it
     (full size, small, missing, empty, oversized), a photo's own magenta
     pixels are kept, and nothing outside the window is touched;
  2. the theme background as loaded never holds the key, and follows a new
     photo, a smaller one and none (photoChanged);
  3. the V59r2 sequence with box art on: the preview gives the screen back
     (drawTopBg with the stage backdrop), B's clear finds no art (an empty
     clear), the page strip redraws twice: the screen is the stage's
     backdrop everywhere, the window stays the stage's, no key pixel;
  4. photo-only mode: the screen comes back with the photo in the window and
     the strip redraw keeps the photo's bottom rows, no key pixel;
  5. a fresh card's first screen (the photo shown, nothing on stage): the
     strip redraw keeps the photo's rows 172-179;
  6. a clear that did remove art still hands the window back to the photo;
  7. restoreTopScreen() asks for the stage backdrop exactly when box art is
     on, and both photo loaders report a new photo.
  8. a theme whose plain picture has the key in its window (Persona 4: no
     top_photo) shows padding there behind objects and with photos off.
The fixture's raw background is checked to carry the key in rows 172-179, so
the strip checks would see it if anything copied it through.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
ARM9 = ROOT / 'romsel_dsimenutheme/arm9'
SRC = ARM9 / 'source'


def function(text, signature):
    start = text.index(signature)
    begin = text.index('{', start)
    depth = 0
    for i in range(begin, len(text)):
        depth += (text[i] == '{') - (text[i] == '}')
        if depth == 0:
            return text[start:i + 1]
    raise AssertionError('Unterminated function: ' + signature)


tt = (SRC / 'graphics/ThemeTextures.cpp').read_text()
parts = [
    function(tt, 'static void shadeTopBorder(u16 *buffer)'),
    function(tt, 'static void fillTopBorderPhotoWindow()'),
    function(tt, 'static void clearPhotoWindowKey(u16 *buffer)'),
    function(tt, 'static u16 groundOf(const u16 *picture)'),
    function(tt, 'void ThemeTextures::loadTopBorderBuffer()'),
    function(tt, 'void ThemeTextures::photoChanged()'),
    function(tt, 'void ThemeTextures::loadPlainTop()'),
    function(tt, 'const u16 *ThemeTextures::objectTopBorder()'),
    function(tt, 'void ThemeTextures::drawTopBg(bool stageBackdrop)'),
    function(tt, 'void ThemeTextures::drawOverBoxArt(uint photoWidth, uint photoHeight)'),
    function(tt, 'bool pagerOwnsStrip() {'),
]
shoulders = function(tt, 'void ThemeTextures::drawShoulders(bool LShoulderActive, bool RShoulderActive, bool composingRestore)')
a = shoulders.index('const bool shadedNavigation = ')
b = shoulders.index("// THE SKIN'S KEYCAP ART")
strip = ('void ThemeTextures::stripRedraw(bool LShoulderActive, bool RShoulderActive) {\n'
         '\tconst Texture *leftTex = &keycap, *rightTex = &keycap;\n'
         + shoulders[a:b] +
         '\t(void)ink; (void)leftMask; (void)rightMask;\n}\n')

# 7. The call sites.
preview = function((SRC / 'gamePreview.cpp').read_text(), 'void restoreTopScreen(bool keepBatch = false)')
assert 'tex().drawTopBg(ms().showBoxArt != 0);' in preview, 'restoreTopScreen must ask for the stage backdrop when box art is on'
assert 'tex().drawTopBg();' not in preview, 'restoreTopScreen still repaints the bare photo background'
gfx = (SRC / 'graphics/graphics.cpp').read_text()
load = function(gfx, 'void loadPhoto(const std::string &path, const bool bufferOnly) {')
assert load.index('tex().photoChanged();') < load.index('if (!bufferOnly) photoToScreen();'), 'loadPhoto must report the new photo, buffer-only loads too'
shot = function(gfx, 'bool loadBootstrapScreenshot(FILE *file, const bool bufferOnly) {')
assert shot.index('tex().photoChanged();') > shot.index('tex().photoBuffer()[y * photoWidth + col] = val;'), \
    'loadBootstrapScreenshot must report the photo once it is in the buffer'

harness = r'''
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <vector>
#include "navigationShade.h"
#include "photoWindow.h"
#include "common/pictureGround.h"
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef unsigned uint;
#define RGB15(r,g,b) ((r)|((g)<<5)|((b)<<10))
#define BIT(n) (1u<<(n))
#define NAV_BAR_TOP 172
#define NAV_BAR_BOTTOM 191
#define TFN_BG_TOPBG "top"
#define TFN_FALLBACK_BG_TOPBG "nitro:top"
static const int SCREEN_WIDTH = 256, SCREEN_HEIGHT = 192, BG_BUFFER_PIXELCOUNT = 256 * 192;
static const u16 KEY = 0xFC1F;
static u16 *colorTable = nullptr;
static bool clockInkReady = false, nameInkReady = false; static int clockLead = -1;   // the status letters' ink, decided anew with a new picture
static bool keyedStage = false;   // a theme whose plain picture has the key in its window too (no top_photo of its own)
static void tonccpy(void *d, const void *s, size_t n) { memcpy(d, s, n); }
static void wholeCopy(void *d, const void *s, unsigned n) { memcpy(d, s, n); }
static void navLogNote(const char *) {}
struct TWLSettings { enum { EThemeDSi = 0, ETheme3DS = 1 }; };
struct Settings { int theme = 0; bool macroMode = false, showPhoto = true; int showBoxArt = 1; } settings;
Settings &ms() { return settings; }
struct Config { bool photo = true; bool renderPhoto() { return photo; }
    int shoulderLRenderY() { return 172; } int shoulderRRenderY() { return 172; } } config;
Config &tc() { return config; }

// The photo template: shaded art everywhere except its key-coloured window.
static u16 templatePixel(int x, int y) {
    if (x >= 24 && x < 232 && y >= 24 && y < 180) return KEY;
    return 0x8000 | ((x * 3 + y) & 31) | (((y / 6) & 31) << 5) | (((x / 9) & 31) << 10);
}
static u16 stagePixel(int x, int y) { if (keyedStage && x >= 24 && x < 232 && y >= 24 && y < 180) return KEY; return 0x8000 | ((x + 2 * y) & 31) << 5 | 12; }
enum class TextureType { Bmp, Png, CompressedGrf };
struct Texture {
    TextureType type() const { return TextureType::Png; } u32 texLength() const { return 256 * 192; }
    bool stage = false;
    enum class Fit { Any, Screen, Dots };
    Texture(const char *path = "", const char * = nullptr, const char * = nullptr) : Texture(path, nullptr, Fit::Any) {}
    Texture(const char *path, const char *, Fit) : stage(!strcmp(path, TFN_BG_TOPBG)) {}
    void copy(u16 *dst, bool) const { for (int y = 0; y < 192; y++) for (int x = 0; x < 256; x++) dst[y * 256 + x] = stage ? stagePixel(x, y) : templatePixel(x, y); }
    unsigned texHeight() const { return 20; }
    void drop() {}
};
static bool _topKept = false;   // the top background's one copy
static Texture keycap;
static int pagerRode = -1;
static const u8 *navigationMatte(const Texture *, int) { return nullptr; }

static u16 _bgSubBuffer[256 * 192];
static u16 _bgSubBufferB[256 * 192];
static u16 *_bgSubBuffer2 = _bgSubBuffer;
static u16 _topBorderBuffer[256 * 192];
static u16 *_photoBuffer = nullptr, *_photoBuffer2 = nullptr;
static bool topBorderBufferLoaded = false;
static std::unique_ptr<u16[]> objectBorderBuffer;
static bool objectBorderRaw = false;
static bool objectPhotoHidden = false;
static int statusBackdropLight = 155, navigationBackdropLight = 0;
static bool boxArtColorDeband = false;
uint boxArtWidth = 0, boxArtHeight = 0;
uint photoWidth = 0, photoHeight = 0;
static unsigned barBgVersion = 0;
static std::vector<Texture> _backgroundTextures;
static int restores = 0, commits = 0;

struct ThemeTextures {
    void loadTopBorderBuffer();
    static u16 packedGround[2];
    const u16 *objectTopBorder();
    void loadPlainTop();
    void photoChanged();
    void drawTopBg(bool stageBackdrop = false);
    void drawOverBoxArt(uint photoWidth, uint photoHeight);
    u16 *beginBgSubModify() { return _bgSubBuffer; }
    void commitBgSubModify() { ++commits; }
    void restoreBoxArtRectPixels(uint, uint, bool = true) { ++restores; }
    void commitArtRect(int, int) {}
    void stripRedraw(bool LShoulderActive, bool RShoulderActive);
};
u16 ThemeTextures::packedGround[2];
bool pagerOwnsStrip();
'''

tests = r'''
static int keyPixels(const u16 *b) { int n = 0; for (int i = 0; i < 256 * 192; i++) n += b[i] == KEY; return n; }
static u16 photoPixel(int x, int y) { return (x == 7 && y == 9) ? KEY : u16(0x8000 | ((x * 5 + y * 11) & 0x3FF)); }
static std::vector<u16> photo(int w, int h) { std::vector<u16> p(w * h); for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) p[y * w + x] = photoPixel(x, y); return p; }

static void checkFill() {
    std::vector<u16> buf(256 * 192);
    for (int w : {208, 100, 1}) for (int h : {156, 80, 1}) {
        for (int i = 0; i < 256 * 192; i++) buf[i] = i % 3 ? KEY : 0x1234;   // magenta outside the window stays
        std::vector<u16> p = photo(w, h);
        photo_window_fill(buf.data(), p.data(), w, h);
        const int x0 = 24 + (208 - w) / 2, y0 = 24 + (156 - h) / 2;
        for (int y = 0; y < 192; y++) for (int x = 0; x < 256; x++) {
            const u16 v = buf[y * 256 + x];
            const bool inWindow = x >= 24 && x < 232 && y >= 24 && y < 180;
            const bool inPhoto = x >= x0 && x < x0 + w && y >= y0 && y < y0 + h;
            if (!inWindow) assert(v == ((y * 256 + x) % 3 ? KEY : 0x1234));
            else if (inPhoto) assert(v == photoPixel(x - x0, y - y0));
            else assert(v == 0x8000);
        }
    }
    std::vector<u16> big = photo(209, 156);
    for (auto args : {std::make_pair((const u16 *)nullptr, 0), std::make_pair((const u16 *)big.data(), 1), std::make_pair((const u16 *)big.data(), 2)}) {
        for (auto &v : buf) v = KEY;
        const int w = args.second == 1 ? 209 : args.second == 2 ? 0 : 208;
        photo_window_fill(buf.data(), args.first, w, 156);
        for (int y = 0; y < 192; y++) for (int x = 0; x < 256; x++) {
            const bool inWindow = x >= 24 && x < 232 && y >= 24 && y < 180;
            assert(buf[y * 256 + x] == (inWindow ? 0x8000 : KEY));
        }
    }
}

static void reset(bool deband, int showBoxArt) {
    settings = Settings(); settings.showBoxArt = showBoxArt; config = Config();
    boxArtColorDeband = deband; _bgSubBuffer2 = deband ? _bgSubBufferB : _bgSubBuffer;
    topBorderBufferLoaded = false; objectBorderBuffer.reset(); objectPhotoHidden = false;
    boxArtWidth = boxArtHeight = 0; restores = commits = 0;
    _backgroundTextures.assign(1, Texture("top_photo"));
    for (auto &v : _bgSubBuffer) v = 0x7C00; for (auto &v : _bgSubBufferB) v = 0x03E0;
}

int main() {
    {   // the page's plain colour is that of the picture round the photo window, never the key's
        static u16 raw[256 * 192]; for (u16 &dot : raw) dot = KEY;
        assert(groundOf(raw) == 0);
        for (int y = 0; y < 192; ++y) for (int x = 0; x < 256; ++x) if (x < 24 || x >= 232 || y < 24 || y >= 180) raw[y * 256 + x] = 0x8000 | RGB15(3, 4, 5);
        assert(groundOf(raw) == (0x8000 | RGB15(3, 4, 5)));
        for (u16 &dot : raw) if (dot == KEY) dot = 0;   // as a .png has its window
        assert(groundOf(raw) == (0x8000 | RGB15(3, 4, 5)));
    }
    checkFill();
    // The fixture really would leak: its raw background has the key in the strip rows.
    { u16 raw[256 * 192]; Texture("top_photo").copy(raw, false); int n = 0;
      for (int y = 172; y < 180; y++) for (int x = 0; x < 256; x++) n += raw[y * 256 + x] == KEY;
      assert(n == 208 * 8); }
    ThemeTextures tex;
    // 8. A theme with the key in its plain picture: neither the objects' stage nor the menu without photos shows it;
    // the frame round the window is as the theme drew it, and a key-coloured dot outside the window stays.
    for (bool photos : {true, false}) {
        reset(false, 1); keyedStage = true; settings.showPhoto = photos; _photoBuffer = nullptr; photoWidth = photoHeight = 0;
        if (!photos) _backgroundTextures.assign(1, Texture(TFN_BG_TOPBG));
        const u16 *b = tex.objectTopBorder(); assert(keyPixels(b) == 0 && b[100 * 256 + 100] == 0x8000);
        assert(b[100 * 256 + 23] == stagePixel(23, 100) && b[100 * 256 + 232] == stagePixel(232, 100));
        tex.drawTopBg(true); assert(keyPixels(_bgSubBuffer) == 0);
        keyedStage = false;
    }
    std::vector<u16> full = photo(208, 156), small = photo(100, 80);
    for (bool deband : {false, true}) {
        // 2. The background as loaded, and as the photo changes.
        reset(deband, 1);
        _photoBuffer = full.data(); photoWidth = 208; photoHeight = 156;
        tex.loadTopBorderBuffer();
        assert(keyPixels(_topBorderBuffer) == 1);            // only the photo's own magenta pixel
        assert(_topBorderBuffer[(24 + 9) * 256 + 24 + 7] == KEY);
        _photoBuffer = small.data(); photoWidth = 100; photoHeight = 80;
        tex.photoChanged();
        assert(_topBorderBuffer[(24 + 38 + 9) * 256 + 24 + 54 + 7] == KEY && keyPixels(_topBorderBuffer) == 1);
        assert(_topBorderBuffer[30 * 256 + 30] == 0x8000);   // padding round a small photo
        _photoBuffer = nullptr; photoWidth = photoHeight = 0;
        tex.photoChanged();
        assert(keyPixels(_topBorderBuffer) == 0 && _topBorderBuffer[100 * 256 + 100] == 0x8000);
        settings.showPhoto = false;                          // photos off: the background is left as the skin drew it
        for (auto &v : _topBorderBuffer) v = 0x1111; tex.photoChanged();
        assert(_topBorderBuffer[100 * 256 + 100] == 0x1111);

        // 3. V59r2: box art on, the preview returns the screen, B's clear is empty, the strip redraws.
        reset(deband, 1);
        _photoBuffer = full.data(); photoWidth = 208; photoHeight = 156;
        tex.drawTopBg(ms().showBoxArt != 0);
        assert(objectPhotoHidden);
        for (int i = 0; i < 256 * 192; i++) {
            assert(_bgSubBuffer[i] == objectBorderBuffer[i]);   // the stage's own (shaded) backdrop, whole screen
            assert(_bgSubBuffer2[i] == _bgSubBuffer[i]);
        }
        assert(keyPixels(_bgSubBuffer) == 0);
        tex.drawOverBoxArt(208, 156);                        // boxArtWidth/Height are 0: nothing to clear
        assert(objectPhotoHidden && restores == 0);
        for (int redraw = 0; redraw < 2; redraw++) {
            tex.stripRedraw(false, redraw == 1);
            for (int y = 172; y < 192; y++) for (int x = 0; x < 256; x++) {
                assert(_bgSubBuffer[y * 256 + x] == objectBorderBuffer[y * 256 + x]);
                assert(_bgSubBuffer2[y * 256 + x] == objectBorderBuffer[y * 256 + x]);
            }
        }
        assert(keyPixels(_bgSubBuffer) == 0 && keyPixels(_bgSubBuffer2) == 0);

        // 4. Photo-only mode: the photo comes back and survives the strip.
        reset(deband, 0);
        _photoBuffer = full.data(); photoWidth = 208; photoHeight = 156;
        tex.drawTopBg(ms().showBoxArt != 0);
        assert(!objectPhotoHidden);
        for (int y = 24; y < 180; y++) for (int x = 24; x < 232; x++) assert(_bgSubBuffer[y * 256 + x] == photoPixel(x - 24, y - 24));
        tex.stripRedraw(true, true);
        for (int y = 172; y < 180; y++) for (int x = 24; x < 232; x++) {
            assert(_bgSubBuffer[y * 256 + x] == photoPixel(x - 24, y - 24));
            assert(_bgSubBuffer2[y * 256 + x] == photoPixel(x - 24, y - 24));
        }
        assert(keyPixels(_bgSubBuffer) == 1 && keyPixels(_bgSubBuffer2) == 1);   // the photo's own pixel only

        // 5. A fresh card's first screen: box art on, nothing on stage, the photo shown.
        reset(deband, 1);
        _photoBuffer = full.data(); photoWidth = 208; photoHeight = 156;
        tex.photoChanged();                                 // before the background loads: nothing to follow yet
        tex.loadTopBorderBuffer();
        for (int y = 24; y < 180; y++) for (int x = 24; x < 232; x++) _bgSubBuffer[y * 256 + x] = photoPixel(x - 24, y - 24);
        tex.stripRedraw(false, false);
        for (int y = 172; y < 180; y++) for (int x = 24; x < 232; x++) assert(_bgSubBuffer[y * 256 + x] == photoPixel(x - 24, y - 24));

        // 6. A clear that removed art gives the window back to the photo, but not while the stage has it.
        reset(deband, 1);
        objectPhotoHidden = true; boxArtWidth = 128; boxArtHeight = 115;
        tex.drawOverBoxArt(208, 156);
        assert(objectPhotoHidden && restores == 1);           // box art on: the stage keeps the window, empty
        settings.showBoxArt = 0;
        boxArtWidth = 128; boxArtHeight = 115;
        tex.drawOverBoxArt(208, 156);
        assert(!objectPhotoHidden && restores == 2);
    }
    return 0;
}
'''

with tempfile.TemporaryDirectory(prefix='preview-backdrop-') as d:
    path = Path(d)
    source = path / 'test.cpp'
    source.write_text(harness + '\n'.join(parts) + '\n' + strip + tests)
    subprocess.run(['clang++', '-std=c++17', '-O1', '-g', '-fsanitize=address,undefined',
                    '-fno-sanitize-recover=all', '-Wno-unused-variable', '-Wno-unused-function',
                    '-I' + str(ARM9 / 'include'), '-I' + str(ROOT / 'universal/include'), str(source), '-o', str(path / 'test')], check=True)
    subprocess.run([str(path / 'test')], check=True)
print('PASS: the photo window never publishes its key colour: preview return (stage and photo-only), '
      'empty clears, page-strip redraws, fresh first screen, photo changes; both deband modes (ASan/UBSan)')
