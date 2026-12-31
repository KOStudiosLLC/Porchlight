#include "coldPages.h"
#ifdef COLD_TILES
// The settings application as a page of Home. Only the controls, options,
// text and art are shared. Home stays in charge of the card, IRQs and sound.
// The whole file is a cold page (coldPages.h), in the place of the large cover:
// the press that opens it reads it. So no object here may be set up before
// main(). The volume pill's step runs in the vertical blank, only while the page
// is open; it reads no card.
#include "homePage.h"
#include "homeGuestRuntime.h"
#include "common/homeGuestFixed.h"
#include "common/homePageSettings.h"
#include "common/homePageChanges.h"
#include "common/inifile.h"
#include "common/bootstrappaths.h"
#include "common/twlmenusettings.h"
#include "common/bootstrapsettings.h"
#include "common/systemdetails.h"
#include "common/settingsInput.h"
#include "settings/gbarunner2settings.inc"
#include "settings/userpal.h"
#include "graphics/FontGraphic.h"
#include "graphics/graphics.h"
#include "graphics/ThemeTextures.h"
#include "sound.h"
#include "graphics/topSprites.h"
#include "common/hudCore.h"
#include "common/hudPillArt.h"
#include "common/hudPillPlace.h"
#include "common/tonccpy.h"
#include "navSpriteBudget.h"
#include "navHudLayerState.h"
#include "myDSiMode.h"
#include <dirent.h>
#include <unistd.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <new>
#include <malloc.h>
#include <optional>
#include <string_view>
#include <variant>

extern bool useTwlCfg;
extern const char *charUnlaunchBg;
extern int *removeLauncherPatchesPtr;
extern std::string getString(CIniFile &, const std::string &, const std::string &);

// Standalone Settings uses these as permanent singletons. A draft has a
// real end here, including on Back from a card failure.
BootstrapSettings::~BootstrapSettings() = default;
GBAR2Settings::~GBAR2Settings() = default;

namespace HomePage {
namespace Options {
#include "settings/settingsgui.h"
using std::nullopt;
using HomePageStore::Values;
using Names = std::vector<std::string>;
static constexpr int CURSOR_HEIGHT = SCREEN_HEIGHT - 40 - 30;
static constexpr unsigned Pixels = 256 * 192;
static int currentTheme, titleDisplayLength;
static bool lcdSwapped, currentMacroMode, hiyaAutobootFound;

// Resolve translations only for the lifetime of this page. A permanent
// std::string for each entry would take 8880 bytes of the game's loan.
enum Word {
#define STRING(what, def) SettingsWord_##what,
#include "settings/language.inl"
#undef STRING
    WordCount
};
static constexpr uint32_t schema = [] {
    uint32_t sum = 2166136261u;
#define STRING(what, def) #what,
    for (const char *key : {
#include "settings/language.inl"
    }) {
        do { sum = (sum ^ uint8_t(*key)) * 16777619u; } while (*key++);
    }
#undef STRING
    return sum;
}();
#define STR_(name) (visit->words[SettingsWord_##name])

struct Paper {
    std::unique_ptr<u8[]> art, ink;
    u16 palette[256]{};
    bool load(const char *name) {
        art.reset(new (std::nothrow) u8[Pixels]);
        ink.reset(new (std::nothrow) u8[Pixels]);
        if (!art || !ink) return false;
        auto read = [&](const char *suffix, void *where, size_t length) {
            char path[72];
            snprintf(path, sizeof path, "nitro:/guest/settings/%s.%s.bin", name, suffix);
            FILE *f = fopen(path, "rb");
            if (!f) return false;
            const bool ok = fread(where, 1, length, f) == length && !ferror(f);
            fclose(f);
            return ok;
        };
        if (!read("img", art.get(), Pixels) || !read("pal", palette + 16, 240 * 2)) return false;
        unsigned favourite = useTwlCfg ? __hg_fixed.twlSettings[0x44] : PersonalData->theme;
        if (favourite >= 16) favourite = 0;
        palette[1] = 0xb9ce; palette[2] = 0xd6b5; palette[3] = 0xffff;
        std::copy_n(palUserFont[favourite], 4, palette + 4);
        if (colorTable) for (auto &c : palette) c = colorTable[c & 0x7fff];
        return true;
    }
};

struct Visit {
    Screen &screen;
    Paper paper[2];
    Fonts fonts;
    TWLSettings menu;
    BootstrapSettings loader;
    GBAR2Settings runner;
    struct { Names ak, r4, dsi, _3ds, lut, font, unlaunch, border; } lists;
    std::string lut;
    SettingsGUI controls;
    std::string words[WordCount];
    HomePageRoom::Names names;
    Values before;
    unsigned fresh = 0;
    std::unique_ptr<void, void (*)(void *)> news{nullptr, [](void *) {}};     // Updates::News, made as its page is
    Result result = Result::Back;
    explicit Visit(Screen &s): screen(s) {
        // loadSettings publishes two pointers for the standalone launcher.
        // They must never be left pointing into a draft.
        const char *oldName = charUnlaunchBg;
        int *oldPatches = removeLauncherPatchesPtr;
        menu.loadSettings();
        charUnlaunchBg = oldName;
        removeLauncherPatchesPtr = oldPatches;
        loader.loadSettings();
        runner.loadSettings();
    }
};
static Visit *visit;
// The names the shared rows and choices know them by.
#define akThemeList (visit->lists.ak)
#define r4ThemeList (visit->lists.r4)
#define dsiThemeList (visit->lists.dsi)
#define _3dsThemeList (visit->lists._3ds)
#define colorLutList (visit->lists.lut)
#define fontList (visit->lists.font)
#define unlaunchBgList (visit->lists.unlaunch)
#define gbaBorderList (visit->lists.border)
#define colorLutName (visit->lut)
static TWLSettings &ms() { return visit->menu; }
static BootstrapSettings &bs() { return visit->loader; }
static GBAR2Settings &gs() { return visit->runner; }
static SettingsGUI &gui() { return visit->controls; }

static unsigned pageFresh() { return visit->fresh; }
static void pageWrong() { snd().playWrong(); }
static void pageSelect() { snd().playSelect(); }
static void pageLaunch() { snd().playLaunch(); }
static void pageBack() { snd().playBack(); }
static void pageSwitch(u8 pan) { snd().playSwitch(pan); }
static void keySound(bool ok) { if (ok) pageSelect(); else pageWrong(); }
static void keyMusic() {}   // HomePage::read services the current stream.
static u16 keyFrame() { return HomePage::read().held & ~KEY_LID; }

enum class FontPalette { regular, user };
static void clearText(bool top) { memset(visit->paper[top].ink.get(), 0, Pixels); }
static void clearText() { clearText(false); clearText(true); }
static void clearScroller() {}   // it is part of the disposable ink
static void drawScroller(int y, int h, bool left) {
    for (int i = 0; i < h && y + i < 192; ++i) {
        u8 *start = visit->paper[0].ink.get() + (y + i) * 256 + (left ? 2 : 250);
        start[0] = start[3] = 2;
        start[1] = start[2] = i == 0 || i == h - 1 ? 2 : 3;
    }
}
template <typename Text>
static void print(FontGraphic *font, bool top, int x, int y, const Text &text, Alignment side, FontPalette pal) {
    u8 *const original = FontGraphic::textBuf[top];
    const bool touched = FontGraphic::textTouched[top];
    FontGraphic::textBuf[top] = visit->paper[top].ink.get();
    const Fonts::Plain plain;
    font->print(x, y, top, text, side, pal == FontPalette::regular ? ::FontPalette::regular : ::FontPalette::disabled);
    FontGraphic::textBuf[top] = original;
    FontGraphic::textTouched[top] = touched;
}
template <typename Text>
static void printSmall(bool top, int x, int y, const Text &text, Alignment side = Alignment::left,
                       FontPalette pal = FontPalette::regular) { print(visit->fonts.small, top, x, y, text, side, pal); }
template <typename Text>
static void printLarge(bool top, int x, int y, const Text &text, Alignment side = Alignment::left,
                       FontPalette pal = FontPalette::regular) { print(visit->fonts.large, top, x, y, text, side, pal); }
static int calcSmallFontWidth(const std::u16string &text) { const Fonts::Plain plain; return visit->fonts.small->calcWidth(text); }
static int calcSmallFontWidth(const std::string &text) { return calcSmallFontWidth(FontGraphic::utf8to16(text)); }
template <typename Text>
static int calcSmallFontHeight(const Text &text) {
    return text.empty() ? 0 : visit->fonts.small->lineHeight(text) * (1 + std::count(text.begin(), text.end(), '\n'));
}
static void updateText(bool top) {
    const auto &p = visit->paper[top];
    const bool upper = top != lcdSwapped;
    if (currentMacroMode && upper) {
        alignas(4) u16 blank[256];
        std::fill_n(blank, 256, 0x8000);
        for (unsigned y = 0; y < 192; ++y) visit->screen.row(true, y, blank);
        return;
    }
    for (unsigned y = 0; y < 192; ++y) {
        u8 line[256];
        const u8 *art = p.art.get() + y * 256, *ink = p.ink.get() + y * 256;
        for (int x = 0; x < 256; ++x) line[x] = (ink[x] & 7) ? (ink[x] & 7) : art[x];
        visit->screen.row(upper, y, line, p.palette);
    }
}

// The volume and brightness pill, the program's own (settings/settingsHud.inc).
// Upper screen: entry and memory of Home's own pill. The other one, for a
// console with one screen: the same place among Home's lower pieces. What
// stood in both comes back as the page goes.
static volatile u16 *pillOam(bool swapped) { return swapped ? OAM : OAM_SUB; }
static u16 pillTile(bool swapped, u16 a2) {      // the lower engine counts in 256-byte units
    return swapped ? (a2 & 0xfc00) | ((a2 & 0x3ff) >> 1) : a2;
}
static constexpr unsigned PillBytes = NAV_SPRITE_VOLUME_BYTES;
static void *pillPlace(bool swapped) {
    return reinterpret_cast<u8 *>(swapped ? SPRITE_GFX : SPRITE_GFX_SUB) + NAV_SPRITE_VOLUME_BYTE;
}
static void pillPicture(const u16 *picture) { for (bool low : {false, true}) tonccpy(pillPlace(low), picture, PillBytes); }
static u16 pillPaper(int x, int y) { return visit->paper[1].palette[visit->paper[1].art[y * 256 + x]]; }
static bool pillScreenBlack() { return black(); }
static void pillColours(u16 &body, u16 &ink, u16 &fill) { u32 is[3]; if (tex().levelLook(is)) body = is[0], ink = is[1] >> 16, fill = is[2]; }
#define SETTINGS_HUD_PAGE
#include "settings/settingsHud.inc"
#undef SETTINGS_HUD_PAGE
struct Level {
    SettingsHud state{};
    u8 under[2][PillBytes];
    static void blank() {
        HomeGuestStatus st;
        if (hgStatusRead(&st) && (st.valid & HGA_STATUS_PM) && st.brightness != pageHud->lastBrightness)
            settingsHudBrightnessReport(st.brightness);
        settingsHudVBlank();
    }
    static void lid(bool shut) { if (shut) settingsHudLidShut(); else settingsHudLidWake(); }
    static constexpr Over Steps{blank, lid};
    Level() {
        static_assert(sizeof state.frames[0] == PillBytes);
        for (bool low : {false, true}) tonccpy(under[low], pillPlace(low), PillBytes);
        pageHud = &state;
        settingsHudInit();
        over = &Steps;
    }
    ~Level() {
        over = nullptr;
        swiWaitForVBlank();
        pageHud = nullptr;
        for (bool low : {false, true}) tonccpy(pillPlace(low), under[low], PillBytes);
    }
};
#include "settings/settingsControls.inc"
#include "settings/settingsKeyNames.inc"
#include "settings/settingsKeyClash.inc"
#include "settings/settingsHotkeys.inc"
#include "settings/settingsChoices.inc"
#include "settings/settingsIntro.inc"
#include "settings/settingsUpdates.inc"

template<typename T> static std::string number(T v) { return std::to_string(int(v)); }
static std::string hexKey(unsigned v) {
    char out[12];
    snprintf(out, sizeof out, "%x", v);
    return out;
}
static void snapshot(Values &out) {
#define PAGE_FIELD(id, group, key, expression) out[id] = expression;
#include "common/homePageFields.inc"
#undef PAGE_FIELD
    // On first choice the logo and the "Porchlight" marker are one edit.
    // Without the marker loadSettings would hide the newly selected logo.
    if (!ms().splashChosen && !ms().dsiSplash && ms().porchlightSplash) out[HomePageStore::LogoChoice].clear();
}

void SettingsGUI::swapScreens() {
    pageSwitch(128);
    lcdSwapped = !lcdSwapped;
    titleDisplayLength = 0;
    draw();
}
void SettingsGUI::saveAndExit(int) {
    pageBack();
    Values after;
    snapshot(after);
    if (visit->before != after || HomePageSettings::unconfirmed()) {
        const unsigned unread = (unsigned(ms().unread) << HomePageStore::Settings) |
            (unsigned(!bs().couldRead()) << HomePageStore::Bootstrap) |
            (unsigned(!gs().couldRead()) << HomePageStore::Runner);
        if (HomePageSettings::save(visit->before.data(), after.data(), unread)) {
            visit->result = Result::Changed;
        } else {
#include "settings/settingsSaveError.inc"
            unsigned down;
            do { down = HomePage::read().down; } while (!(down & (KEY_A | KEY_B)));
            if (!(down & KEY_A)) { draw(); return; }
        }
    }
    _isExited = true;
}

// A held game always has the DSi SD service. Do not query the game's locked
// SCFG registers or probe its WRAM, Slot-2, power chip or DLDI area.
static constexpr bool isDSiMode() { return true; }
static constexpr bool dsiFeatures() { return true; }
static constexpr bool sdFound() { return true; }
static constexpr bool flashcardFound() { return false; }
static constexpr bool settingsScfgLocked() { return false; }
static constexpr bool settingsFullWram() { return true; }
static constexpr bool settingsGbaSlot() { return false; }
static bool settingsLimitedAlready() { return ms().limitedMode != 0; }
static void opt_update() { pageWrong(); }               // requires a flashcard
static void opt_set_luma_autoboot() { pageWrong(); }    // 3DS only
static void opt_macro_try() { currentMacroMode = ms().macroMode; lcdSwapped = false; }
static void opt_wifiLed_toggle(bool, bool) {}   // applied by the next full menu
static void opt_powerLed_toggle(bool, bool) {}
static void opt_hiya_autoboot_toggle(bool, bool) {}
static void opt_reboot_system_menu() {
    gui().saveAndExit(currentTheme);
    if (gui().isExited()) visit->result = visit->result == Result::Changed ? Result::SystemChanged : Result::System;
}
// The updates program is one of its own: the game is closed first, with the question, and the menu starts it.
namespace Updates {
static News &updatesNews() {
    if (!visit->news) visit->news = {new News(), [](void *n) { delete static_cast<News *>(n); }};
    return *static_cast<News *>(visit->news.get());
}
static void check() {
    if (access("sd:/_nds/TWiLightMenu/updates.srldr", F_OK)) { pageWrong(); return; }
    gui().saveAndExit(currentTheme);
    if (gui().isExited()) visit->result = visit->result == Result::Changed ? Result::UpdatesChanged : Result::Updates;
}
static void putIn() { check(); }
}
static void updatesAddPage(SettingsGUI &g) { Updates::addPage(g); }
static void pages() {
    const bool gbaR3Found = !access("sd:/_nds/TWiLightMenu/emulators/GBARunner3.nds", F_OK);
    const bool extraUIMusicInstalled = !access("sd:/_nds/TWiLightMenu/addons/Extra UI Music", F_OK);
    const bool emulatorsInstalled = !access("sd:/_nds/TWiLightMenu/addons/Virtual Console", F_OK);
    const bool sharedFound = !access("sd:/shared1", F_OK);
    constexpr bool widescreenFound = false, lumaFound = false;
#include "settings/settingsRows.inc"
    gui().show();
}
static bool list(Names &out, const char *path, const char *suffix = nullptr, bool stem = false) {
    DIR *d = opendir(path);
    if (!d) return true;
    bool room = true;
    while (const dirent *ent = readdir(d)) {
        const char *name = ent->d_name;
        if (!strcmp(name, ".") || !strcmp(name, "..") || !strcmp(name, "...") || !strncmp(name, "._", 2)) continue;
        size_t len = strlen(name);
        if (suffix) {
            const size_t n = strlen(suffix);
            if (len <= n || strcasecmp(name + len - n, suffix)) continue;
            if (stem) len -= n;
        }
        static_assert(sizeof(std::string) <= 24 && sizeof(std::variant<bool,int,cstr>) <= 8,
                      "name room must cover the ARM9 containers");
        if (!visit->names.add(len, [](unsigned extra) {
            // The paper and screen are already in hand. Ask about the
            // remaining work without extending Home's loan.
            constexpr unsigned work = HomePageRoom::Settings - 4 * Pixels;
            if (extra > UINT32_MAX - work) return false;
            return HomePageRoom::fits(work + extra, true, mallinfo().fordblks,
                [](const uint32_t *sizes, uint32_t n) { return hgHeapPlanFits(sizes, n, nullptr); });
        })) { room = false; break; }
        out.emplace_back(name, len);
    }
    closedir(d);
    return room;
}
static bool prepare() {
    lcdSwapped = false; titleDisplayLength = 0; logoSkip = {};
    currentTheme = ms().theme;
    currentMacroMode = ms().macroMode;
    if (!visit->paper[0].load(currentTheme == 4 ? "saturn_bg" : "sub_bg") ||
        !visit->paper[1].load(currentTheme == 4 ? "saturn_bg" : "top_bg")) return false;
    HomePageSettings::extras(colorLutName, hiyaAutobootFound);
    if (!list(dsiThemeList, "sd:/_nds/TWiLightMenu/dsimenu/themes") ||
        !list(_3dsThemeList, "sd:/_nds/TWiLightMenu/3dsmenu/themes") ||
        !list(akThemeList, "sd:/_nds/TWiLightMenu/akmenu/themes") ||
        !list(r4ThemeList, "sd:/_nds/TWiLightMenu/r4menu/themes") ||
        !list(colorLutList, "sd:/_nds/colorLut", ".lut", true) ||
        !list(fontList, "sd:/_nds/TWiLightMenu/extras/fonts") ||
        !list(unlaunchBgList, "sd:/_nds/TWiLightMenu/unlaunch/backgrounds", ".gif")) return false;
    if (std::find(colorLutList.begin(), colorLutList.end(), "Default") == colorLutList.end())
        colorLutList.insert(colorLutList.begin(), "Default");
    {
        struct ReadOnlyIni : CIniFile {
            explicit ReadOnlyIni(const std::string &path): CIniFile(path) { m_bReadOnly = true; }
        } strings("nitro:/guest/settings/" + ms().getGuiLanguageString() + ".ini");
        std::unique_ptr<FILE,decltype(&fclose)> table(fopen("nitro:/guest/settings/words.bin","rb"), fclose);
        uint32_t check;
        if (!table || fread(&check, 1, 4, table.get()) != 4 || check != schema) return false;
        for (auto &word : visit->words) {
            uint16_t n[2];
            char key[96], fallback[1024];
            if (fread(n, 1, 4, table.get()) != 4 || !n[0] || n[0] >= sizeof key || n[1] >= sizeof fallback ||
                fread(key, 1, n[0], table.get()) != n[0] || fread(fallback, 1, n[1], table.get()) != n[1])
                return false;
            key[n[0]] = fallback[n[1]] = 0;
            word = getString(strings, key, fallback);
        }
    }
    snapshot(visit->before);
    if (!visit->fonts.load(true, 96 * HomePageRoom::KiB)) return false;   // the rows and the pill are still to come
    pages();
    return visit->screen.take(App::Settings, Music::choice(ms().settingsMusic, currentTheme));
}
static void run() {
    keysSetRepeat(25, 5);
    // Without room for the pill the page is still the page.
    const std::unique_ptr<Level> level(new (std::nothrow) Level);
    gui().draw();
    visit->screen.fade(true);
    unsigned frame = 0;
    SettingsInput::SelectTap tap;
    tap.begin(0, ++frame);
    HomeGuestStatus last{};
    hgStatusRead(&last);
    while (!gui().isExited()) {
        Input event = HomePage::read();
        if (event.reset) tap.begin(event.held, ++frame);
        unsigned events = 0;
        HomeGuestStatus now{};
        if (hgStatusRead(&now) && (now.valid & HGA_STATUS_PM)) {
            if (last.valid & HGA_STATUS_PM) {
                if (now.brightness != last.brightness) events |= NavArb::EBrightness;
                if (now.volume != last.volume || now.volumePresses != last.volumePresses)
                    events |= now.volume < last.volume ? NavArb::EVolDown : NavArb::EVolUp;
            }
            last = now;
        }
        if (tap.step(event.held, events, ++frame) && currentMacroMode && !gui().asksToKeep()) gui().swapScreens();
        if (level) settingsHudService();
        bool redraw = gui().keepTick();
        if (currentMacroMode && ++titleDisplayLength % 240 == 0) {
            titleDisplayLength %= 480;
            redraw = true;
        }
        visit->fresh = event.down;
        const unsigned pressed = event.repeat;
        if (pressed) gui().processInputs(pressed, event.pen);
        if ((pressed || redraw) && !gui().isExited()) gui().draw();
    }
    if (visit->result == Result::Changed) visit->screen.reopen();
    visit->screen.leave();
    keysSetRepeat(10, 2);
}
} // namespace Options

static Result settingsPage() {
    if (Options::visit || visible || hgSdBusy()) return Result::Failed;
    Screen screen;
    if (!screen.reserve(HomePageRoom::Settings)) return Result::Failed;
    // A left an unconfirmed answer on a previous visit. Read the card
    // again before basing another draft on it.
    if (HomePageSettings::unconfirmed() && !HomePageSettings::begin()) return Result::Failed;
    std::unique_ptr<Options::Visit> session(new (std::nothrow) Options::Visit(screen));
    if (!session) return Result::Failed;
    Options::visit = session.get();
    const bool ok = Options::prepare();
    if (ok) Options::run();
    Options::visit = nullptr;
    return ok ? session->result : Result::Failed;
}
Result settings() { return settingsPage(); }     // reached through its door (coldTiles.cpp)
} // namespace HomePage
#endif
