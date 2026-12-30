#include "navInFolder.h"
#ifdef NAV_IN_FOLDER
#include "common/tonccpy.h"
#include "common/twlmenusettings.h"
#include "fileBrowse.h"
#include "graphics/draw2d.h"
#include "graphics/fontHandler.h"
#include "graphics/FontGraphic.h"
#include "graphics/ThemeTextures.h"
#include "homeGuest/menuHome.h"
#include "iconTitle.h"
#include "navGames.h"
#include "navHistory.h"
#include "navLibrary.h"
#include "navObjectScene.h"
#include "navTransition.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <strings.h>

extern FontGraphic *compactFont;
extern int file_count;
#pragma GCC optimize ("Os")   // seldom run

namespace {
// Screen lines and columns. The front ends where the bar begins.
constexpr int Top = 140, High = 171 - Top, PictureX = 14, PictureY = 137, KeyLeft = 96, NameX = 207, NameWide = 86, Line = 11;
enum : u8 { Edge = 1, Lit, Board, BoardTones = 4, Ink = Board + BoardTones - 1, InkTones = 3 };          // the front's colours; Ink + 1..3: a letter's three levels
constexpr int BackTones = 9;

struct Stand {
    uint32_t id = 0; int letter = -1, total = 0, said = -1, countX = 0; bool pictured = false; u8 page = 0; std::string path;            // said: the number that stands on it
    glImage front[4] = {}, picture = {}, count = {};
    u8 *frontDots = nullptr, *pictureDots = nullptr, *countDots = nullptr;                              // count: two pages, so that what is on the screen is never written
} stand[2];
constexpr int FrontBytes = 256 * 32 / 2, PictureBytes = 32 * 32 / 2, CountBytes = 64 * 32 / 2;
volatile bool lifted = false;                                                                           // a carried tile shows the row above the folder
volatile int browse = -1;                                                                              // the one Browse is in
#ifdef HOME_GUEST
u8 (*digit)[Line][8];                                                                                   // 0-9 and the stroke
#else
u8 digit[11][Line][8];
#endif
int digitWide[11], gap = 3; bool digits = false;

// The dots' memory: the menu's own; in Home the heap's, from the first folder on.
bool dotsFor(Stand &s) {
    if (s.frontDots) return true;
#ifdef HOME_GUEST
    u8 *const at = reinterpret_cast<u8 *>(new (std::nothrow) u32[(FrontBytes + PictureBytes + CountBytes) / 4]);
    if (!at) return false;
#else
    alignas(4) static u8 room[2][FrontBytes + PictureBytes + CountBytes]; u8 *const at = room[&s - stand];
#endif
    s.pictureDots = at + FrontBytes; s.countDots = s.pictureDots + PictureBytes; s.frontDots = at;
    return true;
}

struct Rgb { float r, g, b; };
Rgb mix(Rgb a, Rgb b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
u16 pack(Rgb c) { auto five = [](float v) { return u16(std::clamp(int(v + .5f), 0, 31)); }; return five(c.r) | five(c.g) << 5 | five(c.b) << 10; }
// v to the power of 2.4: v * v times the fifth root of v * v (powf would be 2.4 KB of Home that nothing else there asks for).
float power(float v) { const float is = v * v; float root = 1; for (int i = 0; i < 12; ++i) { const float two = root * root; root = (4 * root + is / (two * two)) / 5; } return is * root; }
float light(Rgb c) { auto one = [](float v) { v /= 31; return v <= .04045f ? v / 12.92f : power((v + .055f) / 1.055f); }; return one(c.r) * .2126f + one(c.g) * .7152f + one(c.b) * .0722f; }
float contrast(Rgb a, Rgb b) { const float x = light(a), y = light(b); return (std::max(x, y) + .05f) / (std::min(x, y) + .05f); }

void dot(u8 *to, int wide, int x, int y, int c) { u8 &two = to[(y * wide + x) >> 1]; two = x & 1 ? (two & 15) | c << 4 : (two & 0xF0) | c; }

// The front: paper with round corners, a thin edge and inside it a line that catches the light.
bool frontIn(int x, int y) { static const u8 in[] = {4, 2, 1, 1}; const int by = y < 4 ? in[std::max(y, 0)] : 0; return y >= 0 && x >= 2 + by && x < 254 - by; }
bool frontEdge(int x, int y) { return frontIn(x, y) && !(frontIn(x - 1, y) && frontIn(x + 1, y) && frontIn(x, y - 1)); }
int frontDot(int x, int y) {
    if (!frontIn(x, y)) return 0;
    if (frontEdge(x, y)) return Edge;
    if (frontEdge(x - 1, y) || frontEdge(x + 1, y) || frontEdge(x, y - 1)) return Lit;
    return Board + y * BoardTones / High;
}
// The back, with the tab at its left: 256 x 77 dots from line D2BackTop on.
bool backIn(int x, int y) {
    static const u8 in[] = {4, 2, 1, 1};
    if (y < 0 || y >= 77 || x < 5 + (y < 4 ? in[y] : 0)) return false;                                  // the tab begins at the folder's own left edge
    if (y < 10) return x < 86 + std::max(0, y - 1) - (y ? 0 : 2);
    return x < 251 - (y < 14 ? in[y - 10] : 0);
}
int backDot(int x, int y) {
    if (!backIn(x, y)) return 0;
    if (!backIn(x - 1, y) || !backIn(x + 1, y) || !backIn(x, y - 1)) return Edge;
    if (!backIn(x - 2, y) || !backIn(x + 2, y) || !backIn(x, y - 2)) return Lit;
    return Board + std::clamp((y - 14) * (BackTones - 1) / 40, 0, BackTones - 1);
}

// Words as the menu's small letters draw them: rows of 256 with the levels 1-3.
struct Page {
    static constexpr int Rows = 32; std::unique_ptr<u8[]> dots{new (std::nothrow) u8[256 * Rows]};
    void print(std::u16string_view text, int x) {
        toncset(dots.get(), 0, 256 * Rows);
        u8 *const was = FontGraphic::textBuf[0]; const bool touched = FontGraphic::textTouched[0];
        FontGraphic::textBuf[0] = dots.get(); compactFont->print(x, 8, false, text, Alignment::left, FontPalette::regular);
        FontGraphic::textBuf[0] = was; FontGraphic::textTouched[0] = touched;
    }
    int level(int x, int y) const { return x < 0 || x > 255 || y < -8 || y >= Rows - 8 ? 0 : dots[(y + 8) * 256 + x] & 3; }
};
void learnDigits(Page &page) {
    if (digits) return;
#ifdef HOME_GUEST
    if (!digit && !(digit = reinterpret_cast<u8 (*)[Line][8]>(new (std::nothrow) u8[11 * Line * 8]))) return;
#endif
    for (int i = 0; i < 11; ++i) {
        const char16_t c = i < 10 ? u'0' + i : u'/'; const std::u16string_view one(&c, 1);
        page.print(one, 8); digitWide[i] = compactFont->calcWidth(one);
        for (int y = 0; y < Line; ++y) for (int x = 0; x < 8; ++x) digit[i][y][x] = page.level(8 + x, y);
    }
    gap = compactFont->calcWidth(u" "); digits = true;
}
int wide(int n) { int w = 0; do w += digitWide[n % 10]; while (n /= 10); return w; }
// The number changes, its left end does not: in the middle is what lies between the narrowest and the widest this row can show.
void room(int total, int &middle, int &widest) {
    int least = 1 << 30, most = 0; for (int n = 1; n <= total; ++n) { least = std::min(least, wide(n)); most = std::max(most, wide(n)); }
    if (!total) least = 0;
    const int rest = 2 * gap + digitWide[10] + wide(total); middle = (least + most) / 2 + rest; widest = most + rest;
}

// The name, on two lines when it does not fit on one: parted where the longer half is shortest;
// if a half is then still too long, the first line takes the words it can hold and only the end is cut.
void name(Stand &s, Page &page, std::u16string text) {
    auto wide = [](std::u16string_view t) { return compactFont->calcWidth(t); };
    std::u16string line[2] = {text}; int lines = 1;
    if (wide(text) > NameWide) {
        size_t at = std::u16string::npos; int least = 1 << 30;
        for (size_t i = 0; (i = text.find(u' ', i)) != std::u16string::npos; ++i)
            if (const int w = std::max(wide(std::u16string_view(text).substr(0, i)), wide(std::u16string_view(text).substr(i + 1))); w < least) { least = w; at = i; }
        if (least > NameWide) for (size_t i = 0; (i = text.find(u' ', i)) != std::u16string::npos && wide(std::u16string_view(text).substr(0, i)) <= NameWide; ++i) at = i;
        if (at != std::u16string::npos) { line[0] = text.substr(0, at); line[1] = text.substr(at + 1); lines = 2; }
    }
    for (int i = 0; i < lines; ++i) {
        if (wide(line[i]) > NameWide) { while (!line[i].empty() && wide(line[i] + u"...") > NameWide) line[i].pop_back(); line[i] += u"..."; }
        const int w = wide(line[i]), left = NameX - w / 2, y = (High - Line * lines) / 2 + Line * i;
        page.print(line[i], left);
        for (int dy = -2; dy < Line + 3; ++dy) for (int x = std::max(KeyLeft + 64, left - 2); x < std::min(250, left + w + 2); ++x) if (const int l = page.level(x, dy); l && y + dy > 1 && y + dy < High) dot(s.frontDots, 256, x, y + dy, Ink + l);
    }
}

void makeTexture(glImage *image, int tileW, int tileH, int w, int h, int sizeX, int sizeY, const u16 *colours, const u8 *dots) {
    if (image->textureID) { int id = image->textureID; d2DeleteTexture(&id); }                          // a new number: no piece cut from the old dots is left
    image->textureID = 0; d2LoadTileSetKept(image, tileW, tileH, w, h, GL_RGB16, sizeX, sizeY, 0, 16, colours, dots);
}

// Its first picture is drawn in the refresh that also brings the row's new tiles: what is known of it is cut before.
void cutAhead(const Stand &s) {
    for (const glImage &i : s.front) d2Ahead(&i);
    if (s.pictured) d2Ahead(&s.picture);
}

#ifdef HOME_GUEST
void giveBack(Stand &s) {
    for (glImage *i : {&s.front[0], &s.picture, &s.count}) if (i->textureID) { int id = i->textureID; d2DeleteTexture(&id); i->textureID = 0; }
    delete[] reinterpret_cast<u32 *>(s.frontDots); s.frontDots = nullptr; s.id = 0;
}
#endif

// Is Browse in this one now? On the way out it is not any more, while its front still leaves. The refresh interrupt asks: only what
// lies ready is compared (NavGames::on() goes to the settings' text, which the main loop may be writing).
bool here(const Stand &s) { return (s.letter < 0 || s.letter == NavGames::letterMark()) && !strcasecmp(s.path.c_str(), ms().romfolder[ms().secondaryDevice].c_str()); }      // the settings may spell it otherwise than the card, until something is made in it

// What of a front does not follow from the folder's way and count: the name it says and its own picture.
struct Looks {
    std::string name; bool pictured = false; alignas(4) u8 tiles[512]; u16 colours[16];
    Looks(const std::string &leaf, const std::string &said) : name(said) { memset(tiles, 0, sizeof tiles); memset(colours, 0, sizeof colours); pictured = navFolderOwnIcon(leaf.c_str(), colours, tiles); }
    bool same(const Looks &o) const { return name == o.name && pictured == o.pictured && (!pictured || (!memcmp(tiles, o.tiles, sizeof tiles) && !memcmp(colours, o.colours, sizeof colours))); }
};
std::unique_ptr<Looks> aheadLooks; int aheadIn = -1;                                                    // the stand that was filled at rest, not shown yet

bool fillStand(Stand &s, int which, Looks &looks, uint32_t id, int total) {
    Page page; if (!page.dots || !compactFont) return false;
    learnDigits(page);
    if (!digits || !dotsFor(s)) return false;
    u8 *const tiles = looks.tiles; u16 *const colours = looks.colours;
    s.pictured = looks.pictured;
    float board[3] = {27, 28, 27}, inside[3] = {23, 23, 22}, night = 0;
    navObjectPaper(s.pictured ? tiles : nullptr, s.pictured ? colours : nullptr, id, board, inside, night);
    // The front is as light as that of the folder above. Only where the theme's word (Play) has no frame of its own and
    // stands on this front can a dark theme's be in the shade: when the word reads better so.
    const Rgb in = {inside[0], inside[1], inside[2]}, own = {board[0], board[1], board[2]}, white = {31, 31, 31}, black = {0, 0, 0};
    const Rgb full = {std::min(31.f, own.r * 1.07f), std::min(31.f, own.g * 1.07f), std::min(31.f, own.b * 1.07f)}, shade = mix(own, black, .5f * night);
    const u16 bare = tex().bareWord(); const Rgb word = {float(bare & 31), float(bare >> 5 & 31), float(bare >> 10 & 31)};
    Rgb face = bare && contrast(word, shade) > contrast(word, full) ? shade : full;
    const Rgb to = contrast(word, mix(face, white, .52f)) > contrast(word, mix(face, black, .52f)) ? white : black;                      // where twelve steps end
    if (bare) for (int i = 0; i < 12 && contrast(word, face) < 3.5f; ++i) face = mix(face, to, .06f);     // a grey one in a dark theme: black letters on it
    const Rgb back = mix(in, black, .38f * night), dark = {5, 5, 5.5f}, pale = {30, 30, 30}, ink = contrast(dark, face) > contrast(pale, face) ? dark : pale;
    u16 tone[16] = {};
    tone[Edge] = pack(mix(face, black, .3f)); tone[Lit] = pack(mix(face, white, light(face) > .2f ? .8f : .35f));
    for (int i = 0; i < BoardTones; ++i) tone[Board + i] = pack(mix(face, black, .06f * i / (BoardTones - 1)));
    for (int l = 1; l <= InkTones; ++l) tone[Ink + l] = pack(mix(face, ink, l == 3 ? 1 : l * .35f));
    u16 backTone[16] = {};
    backTone[Edge] = pack(mix(back, black, .18f)); backTone[Lit] = pack(mix(back, white, .4f));
    for (int i = 0; i < BackTones; ++i) backTone[Board + i] = pack(mix(back, black, .4f * i / (BackTones - 1)));
    u16 countTone[16] = {}; for (int l = 1; l <= InkTones; ++l) countTone[l] = pack(mix(face, ink, .75f * (l == 3 ? 1 : l * .35f)));

    memset(s.frontDots, 0, FrontBytes); memset(s.countDots, 0, CountBytes);
    for (int y = 0; y < High; ++y) {                                                                   // below the upper edge all but the ends of a line is plain paper
        if (y > 1) memset(s.frontDots + y * 128 + 4, frontDot(128, y) * 17, 120);
        for (int x = 0; x < 256; ++x) { if (y > 1 && x == 8) x = 248; dot(s.frontDots, 256, x, y, frontDot(x, y)); }
    }
    if (s.letter < 0) name(s, page, FontGraphic::utf8to16(looks.name));   // a letter's picture is its name
    if (s.pictured) for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; x += 2) s.pictureDots[(y * 32 + x) / 2] = tiles[((y >> 3) * 4 + (x >> 3)) * 32 + (y & 7) * 4 + ((x & 7) >> 1)];
    makeTexture(s.front, 64, 32, 256, 32, TEXTURE_SIZE_256, TEXTURE_SIZE_32, tone, s.frontDots);
    for (glImage &i : s.front) i.height = High;
    if (s.pictured) makeTexture(&s.picture, 32, 32, 32, 32, TEXTURE_SIZE_32, TEXTURE_SIZE_32, colours, s.pictureDots);
    glImage half[2] = {}; half[0].textureID = s.count.textureID; makeTexture(half, 64, 16, 64, 32, TEXTURE_SIZE_64, TEXTURE_SIZE_32, countTone, s.countDots); s.count = half[0];
    int w, most; room(total, w, most); const int from = s.pictured ? PictureX + 32 : 5; s.countX = (from + KeyLeft - w) / 2; s.count.width = most <= 32 ? 32 : 64;
    cutAhead(s);
    d2BackColours(which, backTone); s.id = id; s.total = total; s.said = -1; s.page = 0;
    return s.front[0].textureID && s.count.textureID;
}

void say(Stand &s, int n) {
    s.said = n; s.page ^= 1; u8 *const to = s.countDots + s.page * 512; memset(to, 0, 512);
    int x = 0; auto put = [&](int d) { for (int y = 0; y < Line; ++y) for (int i = 0; i < 8 && x + i < 64; ++i) if (const int l = digit[d][y][i]) dot(to, 64, x + i, y, l); x += digitWide[d]; };
    auto number = [&](int v) { int of[6], k = 0; do of[k++] = v % 10; while ((v /= 10) && k < 6); while (k) put(of[--k]); };
    number(n); x += gap; put(10); x += gap; number(s.total);
    s.count.v_off = s.page * 16; d2TexSource(s.count.textureID, 64, 32, s.countDots);
}
}

static void comeTo(int total) {
    lifted = false;
    std::string path = ms().romfolder[ms().secondaryDevice];
    while (!path.empty() && path.back() == '/') path.pop_back();
    const size_t root = path.find(':'), at = path.find_last_of('/'); const std::string under = root == std::string::npos ? path : path.substr(root + 1);
    if (ms().theme != TWLSettings::EThemeDSi || ms().macroMode || !navLibraryEnabled() || !d2BackMade(backDot)) { browse = -1; return; }
    if (!digits && compactFont) if (Page page; page.dots) learnDigits(page);                           // here, in the row of folders, so that the first folder opens as quickly as the next
    const bool found = navPlaceOfGames(), letter = found && NavGames::at() == NavGames::At::Letter;
    if (found ? NavGames::at() == NavGames::At::Row : at == std::string::npos || under.empty() || under == "/roms" || under == "/roms/nds") { browse = -1; return; }
    const uint32_t id = navObjectHereIdentity(); const int now = browse;
    if (now >= 0 && stand[now].id == id && stand[now].total == total) return;
    const int to = now == 0, made = aheadIn; aheadIn = -1;
    const std::string leaf = letter ? NavGames::under().name : path.substr(at + 1), &whole = ms().romfolder[ms().secondaryDevice];
    Looks looks(leaf, NavGames::on() && !NavGames::under().name.empty() ? NavGames::under().name : leaf);
    if (made == to && !letter && aheadLooks && stand[to].letter < 0 && stand[to].path == whole && stand[to].total == total && looks.same(*aheadLooks)) {
        stand[to].id = id; cutAhead(stand[to]);                                                        // made while the row rested: again only the pieces a long rest has let go
        browse = to; return;
    }
    stand[to].path = whole; stand[to].letter = letter ? NavGames::letter() : -1;
    browse = fillStand(stand[to], to, looks, id, total) ? to : -1;
}
void navInFolderRow() { if (!navLibraryRecent()) comeTo(navOnlyBackHere() ? 0 : file_count); }         // Browse stays where it is; the way out is no game: no count
void navInFolderAhead(const std::string &path, int total) {
    if (navLibraryRecent() || lifted || ms().theme != TWLSettings::EThemeDSi || ms().macroMode || !navLibraryEnabled() || !digits || !d2BackMade(backDot)) return;
    const int to = browse == 0; Stand &s = stand[to];
    if (aheadIn == to && s.path == path && s.total == total) return;
    const std::string leaf = path.substr(path.rfind('/') + 1); if (leaf.empty()) return;
    aheadIn = -1; std::unique_ptr<Looks> looks(new (std::nothrow) Looks(leaf, leaf)); if (!looks) return;
    s.path = path; s.letter = -1;
    if (!fillStand(s, to, *looks, 0, total)) { s.id = 0; return; }                                      // (0: no folder's number, so that no row takes it for its own)
    aheadLooks = std::move(looks); aheadIn = to;
}
void navInFolderAheadStays() { if (aheadIn >= 0 && aheadIn != browse && aheadLooks) cutAhead(stand[aheadIn]); }
void navInFolderThemeCame() { if (browse >= 0) { stand[browse].id = 0; navInFolderRow(); } }
#ifdef HOME_GUEST
int navInFolderStands() { return navLibraryRecent() || lifted ? -1 : browse; }
#else
int navInFolderStands() { return navLibraryRecent() || lifted || homePageStill ? -1 : browse; }   // (while the menu paints Home's page, none: PageCompose does not know the back's layer)
#endif
void navInFolderLifted(bool on) { lifted = on; }
void navInFolderCount() {
    const int which = navInFolderStands(); if (which < 0) return;
#ifdef HOME_GUEST
    if (Stand &old = stand[!which]; old.frontDots && aheadIn != !which && !navTransitionActive()) giveBack(old);             // the one that has left, not one made for the row to come
#endif
    Stand &s = stand[which]; const int total = navOnlyBackHere() ? 0 : file_count;
    if (s.total == total || !here(s)) return;
    int w, most; room(total, w, most); const int from = s.pictured ? PictureX + 32 : 5, held = enterCriticalSection();
    s.countX = (from + KeyLeft - w) / 2; s.count.width = most <= 32 ? 32 : 64; s.total = total; s.said = -1;
    leaveCriticalSection(held);
}
bool navInFolderNamed() { return navInFolderStands() >= 0; }
static void folderFront(Stand &s, int n) {
    const bool in = here(s);                                                                           // on the way out the place is the next row's already: the number stays
    const bool counts = s.total > 0 && (in ? n <= s.total : s.said > 0);
    if (in && counts && n != s.said) say(s, n);
    for (int i = 0; i < 4; ++i) navTransitionSprite(i * 64, Top, GL_FLIP_NONE, &s.front[i]);
    if (s.pictured) navTransitionSprite(PictureX, PictureY, GL_FLIP_NONE, &s.picture);
    if (counts) navTransitionSprite(s.countX, Top + (High - Line) / 2, GL_FLIP_NONE, &s.count);
}
void navInFolderFront(int slot) { if (const int which = navInFolderStands(); which >= 0) folderFront(stand[which], ms().pagenum[ms().secondaryDevice] * 40 + slot + 1); }
static int behind;
void navInFolderBehind(int total, int place, int line, int lines) {
    comeTo(total); behind = place;
    if (browse >= 0) navTransitionStandsIn(false, browse, [] { folderFront(stand[browse], behind); }, line, lines);
}
#endif
