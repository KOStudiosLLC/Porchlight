// footer_strip_test.cpp - footer B's hints against the registry rows that act.
//
// Built by footer_strip_test.py with the REAL navFooterStrip.h (what the bar and
// every sheet's strip say, and how a hint is drawn) and the REAL input registry
// (common/navShortcutTable.h, navInputArbiter.h). Nothing here restates a rule;
// it feeds the product's code every state and reads what it decided and drew.
//
//   footer_strip_test bar <verbs.txt>    every Browse / Recent / carry state
//   footer_strip_test sheet <rows.txt>   every sheet row the menu prints
//
// Each FAIL line starts with a tag the driver's negative controls name:
//   [ROW]     a hint whose key no live row of the owner answers, or whose
//             recorded action is not that row's
//   [INTENT]  a live row the bar exists to show is missing (Menu, Recent/Folders,
//             the primary action, the carry's two words)
//   [SETTLE]  "Choose" when the step does not change the verb, or no neutral
//             word when it does
//   [DRAW]    ink outside its place or the bar, off the bar's axis, SELECT moved
//   [FIT]     a word the bar can say does not fit its place in either weight
//   [TOUCH]   a column of a place's ink does not answer that place's key
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <set>
#include <string>
#include <vector>

#include "navFooterStrip.h"
#include "navSystemFont.h"
#include "navButtonMarks.h"

// The console takes these three from FontGraphic.cpp; here they are the same
// header-only system font.
int navFooterTextInk(const char16_t *s, size_t n, int *left, int weight) { return navSysTextInk(s, n, left, weight); }
void navFooterTextDraw(uint8_t *buf, int w, int h, int x, int baseline, const char16_t *s, size_t n,
                       uint8_t ink, int weight) { navSysTextDraw(buf, w, h, x, baseline, s, n, ink, 0, weight); }
bool navFooterTextCovers(const char16_t *s, size_t n) { return navSysFontCovers(s, n); }
static_assert(NavFooter::CapCentre == NAV_SYSFONT_CAP_CENTRE, "the strip's capitals centre is the system font's");

using namespace NavFooter;
using namespace NavArb;

static unsigned checks = 0, failures = 0;
// Every kind of failure is printed (up to 12 of each), so one flood cannot
// hide another from the driver's negative controls.
static void fail(const char *tag, const std::string &what) {
    ++failures;
    static std::vector<std::pair<std::string, unsigned>> seen;
    for (auto &t : seen)
        if (t.first == tag) { if (++t.second <= 12) std::printf("FAIL: [%s] %s\n", tag, what.c_str()); return; }
    seen.push_back({tag, 1});
    std::printf("FAIL: [%s] %s\n", tag, what.c_str());
}
static void expect(bool ok, const char *tag, const std::string &what) { ++checks; if (!ok) fail(tag, what); }

static std::u16string utf16(const std::string &s) {
    std::u16string out;
    for (size_t i = 0; i < s.size();) {
        unsigned c = (unsigned char)s[i], n = 0, cp = 0;
        if (c < 0x80) { cp = c; n = 1; }
        else if ((c >> 5) == 6) { cp = c & 31; n = 2; }
        else if ((c >> 4) == 14) { cp = c & 15; n = 3; }
        else { cp = c & 7; n = 4; }
        for (unsigned k = 1; k < n && i + k < s.size(); ++k) cp = (cp << 6) | ((unsigned char)s[i + k] & 63);
        i += n;
        if (cp >= 0x10000) { cp -= 0x10000; out += (char16_t)(0xD800 + (cp >> 10)); out += (char16_t)(0xDC00 + (cp & 1023)); }
        else out += (char16_t)cp;
    }
    return out;
}
static std::string utf8(const std::u16string &s) {
    std::string out;
    for (char16_t c : s) {
        if (c < 0x80) out += (char)c;
        else if (c < 0x800) { out += (char)(0xC0 | (c >> 6)); out += (char)(0x80 | (c & 63)); }
        else { char b[16]; std::snprintf(b, sizeof b, "<U+%04X>", (unsigned)c); out += (c >= 0xE000 && c <= 0xE07E) ? b : std::string(1, '?'); }
    }
    return out;
}
static std::string describe(const Strip &s) {
    std::string out;
    for (int i = 0; i < Slots; ++i) {
        const Hint &h = s.slot[i];
        out += "[";
        if (h.keycap) out += "SELECT ";
        out += utf8(hintText(h));
        out += "]";
    }
    return out;
}

// ---- the registry's own answers, independently of navFooterStrip.h --------------
static const Row *liveRow(uint32_t key, unsigned ctx, uint32_t cond) {
    for (unsigned i = 0; i < kShortcutCount; ++i) {
        const Row &r = kShortcuts[i];
        if (!(r.sources & SrcPhysical) || !rowLive(r, ctx, cond)) continue;
        if (r.kind != Press && r.kind != Repeat && r.kind != Tap && r.kind != Continuous && r.kind != Hold) continue;
        if (r.keys & key) return &r;
    }
    return nullptr;
}
static bool actionLive(uint16_t action, unsigned ctx, uint32_t cond) {
    for (unsigned i = 0; i < kShortcutCount; ++i) {
        const Row &r = kShortcuts[i];
        if (r.action == action && (r.sources & SrcPhysical) && rowLive(r, ctx, cond)) return true;
    }
    return false;
}
// The key each authored mark stands for, as navButtonMarks.h names them.
static uint32_t markKey(char16_t m) {
    switch (m) {
        case 0xE000: return KA; case 0xE001: return KB; case 0xE002: return KX; case 0xE003: return KY;
        case 0xE004: return KL; case 0xE005: return KR; case 0xE079: return KUp; case 0xE07A: return KDown;
        case 0xE07B: return KLeft; case 0xE07C: return KRight; case 0xE07D: return KUp | KDown;
        case 0xE07E: return KLeft | KRight; case 0xE006: return Dpad; default: return 0;
    }
}

// Every hint in a strip: its keys answered by live rows of the owner, and the
// action it recorded is the row's.
static void checkRows(const Strip &s, unsigned ctx, uint32_t cond, const std::string &where) {
    for (int i = 0; i < Slots; ++i) {
        const Hint &h = s.slot[i];
        if (h.empty()) continue;
        ++checks;
        if (h.keycap) {
            const Row *r = liveRow(KSelect, ctx, cond);
            if (!r || r->action != h.action) fail("ROW", where + ": SELECT shown with no live SELECT row");
            continue;
        }
        const Row *first = nullptr;
        for (int k = 0; k < h.marks; ++k) {
            const Row *r = liveRow(markKey(h.mark[k]), ctx, cond);
            if (!r) { fail("ROW", where + ": place " + std::to_string(i) + " promises " + utf8(hintText(h)) + " but no live row answers its key"); break; }
            if (!first) first = r;
        }
        if (first && first->action != h.action)
            fail("ROW", where + ": place " + std::to_string(i) + " records action " + std::to_string(h.action) +
                        ", the row answering its key is " + std::to_string(first->action));
    }
}

// ---- drawing ------------------------------------------------------------------------
static uint8_t buf[256 * 192];
struct Box { bool any = false; int x0 = 999, x1 = -1, y0 = 999, y1 = -1; };
static Box inkIn(int x0, int x1, int y0, int y1) {
    Box b;
    for (int y = std::max(0, y0); y <= std::min(191, y1); ++y)
        for (int x = std::max(0, x0); x <= std::min(255, x1); ++x)
            if (buf[y * 256 + x]) { b.any = true; b.x0 = std::min(b.x0, x); b.x1 = std::max(b.x1, x); b.y0 = std::min(b.y0, y); b.y1 = std::max(b.y1, y); }
    return b;
}
static int placeWidth(const Strip &s, int i) {
    return barSlotWidth(i) + (i == 1 && s.slot[2].empty() ? BarRight - BarSlotX[2] + NAV_GROUP_GAP_MIN : 0);
}

static void checkDrawn(const Strip &raw, const std::string &where) {
    static std::set<std::string> seen;   // many states show the same bar: each bar is drawn once
    if (!seen.insert(describe(raw)).second) return;
    for (int weight = 0; weight < 2; ++weight) {
        Strip s = raw;
        barPack(s, weight);
        if (!s.packed()) for (int i = 0; i < 3; ++i) if (!s.slot[i].empty()) s.slot[i] = fitHint(s.slot[i], placeWidth(s, i), weight);
        std::memset(buf, 0, sizeof buf);
        for (int i = 0; i < 3; ++i)
            if (!s.slot[i].empty()) drawHint(buf, 256, 192, s.packed() ? s.at[i] : BarSlotX[i], BarBaseline, s.slot[i], (uint8_t)(1 + i), weight);
        const std::string w = where + (weight ? " (bold)" : " (regular)");
        const Box all = inkIn(0, 255, 0, 191);
        ++checks;
        if (all.any && (all.x0 < NAV_FOOTER_X || all.x1 >= NAV_FOOTER_X + NAV_FOOTER_W || all.y0 < NAV_BAR_TOP || all.y1 > NAV_BAR_BOTTOM))
            fail("DRAW", w + ": ink x " + std::to_string(all.x0) + ".." + std::to_string(all.x1) + " rows " +
                         std::to_string(all.y0) + ".." + std::to_string(all.y1) + " leaves the bar between the page arrows");
        for (int i = 0; i < 3; ++i) {
            const Hint &h = s.slot[i];
            if (h.empty()) continue;
            // This place's ink, by its own palette index.
            Box b;
            for (int y = 0; y < 192; ++y)
                for (int x = 0; x < 256; ++x)
                    if (buf[y * 256 + x] == 1 + i) { b.any = true; b.x0 = std::min(b.x0, x); b.x1 = std::max(b.x1, x); b.y0 = std::min(b.y0, y); b.y1 = std::max(b.y1, y); }
            ++checks;
            if (!b.any) { fail("DRAW", w + ": place " + std::to_string(i) + " drew nothing"); continue; }
            const int from = s.packed() ? s.at[i] : BarSlotX[i];
            if (b.x0 != from) fail("DRAW", w + ": place " + std::to_string(i) + " starts at x " + std::to_string(b.x0) + ", its place is " + std::to_string(from));
            if (b.x1 >= from + (s.packed() ? hintInk(h, weight) : placeWidth(s, i))) fail("DRAW", w + ": place " + std::to_string(i) + " runs to x " + std::to_string(b.x1) + " past its width");
            if (h.keycap) {
                const Box k = inkIn(from, from + NAV_SELECT_W - 1, NAV_BAR_TOP, NAV_BAR_BOTTOM);
                if (k.y0 != NAV_BAR_SELECT_Y || k.y1 != NAV_BAR_SELECT_Y + NAV_SELECT_H - 1)
                    fail("DRAW", w + ": SELECT rows " + std::to_string(k.y0) + ".." + std::to_string(k.y1) + ", the bar's are 177..185");
            } else {
                const int idx = navMarkIndex((uint16_t)h.mark[0]);
                const Box m = inkIn(from, from + (h.arrow && h.marks < 2 ? ArrowW : navMarks[idx].w) - 1, NAV_BAR_TOP, NAV_BAR_BOTTOM);
                const int half = ((h.arrow && h.marks < 2 ? ArrowH : navMarks[idx].h) - 1) / 2;
                if (h.arrow) {   // solid, and pointing where its key goes: one dot at the tip, nine at the foot
                    const int x0 = from + arrowAt(h, weight);
                    auto row = [&](int y) { int n = 0; for (int x = 0; x < ArrowW; ++x) n += buf[y * 256 + x0 + x] != 0; return n; };
                    for (int r = 0; r < ArrowH; ++r)
                        if (row(NAV_BAR_AXIS - ArrowH / 2 + r) != 1 + 2 * (markKey(h.mark[h.marks - 1]) == KUp ? r : ArrowH - 1 - r))
                            fail("ARROW", w + ": the arrow does not point where its key goes");
                }
                if (m.y0 != NAV_BAR_AXIS - half || m.y1 != NAV_BAR_AXIS + half)
                    fail("DRAW", w + ": mark of place " + std::to_string(i) + " rows " + std::to_string(m.y0) + ".." + std::to_string(m.y1) + " is off the axis 181");
            }
            // Touch: every column of this place's ink answers this place's key.
            for (int x = b.x0; x <= b.x1; ++x) {
                ++checks;
                if (barPlaceAt(s, x) != i || barPlaceKeys(s, i) != (h.keycap ? KSelect : markKey(h.mark[0]))) {
                    fail("TOUCH", w + ": a tap at x " + std::to_string(x) + " does not answer place " + std::to_string(i));
                    break;
                }
            }
            // Places never touch: at least a group gap between inks.
            if (i > 0 && !s.slot[i - 1].empty()) {
                Box p;
                for (int y = 0; y < 192; ++y) for (int x = 0; x < 256; ++x)
                    if (buf[y * 256 + x] == i) { p.any = true; p.x1 = std::max(p.x1, x); }
                if (p.any && b.x0 - p.x1 - 1 < NAV_GROUP_GAP_MIN)
                    fail("DRAW", w + ": places " + std::to_string(i - 1) + " and " + std::to_string(i) + " are " + std::to_string(b.x0 - p.x1 - 1) + " px apart");
            }
        }
    }
}

static void checkFits(const std::u16string &word, char16_t mark, bool keycap, int place, const std::string &what, char16_t arrow = 0) {
    for (int weight = 0; weight < 2; ++weight) {
        Hint h; h.word = word; h.keycap = keycap;
        if (!keycap) { h.mark[0] = mark; h.marks = 1; h.arrow = arrow || mark == 0xE079 || mark == 0xE07A; }
        if (arrow) { h.mark[1] = arrow; h.marks = 2; }
        Strip s; s.slot[place] = h;
        ++checks;
        if (hintInk(h, weight) > placeWidth(s, place))
            fail("FIT", what + " \"" + utf8(word) + "\" is " + std::to_string(hintInk(h, weight)) + " px in the " +
                        (weight ? "bold" : "regular") + " weight; place " + std::to_string(place) + " has " + std::to_string(placeWidth(s, place)));
    }
}

// The middle word between its neighbours: whole, in its place, whatever comes behind it (checkFits() measures it with nothing there,
// where a longer one fits). A word in the player's language stands wherever it can; else the English one does.
static void checkMiddle(const std::u16string &word, char16_t mark, const char16_t *english, const std::string &what) {
    for (int weight = 0; weight < 2; ++weight) {
        Hint h; h.mark[0] = mark; h.marks = 1; h.word = word;
        const bool can = navFooterTextCovers(word.data(), word.size()) && hintInk(h, weight) <= BarSlotX[2] - NAV_GROUP_GAP_MIN - BarSlotX[1];
        const std::u16string said = h.word = barWord(mark, word, english, weight);
        const std::string where = what + " \"" + utf8(word) + "\"" + (weight ? " (bold)" : " (regular)");
        ++checks;
        expect(said == (can ? word : std::u16string(english)), "FIT", where + ": the bar says \"" + utf8(said) + "\"");
        expect(fitHint(h, barSlotWidth(1), weight).word == said && BarSlotX[1] + hintInk(h, weight) + NAV_GROUP_GAP_MIN <= BarSlotX[2], "FIT", where + " does not stand whole beside its neighbour");
    }
}

static int barMode(const char *verbsPath) {
    const unsigned owners[] = {CtxBrowse, CtxRecent, CtxCarry, CtxDetails, CtxDialog, CtxPrompt, CtxSelectMenu,
                               CtxPrefs, CtxPerGame, CtxCheats, CtxTransition, CtxLidShut, CtxCommitted};
    const uint32_t bits[] = {FLibrary, FKiosk, FCanDelete, FHookHold, FDsiBrightness, FReadOnly};
    const Selection sels[] = {SelNone, SelOpen, SelBack, SelPlay};
    const uint32_t prims[] = {0, KA, KY};
    const char16_t *verbs[] = {u"Open", u"Back", u"Play"};
    unsigned states = 0;
    for (unsigned ctx : owners)
        for (unsigned m = 0; m < (1u << (sizeof(bits)/sizeof(bits[0]))); ++m) {
            uint32_t cond = 0;
            for (unsigned b = 0; b < sizeof(bits)/sizeof(bits[0]); ++b) if (m & (1u << b)) cond |= bits[b];
            if (ctx == CtxCarry) {
                const char16_t *drops[] = {u"Put back", u"Put here", u"Make a folder", u"Put in folder", u"Move here", u""};
                const char16_t *backs[] = {u"Cancel", u"Not now", u""};
                for (auto d : drops) for (auto cancel : backs) for (int down = -1; down <= 1; ++down) {
                    const char16_t *b = down < 0 && *cancel ? u"Back" : cancel;   // the one word Down goes back with (fileBrowse.cpp carryFooter)
                    BarState s; s.ctx = ctx; s.cond = cond; s.drop = d; s.back = b; s.down = down;
                    const Strip out = barStrip(s, nullptr, kShortcuts, kShortcutCount);
                    const std::string where = "carry cond " + std::to_string(cond) + " " + describe(out);
                    ++states;
                    checkRows(out, ctx, cond, where);
                    expect(out.slot[1].empty() == (!*d || !actionLive(ActCarryDrop, ctx, cond)), "INTENT", where + ": the drop word");
                    for (int i = 0; i < 2; ++i) if (!out.slot[i].empty()) {
                        const bool said = out.slot[i].arrow && out.slot[i].marks == 2 && out.slot[i].mark[1] == 0xE07A;
                        const bool plain = !out.slot[i].arrow && out.slot[i].marks == 1;
                        const bool does = down == (i ? 1 : -1) && actionLive(ActCarryDropDown, ctx, cond);
                        expect(does ? said : plain, "INTENT", where + ": Down is said where it acts, and only there");
                    }
                    expect(out.slot[0].empty() == (!*b || !actionLive(ActCarryCancel, ctx, cond)), "INTENT", where + ": the back word");
                    checkDrawn(out, where);
                }
                continue;
            }
            for (Selection sel : sels) for (uint32_t prim : prims) for (int settling = 0; settling < 2; ++settling)
                for (int v = 0; v < 3; ++v) for (int shownKind = 0; shownKind < 3; ++shownKind) for (int at = 0; at < 3; ++at) {
                    if (sel == SelNone && prim) continue;
                    BarState s; s.ctx = ctx; s.cond = cond; s.selection = sel; s.primary = prim;
                    s.settling = settling; s.verb = verbs[v];
                    s.place = NavPlace::Kind(at); s.onlyGames = at == 1;
                    BarState settledState = s; settledState.settling = false;
                    const Strip settledStrip = barStrip(settledState, nullptr, kShortcuts, kShortcutCount);
                    Hint shown;   // 0: nothing shown, 1: the same as this entry's, 2: something else
                    if (shownKind == 1) shown = settledStrip.slot[1];
                    if (shownKind == 2) { shown.mark[0] = 0xE000; shown.marks = 1; shown.word = u"Zzz"; }
                    const Strip out = barStrip(s, &shown, kShortcuts, kShortcutCount);
                    ++states;
                    const std::string where = std::string("ctx ") + ctxName(ctx) + " cond " + std::to_string(cond) +
                        " sel " + std::to_string(sel) + " primary " + std::to_string(prim) + (settling ? " settling" : "") +
                        " shown " + std::to_string(shownKind) + " " + describe(out);
                    checkRows(out, ctx, cond, where);
                    const bool bar = ctx == CtxBrowse || ctx == CtxRecent;
                    if (!bar) { expect(out.count() == 0, "INTENT", where + ": a bar outside Browse/Recent/carry"); continue; }
                    const Row *sel0 = liveRow(KSelect, ctx, cond), *a = liveRow(KA, ctx, cond), *y = liveRow(KY, ctx, cond);
                    const bool activate = a && a->action == ActActivate;
                    const Row *b = liveRow(KB, ctx, cond);
                    const bool wayOut = at && b && b->action == ActBack;   // in a folder B leads out: the first place says where
                    if (wayOut) expect(out.slot[0].action == ActBack && out.slot[0].word == (at == 1 ? u"Folders" : u"Back"), "INTENT", where + ": the way out of a folder");
                    else expect(!out.slot[0].empty() == (sel0 && sel0->action == ActSelectMenu) && !out.slot[0].marks, "INTENT", where + ": Menu");
                    const bool toOther = ctx == CtxRecent ? actionLive(ActToBrowse, ctx, cond) && liveRow(KDown, ctx, cond)
                                                          : liveRow(KUp, ctx, cond) && liveRow(KUp, ctx, cond)->action == ActToRecent;
                    expect(!out.slot[2].empty() == toOther, "INTENT", where + ": Recent/Folders");
                    if (toOther) expect(out.slot[2].arrow && out.slot[2].word == (ctx == CtxBrowse ? u"Recent" : at == 1 ? u"Games" : u"Folders"), "INTENT", where + ": what lies there");
                    if (sel != SelNone && !settling) {
                        const bool want = prim == KY ? y && y->action == ActDetails : prim == KA ? activate : false;
                        expect(!out.slot[1].empty() == want, "INTENT", where + ": the primary action");
                    }
                    if (sel == SelNone) expect(out.slot[1].empty(), "INTENT", where + ": no primary without a selection");
                    // Settling: the neutral word only when the step changes the verb.
                    if (sel != SelNone && settling) {
                        // Nothing to change: the place shows what this entry offers
                        // already (or nothing, and it offers nothing).
                        const bool same = shownKind == 1 || (shownKind == 0 && settledStrip.slot[1].empty());
                        const bool choose = !out.slot[1].empty() && out.slot[1].word == u"Choose";
                        if (same) expect(out.slot[1] == settledStrip.slot[1], "SETTLE", where + ": a step that keeps the verb must not flicker to Choose");
                        else expect(choose == activate, "SETTLE", where + ": a step that changes the verb says Choose while it settles");
                    }
                    checkDrawn(out, where);
                }
        }
    // The way back after a change, a game in "Deleted", and the question about it (navUndo.h).
    for (unsigned m = 0; m < 8; ++m) for (unsigned ctx : {unsigned(CtxBrowse), unsigned(CtxRecent)}) for (int at = 0; at < 3; ++at) for (int settling = 0; settling < 2; ++settling) {
        const uint32_t open = FLibrary | FHookHold | FCanDelete;
        BarState s; s.ctx = ctx; s.place = NavPlace::Kind(at); s.settling = settling;
        s.cond = open | (m & 1 ? FUndo : 0u) | (m & 2 ? FDeleted : 0u);
        if (m & 1) s.undo = u"Undo";
        const bool lies = m & 2, may = !(m & 4);
        if (!may) s.cond &= ~FCanDelete;
        s.selection = SelPlay; s.primary = lies ? KA : KY; s.verb = lies ? u"Restore" : u"Play";
        if (lies) s.gone = u"Delete";
        const Strip out = barStrip(s, nullptr, kShortcuts, kShortcutCount);
        const std::string where = std::string("undo ") + ctxName(ctx) + " " + std::to_string(m) + " " + describe(out);
        ++states;
        checkRows(out, ctx, s.cond, where);
        const bool offers = (m & 1) && ctx == CtxBrowse;   // Recent keeps B for its own way out, and nobody deletes there
        expect((out.slot[0].action == ActUndo) == offers, "INTENT", where + ": the way back is said where B takes it, and only there");
        if (offers) expect(out.slot[2].empty() && liveRow(KB, ctx, s.cond)->action == ActUndo, "INTENT", where + ": and it has the room");
        if (ctx == CtxBrowse && !settling) expect(out.slot[1].action == (lies ? ActRestore : ActDetails), "INTENT", where + ": what the first button does");
        if (ctx == CtxBrowse && !offers) expect((out.slot[2].action == ActRemoveDeleted) == (lies && may), "INTENT", where + ": X");
        if (ctx == CtxBrowse) checkDrawn(out, where);
    }
    for (int counts = 0; counts < 2; ++counts) {
        BarState s; s.ctx = CtxDialog; s.cond = FLibrary | FDeleted | (counts ? FPromptShown : 0u); s.keep = u"Cancel"; s.remove = u"Hold to delete";
        const Strip out = barStrip(s, nullptr, kShortcuts, kShortcutCount);
        const std::string where = "the question " + describe(out);
        checkRows(out, CtxDialog, s.cond, where);
        expect(out.slot[1].empty() == !counts && out.slot[2].empty(), "INTENT", where + ": the word for yes comes with the moment it counts");
        checkDrawn(out, where);
    }
    // Every word the bar can say fits its place in both weights.
    checkFits(u"Menu", 0, true, 0, "Menu");
    for (auto w : {u"Choose", u"Details", u"Open", u"Back", u"Play"}) checkMiddle(w, 0xE000, w, "primary");
    // The bars that pack say their words whole; one that is too long for all of it loses letters, never a neighbour.
    const char16_t *packs[][3] = {{u"Undo", u"Details", u""}, {u"Back", u"Restore", u"Delete"}, {u"Cancel", u"Hold to delete", u""}, {u"Undo delete", u"Details", u""}, {u"Undo delete", u"Choose", u""}, {u"Undo delete", u"Restore", u""}, {u"Back", u"Restore", u"Remove"},
                                  {u"Back", u"Choose", u"Remove"}, {u"Keep", u"Hold to remove", u""}, {u"A word much longer than the whole bar", u"Details", u""}, {u"Keep", u"A word much longer than the whole bar", u""}};
    for (const auto &words : packs) for (int weight = 0; weight < 2; ++weight) {
        Strip s; s.packs = true;
        for (int i = 0; i < 3; ++i) if (*words[i]) { s.slot[i].mark[0] = i == 0 ? 0xE001 : i == 1 ? 0xE000 : 0xE002; s.slot[i].marks = 1; s.slot[i].word = words[i]; }
        barPack(s, weight);
        int right = 0;
        for (int i = 0; i < 3; ++i) if (*words[i]) {
            const int at = s.packed() ? s.at[i] : BarSlotX[i];
            expect(at >= right && at + hintInk(s.slot[i], weight) <= BarRight, "FIT", utf8(words[i]) + " leaves the bar or its neighbour");
            expect(s.slot[i].word == words[i] || words[i][0] == u'A', "FIT", utf8(words[i]) + " is cut");
            right = at + hintInk(s.slot[i], weight) + NAV_GROUP_GAP_MIN;
        }
    }
    for (auto w : {u"Recent", u"Folders", u"Games"}) checkFits(w, 0xE079, false, 2, "view");
    for (auto w : {u"Folders", u"Back"}) checkFits(w, 0xE001, false, 0, "way out");
    for (auto w : {u"Cancel", u"Not now"}) checkFits(w, 0xE001, false, 0, "carry back");
    for (auto w : {u"Put back", u"Put here", u"Make a folder", u"Put in folder", u"Move here"}) checkFits(w, 0xE000, false, 1, "carry drop", 0xE07A);
    // The shipped translations of Open / Back / Play: the system font's own
    // ones that fit (for the others the English word: barWord()).
    std::ifstream in(verbsPath);
    std::string line;
    unsigned translations = 0, fallback = 0;
    while (std::getline(in, line)) {
        const size_t tab = line.find('\t');
        if (tab == std::string::npos) continue;
        const std::u16string word = utf16(line.substr(tab + 1));
        const std::string from = line.substr(0, tab);
        const char16_t *english = from.find(":BACK") != from.npos ? u"Back" : from.find(":NAV_OPEN") != from.npos ? u"Open" : u"Play";
        ++(navFooterTextCovers(word.data(), word.size()) ? translations : fallback);
        checkMiddle(word, 0xE000, english, "translation " + from);
    }
    std::printf("INFO: %u bar states, %u translated verbs in the system font, %u fall back to English\n", states, translations, fallback);
    return 0;
}

// Sheet rows: "<id>\t<ctx>\t<cond>\t<row>" in, one line per hint out:
//   HINT <id> <mark> <action> <rowKeys> <legacy>   bound to that row
//   DROP <id> <mark>                               no live row answers it
static int sheetMode(const char *rowsPath) {
    std::ifstream in(rowsPath);
    std::string line;
    unsigned rows = 0;
    while (std::getline(in, line)) {
        std::vector<std::string> f;
        size_t a = 0;
        for (int k = 0; k < 3; ++k) { const size_t t = line.find('\t', a); if (t == std::string::npos) break; f.push_back(line.substr(a, t - a)); a = t + 1; }
        if (f.size() != 3) continue;
        const std::string id = f[0];
        const unsigned ctx = (unsigned)std::stoul(f[1]);
        const uint32_t cond = (uint32_t)std::stoul(f[2]);
        const std::u16string row = utf16(line.substr(a));
        Hint parsed[8];
        const int n = parseRow(row, parsed, 8);
        const Strip s = sheetStrip(parsed, n, ctx, cond, kShortcuts, kShortcutCount);
        ++rows;
        checkRows(s, ctx, cond | FPromptShown, "sheet " + id + " " + describe(s));
        for (int i = 0; i < n; ++i)
            for (int k = 0; k < parsed[i].marks; ++k) {
                const char16_t m = parsed[i].mark[k];
                bool kept = false;
                for (const Hint &h : s.slot) for (int j = 0; j < h.marks; ++j) kept |= h.mark[j] == m && h.word == parsed[i].word;
                if (!kept) { std::printf("DROP %s %04X\n", id.c_str(), (unsigned)m); continue; }
                const Row *r = liveRow(markKey(m), ctx, cond | FPromptShown);
                std::printf("HINT %s %04X %u %u %d\n", id.c_str(), (unsigned)m, r ? r->action : 0, r ? r->keys : 0,
                            r ? ((r->flags & Legacy) ? 1 : 0) : 0);
            }
        // Order: B first, then A, then Y, then the rest; nothing twice.
        int last = -1;
        for (const Hint &h : s.slot) {
            if (h.empty()) continue;
            ++checks;
            if (sheetOrder(h) < last) fail("ROW", "sheet " + id + ": hints out of the strip's order " + describe(s));
            last = sheetOrder(h);
        }
    }
    std::printf("INFO: %u sheet rows\n", rows);
    return 0;
}

// Home's own three words (navFooter.cpp barNow): built with HOME_GUEST, and as the menu, which draws them ahead for Home (homePageStill).
static int homeMode() {
    // All three stand beside each other, so the middle one has only its own place.
    auto whole = [](char16_t mark, const char16_t *word, int place) {
        Hint h; h.mark[0] = mark; h.marks = 1; h.word = word; h.arrow = mark == 0xE079;
        for (int weight = 0; weight < 2; ++weight)
            expect(fitHint(h, barSlotWidth(place, HomeMiddleX), weight).word == h.word, "FIT", "Home cuts " + utf8(h.word) + (weight ? " (bold)" : " (regular)"));
    };
    whole(0xE002, u"Close", 0);
    for (auto w : {u"Resume", u"Play", u"Open", u"Back", u"Choose"}) whole(0xE000, w, 1);
    // The first place's other words, beside whatever the middle can say there; both keep their gap.
    for (auto w : {u"Close", u"Folders", u"Back", u"Resume"}) for (auto m : {u"Play", u"Open", u"Back", u"Choose"}) for (int weight = 0; weight < 2; ++weight) {
        Hint a, b; a.mark[0] = 0xE001; b.mark[0] = 0xE000; a.marks = b.marks = 1; a.word = w; b.word = m;
        const int first = barFirstWidth(b, weight), x = barMiddleX(a, weight);
        expect(fitHint(a, first, weight).word == a.word, "FIT", "Home cuts " + utf8(a.word) + " beside " + utf8(b.word));
        expect(x - BarSlotX[0] - hintInk(a, weight) >= NAV_GROUP_GAP_MIN && x + hintInk(b, weight) + NAV_GROUP_GAP_MIN <= BarSlotX[2],
               "FIT", "Home's " + utf8(a.word) + " and " + utf8(b.word) + " stand too close");
    }
    whole(0xE003, u"Details", 2);
    for (auto w : {u"Recent", u"Folders", u"Games"}) whole(0xE079, w, 2);
    // The menu draws the waiting game's bar ahead for Home: "Close" leaves the middle place where it is, and both programs cut there at the same dot.
    Hint close; close.mark[0] = 0xE002; close.marks = 1; close.word = u"Close";
    for (int weight = 0; weight < 2; ++weight) expect(barMiddleX(close, weight) == BarSlotX[1], "FIT", "Close moves the middle place");
    expect(barSlotWidth(1, HomeMiddleX) == BarSlotX[2] - NAV_GROUP_GAP_MIN - HomeMiddleX, "FIT", "the middle place Home has is not the one the menu draws into");
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 3) { std::printf("usage: footer_strip_test bar|sheet <file>\n"); return 2; }
    const int r = std::strcmp(argv[1], "home") == 0 ? homeMode() : std::strcmp(argv[1], "bar") == 0 ? barMode(argv[2]) : sheetMode(argv[2]);
    std::printf("SUMMARY: %u checks, %u failures\n", checks, failures);
    return r || failures ? 1 : 0;
}
