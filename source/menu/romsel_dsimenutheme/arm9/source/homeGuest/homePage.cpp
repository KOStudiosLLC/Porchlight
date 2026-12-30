#ifdef HOME_GUEST_HW
#include "navFolderPop.h" // case raster declares rgb() before libnds defines its rgb type
#include "homePage.h"
#include <string>
#include "navInput.h"
#include "navArbiterWiring.h"
#include "homeRoom.h"
#include "common/homeSettingsStore.h"
#include "gamePreview.h"
#include "navRing.h"
#include "navHudLayer.h"
#include "navSpriteBudget.h"
#include "menuHome.h"
#include "homeGuestRuntime.h"
#include "graphics/topSprites.h"
#include "graphics/FontGraphic.h"
#include "graphics/ThemeTextures.h"
#include "graphics/graphics.h"
#include "pagePaper.h"
#include "common/twlmenusettings.h"
#include <calico/arm/common.h>
#include <cstdlib>
#include <cstdio>
#include <new>

void homeSoundService();
bool menuHomeLidShut();
void menuHomeLidSleep();
void homeSoundLidPause();
void homeSoundLidResume();
bool homeSoundLidSilent();
extern FontGraphic *smallFont, *largeFont;
extern bool fadeType, fadeSleep, controlTopBright;
extern int screenBrightness;
void SetBrightness(u8 screen, s8 bright);
extern bool fontFromTheme;
extern bool fileExists(const char *);

// Two loaded pieces use these (Settings and the pages of wide tiles), and neither may reach into the other: so they stay in the program.
template void std::u16string::reserve(std::size_t);
template std::u16string &std::u16string::append(const char16_t *, std::size_t);

namespace HomePage {
volatile bool visible;
const Over *volatile over;
static bool resetInput, held;   // held: Home's vertical blank keeps the screens black
static constexpr uintptr_t Blocks[] = {0x06420000u, TopBlocks};
static constexpr unsigned Bytes = 256 * 192 * 2;
static_assert(TopFirstOam + TopOams == 128);
static_assert(Bytes == HomePageRoom::Surface && Bytes <= HomeRoom::Bytes, "room for the lower picture");

static inline volatile u16 &brightness(unsigned i) {
    return *reinterpret_cast<volatile u16 *>(i ? HGA_MASTER_BRIGHT_B : HGA_MASTER_BRIGHT_A);
}
static inline void dark(int amount) {
    brightness(0) = brightness(1) = amount ? 0x8000 | amount : 0;
}
static bool topFades;
void dark() {
    visible = true;                      // the vertical blank leaves the brightness alone
    for (int i = 1; i <= 8; ++i) { tick(); dark(i * 2); }
    topFades = controlTopBright;
    controlTopBright = fadeSleep = held = true;
    fadeType = false; screenBrightness = 31;
    visible = false;
}
// Home's own word for the upper screen is written only while that one fades: it must not stay black.
static void given() { fadeSleep = held = false; controlTopBright = topFades; }
static void lit() { SetBrightness(0, 0); SetBrightness(1, 0); given(); }
void light() {
    if (!held) return;
    for (fadeType = true; screenBrightness; ) { swiWaitForVBlank(); homeSoundService(); }
    lit();
}
void blank() { if (const Over *const o = over) o->blank(); }
bool black() { return (brightness(1) & 31) >= 16; }
void tick() {
    homeSoundService();
    // An uncertain commit must be fenced even if the user goes Back to
    // the choices. A successful read is the service's proof that it is idle.
    if (hgSdBusy()) homeSettingsCanLeave();
    swiWaitForVBlank();
    if (homeMenuLeaving()) {
        // POWER in a modal page follows Home's existing forced-resume path.
        // Stop writing screens immediately and leave the request to the guest.
        for (;;) {
            // Reads are synchronous on this thread. If a settings write
            // had no certain answer, first ask the service whether it is idle.
            if (homeSettingsCanLeave()) hgLeaveIfSafe();
            swiWaitForVBlank();
        }
    }
    if (menuHomeLidShut()) {
        const u16 a = brightness(0), b = brightness(1);
        navInputLidClose();
        homeSoundLidPause();
        if (over) over->lid(true);
        dark(16);
        for (unsigned n = 0; n < 60 && !homeSoundLidSilent(); ++n) swiWaitForVBlank();
        menuHomeLidSleep();
        homeSoundLidResume();
        navInputLidWake();
        resetInput = true;
        swiWaitForVBlank();
        brightness(0) = a; brightness(1) = b;
        if (over) over->lid(false);
    }
}
Input read() {
    tick();
    const Input event = sample(resetInput);
    resetInput = false;
    return event;
}
static inline u16 *destination(bool top, unsigned y) {
    return reinterpret_cast<u16 *>(Blocks[top] + (y >> 6) * 0x8000 + (y & 63) * 128);
}
__attribute__((target("arm"),optimize("O3")))
void Screen::row(bool top, unsigned y, const u8 *src, const u16 *pal) {
    if (!open || y >= 192) return;
    u16 *dst = destination(top, y);
    for (int i = 0; i < 4; ++i, dst += 4096, src += 64) {
        for (int x = 0; x < 64; x += 2)
            reinterpret_cast<u32 *>(dst)[x / 2] = pal[src[x]] | (u32(pal[src[x+1]]) << 16) | 0x80008000u;
    }
}
void Screen::row(bool top, unsigned y, const u16 *pixels) {
    if (!open || y >= 192) return;
    u16 *dst = destination(top, y);
    for (int i = 0; i < 4; ++i) armCopyMem32(dst + 4096 * i, pixels + 64 * i, 128);
}
void Screen::slide(bool top, unsigned from, unsigned end, int by) {
    const unsigned step = by < 0 ? -by : by;
    if (!open || end > 192 || from >= end || (from >> 6) != ((end - 1) >> 6) || step >= end - from) return;
    u8 *at = reinterpret_cast<u8 *>(destination(top, from));
    for (int i = 0; i < 4; ++i, at += 8192) {
        if (by > 0) armCopyMem32(at, at + step * 128, (end - from - step) * 128);
        else for (unsigned y = end - from - step; y--;) armCopyMem32(at + (y + step) * 128, at + y * 128, 128);
    }
}

static inline volatile u16 *entries(unsigned i) { return i ? OAM_SUB : OAM; }
static inline volatile u16 &ground(unsigned i) { return *(i ? BG_PALETTE_SUB : BG_PALETTE); }
// part: 0 only the first colour ... 16 only the picture. A bitmap sprite has a blend of its own.
static inline u16 part15(u16 word, int part) { return (word & 0xfff) | (part ? part - 1 : 0) << 12; }
void Screen::page(int part) {
    for (unsigned i = 0; i < 2; ++i)
        for (int j = TopFirstOam; j < 128; ++j) entries(i)[4 * j + 2] = part15(entries(i)[4 * j + 2], part);
}
void Screen::home(int part) {
    for (unsigned i = 0; i < 2; ++i) {
        (i ? REG_BLDALPHA_SUB : REG_BLDALPHA) = part | (16 - part) << 8;
        for (int j = 0; j < 128; ++j)
            if ((table[i][4 * j] & 0xc00) == 0xc00 && table[i][4 * j + 2] >> 12 == 15) entries(i)[4 * j + 2] = part15(table[i][4 * j + 2], part);
    }
}
void Screen::fade(bool in) {
    for (int i = 1; i <= 8; ++i) { tick(); page(in ? i * 2 : 16 - i * 2); }
}
void Screen::leave() {
    // Nothing of the first colour shows yet: Home's ground can take its place at once.
    u16 two[2] = {0, 0};                                        // upper, lower
    if (stayDark || !tex().ground(two)) two[0] = two[1] = 0;
    swiWaitForVBlank();
    ground(0) = two[1] & 0x7fff; ground(1) = two[0] & 0x7fff;
    fade(false);
}
Fonts::Plain::Plain() { FontGraphic::plain = true; }
Fonts::Plain::~Plain() { FontGraphic::plain = false; }
void Fonts::drop() {
    if (own) { if (large != small) delete large; delete small; }
    own = false; small = smallFont; large = largeFont;
}
// The programs' own order (settings, manual: graphics/fontHandler.cpp). True: the chosen font has this size.
static bool fontFile(char (&path)[320], const char *size) {
    for (int i = 0; i < 3; ++i) {
        snprintf(path, sizeof path, "sd:/_nds/TWiLightMenu/extras/fonts/%s/%s%s.nftr",
                 i < 2 ? ms().font.c_str() : "Default", size, i == 1 ? "" : "-dsi");
        if (fileExists(path)) return i < 2;
    }
    snprintf(path, sizeof path, "nitro:/graphics/font/%s.nftr", size);
    return false;
}
bool Fonts::load(bool both, unsigned later) {
    drop();
    char path[320];
    const bool chosen = fontFile(path, "small");
    if (!fontFromTheme && chosen) return small && large;
    own = true;
    large = small = new (std::nothrow) FontGraphic(path, true, false);
    // A font of one size serves for both.
    if (both && (fontFile(path, "large") || !chosen)) large = new (std::nothrow) FontGraphic(path, true, false);
    if (!small || !large || !small->whole() || !large->whole() || !HomePageRoom::fits(later, true, mallinfo().fordblks,
            [](const uint32_t *sizes, uint32_t count) { return hgHeapPlanFits(sizes, count, nullptr); })) drop();
    return small && large;
}
static bool available() {
    return !visible && !homeMenuLeaving() && !homeMenuStayed() && !homeMenuPreparing() &&
        !topSpritesHeld() && hgBoot() && (hgBoot()->flags & HGA_BOOT_HARDWARE) && !hgSdBusy();
}
bool Screen::reserve(unsigned bytes) {
    if (open || saved || !available()) return false;
    // The upper screen has its own held copy. The release also restores
    // the source of the fine photo. Only the lower one needs extra room.
    u32 capacity;
    if (HomeRoom::room && HomeRoom::kept && gamePreviewGiveRoom() &&
        (saved = static_cast<u16 *>(HomeRoom::take(HomeRoom::Page)))) loan = true;
    else if ((saved = reinterpret_cast<u16 *>(navRingBorrowArt(Bytes, &capacity)))) art = true;
#if NAV_FOLDER_POP && NAV_FOLDER_SMALL
    else if ((saved = static_cast<u16 *>(NavFolderPop::lend(Bytes)))) folder = true;
#endif
    if (!HomePageRoom::fits(bytes, saved != nullptr, mallinfo().fordblks,
            [](const uint32_t *sizes, uint32_t count) { return hgHeapPlanFits(sizes, count, nullptr); }))
        return false;
    if (!saved) saved = static_cast<u16 *>(malloc(Bytes));
    return saved != nullptr;
}
bool Screen::take(App app, int track) {
    if (open || !saved || !available()) return false;
    // A missing optional track must not close the controls.
    if (hgBoot()->flags & HGA_BOOT_MUSIC) music.open(track);
    tick();
    previous = navArbiterContext();
    conditions = navArbiterConditionBits();
    navKeyCatcherResync();
    navArbiterEnter(app == App::Manual ? NavArb::CtxManualApp : NavArb::CtxSettingsApp, 0);
    resetInput = true;
    visible = true;
    const bool isDark = held;
    if (isDark) { screenBrightness = 0; fadeType = true; given(); }   // for when Home's vertical blank has the screens again. Dark until the page's own: Home's picture still stands
    for (unsigned i = 0; i < 2; ++i) {
        bright[i] = isDark ? 0 : brightness(i);
        control[i] = i ? REG_DISPCNT_SUB : REG_DISPCNT;
        blend[i] = i ? REG_BLDCNT_SUB : REG_BLDCNT;
        armCopyMem32(table[i], reinterpret_cast<const void *>(i ? 0x07000400u : 0x07000000u), sizeof table[i]);
    }
    if (!isDark) for (int i = 1; i <= 8; ++i) { tick(); dark(i * 2); }
    pageMusic = &music;
    fine = topHeldPhotoFine();
    topSpritesHold();
    armCopyMem32(saved, reinterpret_cast<const void *>(Blocks[0]), Bytes);
    for (unsigned i = 0; i < 2; ++i) {
        volatile u16 *oam = i ? OAM_SUB : OAM;
        for (int j = 0; j < 128; ++j) {
            // The same twelve places as Home's own top picture: under every mark.
            const int n = j - TopFirstOam;
            auto o = oam + 4 * j;
            if (n < 0) { o[0] = ATTR0_DISABLED; continue; }
            o[0] = ((n >> 2) * 64) | ATTR0_BMP;
            o[1] = ((n & 3) * 64) | ATTR1_SIZE_64;
            o[2] = i ? TopFirstTile + n * TopTileStep : 512 + n * 32;
        }
        first[i] = ground(i);
        alpha[i] = i ? REG_BLDALPHA_SUB : REG_BLDALPHA;
        ground(i) = 0;
    }
    REG_BLDCNT = REG_BLDCNT_SUB = PAGE_BLEND;
    REG_DISPCNT = MODE_0_2D | DISPLAY_SPR_ACTIVE | DISPLAY_SPR_1D_BMP | DISPLAY_SPR_1D_BMP_SIZE_256;
    REG_DISPCNT_SUB = MODE_0_2D | DISPLAY_SPR_ACTIVE | DISPLAY_SPR_1D_BMP;
    open = true;
    // Black, and up to the paper the page comes out of.
    u16 paper = app == App::Settings && ms().theme == TWLSettings::EThemeSaturn ? PAGE_PAPER_SATURN : PAGE_PAPER;
    if (colorTable) paper = colorTable[paper];
    tick();                              // in the blank: in the middle of a refresh the line being drawn is still Home's, and would show
    dark(0);
    if (isDark) { SetBrightness(0, 0); SetBrightness(1, 0); }          // Home's own words, for after the page: nothing else writes the upper one again. Not before: the screens are the page's now
    for (int i = 1; i <= 6; ++i) {
        tick();
        u16 c = 0;
        for (int k = 0; k < 15; k += 5) c |= (paper >> k & 31) * i / 6 << k;
        ground(0) = ground(1) = c;
    }
    return true;
}
Screen::~Screen() {
    if (open) {
        page(0);
        if (stayDark) dark(16);
        // Only the first colour shows now, and so it stays until Home's picture lies there at no strength: the release has its sprites whole at once, and its copy takes a refresh.
        else { REG_DISPCNT &= ~DISPLAY_SPR_ACTIVE; REG_DISPCNT_SUB &= ~DISPLAY_SPR_ACTIVE; }
        pageMusic = nullptr;
        topSpritesRelease();
        // A pill that was up when the page came is over, and what the volume and
        // brightness keys did on the page is no news to Home.
        table[1][NAV_SPRITE_VOLUME_OAM * 4] = ATTR0_DISABLED;
        hudLayerLidBlack(false);
        hudLayerLidWake(navConsoleStands(), false);
        if (fine && !stayDark) topHeldPhotoStep(192);
        armCopyMem32(reinterpret_cast<void *>(Blocks[0]), saved, Bytes);
        for (unsigned i = 0; i < 2; ++i) {
            armCopyMem32(reinterpret_cast<void *>(i ? 0x07000400u : 0x07000000u), table[i], sizeof table[i]);
        }
        if (!stayDark) { REG_BLDCNT_SUB = PAGE_BLEND; home(0); }       // (the release has put that out: the upper picture came all at once)
        REG_DISPCNT = control[0]; REG_DISPCNT_SUB = control[1];
        if (!stayDark) {
            for (int i = 1; i <= 8; ++i) { tick(); home(i * 2); }
            brightness(0) = bright[0]; brightness(1) = bright[1];
        }
        REG_BLDCNT = blend[0]; REG_BLDCNT_SUB = blend[1];
        REG_BLDALPHA = alpha[0]; REG_BLDALPHA_SUB = alpha[1];
        ground(0) = first[0]; ground(1) = first[1];
        navKeyCatcherResync();
        navArbiterEnter(previous, conditions);
        // Built anew: until then nothing of Home's own may light the screens again (the vertical blank would, for one refresh).
        if (!stayDark) visible = false;
    }
    if (loan) HomeRoom::give(HomeRoom::Page);
    else if (art) navRingReturnArt();
#if NAV_FOLDER_POP && NAV_FOLDER_SMALL
    else if (folder) NavFolderPop::giveBack();
#endif
    else free(saved);
}
}
#endif
