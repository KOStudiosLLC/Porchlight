// QUICK SWAP, the first thread's part (inside quickSwapPage.cpp): memory, the page's ground, the words, the pictures from the card a piece at a time, and what
// Home asks the loader for. It alone uses the card and the letters. The painting thread comes before it and takes what is marked ready.
volatile int soundAsk; volatile bool refuse;      // soundAsk: 1 A, 2 B, 16 + one of quick swap's, 64 + one of the endings'
#if QUICK_SWAP_MENU
void homeSoundSwap(unsigned i, int = 1024) { soundAsk = 16 + i; }      // (the menu's sounds go out from the first thread alone)
#endif
u32 pullStart;
bool pullPlaying, pullAgain, pullTaper;
#if QUICK_SWAP_MENU
mm_sfxhand pullVoice;
#endif
void soundsNow() { const int a = soundAsk; soundAsk = 0;
    // Keep the recorded pitch on every pull and catch.
    const bool continuing = a >= 128;
    // Leave a soft catch on the picture. Only the final one gets the full gulp.
#if QUICK_SWAP_MENU
    constexpr int gulp = 24; // after the seven page sounds and the pull
#else
    constexpr int gulp = 64 + NavEnding::Swallow;
#endif
    const bool intake = (a & 127) == gulp - 1;
    if (intake) {
        pullStart = __hg_vblank_count;
        pullPlaying = true;
        pullAgain = continuing;
        pullTaper = false;
    }
    const int gain = !continuing ? 255 : intake ? 9 : 32;
    constexpr int rate = 1024;
#if QUICK_SWAP_MENU
    if (a >= 16) {
        const auto voice = snd().playSwap((a & 127) - 16, rate, gain);
        if (intake) pullVoice = voice;
        return;
    }
#else
    if (a >= 64) { homeSoundCue((a & 127) - 64, rate, gain); return; }
#endif
    if (a == 1) snd().playSelect(); else snd().playBack(); }
void largeWhole(int slot, int y, u16 *line); u32 beamLine(); extern volatile bool pullBusy; void pullEnd(); bool pullPaintsStill();

// The games that wait, from the heads of their places. Home reads them itself: it gets ready in a visit nobody sees, at the game's start, and there the
// loader's part is not. Whether one can really come is GO's answer.
QS_STAYS bool have(u16 *&p, int dots) { if (!p) p = new (std::align_val_t(32), std::nothrow) u16[dots]; return p; }
QS_STAYS void readList() {
    if (listed) return;
    const HomeGuestGameInfo *info = homeMenuPausedGameInfo();
    if (!info) return;
    if (!all) all = new (std::nothrow) All;             // (in the menu the list is read anew at every opening)
    if (!all) return;
    listed = true;
    u8 *const sector = all->sector; HopHead &h = *reinterpret_cast<HopHead *>(sector);
    uint32_t root[2]; hopRoot(root, info->ndsPath);     // one that was closed for the running game is given back only once that has shown a picture, and this is read before
    struct { u32 turn, left; int place; } row[HOP_SPOTS]; int rows = 0; u32 runs = 0;
    for (int k = 1; k <= int(HOP_SPOTS); ++k) if (FILE *f = Part::file(k, 0)) {
        const bool is = fread(sector, 1, 512, f) == 512 && h.magic == HOP_HEAD_MAGIC; if (is && h.state == HOP_RUNS && h.turn > runs) runs = h.turn;
        if (is && h.state == HOP_WAITS && !(h.ends[0] == root[0] && h.ends[1] == root[1] && (root[0] | root[1])) && !HomeNotes::shutPlace(k, h.turn, h.left)) row[rows++] = {h.turn, h.left, k};
        fclose(f);
    }
    snprintf(all->games[0].path, sizeof(all->games[0].path), "%s", info->ndsPath); all->games[0].turn = runs; count = 1;
    for (int i = 1; i < rows; ++i) for (int k = i; k && row[k].turn > row[k - 1].turn; --k) std::swap(row[k], row[k - 1]);      // the one that was left last comes first
    for (int i = 0; i < rows && count < Most; ++i) {
        FILE *f = Part::file(row[i].place, HOP_AT_PATHS); if (!f) continue;
        const bool ok = fread(sector, 1, 512, f) == 512 && memchr(sector, 0, 256); fclose(f);
        if (!ok || !strcasecmp(reinterpret_cast<char *>(sector), all->games[0].path)) continue;
        Game &g = all->games[count++]; snprintf(g.path, sizeof(g.path), "%s", reinterpret_cast<char *>(sector));
        g.place = row[i].place; g.turn = row[i].turn; g.leftIs = row[i].left; g.picture = row[i].left ? u32(g.place) : 0; g.left = row[i].left ? time_t(row[i].left) + 946684800 : 0;      // seconds since 2000
    }
    // Home's row shows their small pictures: the room for them now, before anything else has it. (Later there was not always 24 KB left, and the tile showed its box.)
    if (!QUICK_SWAP_MENU) for (int i = 1; i < count; ++i) have(all->games[i].small, SmallDots);
}
bool room() {
#if QUICK_SWAP_MENU
    // No game is held and none is changed for another in here: no lower pictures, and the menu's own upper one waits where Home's lower one would be.
    bool ok = have(all->ground, WholeDots) && have(all->page, WholeDots) && have(all->shown, WholeDots) && have(all->top.dots, WholeDots); kept = all->shown;
    for (Large &l : all->large) ok = ok && have(l.dots, LargeW * LargeH);
    for (int i = 1; i < count; ++i) { Game &g = all->games[i]; ok = ok && have(g.small, SmallDots); if (!g.words) g.words = new (std::nothrow) Words; ok = ok && g.words; }
    return ok;
#else
    bool ok = have(all->ground, WholeDots) && have(all->page, WholeDots) && have(all->shown, WholeDots) && have(all->top.dots, WholeDots) && have(all->low.dots, WholeDots);
    // With just the current game there is no second or third large picture.
    for (int i = 0; i < (count == 1 && newPath.empty() ? 1 : 3); ++i) ok = ok && have(all->large[i].dots, LargeW * LargeH);
    for (int i = 0; i < count; ++i) { Game &g = all->games[i]; ok = ok && have(g.small, SmallDots); if (!g.words) g.words = new (std::nothrow) Words; ok = ok && g.words; }
    if (ok && !hgLowerRows) hgLowerRows = u32(new (std::align_val_t(32), std::nothrow) u16[WholeDots]);      // (without it the page works, and a game that is left has no lower picture)
    return ok;
#endif
}

// The bar's keys (words: lanes/NUI-L/words/review/PAUSED.md): 0 nothing is closed, 1 something is, 2 none is left, 3 one has to go for another. Four of them only have room in the thin letters.
std::unique_ptr<u16[]> barClean; int barIs, barWant; volatile bool barDue; bool barLate;      // barDue: the painting thread is to lay it anew
bool barStep() {
    const State &s = all->rules.s; const int which = s.extra ? 3 : !s.open() ? 2 : s.undo ? 1 : 0; if (which == barIs || !barClean || pullPaintsStill()) return false;
    memcpy(all->ground + Bar * 256, barClean.get(), (WholeDots - Bar * 256) * 2); barWant = which; updateText(false);
    if (const u8 *w = navTextAhead([] {
            navClearHeader();
            if (barWant == 3) printCompact(false, 0, 174, "\uE002 Close without saving    \uE000 Resume    \uE001 Back", Alignment::center, FontPalette::navFooter);
            else if (barWant == 1) printCompact(false, 0, 174, "\uE002 Close    \uE000 Resume    \uE003 Undo    \uE001 Back", Alignment::center, FontPalette::navFooter);
            else printSmall(false, 0, 174, barWant ? "\uE003 Undo      \uE001 Back" : "\uE002 Close      \uE000 Resume      \uE001 Back", Alignment::center, FontPalette::navFooter);
            updateText(false, false); }))
        for (int i = Bar * 256; i < WholeDots; ++i) if (w[i]) all->ground[i] = BG_PALETTE[w[i]] | 0x8000;
    barIs = which; barDue = true; return true;
}
// THE GROUND: the theme's own wallpaper, deeper, so that white edges and pale pictures stand out, without its title box; and its bar.
void groundMake() {
    u16 *const g = all->ground; const auto part = [](u16 c, int k) { return c >> 5 * k & 31; };
    tex().copyBottomBg(1, g);
    int sum[3] = {}, soft[3] = {}, n = 0;
    for (int y = 0; y < 192; y += 2) for (int x = 0; x < 256; x += 3, ++n) { const u16 c = g[y * 256 + x]; const int least = std::min(part(c, 0), std::min(part(c, 1), part(c, 2))); for (int k = 0; k < 3; ++k) { sum[k] += part(c, k); soft[k] += part(c, k) - least; } }
    const bool light = std::max(sum[0], std::max(sum[1], sum[2])) * 255 > 150 * 31 * n; const int most = std::max(1, std::max(soft[0], std::max(soft[1], soft[2])));
    u16 deep[3][32];
    for (int k = 0; k < 3; ++k) for (int v = 0; v < 32; ++v) {
        const float m = float(sum[k]) / n, own = light ? 1 - .40f * (1 - float(soft[k]) / most) : .66f, to = (m + (v - m) * (light ? .72f : .8f)) * own * (light ? .97f : 1.f);
        deep[k][v] = u16(std::max(0, std::min(31, int(to + .5f))));
    }
    for (int y = 0; y < 192; ++y) for (int x = 0; x < 256; ++x) {
        u16 &c = g[y * 256 + x];
        if (y < Bar) c = 0x8000 | deep[0][c & 31] | deep[1][c >> 5 & 31] << 5 | deep[2][c >> 10 & 31] << 10;
        else c |= 0x8000;
    }
    barClean.reset(new (std::nothrow) u16[WholeDots - Bar * 256]); if (barClean) memcpy(barClean.get(), g + Bar * 256, (WholeDots - Bar * 256) * 2);
    barIs = -1; made = true;
}

// ------------------------------------------------------------------ the words
void nameOf(Game &g) {
    if (g.name[0]) return;
    std::string n = homeEndingTitleOf(g.path); std::replace(n.begin(), n.end(), '\n', ' '); snprintf(g.name, sizeof(g.name), "%s", n.empty() ? "?" : n.c_str());
}
QS_STAYS void whenOf(int k, bool above_, char *to, int size) {
    const Game &g = all->games[k];
    if (refused && k == refusedId) { snprintf(to, size, "Couldn't resume"); return; }
    if (above_ && !k) { snprintf(to, size, "Current game"); return; }
    homePausedSince(k ? g.left : time(nullptr), to, size, !above_);
}
// What is drawn ahead of time in one go, each line in the middle of the store: which letters (0 large, 1 small, 2 thin), on which row, what.
struct Written { int letters, y; std::u16string says; }; Written drawn[4]; int drawns;
int wideOf(int letters, const std::u16string &t) { return letters == 2 ? calcCompactFontWidth(t) : letters ? calcSmallFontWidth(t) : calcLargeFontWidth(t); }
const u8 *drawAhead() {
    updateText(false);
    return navTextAhead([] {
        navClearHeader(); for (int i = 0; i < drawns; ++i) { const Written &l = drawn[i]; const std::u16string_view t = l.says; if (l.letters == 2) printCompact(false, 0, l.y, t, Alignment::center, FontPalette::titlebox); else if (l.letters) printSmall(false, 0, l.y, t, Alignment::center, FontPalette::titlebox); else printLarge(false, 0, l.y, t, Alignment::center, FontPalette::titlebox); }
        updateText(false, false); });                   // (false: into the store, not onto Home's page, which is still there)
}
void inkTo(u8 *to, int wide, int rows, const u8 *from, int y) { for (from += y * 256 + 128 - wide / 2; rows--; from += 256, to += wide) for (int x = 0; x < wide; ++x) to[x] = from[x] & 3; }      // of a dot's number the letters' level
// On one line: what is too long ends in dots, after a letter or a figure.
std::u16string oneLine(std::u16string u, int letters, int wide) {
    if (wideOf(letters, u) <= wide) return u;
    while (u.size() > 1 && (wideOf(letters, u + u"...") > wide || (u.back() < 128 && !isalnum(u.back())))) u.pop_back();
    return u + u"...";
}
// The whole name on two lines, as even as its words allow. false: it has no room there.
bool twoLines(const std::u16string &n, int letters, int wide, std::u16string &a, std::u16string &b) {
    if (wideOf(letters, n) <= wide) { a = n; b.clear(); return true; }
    size_t fits = 0, both = 0; int least = wide + 1;
    for (size_t i = n.find(u' '); i != std::u16string::npos; i = n.find(u' ', i + 1)) if (const int w = wideOf(letters, n.substr(0, i)); w <= wide) { fits = i; if (const int most = std::max(w, wideOf(letters, n.substr(i + 1))); most < least) least = most, both = i; }
    if (!fits) { a = oneLine(n, letters, wide); b.clear(); return false; }
    a = n.substr(0, both ? both : fits); b = oneLine(n.substr((both ? both : fits) + 1), letters, wide); return both;
}
bool wordsMake(int k, int kind) {                       // kind: 1 it lies alone, 2 with one other, 3 with more
    Game &g = all->games[k]; Words &w = *g.words; nameOf(g); const std::u16string name = FontGraphic::utf8to16(g.name); const int wide = kind == 1 ? 118 : kind == 2 ? 102 : 70;      // (white on both sides, and the frame lies over a part of it)
    std::u16string a, b;
    const std::u16string one = oneLine(name, 2, wide); const bool big = kind < 3 && twoLines(name, 1, wide, a, b); if (!big) twoLines(name, 2, wide, a, b);
    char when[40]; whenOf(k, false, when, sizeof(when)); drawn[0] = {2, 4, one}; drawn[1] = {big ? 1 : 2, 24, a}; drawn[2] = {big ? 1 : 2, 48, b}; drawn[3] = {2, 72, FontGraphic::utf8to16(when)}; drawns = 4;
    const u8 *const ink = drawAhead(); if (!ink) return false;
    g.said = 0; inkTo(w.dots + Words::One * Words::W, Words::W, 12, ink, 4); inkTo(w.dots + Words::Name * Words::W, Words::W, 17, ink, 24); inkTo(w.dots + Words::Next * Words::W, Words::W, 17, ink, 48); inkTo(w.dots + Words::When * Words::W, Words::W, 12, ink, 72);
    size_t n = 0; w.cut = one != name; if (w.cut) while (n < one.size() - 3 && n < a.size() && one[n] == a[n]) ++n;
    w.big = big; w.lines = b.empty() ? 1 : 2; w.share = int16_t(n ? calcCompactFontWidth(one.substr(0, n)) : 0); w.measure(); g.kind = kind; g.said = opening; return true;
}
bool wordsStep() {                                      // true: one of them was made anew. Never while anything of it is seen (wordsOff)
    if (pullPaintsStill()) return false;
    const State s = all->rules.s; const int kind = kindIs;
    for (int i = -1; i < count; ++i) { const int k = i < 0 ? s.sel : i; if (k < 0 || k >= count || !s.has(k) || !wordsOff[k]) continue; const Game &g = all->games[k]; if ((g.said != opening || g.kind != kind) && wordsMake(k, kind)) return true; }
    return false;
}
bool titleStep(int k) {                                 // what the large card above says
    static unsigned says; if (k < 0 || titleSlot(k) >= 0 || (k != New && k >= count) || pullPaintsStill()) return false;
    const int slot = titleOf[0] == above || titleHeld == 0 ? 1 : titleOf[1] == above || titleHeld == 1 ? 0 : titleOf[0] >= 0; if (titleOf[slot] >= 0 && (titleOf[slot] == above || titleHeld == slot)) return false;
    titleOf[slot] = -1; Title &t = all->title[slot]; std::u16string name; char what[48] = "Close one game to play it";
    if (k == New) { if (newName.empty()) newName = homeEndingTitleOf(newPath); std::replace(newName.begin(), newName.end(), '\n', ' '); name = FontGraphic::utf8to16(newName); }
    else { nameOf(all->games[k]); name = FontGraphic::utf8to16(all->games[k].name); whenOf(k, true, what, sizeof(what)); }
    int letters = 0; while (letters < 2 && wideOf(letters, name) > 168) ++letters;
    drawn[0] = {letters, 4 + letters, oneLine(name, letters, 168)}; drawn[1] = {2, 32, FontGraphic::utf8to16(what)}; drawn[2] = {2, 56, k == New ? u"Unsaved progress will be lost" : u""}; drawns = 3;
    const u8 *const ink = drawAhead(); if (!ink) return false;
    inkTo(t.dots, Title::W, 17, ink, 4); inkTo(t.dots + 17 * Title::W, Title::W, 12, ink, 32); inkTo(t.dots + 29 * Title::W, Title::W, 12, ink, 56);
    if (k == New) t.row[0] = 2, t.row[1] = 18, t.row[2] = 29; else t.row[0] = 2, t.row[1] = 18, t.row[2] = -1;
    titleSays[slot] = ++says; titleOf[slot] = k; return true;
}
bool notesStep() {                                      // the two lines that stand where nothing lies any more
    if (noted) return false;
    drawn[0] = {2, 4, u"No paused games"}; drawn[1] = {2, 32, u"No other paused games"}; drawns = 2; const u8 *const ink = drawAhead(); if (!ink) return false;
    inkTo(all->note[0], NoteW, 12, ink, 4); inkTo(all->note[1], NoteW, 12, ink, 32); int sum = 0;
    for (int i = 0; i < 2; ++i) {
        u8 *const n = all->note[i];
        for (int y = 0; y < 12; ++y) for (int x = 1; x < NoteW - 1; ++x) if (!n[y * NoteW + x]) for (int d = 0; d < 9; ++d) if (const int r = y + d / 3 - 1; r >= 0 && r < 12 && n[r * NoteW + x + d % 3 - 1] - 1u < 3u) { n[y * NoteW + x] = 4; break; }
    }
    for (int y = NoteY; y < NoteY + 12; ++y) { const u16 *const g = all->ground + y * 256; for (int x = 48; x < 208; x += 4) sum += (g[x] & 31) * 77 + (g[x] >> 5 & 31) * 150 + (g[x] >> 10 & 31) * 29; }
    noteLight = sum < 14 * 256 * 12 * 40;
    return noted = true;
}

// ------------------------------------------------------------------ the pictures
QS_STAYS QS_ARM void smaller(const u16 *from, u16 *to) {        // four dots into one
    constexpr u32 M = 0x03E07C1F;                       // green in the upper half, room for four above each colour
    const u32 *a = reinterpret_cast<const u32 *>(from), *b = a + 128; u32 *o = reinterpret_cast<u32 *>(to);
    for (int y = 0; y < SmallH; ++y, a += 128, b += 128) for (int x = 0; x < SmallW / 2; ++x, a += 2, b += 2) {
        u32 two = 0;
        for (int i = 1; i >= 0; --i) { const u32 p = a[i], q = b[i], r = ((p << 16 | (p & 0xFFFF)) & M) + ((p >> 16 | (p & 0xFFFF0000)) & M) + ((q << 16 | (q & 0xFFFF)) & M) + ((q >> 16 | (q & 0xFFFF0000)) & M) + 0x00400802, m = r >> 2 & M; two = two << 16 | ((m | m >> 16) & 0xFFFF); }
        *o++ = two | 0x80008000;
    }
}
QS_ARM void largeRows(const u16 *from, Large &l, int rows) {      // 256 x 192 to 168 x 126, each dot from its four neighbours. The one that waits to start has fewer rows: the middle ones
    constexpr u32 M = 0x03E07C1F; const auto wide = [](u32 c) __attribute__((always_inline)) { return (c | c << 16) & 0x03E07C1Fu; }; const int all_ = l.id == New ? NewH : LargeH, off = (LargeH - all_) / 2;
    for (; rows > 0 && l.rows < all_; --rows, ++l.rows) {
        const int v = (l.rows + off) * 256 / 21 + 2, y = v >> 3, fy = v & 7; const u16 *a = from + y * 256, *b = y < 191 ? a + 256 : a; u16 *o = l.dots + l.rows * LargeW;
        for (int x = 0; x < LargeW; ++x) {
            const int u = (x * 780 >> 6) + 2, i = u >> 3, f = u & 7;      // 32/21 in eighths
            const u32 p = (wide(a[i]) * (8 - f) + wide(a[i + 1]) * f + 0x00801004) >> 3 & M, q = (wide(b[i]) * (8 - f) + wide(b[i + 1]) * f + 0x00801004) >> 3 & M, m = (p * (8 - fy) + q * fy + 0x00801004) >> 3 & M;
            o[x] = 0x8000 | m | m >> 16;
        }
    }
}
QS_STAYS bool placesStep() {                                     // after a hop: which place each game has now, from the loader itself
    HopRow *const row = static_cast<HopRow *>(memalign(32, HOP_SPOTS * sizeof(HopRow))); if (!row) return false;
    static int tries; u32 no; const bool ok = hgSdHop(HGA_SD_HOP_LIST, 0, row, HOP_SPOTS * sizeof(HopRow), &no) && !no;
    if (ok && !shutPath.empty()) { for (int k = 0; k < int(HOP_SPOTS); ++k) if (row[k].state == HOP_WAITS && !strcasecmp(row[k].game, shutPath.c_str())) hgSdHop(HGA_SD_HOP_DROP, row[k].number, nullptr, 0, &no); shutPath.clear(); }
    for (int k = 0; ok && !nobody() && k < int(HOP_SPOTS); ++k) if (row[k].state && row[k].state != HOP_WAITS && !strcasecmp(row[k].game, all->games[0].path)) { all->games[0].since = row[k].since; all->games[0].how = row[k].sinceHow; }
    for (int i = 1; ok && i < count; ++i) {
        Game &g = all->games[i]; g.place = 0; g.picture = 0;
        for (int k = 0; k < int(HOP_SPOTS); ++k) if (row[k].state == HOP_WAITS && !strcasecmp(row[k].game, g.path)) {
            g.place = int(row[k].number); g.since = row[k].since; g.how = row[k].sinceHow; g.picture = row[k].left ? row[k].picture : 0; if (row[k].left) g.left = time_t(row[k].left) + 946684800;
        }
    }
    free(row); if (ok || ++tries == 4) { placesDue = false; tries = 0; }
    return true;
}
// The word beside a kept picture (home_hop.h HOP_PICTURES +55): 1 upper, 2 lower, 4 that game's first engine is on the upper screen, 8 it tells nobody which game it is.
QS_STAYS u32 besidePicture(int id) {
    u32 *const word = reinterpret_cast<u32 *>(all->sector); const Game &g = all->games[id];
    if (g.picture >= 8) return hgSdReadSectors(g.picture + 55, 1, word) ? word[0] : 0;
    FILE *f = g.picture ? Part::file(g.place, HOP_PICTURES + 55) : nullptr; if (!f) return 0;
    const bool ok = fread(word, 1, 512, f) == 512; fclose(f); return ok ? word[0] : 0;
}
#include "quickSwapCover.h"
bool wholeStep(Whole &w, int id, Kept k, u32 bytes) {  // true: there was something to do
    if (w.id == id && (w.ready || w.none)) return false;
    if (w.id != id) {
        w.file.close(); w.ready = false; w.none = false; w.have = 0; w.id = id; if (&w == &all->top) { topMade = false; topLarge = -1; }
        if (!(besidePicture(id) & (k == Kept::Low ? 2 : 1)) || !w.file.open(all->games[id].picture, k)) w.none = true;
        return true;
    }
    const u32 n = w.file.read(reinterpret_cast<u8 *>(w.dots) + w.have, bytes); w.have += n; if (n && w.have < WholeDots * 2) return true;
    w.file.close(); if (w.have >= WholeDots * 2) w.ready = true; else w.none = true;
    return true;
}
// The page without cards and words, for what lies under it as it goes and no picture is known.
void plainLow() { memcpy(all->low.dots, all->ground, Bar * 512); if (barClean) memcpy(all->low.dots + Bar * 256, barClean.get(), (WholeDots - Bar * 256) * 2); else for (int y = Bar; y < 192; ++y) memcpy(all->low.dots + y * 256, all->ground + (2 * Bar - 1 - y) * 256, 512); }
bool lowStep(int id, u32 bytes) {                       // the lower one: the page goes down off it
#if QUICK_SWAP_MENU
    return false;
#endif
    Whole &w = all->low; if (wholeStep(w, id, Kept::Low, bytes)) return true;
    if (!w.none || w.ready) return false;
    plainLow(); w.ready = true; return true;
}
// THE HELD GAME'S LOWER SCREEN, for its place. With its main engine below the loader has taken it at the press; with it above the loader paints it here, a stretch of
// rows at a time and with the interrupts off, so right after a blank. true: there was something to do.
#if QUICK_SWAP_MENU
bool lowerStep() { return false; }
void sendPrint() {}
#else
QS_STAYS void lowerBegin() { const HomeGuestBoot *b = hgBoot(); lowerAt = !hgLowerRows || !hgHwPhotoVisit() ? -1 : b->displayFlags & HGA_DISP_LOWER ? int(HGA_LOWER_DONE) : b->displayFlags & HGA_DISP_PAINTS ? 0 : -1; }
QS_STAYS bool lowerStep() {
    if (lowerAt < 0 || lowerAt >= int(HGA_LOWER_DONE) || nobody()) return false;
    swiWaitForVBlank(); while (REG_VCOUNT >= 192) ;
    if (REG_VCOUNT < 24) { const u32 to = reinterpret_cast<HomeGuestLower>(hgBoot()->lower)(hgLowerRows, lowerAt); lowerAt = to ? int(to) : -1; }
    return true;
}
#endif
// In use: it stands above, is on its way, or is the next to be there.
bool largeUsed(int id) { return id >= 0 && up && (id == above || airOf(id) || id == all->rules.s.top || id == all->rules.s.sel || id == wantsTop(all->rules.s)); }
bool largeStep(int id, u32 bytes) {        // true: there was something to do
    if (id < 0 || largeOf(id) >= 0) return false;
    const u16 *from = hgKeepRows; bool made_ = id == New;
    if (!made_) { const Game &g = all->games[id]; if (!g.has && !g.none) return false; made_ = g.none; if (g.lower && !id) from = reinterpret_cast<const u16 *>(hgLowerRows); }
    if (made_) { if (all->top.id != id || !topMade) { if (pullBusy) return false; coverDue = id; return coverStep(); } from = all->top.dots; }
    else if (id) { if (pullBusy) return false; const Game &g = all->games[id]; Whole &w = g.lower ? all->low : all->top; if (wholeStep(w, id, g.lower ? Kept::Low : Kept::Top, bytes)) return true; if (!w.ready || w.none) return false; from = w.dots; }
    int into = -1; for (int i = 0; i < 3; ++i) if (all->large[i].id == id) into = i;
    for (int i = 0; i < 3 && into < 0; ++i) {
        const auto ime = REG_IME; REG_IME = 0; Large &l = all->large[i];
        if (l.dots && !largeUsed(l.id)) { l.ready = false; l.id = id; l.rows = 0; into = i; }
        REG_IME = ime;
    }
    if (into < 0) return false;
    Large &l = all->large[into];
    if (l.rows < (id == New ? NewH : LargeH)) { largeRows(from, l, bytes < Piece ? 16 : 64); return true; }
    l.ready = true; return true;
}
// The held game's small print: its upper picture's, or, where that is of one colour or nearly and the lower one is there and is not, the lower one's.
QS_STAYS void smallOwn() {
#if !QUICK_SWAP_MENU
    Game &g = all->games[0]; smaller(hgKeepRows, g.small); g.lower = false;
    if (lowerAt == int(HGA_LOWER_DONE) && !Tone::tells(g.small, SmallW, SmallH)) { smaller(reinterpret_cast<const u16 *>(hgLowerRows), g.small); g.lower = Tone::tells(g.small, SmallW, SmallH); if (!g.lower) smaller(hgKeepRows, g.small); }
    g.has = true;
#endif
}
QS_STAYS bool smallStep(int id) {
    Game &g = all->games[id]; if (g.has || g.none || !id) return false;
    Part f; const u32 what = besidePicture(id);
    g.lower = what & 16;
    if ((what & 9) == 1 && f.open(g.picture, Kept::Little) && f.read(g.small, SmallDots * 2) == SmallDots * 2) g.has = true; else g.none = true;
    f.close(); return true;
}
bool smallsAhead() {                                    // the menu's page has nothing read ahead: in the wait for the upper screen, one a call. false: all are there
    if (QUICK_SWAP_MENU) for (int i = 1; i < count; ++i) if (smallStep(i)) return true;
    return false;
}
// One piece of what the page will need, the most pressing one. false: all of it is there.
bool piece(u32 bytes) {
    if (placesDue) return placesStep();
    for (int i = 1; i < count; ++i) if (smallStep(i)) return true;
    if (!up) {                                          // ahead of time: the names, and the large picture of the one that is likely to be wanted first
        for (int i = 0; i < count; ++i) if (!all->games[i].name[0]) { nameOf(all->games[i]); return true; }
        return count > 1 && (largeStep(1, bytes) || (nobody() && count > 2 && largeStep(2, bytes)));
    }
    const State s = all->rules.s; const int w = wantsTop(s);
    const bool soon = waiting || pullF >= 0;               // one is about to be pulled in, or is: its setting up waits for whatever is read here, seven refreshes for one piece, and throws it away
    if (barStep() || titleStep(w) || wordsStep() || (!s.lows && notesStep()) || (!soon && largeStep(w, bytes))) return true;      // (the notes: before a cover, which takes seconds)
    if (s.sel != w && s.open() && ((!soon && largeStep(s.sel, bytes)) || (!s.extra && titleStep(s.sel)))) return true;
    if (soon) return true;                                 // nor does ahead() ask for the next game: that holds this thread up for seven refreshes, too
    if (pullBusy || crossT < D2CrossSteps || homeward) return false;      // the pull is drawn where the whole pictures go (quickSwapPull.h), and Home's page lies there while one goes over into the other
    if (s.lows > 1) if (const int k = s.low[(std::max(0, s.at(s.sel)) + 1) % s.lows]; largeStep(k, bytes)) return true;
    if (coverStep() || notesStep()) return true;
    if (s.sel > 0 && s.has(s.sel) && !QUICK_SWAP_MENU && ((!all->games[s.sel].none && wholeStep(all->top, s.sel, Kept::Top, bytes)) || lowStep(s.sel, bytes))) return true;      // (none: what stands in for it lies there)
    return lowerStep();
}

// ------------------------------------------------------------------ the loader
#if !QUICK_SWAP_MENU
// The held game's picture for its place (home_hop.h HOP_PICTURES), once a visit: it lies there unchanged until the loader has answered GO or KEEP.
QS_STAYS void sendPrint() {
    if (sent) return;
    sent = true; Game &g = all->games[0]; const u16 *const photo = hgHwPhotoVisit() ? hgKeepRows : nullptr; u32 no;
    print = new (std::align_val_t(32), std::nothrow) u8[HOP_SMALL_SECTORS * 512]; if (!print) return;
    memset(print, 0, HOP_SMALL_SECTORS * 512);          // without a picture it has its time at least
    u32 beside[3] = {0, u32(hgKeepRows), 0};            // (the two whole ones are written from where they lie)
    if (photo && have(g.small, SmallDots)) {
        smallOwn();                                     // anew: a Home that was kept still has the one of the pause before
        const bool low = lowerAt == int(HGA_LOWER_DONE); if (low) { beside[2] = hgLowerRows; armDCacheFlush(reinterpret_cast<void *>(hgLowerRows), WholeDots * 2); }
        armDCacheFlush(hgKeepRows, WholeDots * 2);
        beside[0] = 1 | low << 1 | (hgBoot()->displayFlags & HGA_DISP_ENGINE_A_TOP ? 4 : 0) | (g.lower ? 16 : Tone::tells(g.small, SmallW, SmallH) ? 0 : 8);      // (the picture is always the upper screen's)
        memcpy(print, g.small, SmallDots * 2);
    }
    memcpy(print + 55 * 512, beside, sizeof(beside));
    hgSdHop(HGA_SD_HOP_PRINT, u32(time(nullptr) - 946684800), print, HOP_SMALL_SECTORS * 512, &no);
}
#endif
// Ahead of A, on the page and in the row alike: may this one come (once: GO takes this answer, and the loader reads it ahead from here on; a second ASK would throw
// that away), and the held one's picture for its place, once its memory is out. true: there was something to do.
bool asks(int id, bool keeps) {
    const int place = all->games[id].place; u32 no, live[3]; if (!place) return false;
    if (sure != place) { sure = place; hgSdHop(HGA_SD_HOP_ASK, place, nullptr, 0, &no); return true; }
    hgSdHopLive(live); if (sent || !keeps || !live[2] || live[0] < live[2]) return false;
    if (!lowerStep()) sendPrint(); return true;
}
// Once everything that is seen is there and the mark has rested.
bool ahead() {
    const State &s = all->rules.s;
    if (s.mode != Stand || !s.sel || !s.has(s.sel) || restT < 12 || !all->games[s.sel].place) return false;
    return asks(s.sel, !(s.shut & 1));
}
bool gives(); void playedNote(int id);
// A was pressed on another game: what is still missing of its two pictures, then the held one's print, then: go. true: there was something to do.
bool goes() {
    const State &s = all->rules.s; const int id = s.sel; Game &g = all->games[id]; u32 no;
    if (placesDue) return placesStep();
    if (pullBusy) { pullEnd(); return true; }
    if (g.none && !g.has) { coverDue = id; return coverStep(); }
    if (smallStep(id) || largeStep(id, Piece) || titleStep(id) || wordsStep()) return true;      // (the names below as well: A from Home's row comes before the last of them, and the camera waits for every card)
    if ((g.none || g.lower || (all->top.id == id && all->top.none)) && !(topLarge == id && all->top.id == id && all->top.ready && !topMade)) {         // no picture of its own, or one that shows nothing: its print grows and stands until the game is there (it went over into the black it was paused in, for five seconds)
        Whole &w = all->top; w.file.close(); w.id = topLarge = id; topMade = w.none = false; const int i = largeOf(id);
        for (int y = 0; y < 192; ++y) if (i >= 0) largeWhole(i, y, w.dots + y * 256); else memcpy(w.dots + y * 256, wallRow(y), 512);
        w.ready = true; return true;
    }
    if (wholeStep(all->top, id, Kept::Top, Piece)) return true;
    if (all->top.none && !all->top.ready) return true;  // (as above)
    if (lowStep(id, Piece)) return true;
    if (!sent && !(s.shut & 1)) { if (!lowerStep()) sendPrint(); return true; }
    if (said > 0) return false;
    if (said == 0) return !(s.shut & 1) && !all->games[0].none && largeStep(0, Bit);     // the game one leaves is the one before next time: its large picture, asleep
    if (s.t < Ours) return false;
    refused = 0;
    // Closed ones are given back only once the loader has said that this one may come: after a no the page stands again, Undo and all.
    if (!g.place) no = HOP_NO_GAME; else if (no = 0; (s.shut >> 1) && s.undo && !hgSdHop(HGA_SD_HOP_ASK, g.place, nullptr, 0, &no)) no = HOP_NO_CARD;
    if (!no) {
        if (gives()) return true;                       // (GO takes no such order any more once it has said yes)
#ifdef HOME_GUEST
        homeSavesFirst();
#endif
        if (s.shut & 1) playedNote(0);
        mainAbove = besidePicture(id) & 4;
        if (!hgSdHop(HGA_SD_HOP_GO, g.place | (s.shut & 1 ? HOP_GO_SHUT : 0), nullptr, 0, &no)) no = HOP_NO_CARD;
    }
    // A save is under way: the next pass asks again. But a held game never ends it (Mini-Land Mayhem making its save: the choice stood for ever), so after half a second it is a no.
    { static u8 nows; if (no != HOP_NO_NOW) nows = 0; else if (++nows < 30) return false; else nows = 0; }
    { static bool again; if ((no == HOP_NO_CARD || no == HOP_NO_FAT) && !again) { again = true; return true; } again = false; }      // the card was not read: once more
    said = int(no); quickSwapTimes[6] = 0x100 + no; if (no) { refused = no; refusedId = id; refuse = true; }
    return true;
}

#if !QUICK_SWAP_MENU
// TAKEN BACK AFTER THE YES. The other game has been coming into the held one's memory since then. The loader puts that back from the held one's place, and until all of it
// is there again nothing goes on here: neither a way out nor the next A. The page is back at once, and what is pressed on it meanwhile counts.
void recalls() {
    u32 no, live[3]; if (!hgSdHop(HGA_SD_HOP_KEEP, HOP_KEEP_BACK, nullptr, 0, &no) || no) { recall = 0; return; }
    recall = 2; do { if (soundAsk) soundsNow(); swiWaitForVBlank(); hgSdHopLive(live); } while (recall || live[1]);
}
#endif
// ------------------------------------------------------------------ closing one
// Its place tells nobody any more when it was played: a note does, for Recent (homeNotes.h). Not of one that nobody has gone into since the menu, nor of the menu's
// own start; and once, also where a way out is asked for again and again. (The menu itself has noted all of them when it opened.)
QS_STAYS void playedNote(int id) {
#ifdef HOME_GUEST
    static u32 noted; const int before = bs().playedBefore; const Game &g = all->games[id];
    if (before >= 0 && g.turn > u32(before) + 1 && g.turn != noted && HomeNotes::keepPlayed(g.path, g.turn)) noted = g.turn;
#else
    (void)id;
#endif
}
QS_STAYS bool placeGiven(int id) {                               // false: the card has refused, it still waits
    Game &g = all->games[id]; sure = 0;
#if QUICK_SWAP_MENU
    if (g.place) { if (!homeOpenGameClose({g.path, "", unsigned(g.place)})) return false; homeWaitsForget(g.path, g.place); }
#else
    u32 no = 0;
    if (g.place && !hgSdHop(HGA_SD_HOP_DROP, g.place, nullptr, 0, &no)) return false;
#ifdef HOME_GUEST
    if (g.place && no == HOP_NO_GAME && HomeNotes::keepShut(g.place, g.turn, g.leftIs)) no = 0;      // over a program that can not wait nobody empties a place: a note, and the menu does it
#endif
    if (g.place && no && no != HOP_NO_STATE) return false;      // (HOP_NO_STATE: it does not wait any more)
#endif
    playedNote(id);
    g.place = 0; return true;
}
QS_STAYS static void leaves(int id) {                            // this game waits no longer
    if (id <= 0 || id >= count) return;
    placeGiven(id); if (refusedId > id) --refusedId; if (asked > id) --asked;
    std::rotate(all->games + id, all->games + id + 1, all->games + count); Game &g = all->games[--count]; u16 *const small = g.small; Words *const words = g.words; g = Game(); g.small = small; g.words = words;
    for (Large &l : all->large) { if (l.id == id) { l.id = -1; l.ready = false; } else if (l.id > id) --l.id; }
    all->top.file.close(); all->low.file.close(); all->top.id = all->low.id = -1; all->top.ready = all->low.ready = false;
}
// ONE LEAVES THE CHOICE: only now the places of the closed ones are given back, one a call. (The held one: homeMenuGiveUp, or after a hop shutPath.) The list keeps
// them, marked, for the page is still there. true: there was something to do.
bool gives() {
    const State &s = all->rules.s; if (!(s.shut >> 1)) return false;
    if (placesDue) return placesStep();
    all->rules.given();
    for (int i = 1; i < s.n; ++i) if ((s.shut >> i & 1) && !all->games[i].gone) { all->games[i].gone = true; placeGiven(i); return true; }      // (the card refuses: it waits still, and is in the list again after the next start)
    return false;
}
QS_STAYS void goneOff() { for (int i = count - 1; i > 0; --i) if (all->games[i].gone) leaves(i); }      // out of the list, once nothing is painted from it
// ------------------------------------------------------------------ the opening
int paints(void *); void sceneOpens(int on, bool risen, int behind); void sceneUpper();
#if !QUICK_SWAP_MENU
// Home's memory is in pieces and one of 96 KB is missing. The folder on the upper screen has more than that, and none stands there now: the lower whole picture lies in
// its room until the rooms go (quickSwapTrim).
void folderLends() {
    Whole &w = all->low; if (folderLent) return;
    const u32 at = u32(NavFolderPop::lend(WholeDots * 2 + 31)); if (!at) return;
    w.file.close(); w.id = -1; w.have = 0; w.ready = w.none = false;
    delete[] w.dots; w.dots = reinterpret_cast<u16 *>((at + 31) & ~31u); folderLent = true;
}
#endif
bool begins(int chosen) {
#if QUICK_SWAP_MENU
    d2StrokePlainIs(d2BaseLeading());                   // what is seen between the row and the page: Home's own
#endif
    const auto at = [](int i) { quickSwapOpen[i] = beamLine(); }; at(0);
#if !QUICK_SWAP_MENU
    // The selected box stays. Unseen neighbours and idle movie frames
    // otherwise occupy the same space as the two screens of the choice.
    GameCaseDrawn::drop();
    gameCaseCoversGive();
    gamePreviewTrimIdle();
#endif
    readList(); if (!all || !listed) return false;
    if (!room()) {                                      // Home's largest pieces first: they come back by themselves when the row stands again
        gamePreviewRelease(false); gameSfxRelease();
#if !QUICK_SWAP_MENU
        gameCaseDrawnDrop(); gameCaseMemoryGive();
        for (int i = 0; i < 20 && !gamePreviewGiveRoom(); ++i) { gameCaseTick(); swiWaitForVBlank(); }
        gamePreviewTrimIdle();
        if (!room()) { folderLends(); if (!room()) hgSpareGive(); }
#endif
        if (!room()) return false;
    }
#if QUICK_SWAP_MENU
    if (count < 2) return false;
#endif
    at(1);
    quickSwapTimes[7] = 1; quickSwapTimes[3] = __hg_vblank_count - wantVb; ++opening; const bool stroke = hgHwStroke(), risen = homeWayStands, stands = topSpritesHeld() && stroke && !risen; Game &own = all->games[0]; own.has = own.none = false; own.said = 0; noted = false;
    if (stands && hgHwStrokeUpperOn()) { menuHomePlain(true); hgHwStrokeUpperTo(TopPose); }      // (called by the second tap it stood whole until the wait below gave up: 40 refreshes)
    if (!made) groundMake();
    at(2);
    if (!nobody() && hgHwPhotoVisit()) smallOwn(); else own.none = true;
    for (Large &l : all->large) if (l.id == 0 || l.id == New) { l.id = -1; l.ready = false; }      // of another moment
    if (gamePreviewOwnsTopScreen()) { gamePreviewRelease(false); gameSfxRelease(); }      // the tile's clip has the upper screen: it goes first
    for (int i = 0; i < 40 && (gamePreviewRestorePending() || !tex().stageOpen(screen, stage, border)); ++i) { gameCaseTick(); smallsAhead(); swiWaitForVBlank(); }
    if (!screen || !stage || !tex().stageOpen(screen, stage, border)) return false;
    for (int i = 0; i < 8 && tex().bgSubCommitQueued(); ++i) swiWaitForVBlank();
#if !QUICK_SWAP_MENU
    if (d2LeafStands()) { lowLevel = 16; fades = 1; }
#endif
    at(3); quickSwapTimes[7] = 2; gameCasePausePaint(true);      // the card's own drawing rests until Home has its picture back
    const int sel = !newPath.empty() ? -1 : chosen > 0 ? chosen : fromRow && rowOn() > 0 ? rowOn() : -1; if (!newPath.empty()) for (int i = 0; i < 4 && (placesDue = true, placesStep(), placesDue); ++i) ;      // (the running game's last save counts as of now)
    all->rules.open(count, sel, homeMenuCanStay(), nobody(), !newPath.empty());
    for (int i = 1; i < count; ++i) smallStep(i);       // the page comes with all of them, not one white
    at(4);
    // Whose picture stands above now: the held game's own, or the one on Home's card. It is the same card from here on. Home's own picture waits in the held copy, which shows until the blank below
    const int on = stands || risen ? 0 : cardOf(); armCopyMem32(all->shown + 20 * 256, screen + 20 * 256, 172 * 512); if (!stands) topSpritesKeep(all->shown);
    zoomWas = 0;                                        // (the last ride ended in a game: one picture more of it came here, the bare wallpaper around an empty card)
    zoomT = goT = waiting = topJob = jobNext = 0; full = goesBack = rowDue = outDue = ended = returns = refuse = handed = false; said = -1; recall = 0; topLarge = -1; lent = 0; oldUp = stands ? nullptr : all->shown;
    crossT = D2CrossSteps; bareT = 0; homeLies = crossBack = false; barStep(); if (oldUp) differsIn(oldUp, false); if (risen) while (largeStep(0, Piece)) ; sceneOpens(on, risen, risen && fromRow ? cardOf() : -1);
    at(5);
    next = Shot(); next.homeDy = stroke ? hgHwStrokeDown() : 0; bool lies = false;
#if QUICK_SWAP_MENU
    if (next.homeDy == 192) { next.dy = 40; next.level = 1; }
#else
    // The page comes out of what stands on this screen, in its place: the game's own picture, the plain colour, Home's page, or one of them half gone over into another already.
    if (!d2LeafStands()) {
        if (next.homeDy >= 192) { lowLevel = 0; fades = 1; d2LeafPlain(); }
        else {
            all->low.file.close(); all->low.id = -1; all->low.ready = false; int is = 0; for (int i = 0; i < 20 && !(is = d2PageBegin()); ++i) swiWaitForVBlank();
            if (is > 0) { covers = homeLies = true; d2CrossLeaves(all->low.dots); d2CrossBetween(all->low.dots, all->page); }
            d2PageEnd();
        }
    }
    lies = d2LeafStands(); if (lies) { next.homeDy = 192; crossT = 0; }
    if (fades) { for (int i = 0; lowLevel && i < 8; ++i) swiWaitForVBlank(); lowLevel = 0; swiWaitForVBlank(); d2LeafFill(all->page); next.level = 0; }
#endif
    shot = next; if (lies) d2LeafIs(all->page); else d2LeafOpen(all->page);
    if (fades) fades = 2;                               // it comes from the next blank on, a step in each: both screens stood still until the upper one was made, too
    sceneUpper(); quickSwapTimes[7] = 3;
    if (static bool on; !on) { on = true; threadPrepare(&all->thread, paints, nullptr, all->stack + sizeof(all->stack), MAIN_THREAD_PRIO - 2); threadAttachLocalStorage(&all->thread, nullptr); threadStart(&all->thread); }
    at(6);
    // both screens in one blank, and the held game's picture has come to rest before
    for (int i = 0; i < 40 && stroke && hgHwStrokeUpperOn() && (!hgHwStrokeUpperRests() || dropped != LargeDrop); ++i) { swiWaitForVBlank(); if (!fades && crossT < D2CrossSteps - 2) d2CrossStep(all->page, crossT++); }      // (below it begins already and goes on: that has nothing to wait for. The last two steps are the painter's)
    if (stands) menuHomePlain(true);
    int tries = 4; do swiWaitForVBlank(); while ((REG_VCOUNT < 192 || REG_VCOUNT > 250) && --tries);
    { const auto ime = REG_IME; REG_IME = 0; hgHwVisitRest(); if (stands) { hgHwPhotoReleased(); topSpritesRelease(); } if (risen) { topSpritesStay(); homeWayStands = false; } layLate = 0; if (fades) { if (crossT < D2CrossSteps - 2) ++crossT; shot.level = next.level = lowLevel = rise(crossT); } up = true; covers = false; REG_IME = ime; }
    if (!fades && crossT < D2CrossSteps - 2) d2CrossStep(all->page, crossT++);      // (the painter begins a refresh from now: the page took no step in this one)
    at(7);
    if (stands) topSpritesKeep(all->shown);
    lastVb = openVb = __hg_vblank_count; lit = true; homeSoundSwap(6); quickSwapTimes[7] = 4;
    return true;
}
