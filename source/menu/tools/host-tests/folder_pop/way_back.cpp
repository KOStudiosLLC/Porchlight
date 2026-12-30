// navFolderPop.cpp as it is, on a stand-in stage (nav_folder_emptied_test.py).
#include <string>
#include <vector>
static void folderYield(); static bool alone = true, yields = true;
#define FOLDER_YIELD() folderYield()
#include "navFolderPop.cpp"                                    // as it is, with a look inside
#include "graphics/ThemeTextures.h"
#include "graphics/topBox.h"
#include "gameCaseRaster.h"
#include <cstdlib>
volatile u32 vblankCount = 0; static void beat(); int lineNow = 0; int titleboxXspacing = 58; bool startsCard = false, menuOpen = false; NavRowTiles navRowTiles; u16 oamStore[512], gfxStore[65536], paletteStore[256]; u32 padNow = 0; u32 keysCurrent() { return padNow; } int navTransitionRowAt(bool) { return 0; } bool navTransitionLifts(int, int) { return true; }
bool ThemeTextures::_caseStageHeld = false, ThemeTextures::_caseStageStraight = false; u32 ThemeTextures::stripSerial = 1;
static u16 screen[2][192 * 256], clean[2][192 * 256]; static u32 roll(u32 n); static bool two = false, pending = false, rowHeld = false; static int bad = 0, draws = 0, wipes = 0; static StageCompose::Covered covered;
const u16 *ThemeTextures::stageGround() { return clean[0] + 20 * 256 + 32; }
ThemeTextures &tex() { static ThemeTextures t; return t; }
static bool deferred = false, letGo = false; static int refused = 0;
bool ThemeTextures::bgSubDeferred() { return deferred; } void ThemeTextures::deferBgSub(bool d) { deferred = d; }
bool ThemeTextures::bgSubCommitLate() { if (!pending) { puts("late, and nothing waits"); ++bad; } if (roll(2)) return false; pending = false; return true; }
void ThemeTextures::stageClaim() { if (_caseStageHeld) letGo = false; }
bool ThemeTextures::caseStageOpen(CaseStage &s, bool, bool mine) { if (letGo) ++refused; if (!_caseStageHeld || letGo || (pending && !mine)) return false; const int at = 20 * 256 + 32; s = {screen[0] + at, two ? screen[1] + at : nullptr, clean[0] + at, clean[1] + at, nullptr, &covered, false, 7}; return true; }
void ThemeTextures::caseStageClose(int a, int b, int l, int r, bool) { if (const int side = NavFolderPop::Tosses ? 32 : 0; a < 0 || b > 171 || a > b || l < -side || r > 192 + side || l >= r) { printf("sent outside: rows %d..%d, %d..%d\n", a, b, l, r); ++bad; } _caseStageHeld = _caseStageStraight = true; pending = true; ++draws; }
bool ThemeTextures::stripOpen(u16 *&a, u16 *&b) { a = screen[0] + 20 * 256 + 32; b = two ? screen[1] + 20 * 256 + 32 : nullptr; return true; }
bool ThemeTextures::drawGameCase(const u16 *, const u8 *, int) { for (int k = 0; k < 2; ++k) memcpy(screen[k] + 20 * 256, clean[k] + 20 * 256, 152 * 512); _caseStageHeld = true; letGo = false; pending = true; ++wipes; return true; }
void ThemeTextures::stageFolderReady(const s16 *l, const s16 *r, const s16 *a, const s16 *b) { for (int y = 0; y < 152; ++y) if (l[y] < 0 || r[y] > 192 || (a[y] < b[y] && (a[y] < l[y] || b[y] > r[y]))) { printf("solid outside row %d\n", y); ++bad; return; } }
bool systemIcon(int k, u16 *p, u8 *t) { if (k > 5) return false; for (int i = 0; i < 16; ++i) p[i] = u16(i * 99 * k); memset(t, k * 17, 512); return true; } bool unknownIcon(u16 *p, u8 *t) { return systemIcon(5, p, t); }
void topBoxUnready() {} void navLogNote(const char *s) { puts(s); } static void (*amid)() = nullptr; bool navTransitionHolding() { if (amid) amid(); return rowHeld; }
static int given = 0; static u32 rng; static u32 roll(u32 n) { rng = rng * 1664525u + 1013904223u; return (rng >> 9) % n; }
static u8 besideArt[8][512]; static u16 besidePal[8][16]; static u8 besideCloth[2048]; static u16 besideInk[16];
int navObjectFolderAt(uint32_t) { return int(roll(6)) - 1; }
bool navObjectBeside(int way, uint32_t &id, NavObject::Source &src, int &sheets, int &system) { if (roll(5) == 0) return false; id = 1 + u32(ms().cursorPosition[0] + way + 9) % 9; const u32 a = id % 9; src.material = besideCloth; src.materialPalette = besideInk; src.materialColours = 16; src.icon = a < 8 ? besideArt[a] : nullptr; src.iconPalette = a < 8 ? besidePal[a] : nullptr; sheets = a == 3 ? 2 : 0; system = a == 3 ? 4 : 0; return true; }
// One refresh of the screen, and the flight's own thread in it (navFolderToss.h, Alone), as long as it runs. It comes at any moment, also while a folder is being made or printed.
static long alones = 0;
#if NAV_FOLDER_SMALL
static void beat() { ++vblankCount; } static void folderYield() {} static long owedOnes = 0; static void between() {}
#else
static void beat() { ++vblankCount; using namespace NavFolderPop; if (!alone || !Alone::runs) return; const u32 at = Alone::flownVb; if (!Alone::turn()) Alone::runs = false; alones += Alone::flownVb != at; }
static void folderYield() { while (yields && NavFolderPop::flying && roll(3) == 0) { pending = false; beat(); } }
// A refresh falls into the middle of the menu's own work on it: the flight's thread has to let it be, and its picture is owed.
static long owedOnes = 0; static void between() { static bool in = false; if (in || !yields || !alone || NavFolderPop::mine <= 0 || roll(4)) return; in = true; pending = false; beat(); owedOnes += NavFolderPop::Alone::owed; in = false; }
#endif
static int off() { int n = 0; for (int i = 20 * 256; i < 172 * 256; ++i) n += screen[0][i] != clean[0][i]; return n; }
// GAMES TILE LATE: a folder with GAMES games is opened, then the row inside stands on the way back's tile, TILE (5: this folder's own name, 9: another), LATE refreshes
// after the folder has left the stage, or has gone (GAMES 0 and 1: it does not leave before that); -1: nothing was opened before.
int main(int, char **argv) {
    rng = 1; yields = false; for (int k = 0; k < 2; ++k) for (int i = 0; i < 192 * 256; ++i) { const int v = 24 + (i >> 8) / 40; screen[k][i] = clean[k][i] = u16(0x8000 | v << 10 | v << 5 | v); }
    static u8 material[2048]; static u16 mp[16]; for (int i = 0; i < 2048; ++i) material[i] = u8(i % 7 ? 0x11 : 0x23); mp[1] = 0xF39C; mp[2] = 0x8000; mp[3] = 0x801F;
    static u16 frame[192 * 152]; static u8 alpha[192 * 152]; NavObject::Source src; src.material = material; src.materialPalette = mp; src.materialColours = 16;
    using namespace NavFolderPop; if (!here()) return 1;
    const int games = atoi(argv[1]), late = atoi(argv[3]); const u32 id = 5, tile = atoi(argv[2]);
    auto one = [&] { pending = false; beat(); if (NavFolderPop::onStage() || want) NavFolderPop::tick(1, frame, alpha, true); NavFolderPop::gamesVBlank(); };
    int left = -1;
    if (games >= 0) {
        NavFolderContents::Sample had; had.count = games; had.ready = true; for (int i = 0; i < games; ++i) { had.children[i].kind = NavFolderContents::Kind::File; had.children[i].hasIcon = false; }
        select(id, src); for (int t = 0; t < 400; ++t) { one(); if (t == 12) children(id, generation(id), had); }
        if (!onStage() || off() < 9000) { puts("it did not come up"); return 1; }
        enter(id); release();
        for (int t = 0; t < 200 && (left < 0 || t < left + late); ++t) { rowHeld = t < 10; if (t == 10) rowComes(0); one(); if (left < 0 && (aloft() || f.gone())) left = t; }
        if (left < 0) { puts("it did not go"); return 1; }
    }
    select(tile, src, true); int first = -1; for (int t = 0; t < 200; ++t) { one(); if (first < 0 && off() > 9000) first = t; }
    const int stood = off(); const bool shows = onStage(), up = aloft(); release(); for (int t = 0; t < 200; ++t) one();
    printf("%d %d %d %d %d\n", first, stood, shows, up, off());   // seen after, dots at rest, on the stage, aloft; dots left when it was let go
}
