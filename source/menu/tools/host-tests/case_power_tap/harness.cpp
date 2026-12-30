// case_power_tap harness: the REAL gameCase.cpp, compiled on the host with the
// stubs beside this file, driven the way the menu drives it, with and without
// POWER taps. Used by tools/host-tests/power_tap_states_test.py.
//
// The runner copies gameCase.cpp next to this file and the stubs, so its own
// quoted includes of the platform headers (ThemeTextures, the settings, the
// row tables, preview/sfx/card-run state) find the stubs first; every other
// header (the case's motion, interior, items, handling, raster, the look) is
// the product's, unchanged. One tick is one bgOperations() pass: the POWER
// tap first (navPowerReply.cpp powerReplyService() runs before gameCaseTick()),
// then gameCaseTick(). Files the case reads are served from a host folder:
// caseart/caseinside written by the runner, the built-in fallback card label
// from the tree's nitrofiles.
//
//   harness <sd-root> <nitro-root> <scenario> <taps>
//     <taps>: "-" none, or comma separated ticks, or "every:<from>:<to>:<step>"
// Prints one line a tick: "U <user state>" and "V <visual state>".
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <functional>

// ------------------------------------------------------------- files
static std::string sdRoot, nitroRoot;
static FILE *hostFopen(const char *path, const char *mode) {
    std::string p(path);
    if (p.rfind("sd:/", 0) == 0 || p.rfind("fat:/", 0) == 0) p = sdRoot + p.substr(p.find(':') + 1);
    else if (p.rfind("nitro:/", 0) == 0) p = nitroRoot + p.substr(6);
    return std::fopen(p.c_str(), mode);
}
#define fopen hostFopen

// ------------------------------------------------------------- the platform, as gameCase.cpp sees it
#include "nds.h"
#include "graphics/ThemeTextures.h"
#include "common/twlmenusettings.h"
volatile u32 vblankCount = 1000;
bool ThemeTextures::locked = false;
static ThemeTextures theTex;
ThemeTextures &tex() { return theTex; }
static HostSettings theSettings;
HostSettings &ms() { return theSettings; }
char gameTid[40][5]; bool isTwlm[40]; int bnrRomType[41]; bool isHomebrew[41]; bool isValid[40]; bool isDirectory[40];
static bool hostPreviewOwns = false;
bool navLibraryEnabled() { return true; }
bool navLibraryCaseArt() { return true; }
void navLogNote(const char *) {}
bool navTrace(void) { return false; }
u32 navTicks(void) { return 0; }
u32 navTicksToUs(u32) { return 0; }
bool gamePreviewCaseFallback() { return false; }
bool gamePreviewSuppressCover() { return ms().gamePreview && !gamePreviewCaseFallback(); }
bool gamePreviewOwnsTopScreen(void) { return hostPreviewOwns; }
#ifndef HOME_GUEST      // (Home has its own in graphics/clipFade.h)
bool clipFadeWaits() { return false; }      // no clip becomes the front of a box here
bool clipFadeFront(unsigned short *) { return false; }
void clipFadeNarrows() {}
void clipFadeNoBox(bool) {}
#endif
bool gamePreviewBusy(void) { return false; }
bool gamePreviewLeaving() { return false; }   // no clip's last picture stands in these scenes
bool homeEndingBack() { return false; }        // no question is taken back in these scenes
bool gameSfxPriming(void) { return false; }
bool cardRunBusy(void) { return false; }
bool navHeldMoves() { return false; }
// No folder, Back or app on this stage: a game row is selected.
#include "navObjectScene.h"
bool navObjectTick(int, u16 *, u8 *) { return false; }
bool navObjectOnStage() { return false; }
bool navObjectFolderOpens() { return false; }
bool navObjectFolderWanted() { return false; }
bool navObjectFolderBrings() { return false; }
static bool hostWants = false; bool navObjectWanted() { return hostWants; }
static bool hostPicture = false; bool navHeldOnStage() { return hostPicture; } bool navHeldLeaves() { return false; }
void navObjectReset() {}
void navObjectTaken() {}
void navObjectRepaint() {}
bool navTransitionActive() { return false; }
bool navTransitionHolding() { return false; }
void navObjectRelease() {}

#include "gameCaseHost.h"
#include "gameCase.cpp"
#include "rowCoversHost.h"

// ------------------------------------------------------------- driving it
static u16 cover[128 * 128];
static uint32_t fnv(const void *data, size_t n, uint32_t h = 2166136261u) {
    const uint8_t *p = static_cast<const uint8_t *>(data);
    for (size_t i = 0; i < n; ++i) { h ^= p[i]; h *= 16777619u; }
    return h;
}
static void selectGame(const char *tid, int row) {
    ms().cursorPosition[0] = row;
    std::memcpy(gameTid[row], tid, 4); gameTid[row][4] = 0;
    isValid[row] = true; isDirectory[row] = false; bnrRomType[row] = 0; isHomebrew[row] = false; isTwlm[row] = false;
    gameCaseFront(cover, nullptr, 128, 128);   // fileBrowse.cpp updateBoxArt(): the row's cover
    boxArtLoaded = true;
}
// Everything the player or the menu set, and every motion the case runs on its own.
static void userState(char tag, int tick) {
    std::printf("%c %d preview=%d details=%d wanted=%d auto=%d paused=%d scale=%d vel=%d yaw=%d zoom=%d age=%u cur=%s next=%s "
                "hands=%d/%d/%d interior=%d/%d/%u/%d/%d/%d/%d origin=%d/%d/%d/%d/%d/%d/%u held=%d/%d settle=%d/%d "
                "launch=%d/%d/%d/%d/%d/%d/%d quick=%d/%d/%d/%d closedYaw=%d contents=%s/%u/%u/%u fallback=%d/%d\n",
                tag, tick, int(hostPreviewOwns), details, wanted, automatic, paintPaused, scale, velocity, yaw, zoom, motionAge, current.id, next.id,
                hands.turn, hands.heldFrames, hands.zoom,
                int(interior.view), interior.selected, interior.available, interior.hinge, interior.extraction, interior.hingeVelocity, interior.itemVelocity,
                caseOrigin.captured, caseOrigin.automatic, caseOrigin.yaw, caseOrigin.tilt, caseOrigin.lift, caseOrigin.zoom, caseOrigin.motionAge,
                held.yaw, held.zoom, settle.clips, settle.halo,
                int(cartridgeLaunch.phase), cartridgeLaunch.frame, cartridgeLaunch.yaw, cartridgeLaunch.zoom, cartridgeLaunch.click, cartridgeLaunch.alignedAge, cartridgeLaunch.minimumAlignment,
                quickLaunch, quickMotion.frame, quickMotion.returning, quickMotion.withCase, closedYaw,
                contentsId, contentsFlags, unsigned(contentsRead), manualPages, fallbackReady, int(fallbackRead));
}
// What is on screen: the arena's alpha, and the colour only where it shows
// (the arena keeps stale colour under alpha 0; drawObjectRect never reads it).
static void visualState(int tick) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < Pixels; ++i) { const u16 c = alpha[i] ? frame[i] : 0; h = fnv(&c, 2, h); }
    // The arena is on the top screen while the case (or quick launch, or
    // Details) presents it and no preview owns the screen - gameCaseStageBounds().
    const bool shown = !gamePreviewOwnsTopScreen() && ((scale > 0 && current.id[0]) || quickLaunch || details);
    // On the first opening tick the body has already eased toward rest. Report
    // the actual angle it captured, before that first step of the spring.
    int takenYaw = -1;
#if CASE_BODY
    if (body.held.of && body.held.n <= 1)
        takenYaw = CaseMove::units(CaseMove::Yaw + body.held.x[0]) & 32767;
#endif
    std::printf("V %d look=%d/%d/%d/%d pixels=%08x alpha=%08x shown=%d takenYaw=%d\n", tick, look.yaw, look.perk, look.hold, look.twitch,
                h, fnv(alpha, sizeof(alpha)), int(shown), takenYaw);
}

struct Step { int tick; std::function<void()> act; };
struct Scenario { const char *name; int ticks; std::vector<Step> steps; };
static int held_dir = 0;   // a D-pad direction held from one tick to the next
static std::vector<Scenario> scenarios() {
    std::vector<Scenario> s;
    auto browse = [](const char *tid) { return Step{0, [tid] { selectGame(tid, 3); }}; };
    // Browsing: the case arrives, turns by itself; the player moves on; a new case arrives.
    s.push_back({"browse-arrive-turn-leave", 260, {browse("ABCE"),
        {170, [] { gameCaseLeave(); }}, {200, [] { selectGame("NOCE", 4); }}}});
    // The player moves straight from one game to the next: the new case waits
    // while the old one shrinks away, then replaces it.
    s.push_back({"browse-next-game", 260, {browse("ABCE"), {170, [] { selectGame("CRDE", 4); }}}});
    // A game with no case art: the row's own cover on the case.
    s.push_back({"browse-no-caseart", 160, {browse("NOCE")}});
    // Details: open, turn and zoom the closed case by hand, Auto, open the lid,
    // take the card out, turn it, zoom it, put it back, take the manual, close.
    auto details = [](const char *tid) {
        // gameOverview.cpp: Details pauses the case's paint as it opens and lets it
        // go at its first render (gO:262-263, 479).
        std::vector<Step> v = {{0, [tid] { selectGame(tid, 3); }}, {60, [] { gameCaseSetDetails(true); gameCasePausePaint(true); }},
                               {64, [] { gameCasePausePaint(false); }}};
        auto hold = [&v](int from, int to, int dir) {
            v.push_back({from, [dir] { held_dir = dir; }});
            for (int t = from; t < to; ++t) v.push_back({t, [] { gameCaseTurn(held_dir, true); }});
            v.push_back({to, [] { held_dir = 0; gameCaseTurn(0, false); }});
        };
        hold(80, 110, 1);                                                   // turn the closed case
        v.push_back({115, [] { gameCaseZoom(1); }}); v.push_back({135, [] { gameCaseZoom(0); }});   // zoom in
        v.push_back({150, [] { gameCaseAuto(); }});                         // X: Auto
        v.push_back({190, [] { gameCaseTake(); }});                         // A: open the lid
        v.push_back({240, [] { gameCaseChoose(1); }});                      // choose the Game Card
        v.push_back({250, [] { gameCaseTake(); }});                         // A: take it out
        hold(300, 330, -1);                                                 // turn the card
        v.push_back({335, [] { gameCaseZoom(1); }}); v.push_back({365, [] { gameCaseZoom(0); }});   // zoom it
        v.push_back({370, [] { gameCaseZoom(-1); }}); v.push_back({420, [] { gameCaseZoom(0); }});  // and out
        v.push_back({440, [] { gameCaseBack(); }});                         // B: put it back
        v.push_back({480, [] { gameCaseChoose(0); }});                      // the manual
        v.push_back({490, [] { gameCaseTake(); }});                         // take it out
        hold(540, 560, 1);
        v.push_back({580, [] { gameCaseBack(); }});                         // put it back
        v.push_back({620, [] { gameCaseBack(); }});                         // close the lid
        v.push_back({680, [] { gameCaseSetDetails(false); }});              // leave Details
        return v;
    };
    s.push_back({"details-full-case", 740, details("ABCE")});
    // Details, then per-game settings (Y) or the cover/manual reader: the case is
    // paused under it (gO:530-541, gameCover.cpp:242), then comes back.
    s.push_back({"details-paused", 300, {{0, [] { selectGame("ABCE", 3); }}, {60, [] { gameCaseSetDetails(true); gameCasePausePaint(true); }},
        {64, [] { gameCasePausePaint(false); }}, {150, [] { gameCasePausePaint(true); }}, {200, [] { gameCasePausePaint(false); }}}});
    s.push_back({"details-card-only", 740, details("CRDE")});
    s.push_back({"details-manual-only", 740, details("MANE")});
    s.push_back({"details-no-contents", 740, details("NOCE")});
    // The Game Card launch from Details, and one cancelled.
#if CASE_OLD_GONE   // the card takes over from the hand (gameLaunch.cpp gameLaunchFromHand), or, called back, gives it to the hand again
    static int left = 0; static bool away = false;           // how the hand held the card (a look included): it turns back to just that
    static auto byCard = [] {      // (no card in the hand, as where the store was refused: nothing starts here)
        hostCard = true; away = false; if (!gameCaseCartridgeReady()) return;
        if (!gameCaseLaunchHand()) { std::fprintf(stderr, "the card did not take over\n"); std::exit(3); }
        away = true; left = held.yaw + look.yaw;
    };
    s.push_back({"details-launch", 400, {{0, [] { selectGame("ABCE", 3); }}, {60, [] { gameCaseSetDetails(true); gameCasePausePaint(true); }}, {64, [] { gameCasePausePaint(false); }},
        {100, [] { gameCaseTake(); }}, {150, [] { gameCaseChoose(1); }}, {160, [] { gameCaseTake(); }},
        {230, [] { byCard(); }}}});
    s.push_back({"details-launch-cancel", 360, {{0, [] { selectGame("ABCE", 3); }}, {60, [] { gameCaseSetDetails(true); gameCasePausePaint(true); }}, {64, [] { gameCasePausePaint(false); }},
        {100, [] { gameCaseTake(); }}, {150, [] { gameCaseChoose(1); }}, {160, [] { gameCaseTake(); }},
        {230, [] { byCard(); }},
        {262, [] { if (!away) return; gameCaseLaunchHandHome(); if (held.yaw + look.yaw != left) {
            std::fprintf(stderr, "the hand does not hold the card as it left it: turn %d, was %d\n", held.yaw + look.yaw, left); std::exit(3); } }},
        {280, [] { if (away) gameCaseLaunchHandOver(); hostCard = false; }}}});
#else
    s.push_back({"details-launch", 400, {{0, [] { selectGame("ABCE", 3); }}, {60, [] { gameCaseSetDetails(true); gameCasePausePaint(true); }}, {64, [] { gameCasePausePaint(false); }},
        {100, [] { gameCaseTake(); }}, {150, [] { gameCaseChoose(1); }}, {160, [] { gameCaseTake(); }},
        {230, [] { gameCasePrepareLaunch(); }}, {260, [] { gameCaseLaunchReady(); }}}});
    s.push_back({"details-launch-cancel", 360, {{0, [] { selectGame("ABCE", 3); }}, {60, [] { gameCaseSetDetails(true); gameCasePausePaint(true); }}, {64, [] { gameCasePausePaint(false); }},
        {100, [] { gameCaseTake(); }}, {150, [] { gameCaseChoose(1); }}, {160, [] { gameCaseTake(); }},
        {230, [] { gameCasePrepareLaunch(); }}, {236, [] { gameCaseLaunchCancel(); }}}});
#endif
#if !CASE_OLD_GONE   // (with the start by card there is no other out of the row)
    // Quick launch from browsing, committed and cancelled.
    s.push_back({"quick-launch", 300, {browse("ABCE"), {120, [] { gameCaseBeginQuickLaunch(); }},
        {200, [] { gameCasePrepareLaunch(); }}, {215, [] { gameCaseLaunchReady(); }}}});
    s.push_back({"quick-launch-cancel", 300, {browse("ABCE"), {120, [] { gameCaseBeginQuickLaunch(); }},
        {140, [] { gameCaseCancelQuickLaunch(); }}, {200, [] { gameCaseEndQuickLaunch(false); }}}});
#endif
    // A preview takes the top screen, then gives it back.
    // A preview takes the top screen (the case is cleared), then gives it back
    // and the browser shows the row's case again.
    s.push_back({"preview-owns", 300, {browse("ABCE"), {100, [] { hostPreviewOwns = true; }}, {180, [] { hostPreviewOwns = false; }},
        {181, [] { selectGame("ABCE", 3); }}}});
    return s;
}

int main(int argc, char **argv) {
    if (argc < 5) { std::fprintf(stderr, "usage: harness <sd-root> <nitro-root> <scenario|list> <taps>\n"); return 2; }
    sdRoot = argv[1]; nitroRoot = argv[2];
    const std::vector<Scenario> all = scenarios();
    if (!std::strcmp(argv[3], "list")) { for (const auto &sc : all) std::printf("%s %d\n", sc.name, sc.ticks); return 0; }
    const Scenario *sc = nullptr;
    for (const auto &c : all) if (!std::strcmp(c.name, argv[3])) sc = &c;
    if (!sc) { std::fprintf(stderr, "no scenario %s\n", argv[3]); return 2; }
    std::vector<int> taps;
    const std::string spec = argv[4];
    if (spec.rfind("every:", 0) == 0) {
        int a = 0, b = 0, step = 1; std::sscanf(spec.c_str(), "every:%d:%d:%d", &a, &b, &step);
        for (int t = a; t <= b; t += step) taps.push_back(t);
    } else if (spec != "-") {
        for (const char *p = spec.c_str(); *p;) { taps.push_back(std::atoi(p)); while (*p && *p != ',') ++p; if (*p) ++p; }
    }
    for (int y = 0; y < 128; ++y) for (int x = 0; x < 128; ++x) cover[y * 128 + x] = u16(0x8000 | ((x >> 2) & 31) | ((y >> 2) & 31) << 5 | ((x ^ y) & 31) << 10);
    size_t tapAt = 0;
    for (int t = 0; t < sc->ticks; ++t) {
        ++vblankCount;
        for (const Step &st : sc->steps) if (st.tick == t) st.act();
        userState('P', t);   // what a tap on this tick finds
        // powerReplyService(): the reply asks the object, then the case, to look.
        while (tapAt < taps.size() && taps[tapAt] == t) { gameCaseLook(PowerReply::HoldTicks); ++tapAt; }
        gameCaseTick();
        userState('U', t);
        visualState(t);
    }
    return 0;
}
