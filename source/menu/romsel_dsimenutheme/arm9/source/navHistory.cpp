#include "navInFolder.h"
#include <nds.h>
#include <stdio.h>
#include "navHistory.h"
#include "navUndo.h"
#include "common/powerTapReply.h"   // MENU_POWER_TAP_REPLY
#include "navGames.h"
#include "navHeaderLayout.h"
#include "navLibrary.h"
#include "navCatalogue.h"
#include "cardRun.h"
#include "gamePreview.h"
#include "gameSfx.h"
#include "fileBrowse.h"
#include "navInput.h"
#include "navTrace.h"
#include "common/inifile.h"
#include "common/twlmenusettings.h"
#include "common/systemdetails.h"
#include "graphics/fontHandler.h"
#ifdef HOME_GUEST_HW
#include "homeGuestRuntime.h"
#endif
#include "graphics/ThemeTextures.h"

extern volatile u32 vblankCount;
extern int file_count;
static CIniFile history;
static std::string historyPath;
static bool loaded = false, dirty = false;
static u32 changedAt = 0;

// Hex keys keep all FAT filename characters out of INI syntax, and retain
// the device prefix so an SD folder cannot collide with a flashcard folder.
static std::string key(const std::string &path) {
    static const char hex[] = "0123456789abcdef";
    std::string out;
    for (unsigned char c : path) { out += hex[c >> 4]; out += hex[c & 15]; }
    return out;
}

void navHistoryInit() {
    if (loaded) return;
    loaded = true;
    historyPath = std::string(sys().isRunFromSD() ? "sd:" : "fat:") + "/_nds/TWiLightMenu/nav-history.ini";
    history.LoadIniFile(historyPath);
}

void navHistoryRemember(const std::string &folder, const std::string &name, int index) {
    navHistoryInit();
    const std::string section = key(folder);
    if (history.GetString(section, "name", "") == name && history.GetInt(section, "index", -1) == index) return;
    history.SetString(section, "name", name);
    history.SetInt(section, "index", index);
    dirty = true;
    changedAt = vblankCount;
}

void navHistoryActivity() {
    if (dirty) changedAt = vblankCount;
}

std::string navHistoryName(const std::string &folder) {
    navHistoryInit();
    return history.GetString(key(folder), "name", "");
}

std::string navHistoryKept(const std::string &folder) {
    navHistoryInit();
    const std::string section = key(folder);
    return history.HasItem(section, "name") ? history.GetString(section, "name", "") : std::string();
}

int navHistoryIndex(const std::string &folder, int fallback) {
    navHistoryInit();
    return history.GetInt(key(folder), "index", fallback);
}

#if MENU_POWER_TAP_REPLY
// HasItem, not the defaulting GetInt: a miss must not write "powerTapSeen=0"
// into the file (inifile.h).
bool navHistoryReplySeen() {
    navHistoryInit();
    return history.HasItem("reply", "powerTapSeen") && history.GetInt("reply", "powerTapSeen", 0) != 0;
}
void navHistoryMarkReplySeen() {
    if (navHistoryReplySeen()) return;
    history.SetInt("reply", "powerTapSeen", 1);
    dirty = true;
    changedAt = vblankCount;
}
#endif

bool navHistoryPending() { return dirty; }

void navHistorySave(bool force) {
    const u32 now = vblankCount;
    if (!dirty || (!force && (u32)(now - changedAt) < NavHistoryPolicy::QuietVblanks)) return;
    const bool cardBusy = cardRunBusy();
    const bool irqEnabled = force || REG_IME != 0;
    const bool previewBusy = !force && gamePreviewBusy();
    const bool previewOwnsTop = !force && gamePreviewOwnsTopScreen();
    const bool sfxPriming = !force && gameSfxPriming();
    const bool inputPending = !force && navInputPending();
    const bool cardBudgetTaken = !force && navCardBudgetTaken();
    if (!NavHistoryPolicy::maySave(dirty, force, now, changedAt,
                                   irqEnabled, cardBusy, previewBusy,
                                   previewOwnsTop, sfxPriming,
                                   inputPending, cardBudgetTaken)) return;

    // Forced launch/exit saves retain their old behavior. Idle saves take the
    // iteration's one card-operation slot, then sample the VBlank queue again:
    // an edge arriving between the policy check and the write wins.
    if (!force) {
        navTakeCardBudget();
        if (navInputPending()) return;
    }

#ifdef HOME_GUEST_HW
    // All of it goes out in this one call. Home notes the selection's place a second after every move: a tap on POWER in the half second after that waited for a change that was done.
    struct Whole { const bool alone = !hgSdUnfinished(); bool saved = false; ~Whole() { if (alone && saved) hgSdWhole(); } } whole;
#endif
    static unsigned traceWrites = 0;
    const bool trace = navTrace() && traceWrites < 12;
    const u32 entryVb = trace ? vblankCount : 0;
    const u32 entryTicks = trace ? navTicks() : 0;
    const bool pendingBefore = trace && navInputPending();
    if (trace) navTraceState("history.write.begin");

    navLibrarySave();
    // navLibrarySave can itself be a synchronous replacement. If an input
    // landed during it, leave history dirty rather than immediately doing a
    // second rewrite. The next quiet idle iteration will retry it.
    if (!force && navInputPending()) {
        if (trace) {
            navTraceState("history.write.defer");
            char note[128];
            snprintf(note, sizeof(note), "nav: history flush defer q=%d/1 %lu->%luVB %luus",
                     pendingBefore ? 1 : 0, (unsigned long)entryVb,
                     (unsigned long)vblankCount,
                     (unsigned long)navTicksToUs(navTicks() - entryTicks));
            navLogNote(note);
            ++traceWrites;
        }
        return;
    }

    const bool saved = history.SaveIniFile(historyPath);
#ifdef HOME_GUEST_HW
    whole.saved = saved;
#endif
    if (saved) {
        dirty = false;
        navLogNote("nav: folder history saved");
    } else {
        changedAt = vblankCount;
        navLogNote("nav: folder history save failed; retrying");
    }
    if (trace) {
        const bool pendingAfter = navInputPending();
        navTraceState(saved ? "history.write.ok" : "history.write.fail");
        char note[128];
        snprintf(note, sizeof(note), "nav: history flush force=%d q=%d/%d %lu->%luVB %luus",
                 force ? 1 : 0, pendingBefore ? 1 : 0, pendingAfter ? 1 : 0,
                 (unsigned long)entryVb, (unsigned long)vblankCount,
                 (unsigned long)navTicksToUs(navTicks() - entryTicks));
        navLogNote(note);
        ++traceWrites;
    }
}

std::string navPageLabel() {
    if (navLibraryRecent() || file_count <= 40) return {};
    // Subtract before adding: even an extreme count cannot overflow here.
    const int pages = 1 + (file_count - 1) / 40;
    const int page = std::max(0, std::min(PAGENUM, pages - 1));
    return "Page " + std::to_string(page + 1) + " / " + std::to_string(pages);
}

bool navPageOnBottom() {
    if (gamePreviewDisplayedCoverage() > 0) return true;
    static int previousCount = -1, previousPage = -1;
    static bool fits = false;
    if (previousCount != file_count || previousPage != PAGENUM) {
        previousCount = file_count;
        previousPage = PAGENUM;
        fits = tex().pageCounterFits();
    }
    return !fits;
}

namespace {
bool headerActive = false, headerDirty = false;
int headerY = 0, headerWidth = 220, headerCountRoom = 0, headerCountMiddle = 0;
bool headerSays = false;   // what was just done stands there (NavUndo::line()), until that is over
u32 headerScrollEpoch = 0;
int headerLastSelection = -1, headerScrollPixel = -1;
std::u16string headerPath, headerCount;   // "Folders › Mario & Kirby", "4 / 12"
}

static bool carrySurface = false;
bool navControlHeaderVisible() { return headerActive || carrySurface; }
void navSetCarrySurface(bool carrying) { carrySurface = carrying; }

void navClearHeader() { headerActive = false; }

// Is the place one of the games' own row: it, a letter, or a folder in it? The folders above it (roms/nds) keep their own names, should Browse stand there.
bool navPlaceOfGames() {
    return NavGames::on() && (NavGames::at() != NavGames::At::Folder || NavPlace::kind(ms().romfolder[ms().secondaryDevice]) != NavPlace::Kind::Top);
}
NavPlace::Kind navPlaceKind() {
    static std::string of;
    static NavPlace::Kind kind = NavPlace::Kind::Top;
    const std::string &folder = ms().romfolder[ms().secondaryDevice];
    if (navPlaceOfGames()) {                                                      // there the row of the folders is the top, wherever on the card they lie
        if (NavGames::at() != NavGames::At::Folder) return NavGames::at() == NavGames::At::Row ? NavPlace::Kind::Top : NavPlace::Kind::InFolders;
        static std::string where; static NavPlace::Kind there = NavPlace::Kind::Top; static u32 looked = 0;
        if (folder != where || vblankCount - looked > 60) { where = folder; looked = vblankCount; there = NavGames::folderEndsInRow(folder) ? NavPlace::Kind::InFolders : NavPlace::Kind::Inside; }
        return there;
    }
    if (folder != of) { of = folder; kind = NavPlace::kind(folder); }
    return kind;
}
// The place in the words over the title: "Folders", "Folders/Mario & Kirby/Classics", "Folders/A - C"; "Games" when the row has no folder.
static std::string navPlaceName() {
    const std::string &folder = ms().romfolder[ms().secondaryDevice];
    if (NavGames::grouped()) return NavGames::letter() < 0 ? std::string(navLibraryGroupLabel()) : std::string(navLibraryGroupLabel()) + "/" + NavGames::under().name;
    if (!navPlaceOfGames()) return NavPlace::name(folder, navPlaceKind() == NavPlace::Kind::Top && !navRowHasFolders());
    if (NavGames::at() == NavGames::At::Row) return navRowHasFolders() ? "Folders" : "Games";
    if (NavGames::at() == NavGames::At::Letter) return "Folders/" + NavGames::under().name;
    const std::string in = NavGames::folderInRow(folder);
    if (in.empty()) return NavPlace::name(folder);
    std::string rest = folder.substr(in.size());
    while (!rest.empty() && rest.back() == '/') rest.pop_back();
    return "Folders/" + NavGames::label(in) + rest;
}

std::string navParentFolderLabel() {
    std::string folder = ms().romfolder[ms().secondaryDevice];
    while (!folder.empty() && folder.back() == '/') folder.pop_back();
    const auto slash = folder.find_last_of('/');
    if (!navLibraryRecent() && NavGames::grouped()) return navLibraryGroupLabel();
    if (navLibraryRecent() || slash == std::string::npos) return "Folders";
    if (navPlaceOfGames() && navPlaceKind() == NavPlace::Kind::InFolders) return "Folders";
    const std::string label = NavPlace::name(folder.substr(0, slash));
    const auto leaf = label.find_last_of('/');
    return leaf == std::string::npos ? label : label.substr(leaf + 1);
}

// slot: the tile the title is for (it may be drawn ahead of its press); -1: no tile, no count.
void navDrawFolderLabel(int y, int width, int slot) {
    if (ms().theme != TWLSettings::EThemeDSi || ms().macroMode) return;
    headerSays = (slot < 0 || slot == CURPOS) && !NavUndo::line().empty();   // (a neighbour's title is drawn ahead: for a step, and that ends it)
    if (headerSays) {
        if (navInFolderNamed()) navInFolderCount();
        headerActive = headerDirty = true; headerScrollEpoch = vblankCount; headerY = y; headerWidth = std::min(220, width);
        headerCount.clear(); headerPath = NavUndo::line();
        return;
    }
    if (navInFolderNamed()) { headerActive = false; navInFolderCount(); return; }   // it stands on the folder's front
    headerActive = headerDirty = true;
    headerScrollEpoch = vblankCount;
    headerY = y; headerWidth = std::min(220, width);
    headerCount.clear();
    if (navLibraryRecent()) { headerPath = u"Recently played"; return; }
    headerPath = FontGraphic::utf8to16(navPlaceName());
    for (size_t i = 0; (i = headerPath.find(u'/', i)) != std::u16string::npos; i += 3)
        headerPath.replace(i, 1, u" › ");
    if (slot < 0 || !file_count || navOnlyBackHere()) return;   // (a carried tile that is set down writes its title before it is down: with its new place)
    // The count's left end is fixed for a row: centred anew at every step the name would shake, a "1" is a narrow figure.
    // The line stands in the middle as if its count were halfway between the narrowest and the widest this row can show.
    const std::u16string total = u" / " + FontGraphic::utf8to16(std::to_string(file_count));
    headerCount = FontGraphic::utf8to16(std::to_string(PAGENUM * 40 + slot + 1)) + total;
    static int of = 0, narrow = 0, wide = 0;
    if (of != file_count) {
        int figure[10];
        for (int i = 0; i < 10; ++i) figure[i] = calcCompactFontWidth(std::u16string(1, u'0' + i));
        of = file_count; narrow = 999; wide = 0;
        for (int i = 1; i <= file_count; ++i) {
            int w = 0;
            for (int n = i; n; n /= 10) w += figure[n % 10];
            narrow = std::min(narrow, w); wide = std::max(wide, w);
        }
    }
    const int rest = calcCompactFontWidth(total);
    headerCountRoom = rest + wide; headerCountMiddle = rest + (narrow + wide) / 2;
}

void navHeaderAhead(bool on) {
    static struct { bool active, dirty, says; int y, width, room, middle, last, pixel; u32 epoch; std::u16string path, count; } kept;
    if (on) kept = {headerActive, headerDirty, headerSays, headerY, headerWidth, headerCountRoom, headerCountMiddle, headerLastSelection, headerScrollPixel, headerScrollEpoch, headerPath, headerCount};
    else {
        headerActive = kept.active; headerDirty = kept.dirty; headerSays = kept.says; headerY = kept.y; headerWidth = kept.width; headerCountRoom = kept.room; headerCountMiddle = kept.middle; headerLastSelection = kept.last;
        headerScrollPixel = kept.pixel; headerScrollEpoch = kept.epoch; headerPath = kept.path; headerCount = kept.count;
    }
}
void navPaintHeader() {
    if (!headerActive) return;
    extern FontGraphic *compactFont;
    const int h = compactFontHeight();
    if (headerSays && headerPath != NavUndo::line()) {   // it says something else now, or it is over: the place's own name is back, or in a folder nothing
        navDrawFolderLabel(headerY, headerWidth, CURPOS);
        if (!headerActive) {
            for (int row = std::max(0,headerY); row < std::min(192,headerY+h); ++row) memset(FontGraphic::textBuf[0]+row*256,0,256);
            fontTextTouched(false);
            return;
        }
    }
    // The count keeps its room; a name that does not fit in what is left runs in it.
    const int gap = headerCount.empty() ? 0 : calcCompactFontWidth(u"   "), room = gap ? gap + headerCountRoom : 0;
    const int width = headerWidth - room, fullLabelWidth = calcCompactFontWidth(headerPath);
    const int selection=CURPOS+PAGENUM*40;
    if(selection!=headerLastSelection ||
       (keysHeld()&(KEY_LEFT|KEY_RIGHT|KEY_UP|KEY_DOWN|KEY_L|KEY_R|KEY_TOUCH))) headerScrollEpoch=vblankCount;
    headerLastSelection=selection;
    const int scroll=NavHeaderLayout::pan(std::max(0,fullLabelWidth-width),vblankCount-headerScrollEpoch);
    if (!headerDirty && scroll == headerScrollPixel) return;
    headerDirty = false;
    fontTextTouched(false);   // the header band is repainted in textBuf below
    headerScrollPixel=scroll;
    const int labelWidth = std::min(width,fullLabelWidth), labelX = std::min((256 - labelWidth - (gap ? gap + headerCountMiddle : 0)) / 2, (256 + headerWidth) / 2 - labelWidth - room);
    // Compose only the fixed header band; never redraw the title or footer.
    for (int row = std::max(0,headerY); row < std::min(192,headerY+h); ++row)
        memset(FontGraphic::textBuf[0]+row*256,0,256);
    auto blit = [&](std::u16string_view text, int x, int y, int clippedWidth, int offset, int clipLeft=16, int clipRight=240) {
        size_t first=0;
        while(first<text.size()) {
            const size_t count=text[first]>=0xD800 && text[first]<=0xDBFF && first+1<text.size() ? 2 : 1;
            const int advance=calcCompactFontWidth(text.substr(first,count));
            if(offset<advance) break;
            offset-=advance; first+=count;
        }
        text.remove_prefix(first);
        memset(FontGraphic::textBuf[1],0,256*h);
        compactFont->print(0,0,true,text,Alignment::left,FontPalette::titlebox);
        for (int row=0; row<h; ++row) {
            const int dy=y+row;
            if(dy<headerY || dy>=headerY+h || dy<0 || dy>=192) continue;
            for(int col=0;col<clippedWidth && col+offset<256;++col) {
                const int dx=x+col;
                if(dx>=clipLeft && dx<clipRight && dx>=16 && dx<240) FontGraphic::textBuf[0][dy*256+dx] = FontGraphic::textBuf[1][row*256+col+offset];
            }
        }
    };
    blit(headerPath,labelX,headerY,labelWidth,scroll);
    if (room) blit(headerCount,labelX+labelWidth+gap,headerY,headerCountRoom,0);
}
