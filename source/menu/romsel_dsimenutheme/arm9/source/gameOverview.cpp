#include "graphics/tilePageMenu.h"
#include "navAhead.h"
#include "gameCase.h"
#include "homeGuest/menuHome.h"
#include "navInput.h"
#include "navEarly.h"
#include "navArbiterWiring.h"   // NavArb:: contexts and actions
#include "graphics/navFooter.h"
#include "graphics/navSheetText.h"
#include "myDSiMode.h"          // dsiFeatures(): the console's own SELECT+volume brightness
#include "navTrace.h"
#include "gameCover.h"
#include "gamePreview.h"
#include "gameOverview.h"
#include "navObjectScene.h"
#include "coldPages.h"
#include "overviewScroll.h"
#include "navCatalogue.h"
#include "gameCaseDrawn.h"
#include "navArtwork.h"
#include "navGameIdentity.h"
#include "navGameKey.h"
#include "navBeside.h"
#include "navFacts.h"
#include "navHomebrewTitle.h"
#include <algorithm>
#include <vector>
#include <array>
#include <cstring>
#include <memory>
#include <nds.h>
#include "common/inifile.h"
#include "common/tonccpy.h"
#include "common/twlmenusettings.h"
#include "common/homeGuestFixed.h"
#include "graphics/fontHandler.h"
#include "navSelectSheetView.h"
#include "graphics/navPageInk.h"
#include "pageInks.h"
#include "graphics/navControlBar.h"
#include "graphics/ThemeTextures.h"
#include "fileBrowse.h"
#include "iconTitle.h"
#include "ndsheaderbanner.h"
#include "perGameSettings.h"
#include "navThings.h"
#include "sound.h"

extern bool showdialogbox, dbox_showIcon, dboxStopped, dboxInFrame;
uint32_t navArbiterBrowseConditions();   // fileBrowse.cpp
extern void bgOperations(bool waitFrame);
extern void updateBoxArt();
extern unsigned navPageNow();   // the page of the row: another number after every new listing
extern std::string navCoverKey(), navManualKey();
extern bool navCoverOnCard(bool &drawn);   // the selected game has a cover picture a case can be made of, or a drawn box
extern bool boxArtLoaded;
extern bool shouldersRendered;
extern volatile u32 vblankCount;


namespace {
#ifndef WIDE_TILES      // the page of wide tiles (pages/pageGame.cpp) stands in this one's place: only what is read for it is left
// The two objects the case holds, drawn at the size the console shows them:
// eighteen by nineteen pixels of dark plastic for the card and eighteen by
// eighteen of white paper for the booklet, each centred in its twenty by twenty
// cell and both standing on the cell's row 18. Every pixel was placed by hand;
// nothing here is scaled. The proportions are the real ones: a DS Game Card is
// 32.9 x 34.9 mm (0.943) and the booklet in its box is square (Super Princess
// Peach's printer PDF trims each page to 297 x 297 pt), as are the two 3D
// pieces on the top screen (gameCaseInteriorRaster.h, 34 x 36 and 104 x 102).
//
// The outline is the word's own strongest ink, so it follows the theme and the
// selection. Everything inside is the object's own colour and does NOT follow
// the theme: a DS card is dark plastic and paper is white on every skin. Those
// six colours, plus the chooser's own frame pink, live in palette entries the
// rest of the menu leaves alone; contentsPalette() writes them.
//
//   #  outline, the word's strongest ink   K  plastic   k  plastic in shade
//   p  the chooser's own frame pink        W  white     w  paper in shade, page edges
//                                          g  print     G  heavier print
//
// No pixel inside either silhouette is left clear. On a theme whose dialog is
// patterned (Persona 5) an unchosen tile has no fill, and a clear pixel would
// let that pattern through the object.
//
// Each object is ONE clean outline. Its thickness - the card's edge, the
// booklet's pages - is drawn only as a darker band inside that outline, down
// the right and along the foot, never as a layer that steps outside it: drawn
// that way the face, the band and the outline under it each started a pixel
// further over and the corners read as bitten off (the owner, twice, on
// 2026-09-19 and 2026-09-22). Nowhere on either outline does a 45-degree run go
// longer than one step. The card's corners are the real card's: three square
// and the lower left one pixel round (8 px against 30 px on a 334 px scan -
// under half a pixel and about one and a half at this size); the diagonal cut
// is the LABEL's, at its own lower left. The booklet's corners are square, as
// paper is. tools/host-tests/details_contents_icons_test.py holds both tables
// to these pixels and these rules.
void contentsIcon(int item,int cx,int y,FontPalette palette,bool absent) {
    static const char *const shapes[2][20]={
        {
         "                    "," ################## "," #WWWwWWWWWWWWWWWw# ",
         " #WWWwWWWWWWWWWWWw# "," #WGWwWpppppppppWw# "," #WGWwWpppppppppWw# ",
         " #WGWwWpppppppppWw# "," #WWWwWWWWWWWWWWWw# "," #WgWwWWWWWWWWWWWw# ",
         " #WgWwWgggggggggWw# "," #WgWwWWWWWWWWWWWw# "," #WgWwWggggggWWWWw# ",
         " #WgWwWWWWWWWWWWWw# "," #WgWwWgggggggWWWw# "," #WgWwWWWWWWWWWWWw# ",
         " #WWWwWWWWWWWWWWWw# "," #WWWwWWWWWWWWWWWw# "," #wwwwwwwwwwwwwwww# ",
         " ################## ","                    "},
        {
         " ################## "," #KKKKKKKKKKKKKKKk# "," #KKWWWWWWWWWWKKKk# ",
         " #KWWGGGGGKKKWWKKk# "," #KWWWWWWWWWWWWKKk# "," #KppppppppppppKKk# ",
         " #KppppppppppppKKk# "," #KppppppppppppKKk# "," #KppppppppppppKKk# ",
         " #KppppppppppppKKk# "," #KppppppppppppKKk# "," #KppppppppppppKKk# ",
         " #KWWWWWWWWWWWWKKk# "," #KKWWWWgggggWWKKk# "," #KKKWWWWWWWWWKKKk# ",
         " #KKKKKKkkKKKKKKKk# "," #KKKKKKKKKKKKKKKk# "," #kkkkkkkkkkkkkkkk# ",
         "  ################# ","                    "}
    };
    // An item that is not there keeps the same drawing in faded colours, which
    // sit sixteen entries above the ordinary ones.
    const int faded=absent?16:0;
    for(int py=0;py<20;++py)for(int px=0;shapes[item][py][px];++px) {
        const char c=shapes[item][py][px];
        if(c==' ')continue;
        int entry;
        switch(c) {
            case '#': entry=4*(int)palette+3; break;
            case 'K': entry=48+faded; break;
            case 'k': entry=49+faded; break;
            case 'W': entry=50+faded; break;
            case 'w': entry=51+faded; break;
            case 'g': entry=52+faded; break;
            case 'G': entry=53+faded; break;
            default:  entry=42+faded; break;   // 'p'
        }
        FontGraphic::textBuf[false][(y+py)*256+cx-10+px]=entry;
    }
}

// The six object colours, 5-bit, in the order contentsIcon() maps them onto
// entries 48..53. They are deliberately the same on every theme.
const u8 objectTone[6][3]={{9,9,9},{6,6,6},{31,31,31},{25,25,25},{17,17,17},{12,12,12}};

// Entries 48..53 hold those colours; 64..69 and 58 hold the same colours faded
// five eighths of the way towards the dialog's inside, for an item that is not
// there - the fading the muted greys already get. Thirteen entries in all, and
// nothing else in this menu writes a background palette entry above 47:
// gameOverview owns 28..43, the bottom bar owns 44..47, the trace HUD owns 254
// and 255, and fontInit() writes 0..27.
void contentsPalette(bool darkInk, u16 frame) {
    const int inside[3]={darkInk?31:6,darkInk?31:2,darkInk?31:5};
    auto fade=[&](const u8 *c) {
        return RGB15((c[0]*3+inside[0]*5+4)/8,(c[1]*3+inside[1]*5+4)/8,(c[2]*3+inside[2]*5+4)/8);
    };
    const u8 pink[3]={(u8)(frame&31),(u8)(frame>>5&31),(u8)(frame>>10&31)};   // entry 42, the chosen field's line: pink on the menu's own theme
    BG_PALETTE[58]=fade(pink);
    for(int i=0;i<6;++i) {
        BG_PALETTE[48+i]=RGB15(objectTone[i][0],objectTone[i][1],objectTone[i][2]);
        BG_PALETTE[64+i]=fade(objectTone[i]);
    }
}

// FontGraphic centres a line on its advance box, which carries whatever
// invisible side bearings the face gives its first and last letter. Here that
// leaves "Game Card" and "Nintendo DS" a whole pixel left of the tile they
// name, while the picture above them sits exactly on its middle. Centre the
// visible ink instead - inside these two tiles only. The rest of the menu
// keeps the rule it has today.
void centerItemInk(int x,int y,int height,u8 background) {
    constexpr int WIDTH=98;                      // the tile's interior columns, x+2 .. x+99
    const int left=x+2;
    int first=256,last=-1;
    for(int row=y;row<y+height;++row)for(int col=left;col<left+WIDTH;++col)
        if(FontGraphic::textBuf[false][row*256+col]!=background) {
            first=std::min(first,col);last=std::max(last,col);
        }
    // No ink, or a line that already reaches the tile's edge (it is clipped, or
    // it spills into its neighbour): leave it exactly where it is.
    if(first>last||first<=left||last>=left+WIDTH-1)return;
    // Twice the tile's middle is 2x+101. An even-width line can land on it
    // exactly; an odd-width one cannot, and truncation towards zero then leaves
    // it on whichever side it was already - a line that is as centred as its own
    // ink allows is never nudged, only a line that is a whole pixel out.
    const int shift=(2*x+101-first-last)/2;
    if(!shift||first+shift<left||last+shift>left+WIDTH-1)return;
    for(int row=y;row<y+height;++row) {
        u8 line[WIDTH];
        u8 *const dst=FontGraphic::textBuf[false]+row*256+left;
        memcpy(line,dst,WIDTH);
        memset(dst,background,WIDTH);
        for(int i=0;i<WIDTH;++i)if(line[i]!=background)dst[i+shift]=line[i];
    }
}

std::vector<std::u16string> wrap(std::u16string text, int width, bool large = false, FontGraphic *font = nullptr) {
    std::vector<std::u16string> lines;
    auto measure = [large, font](std::u16string_view s) { return font ? font->calcWidth(s) : large ? calcLargeFontWidth(s) : calcSmallFontWidth(s); };
    while (!text.empty()) {
        // The longest start that fits, by halves: measured letter by letter a description took ten refreshes, and the clip above stood.
        const std::u16string_view all = text;
        const size_t stop = std::min(all.find(u'\n'), all.size());
        size_t end = 0, over = std::min<size_t>(stop, 32);
        while (over < stop && measure(all.substr(0, over)) <= width) { end = over; over = std::min(stop, over + 32); }
        for (++over; over - end > 1;) { const size_t half = (end + over) / 2; if (measure(all.substr(0, half)) <= width) end = half; else over = half; }
        size_t space = end ? all.rfind(u' ', end - 1) : 0;
        if (space == all.npos) space = 0;
        if (end < text.size() && text[end] != u'\n' && space) end = space;
        if (!end) end = 1;
        lines.push_back(text.substr(0, end));
        text.erase(0, end);
        while (!text.empty() && (text.front() == u' ' || text.front() == u'\n')) text.erase(0, 1);
    }
    return lines;
}

std::u16string fit(std::u16string text, int width, bool large = false) {
    auto measure = [large](std::u16string_view s) { return large ? calcLargeFontWidth(s) : calcSmallFontWidth(s); };
    if (measure(text) <= width) return text;
    while (!text.empty() && measure(text + u"…") > width) text.pop_back();
    return text + u"…";
}

// centerHintInk() used to live here. It moved every icon group and every word
// down onto the middle of its OWN ink box, which meant a 12-row font mark and a
// 9-row word could not share a baseline - the mark ended half a pixel low and
// the 9-row SELECT key a whole pixel low - and the baseline itself depended on
// which letters the label happened to contain. The strip is now placed from the
// font's cap-height centre, like every other bar (navControlBar.h), so there is
// nothing left to re-centre.
#endif
// What Details says of one game, read and laid out a step at a time. The regular menu does it while the game rests on the
// row, so that the press only puts the page up; Home, short of memory, when it is asked for.
struct Said {
    std::string file;
    unsigned page = 0;
    int slot = -1, step = 0;
    CIniFile own, info;
    NavFacts::Record known;
    std::vector<std::u16string> titleLines, body;
    std::u16string metadata;
    bool metadataSmall = false, cover = false, drawn = false;
    int sides = -1;          // the cover's sides there is a scan of (gameCoverSides); -1: not asked yet
    bool pageHeld = false;   // its first page waits in navSheetEarlyHold()
    u16 pageInk = 0;
    std::string source;   // whose words these are
#ifdef WIDE_TILES
    std::u16string title, maker, line;      // line: maker, year and kind, uncut
    std::string text;                       // the description as it is written
#endif
    static constexpr int Steps = HG_GUEST_VALUE(6, 5);   // Home asks for the cover later, once its box is settled
    bool done() const { return step >= Steps; }
    void forget() { file.clear(); step = 0; sides = -1; pageHeld = false; own = CIniFile(); info = CIniFile(); known = NavFacts::Record(); }
    void next(const std::string &filename);
};
COLD_PAGE_CODE(overview) void Said::next(const std::string &filename) {
    const std::string tid = navGameKey(CURPOS, Kept::Text);
    const bool homebrew = isHomebrew[CURPOS] && bnrRomType[CURPOS] == 0;
    // By its title too, but not what brings its own words: a changed copy's title may still be the original's.
    const bool changed = navGameChanged(CURPOS);
    switch (step++) {
    case 0: {
        // Native 11px reading face gives prose and metadata their own hierarchy;
        // theme-sized button hints remain familiar. It is the compact face, which
        // is there from the start (fontHandler.cpp): no second copy of its file.
        return;
    }
    case 1: {
        // What lies beside the game says it first, then the record kept by ID.
        const std::string beside = navSlotBeside(CURPOS, NavBeside::Details);
        if (!beside.empty()) own.LoadIniFile(beside);
        return;
    }
    case 2:
        if (!tid.empty())
            info.LoadIniFile(std::string(ms().secondaryDevice ? "fat:" : "sd:") + "/_nds/TWiLightMenu/gameinfo/" + tid + ".ini");
        return;
    case 3: {
        // The pack only for what its own words leave open: it lies at the end of its folder, and that was searched for it each time.
        const auto open = [&](const char *key) { return own.GetString("GAME", key, "").empty() && info.GetString("GAME", key, "").empty(); };
        if (!open("TITLE") && !open("PUBLISHER") && !open("YEAR") && !open("GENRE") && !open("DESCRIPTION")) return;
        // Homebrew is asked for as such, and what its banner says of itself fills what nobody has written down.
        if (homebrew) navFactsAsk("", NavHomebrewTitle::factsName(navHomebrewSaid(CURPOS).title), known);
        else if (!changed || tid.size() == 4) navFactsAsk(tid, changed ? "" : navFileOpsTitle(CURPOS), known);
        return;
    }
    case 4: break;
    default: cover = navCoverOnCard(drawn); return;
    }
    const auto banner = homebrew ? navHomebrewSaid(CURPOS) : NavHomebrewTitle::Said{};
    const auto fact = [&](const char *key, NavFacts::Field field) {
        std::string said = own.GetString("GAME", key, "");
        if (said.empty()) said = info.GetString("GAME", key, "");
        return said.empty() ? known.field[field] : said;
    };
    std::string title = own.GetString("GAME", "TITLE", "");
    if (title.empty() && (!changed || tid.size() != 4)) title = fact("TITLE", NavFacts::Title);   // the original's words, never its name
    if (title.empty()) title = homebrew ? banner.title : navFileOpsTitle(CURPOS);
    if (title.empty()) title = filename.substr(0, filename.rfind('.'));
#ifdef WIDE_TILES
    this->title = FontGraphic::utf8to16(title);
#else
    titleLines = wrap(FontGraphic::utf8to16(title), 216, true);
    FontGraphic &readingFont = *compactFont;
#endif
    std::string context = own.GetString("GAME", "AUTHOR", "");
    if (context.empty()) context = fact("PUBLISHER", NavFacts::Publisher);
    if (context.empty()) context = homebrew ? banner.author : navGameMaker(CURPOS);
#ifdef WIDE_TILES
    maker = FontGraphic::utf8to16(context);
#endif
#ifdef WIDE_TILES
    text.clear();
#endif
    for (const bool genre : {false, true}) {
        const auto value = genre ? fact("GENRE", NavFacts::Genre) : fact("YEAR", NavFacts::Year);
        if (!value.empty()) { if (!context.empty()) context += " · "; context += value; }
#ifdef WIDE_TILES
        if (!value.empty()) { if (!text.empty()) text += " · "; text += value; }
#endif
    }
#ifndef WIDE_TILES
    metadata = FontGraphic::utf8to16(context);
    metadataSmall = !readingFont.covers(metadata);   // a maker in kanji: only the full face writes it
    auto metadataWidth = [&](std::u16string_view line) { return metadataSmall ? calcSmallFontWidth(line) : readingFont.calcWidth(line); };
    if (metadataWidth(metadata) > 216) {
        while (!metadata.empty() && metadataWidth(metadata + u"…") > 216) metadata.pop_back();
        metadata += u"…";
    }
#endif
    auto description = own.GetString("GAME", "DESCRIPTION", "");
    source.clear();
    if (description.empty()) { description = info.GetString("GAME", "DESCRIPTION", ""); source = info.GetString("GAME", "SOURCE", ""); }
    if (description.empty()) { description = known.field[NavFacts::Description]; source = known.field[NavFacts::Source]; }
    if (description.empty()) { description = banner.words; source.clear(); }
    if (description.empty()) source.clear();
#ifdef WIDE_TILES
    line = description.empty() ? maker : FontGraphic::utf8to16(context);      // without a description year and kind are the text
    if (!description.empty()) text = description;
#else
    body = wrap(FontGraphic::utf8to16(description), 210, false, &readingFont);
#endif
    own = CIniFile(); info = CIniFile();
}
#ifndef WIDE_TILES
// Where things stand on the page.
struct Places {
    int titleY = 16, headingLines, metadataY, bodyTop, lineHeight, viewportHeight, maxScroll;
    static constexpr int bodyBottom = 142;
    explicit Places(const Said &said) {
        // A theme's sheet may have a drawing that hangs down into the title's rows: the capitals start two dots under it.
        if (navSheetArtEnd()) titleY = std::min(26, std::max(16, navSheetArtEnd() + 3 - std::max(0, largeFontCapTop())));
        headingLines = std::min(2, (int)said.titleLines.size());
        metadataY = titleY + headingLines * largeFontHeight() + 4;
        bodyTop = metadataY + compactFont->height() + 11;
        lineHeight = compactFont->height() + 3;
        viewportHeight = bodyBottom - bodyTop;
        maxScroll = std::max(0, (int)said.body.size() * lineHeight - 3 - viewportHeight);
    }
};
constexpr auto headingPalette = static_cast<FontPalette>(7);
constexpr auto bodyPalette = static_cast<FontPalette>(8);
constexpr auto mutedPalette = static_cast<FontPalette>(9);
// Derive contrast direction from the theme's existing text, supporting dark themes.
COLD_PAGE_CODE(overview) void pageInks(u16 *inks) { pageInksOf(inks); }
// The button line's main word is in the system's letters: where the title's ink lies in the order of the theme's outlined ones, it takes the body's.
static FontPalette mainWord() { int in, out; return themeLettersClosed(in, out) ? bodyPalette : headingPalette; }
// The page with the case closed (or the card in the hand), into the text page; `spare`: 256 x 192, or null when there was no
// memory for it: then only lines that stand in the window whole are drawn, and none is cut at its edge.
// B closes the page in the refresh it is pressed (navEarlyLeave), also under a drawing of it that takes twenty: what is not
// drawn yet is not wanted any more, and shown after the page had gone its words stood on the row.
bool pageOpen = false;
#ifndef HOME_GUEST
u16 slotsLeft[16 + 22];
bool stoodForStart;
#endif
inline bool pageLeft() { return pageOpen && !*(volatile bool *)&showdialogbox; }
COLD_PAGE_CODE(overview) void drawStanding(Said &said, int scroll, bool caseHere, bool cartridge, u8 *spare) {
    const auto &titleLines = said.titleLines, &body = said.body;
    const auto &metadata = said.metadata;
    const bool metadataSmall = said.metadataSmall;
    const std::string &source = said.source;
    FontGraphic &readingFont = *compactFont;
    const Places at(said);
    const int headingLines = at.headingLines, titleY = at.titleY, metadataY = at.metadataY, bodyTop = at.bodyTop, bodyBottom = at.bodyBottom;
    const int lineHeight = at.lineHeight, viewportHeight = at.viewportHeight, maxScroll = at.maxScroll;
    for (int i = 0; i < headingLines; ++i) {
        auto line = titleLines[i];
        if (i == 1 && titleLines.size() > 2) line = fit(line + u"…", 216, true);
        printLarge(false,20,titleY+i*largeFontHeight(),line,Alignment::left,headingPalette);
    }
    if (pageLeft()) return;
    if (caseHere) printSmall(false, 20, 162, cartridge ? HG_GUEST_VALUE("\uE000 Play", homeMenuPausedSelection() ? "\uE000 Resume" : "\uE000 Play") : "\uE000 Open", Alignment::left, mainWord());
    if (!cartridge) printSmall(false, 0, 162, "\uE003 Options", Alignment::center, bodyPalette);
    printSmall(false, 236, 162, cartridge ? "\uE001 Put back" : "\uE001 Back", Alignment::right, bodyPalette);
    // The mark on the middle of its word's capitals, whatever letters the theme brings for the mark's line.
    const int markY = 147 + readingFont.capCentreRow() - smallFontCapCentre();
    if (scroll < maxScroll) printSmall(false, 20, markY, "\uE07A", Alignment::left, mutedPalette);
    else if (scroll > 0) printSmall(false, 20, markY, "\uE079", Alignment::left, mutedPalette);
    if (metadataSmall) printSmall(false, 20, metadataY - 3, metadata, Alignment::left, mutedPalette);
    updateText(false, false);
    if (pageLeft()) return;
    if (!metadataSmall) readingFont.print(20, metadataY, false, metadata, Alignment::left, mutedPalette);
    if (maxScroll > 0)
        readingFont.print(34, 147, false, scroll < maxScroll ? "More" : "Back to top", Alignment::left, mutedPalette);
    if (source == "GameTDB")
        readingFont.print(236, 147, false, "GameTDB.com", Alignment::right, mutedPalette);
    else if (source == "GameTDB, Nintendo")
        readingFont.print(236, 147, false, "GameTDB · Nintendo", Alignment::right, mutedPalette);
    else if (source == "Wikipedia")
        readingFont.print(236, 147, false, "Wikipedia · CC BY-SA 4.0", Alignment::right, mutedPalette);
    // Keep header and actions fixed; clip moving prose to its own viewport.
    if (spare) memcpy(spare, FontGraphic::textBuf[false], 256 * 192);
    const int first = std::max(0, scroll / lineHeight);
    for (int i = first; i < (int)body.size(); ++i) {
        const int y = bodyTop + i * lineHeight - scroll;
        if (y >= bodyBottom) break;
        if (!spare && (y < bodyTop || y + readingFont.height() > bodyBottom)) continue;
        if (pageLeft()) return;
        readingFont.print(20, y, false, body[i], Alignment::left,
                          y + readingFont.height() > bodyBottom ? mutedPalette : bodyPalette);
    }
    if (spare) {
        memcpy(FontGraphic::textBuf[false], spare, bodyTop * 256);
        memcpy(FontGraphic::textBuf[false] + bodyBottom * 256, spare + bodyBottom * 256, (192 - bodyBottom) * 256);
    }
    if (maxScroll > 0) {
        const int thumbHeight = std::max(8, viewportHeight * viewportHeight / (viewportHeight + maxScroll));
        const int thumbTop = bodyTop + scroll * (viewportHeight - thumbHeight) / maxScroll;
        for (int y = bodyTop; y < bodyBottom; ++y)
            FontGraphic::textBuf[false][y * 256 + 236] = 4 * (int)mutedPalette + (y >= thumbTop && y < thumbTop + thumbHeight ? 3 : 1);
    }
    // A subtle separator creates an action region, not another text line.
    if (!navFooterEnabled()) for (int x = 20; x < 236; ++x) FontGraphic::textBuf[false][158 * 256 + x] = 4 * (int)mutedPalette + 1;
}
#endif
Said *saidKept = nullptr;
u16 inksKept[12], inksBefore[12];
volatile bool inksEarly = false;
// The one that is kept, begun anew if it is another game's.
Said &saidOf(const std::string &filename) {
    if (!saidKept) saidKept = new Said;
    if (saidKept->slot != CURPOS || saidKept->page != ::navPageNow() || saidKept->file != filename) {
        saidKept->forget();
        saidKept->file = filename; saidKept->slot = CURPOS; saidKept->page = ::navPageNow();
    }
    return *saidKept;
}
}

#ifndef WIDE_TILES
COLD_PAGE_CODE(overview) static bool gameOverviewPage(const std::string &filename, bool *found, bool *checked, const GameLaunchCheck &prepareLaunch, const GameLaunchColours &colours, const GameLaunchStays &stays) {
	// Explicit pad ownership:
	// this loop scans the pad itself, so the key catcher must hand it over
	// and take it back re-synced, however few frames this lasts.
	const unsigned pressedBehind = navKeyCatcherResync();
	// Details owns the pad from its first frame, so its sheet's strip is bound
	// to Details' own rows (graphics/navFooter.h), not the dialog context's.
	navArbiterOwn(NavArb::CtxDetails);
	// Its arrows are its own (turn, scroll, choose): the D-pad queue does not
	// bank them for Browse to replay after Details closes (navInput.h).
	NavDpadPause dpadPause;
	// This loop reads the pad once per iteration, and an iteration can outlast
	// a press (navInput.h, navModalButtons*): the keys that act on their edge
	// are sampled at VBlank from here until the loop ends, and a press made
	// inside a long iteration is delivered at the next read, not lost.
	constexpr unsigned modalEdgeKeys = KEY_A | KEY_B | KEY_X | KEY_Y | KEY_LEFT | KEY_RIGHT;
	navModalButtonsBegin(modalEdgeKeys, pressedBehind);
    // One small optional text record, loaded only when the overview is opened.
    // ID chooses metadata; exact filenames continue to identify navigation/save state.
    CIniFile info;
#if defined(HOME_GUEST_HW) && HG_SAYS_ABI_MINOR >= 6
    // The held game's picture stands until its box is whole (gameCaseTick). Without any box to come it goes its own way first.
    const bool pictureStood = navHeldOnStage(), boxBehind = pictureStood && gameCaseBehindHeld(), boxFollows = pictureStood && !boxBehind && gameCaseAnyBehindHeld();
    if (pictureStood && !boxBehind && !boxFollows) navObjectRelease();
    for (int frame = 0; frame < 16 && !boxBehind && !boxFollows && navHeldOnStage(); ++frame) bgOperations(true);
#else
    constexpr bool pictureStood = false, boxBehind = false, boxFollows = false;
#endif
    Said &said = saidOf(filename);
    while (!said.done()) said.next(filename);
    bool early = navSheetEarlyTake(NavSheetDetails);   // the panel may be on its way with this very page
    const auto &titleLines = said.titleLines, &body = said.body;
    const auto &metadata = said.metadata;
    const bool metadataSmall = said.metadataSmall;
    const std::string &source = said.source;
    FontGraphic &readingFont = *compactFont;
    const Places at(said);
    const int headingLines = at.headingLines, titleY = at.titleY, metadataY = at.metadataY, bodyTop = at.bodyTop;
    const int contentsTop = std::min(82,std::max(64,bodyTop));
    const int lineHeight = at.lineHeight, viewportHeight = at.viewportHeight, maxScroll = at.maxScroll;
    int scroll = 0;

    // Separate palette slots avoid changing the theme's normal dialog colors.
    // Derive contrast direction from its existing text, supporting dark themes.
    std::array<u16, 16> originalPalette;
    for (int i = 0; i < 16; ++i) originalPalette[i] = early && i < 12 ? inksBefore[i] : BG_PALETTE[28 + i];
    inksEarly = false;
    // 48..69 are the case contents' own object colours (contentsPalette). They
    // are put back with the rest, so this dialog leaves the palette as it found
    // it even though nothing else in the menu reads them.
    std::array<u16, 22> originalObjects;
    for (int i = 0; i < 22; ++i) originalObjects[i] = BG_PALETTE[48 + i];
    const u16 ink = BG_PALETTE[15];
    const bool darkInk = ((ink & 31) + (ink >> 5 & 31) + (ink >> 10 & 31)) < 48;
    const NavPageInk page = nav_page_ink(ink, navSheetPaper());
    { u16 inks[12]; pageInks(inks); for (int i = 0; i < 12; ++i) BG_PALETTE[28 + i] = inks[i]; }
    std::unique_ptr<u8[]> protectedText(new (std::nothrow) u8[256 * 192]);   // null: the page is drawn without it (drawStanding)
    // A box that stands on the row for this game (it has no preview, or it waits behind Home without a picture) comes
    // along: nothing of it is read again, and it moves while the page comes up around it.
    bool boxComes = boxBehind || gameCaseStandsHere();
#ifdef HOME_GUEST
    if (!boxComes) boxArtLoaded = false;
#endif
    gameCaseSetDetails(true);
    const bool fromFile = !boxComes && gameCaseBehindClip(early);   // its artwork file is there: nothing else is asked of the card
    if (fromFile) boxComes = true;
    gamePreviewExitHold(0);
    if (!boxComes && !boxFollows) gameCasePausePaint(true);
#ifndef HOME_GUEST
    if (!boxComes) boxArtLoaded = false;
#endif
    // Only what is there is offered: without a case there is nothing to turn, open or inspect.
    bool drawnBox = said.drawn, caseHere = said.cover || fromFile || navCoverOnCard(drawnBox);   // a drawn box has no scan behind it to inspect
    int sides = said.sides;                                 // and without a scan of either side there is no way to that page
    bool backComes = true;                                  // a program's own box may have been asked about before its back was there (GameCaseDrawn::frontAlone): once more then
    // Artwork belongs to the modal's live loop, after its entrance and first
    // text draw. Forcing a top-screen commit here stalls that handoff.
    bool play = false;
    keysSetRepeat(18, 6);
    showdialogbox = true;
    dbox_showIcon = false;
    clearText();
    updateText(false);
#ifdef HOME_GUEST
    // Let the existing brief dialog transition settle before placing its text.
    if (!early) bgOperations(true);
#endif
    /* Entrance is awaited by the first complete text publication. */
    bool preparing = false, readinessMessage = false;
    u32 preparationStart = 0;
    // Reuse the clipping buffer for the outgoing synopsis. Preparation adds no
    // image allocation, font reload or per-frame full-screen text layout.
    auto animatePreparation = [&] {
        fontTextTouched(false);   // draws into textBuf by hand (and publishes it itself: navPresentText)
        const unsigned elapsed = vblankCount - preparationStart;
        constexpr unsigned departureFrames = 8;
        BG_PALETTE[40] = 0;
        const int progress = std::min(elapsed, departureFrames);
        const int offset = progress * 6 / departureFrames;
        for (int c = 0; c < 3; ++c) BG_PALETTE[41+c] = nav_page_mix(page.step[1][c], page.paper, progress, departureFrames);   // into the paper
        if (elapsed < departureFrames) {
            for (int y = bodyTop; y < 158; ++y) for (int x = 0; x < 256; ++x) {
                const u8 ink = protectedText && y-offset >= bodyTop ? protectedText[(y-offset)*256+x] : 0;
                FontGraphic::textBuf[false][y*256+x] = ink ? 40 + (ink & 3) : 0;
            }
        } else if (!readinessMessage) {
            memset(FontGraphic::textBuf[false]+bodyTop*256,0,(158-bodyTop)*256);
        } else {
            const int dotsY = bodyTop + viewportHeight/2 + 12;
            for (int y = dotsY-2; y < dotsY+3; ++y)
                memset(FontGraphic::textBuf[false]+y*256+111,0,34);
            // A quiet travelling pulse signifies waiting, never fake progress.
            for (int dot = 0; dot < 3; ++dot) {
                const int phase = (elapsed + 36 - dot*8) % 36;
                const int rise = phase < 12 ? (phase < 6 ? phase : 12-phase)/3 : 0;
                const u8 color = 4*(int)mutedPalette + (phase < 12 ? 3 : 1);
                for (int y = 0; y < 3; ++y) for (int x = 0; x < 3; ++x)
                    FontGraphic::textBuf[false][(dotsY+y-rise)*256+115+dot*12+x] = color;
            }
        }
        navPresentText();
    };
    bool wordsOnly = false;   // the sheet alone: the upper screen has the manual's page still
    auto render = [&] {
        fontTextTouched(false);   // draws into textBuf by hand (and publishes it itself: navPresentText)
        clearText();
        const int interiorView=gameCaseInteriorView();
        const bool manual=gameCaseSelectedItem()==0;
        const bool cartridge = interiorView==2 && !manual;
        const bool closed = !preparing && (!interiorView || cartridge);
        if (closed) { drawStanding(said, scroll, caseHere, cartridge, protectedText.get()); if (pageLeft()) return; }
        else {
        for (int i = 0; i < headingLines; ++i) {
            auto line = titleLines[i];
            if (i == 1 && titleLines.size() > 2) line = fit(line + u"…", 216, true);
            printLarge(false,20,titleY+i*largeFontHeight(),line,Alignment::left,headingPalette);
        }
        if(interiorView && !(interiorView==2 && !manual)) {
            const bool loading=gameCaseContentsLoading();
            const unsigned pages=gameCaseManualPages();
            const std::string pageCount=pages?std::to_string(pages)+(pages==1?" page":" pages"):"Cover only";
            updateText(false,false);
            if(interiorView==2)readingFont.print(20,metadataY,false,"Manual",Alignment::left,mutedPalette);
            if(interiorView==1) {
                // Match the physical left/right contents above. Selection is
                // structural and immediate; the existing 3D halo supplies motion.
                navSheetChoiceShow();   // the theme's colour, as on the SELECT sheet and round the piece above
                BG_PALETTE[43]=page.line;
                contentsPalette(darkInk,BG_PALETTE[42]);
                int in, out; const bool ownOutline=themeLettersClosed(in,out);
                const bool cardAlone=gameCaseNoManual();   // no manual: the card has the middle to itself
                for(int item=cardAlone;item<2;++item) {
                    const int x=cardAlone?77:20+114*item,cx=x+51,y=contentsTop;
                    const bool enabled=gameCaseItemSelectable(item);
                    const bool selected=enabled&&gameCaseSelectedItem()==item;
                    for(int py=0;py<68;++py) for(int px=0;px<102;++px) {
                        if((py<2||py>=66)&&(px<2||px>=100))continue;
                        const bool edge=px<2||px>=100||py<2||py>=66;
                        FontGraphic::textBuf[false][(y+py)*256+x+px]=edge?(selected?42:43):(selected?41:0);
                    }
                    contentsIcon(item,cx,y+10,!enabled?mutedPalette:selected?headingPalette:bodyPalette,!enabled);
                    printSmall(false,cx-128,y+32,item?"Game Card":"Manual",Alignment::center,!enabled?mutedPalette:selected||ownOutline?headingPalette:bodyPalette);
                    const std::string detail=loading?"Loading…":!enabled?"No manual":item?(gameCaseCardHasFace()?"Nintendo DS":"No picture"):pageCount;
                    readingFont.print(cx-128,y+50,false,detail,Alignment::center,mutedPalette);
                }
            } else {
                printLarge(false,20,contentsTop,pageCount,Alignment::left,headingPalette);
            }
            if((interiorView==1&&gameCaseItemSelectable())||(interiorView==2&&pages))
                printSmall(false,20,162,interiorView==1?"\uE000 Take out":"\uE000 Read",Alignment::left,mainWord());
            printSmall(false,236,162,interiorView==1?"\uE001 Close":"\uE001 Put back",Alignment::right,bodyPalette);
            updateText(false,false);
            if(interiorView==1) {
                // The queued names are in the buffer now. Put each line's ink on
                // the middle of its tile, where its picture already sits.
                // Never move half a glyph. The name has 18 rows before the detail
                // line and the detail line has 16 before the tile's frame; a theme
                // whose face is taller than that keeps the placement it has today.
                const int nameRows=smallFontHeight()<=18?smallFontHeight():0;
                const int detailRows=readingFont.height()<=16?readingFont.height():0;
                const bool cardAlone=gameCaseNoManual();
                for(int item=cardAlone;item<2;++item) {
                    const int x=cardAlone?77:20+114*item,y=contentsTop;
                    const u8 fill=gameCaseItemSelectable(item)&&gameCaseSelectedItem()==item?41:0;
                    centerItemInk(x,y+32,nameRows,fill);
                    centerItemInk(x,y+50,detailRows,fill);
                }
            }
            if(!navFooterEnabled())for(int x=20;x<236;++x)FontGraphic::textBuf[false][158*256+x]=4*(int)mutedPalette+1;   // footer B: the strip's keyline
            navPresentText();
            if(wordsOnly) return;
            clearText(true);
            // On the bar axis like every other strip: the row that puts the
            // font's capitals on row 181, not a fixed 174, which sat a row
            // low on a theme whose capitals start a row lower in its tile.
            // In the compact face, as the Details strip's words are, so the
            // case's strips are one weight in every theme: opening the case
            // never turns "Turn Zoom Auto" bold (FontGraphic::controlWeight).
            if(interiorView==1) {
                if(gameCaseItemSelectable(0)&&gameCaseItemSelectable(1))
                    printCompact(true,0,compactFontBarY(),"\uE07B  Choose  \uE07C",Alignment::center,FontPalette::titlebox,true);
            } else printCompact(true,0,compactFontBarY(),"\uE07E Turn    \uE004\uE005 Zoom    \uE002 Auto",Alignment::center,FontPalette::titlebox,true);
            updateText(true,false);
            tex().drawGameCaseControls(true);
            return;
        }
        if (!gameCaseLaunchCommitted()) printSmall(false, 236, 162, "\uE001 Cancel", Alignment::right, mainWord());
        {
            if (metadataSmall) printSmall(false, 20, metadataY - 3, metadata, Alignment::left, mutedPalette);
            updateText(false, false);
            if (!metadataSmall) readingFont.print(20, metadataY, false, metadata, Alignment::left, mutedPalette);
            if (readinessMessage)
                readingFont.print(0,bodyTop+viewportHeight/2-readingFont.height(),false,"Getting ready…",Alignment::center,bodyPalette);
            if (!navFooterEnabled()) for (int x = 20; x < 236; ++x) FontGraphic::textBuf[false][158*256+x] = 4*(int)mutedPalette+1;
            navPresentText();
            animatePreparation();
            clearText(true); updateText(true,false); tex().drawGameCaseControls(true);
            return;
        }
        }
        navPresentText();
        if (gameCaseEnabled()) {
            // The hint strip is the same 20-row band as the bottom bar and is
            // laid out by the same rule (navControlBar.h): the words at the row
            // that puts their font's capitals on the axis, every mark's own
            // centre row on that same axis, and the groups spread with equal
            // inner gaps inside fixed margins. Nothing is re-centred on its own
            // ink afterwards, which is what used to put each mark half a pixel
            // and the SELECT key a whole pixel below the words beside them.
            //
            // "Turn" is one D-pad with its left and right arms filled, not two
            // D-pads: the pair said "left button, right button" where the mark
            // means one control, and it cost 13px of a strip that has none to
            // spare.
            clearText(true);
            const char *icons[] = {"\uE07E", "\uE004\uE005", "\uE002", ""};
            const char *labels[] = {"Turn", "Zoom", "Auto", "Cover"};
            const int hintCount = !caseHere ? 0 : cartridge || drawnBox || !sides ? 3 : 4;
            const int markGap = compactFontMarkGap();
            int iconInk[4], groupInk[4], wordOffset[4], sumInk = 0, widest = 0;
            for (int i = 0; i < 4; ++i) {
                int wordLeft = 0;
                const int word = calcCompactFontInk(labels[i], &wordLeft);
                iconInk[i] = i == 3 ? NAV_SELECT_W : calcSmallFontInk(icons[i]);
                // Where the word must be PRINTED so that its own first inked
                // column lands one mark-to-word gap past the mark's last one.
                wordOffset[i] = iconInk[i] + markGap - wordLeft;
                groupInk[i] = iconInk[i] + markGap + word;
                widest += groupInk[i];
                if (i < hintCount) sumInk += groupInk[i];
            }
            // The words are the system font now, a few pixels wider than the
            // compact face they replaced, so the four groups of the case no
            // longer leave the strip its 8 px gaps inside 8 px margins. As on
            // the bottom bar, the margin gives way first (navGroupMargin), and
            // by the widest thing this strip is ever asked to say - the case's
            // four groups - so the D-pad does not move when the card comes out.
            // They are the compact face's, the regular weight in every theme:
            // in the bold the four groups need 227 px of the 240.
            const int margin = navGroupMargin(NAV_HINT_W, NAV_HINT_MARGIN, widest, 4);
            const int gap = navGroupGap(NAV_HINT_W, margin, sumInk, hintCount);
            const int markY = smallFontBarY(), wordY = compactFontBarY();
            int x = NAV_HINT_X + margin;
            for (int i = 0; i < hintCount; ++i) {
                if (i == 3) printSelectButton(true, x, NAV_BAR_SELECT_Y, FontPalette::titlebox);
                else printSmall(true, x, markY, icons[i], Alignment::left, FontPalette::titlebox, true);
                printCompact(true, x + wordOffset[i], wordY, labels[i], Alignment::left, FontPalette::titlebox, true);
                x += groupInk[i] + gap;
            }
            updateText(true, false);
            tex().drawGameCaseControls(true);
        }
    };
    bool redraw = true;
    u32 wordsFrom = vblankCount;
    unsigned contentsState=~0u;
    bool penHolds=false; int penAt=0;     // the pen turns what stands above: it came down for that, and where it was last
    OverviewScroll scrollMotion(maxScroll, lineHeight, vblankCount);
    bool scrollsItself = protectedText && navSheetBodyBegin({bodyTop, at.bodyBottom, lineHeight, readingFont.height(), (int)body.size(), maxScroll, 4 * (unsigned)bodyPalette, 4 * (unsigned)mutedPalette});
    // Its lines, two a pass (more under a held key), written in the first rows of the page's buffer.
    auto bodyAhead = [&](int lines) {
        if (!protectedText || navSheetBodyNext() < 0) return;
        u8 *const page = FontGraphic::textBuf[false];
        const bool touched = FontGraphic::textTouched[false];
        const size_t rows = lineHeight * 256;
        memcpy(protectedText.get(), page, rows);
        for (int n = 0; n < lines; ++n) if (const int line = navSheetBodyNext(); line >= 0) {
            memset(page, 0, rows);
            readingFont.print(20, 0, false, body[line], Alignment::left, bodyPalette);
            navSheetBodyLine(page);
        }
        memcpy(page, protectedText.get(), rows);
        FontGraphic::textTouched[false] = touched;
    };
    for (;;) {
        // The input arbiter (navInput.h): Details, or the case opened, owns the
        // pad. SELECT is decided there: a tap - let go within 0.5 s, nothing
        // pressed under it, no brightness change - opens the cover, on release;
        // the console's SELECT+volume is brightness and opens nothing; a key
        // pressed or held under SELECT does nothing (the case stops turning).
        // What the arbiter decided is not this loop's to read again.
        // B went by itself in the refresh it was pressed (navEarlyLeave): nothing more is drawn or read here.
        // The case may still be shutting: that goes on over the row (below).
        if (!showdialogbox) { gameCaseBack(); snd().playBack(); break; }
        // Named before the page is drawn: the sheet's strip shows only what
        // this view's rows do (graphics/navFooter.h).
        const int interiorView=gameCaseInteriorView();
        // A was pressed with the case's back to the player: it comes round first, and the page changes when the lid begins to move.
        const bool comesRound=gameCaseChoicesWait();
        if (comesRound) gameCasePausePaint(false);
        const bool dsiBrightness=dsiFeatures() && ms().consoleModel < 2;
        navArbiterOwn(interiorView && !comesRound ? NavArb::CtxInterior : NavArb::CtxDetails);
        const bool scrolls = !interiorView || (interiorView == 2 && gameCaseSelectedItem() == 1);
        if (!scrolls) navSheetBodyRun(false);
        if (interiorView != 2) wordsFrom = vblankCount;
        if (redraw && !comesRound && int(vblankCount - wordsFrom) >= 0) { if (scrollsItself) scroll = navSheetBodyAt(); pageOpen = true; render(); pageOpen = false; redraw = false; gameCasePausePaint(false);
            if (!showdialogbox) continue;   // B came meanwhile
            // The first ones are on the page already, whole: a press finds them however long this pass takes.
            if (scrollsItself && !scroll && !interiorView && !navSheetBodyNext()) {
                for (int line = 0; (line + 1) * lineHeight <= at.bodyBottom - bodyTop && navSheetBodyNext() == line; ++line)
                    navSheetBodyLine(FontGraphic::textBuf[false] + (bodyTop + line * lineHeight) * 256);
                bodyAhead(2);
            }
        }
        if (early) { early = false; navSheetEarlyAwait(); }
        navArbiterConditions(dsiBrightness ? NavArb::FDsiBrightness : 0u);
        navArbiterBrightnessService(dsiBrightness);
        scanKeys();
        const unsigned decided = navArbiterJudge();
        // The edge keys come from the VBlank sampler, not from this scan: the
        // scan reports a press only while the key is still down, and one
        // iteration here can outlast a press.
        navEarlyLeave = false;
        const unsigned edges = navModalButtonsTake();
        const unsigned down = ((keysDown() & ~modalEdgeKeys) | edges) & ~decided, held = keysHeld() & ~decided;
        bool coverRequested = false;
        for (unsigned action; (action = navArbiterTake()) != 0;)
            if (action == NavArb::ActCoverInspect) coverRequested = true;
        if ((down & ~(KEY_UP | KEY_DOWN)) || coverRequested) navSheetBodyRun(false);   // whatever comes of it may take the page
        const unsigned nextContentsState=gameCaseManualPages()*128+gameCaseItemAvailable(0)+2*gameCaseItemAvailable(1)+4*gameCaseContentsLoading()
            +8*gameCaseItemSelectable(0)+16*gameCaseItemSelectable(1)+32*(gameCaseSelectedItem()+1)+(gameCaseNoManual()<<16);
        if(contentsState!=nextContentsState){contentsState=nextContentsState;redraw=true;}
        if (!caseHere && gameCaseEntered() && !gameCaseLeaving()) { navCoverOnCard(drawnBox); caseHere = redraw = true; }
        {
            const int direction = (held & KEY_RIGHT ? 1 : 0) - (held & KEY_LEFT ? 1 : 0);
            touchPosition touch{}; const bool penDown = (held & KEY_TOUCH) && touchRead(&touch);   // (lifted since the keys were read: it has no place, and is lifted)
            if(interiorView==1) {
                penHolds = false;
                const int chosen=gameCaseSelectedItem();
                if(down&KEY_LEFT)redraw|=gameCaseChoose(0);
                if(down&KEY_RIGHT)redraw|=gameCaseChoose(1);
                if(penDown) {
                    if(touch.py>=contentsTop && touch.py<contentsTop+68) {
                        if(touch.px>=20 && touch.px<122 && gameCaseSelectedItem()!=0)redraw|=gameCaseChoose(0);
                        if(touch.px>=134 && touch.px<236 && gameCaseSelectedItem()!=1)redraw|=gameCaseChoose(1);
                    }
                }
                if(gameCaseSelectedItem()!=chosen)snd().playSelect();
            } else {
                if (direction || gameCaseManual()) gameCaseTurn(direction, !(down & (KEY_LEFT | KEY_RIGHT)));
                gameCaseZoom((held & KEY_R ? 1 : 0) - (held & KEY_L ? 1 : 0));
                // The pen, put down on the page above its last line, turns it.
                if (!penDown) { if (penHolds) gameCasePen(false, 0); penHolds = false; }
                else if (penHolds) { gameCasePen(true, direction ? 0 : touch.px - penAt); penAt = touch.px; }
                else if ((down & KEY_TOUCH) && touch.py < 158) { penHolds = true; penAt = touch.px; gameCasePen(true, 0); }
            }
        }
        // A piece put back and the lid shut are heard as themselves (navThings.h); Back is the word for leaving.
        if ((down & KEY_B) || !showdialogbox) { const bool shut=!gameCaseInteriorView(); if(gameCaseBack() && !shut)redraw=true;else { snd().playBack(); break; } }
        if (down & KEY_A) {
            if(gameCaseCartridgeReady()) {
#ifdef HOME_GUEST
                // Keep the cartridge in hand if the player cancels.
                navModalButtonsEnd();
                homePlayFromMenu(filename, CURPOS + PAGENUM * 40);
                navModalButtonsBegin(modalEdgeKeys);
                redraw = true;
                continue;
#else
                // The page stays as it is; only its hints are another's meanwhile.
                auto bottomLine=[&](const char *words,Alignment where,FontPalette ink) {
                    fontTextTouched(false); navFooterSheetWiped();   // its words are gone for the pen too
                    const bool strip=navFooterEnabled();       // the hints stand in the strip under the keyline, wherever they are printed
                    const int top=strip?172:159,end=strip?192:std::min(192,163+int(smallFontHeight()));
                    memset(FontGraphic::textBuf[false]+top*256,0,(end-top)*256);
                    if(words[0]) printSmall(false,where==Alignment::right?236:0,strip && where!=Alignment::right?174:162,words,where,ink);
                    updateText(false,false);navPresentText();
                };
                if(gameLaunchFromHand(prepareLaunch,colours,[&](GameLaunchWords what) {
                    if(what==GameLaunchWords::Again) { showdialogbox=true;dbox_showIcon=false;render();tex().drawGameCaseControls(false); }
                    else if(what==GameLaunchWords::Home) render();
                    if(what==GameLaunchWords::Cancel || what==GameLaunchWords::Again) bottomLine("\uE001 Cancel",Alignment::right,mainWord());
                    else if(what==GameLaunchWords::Starting) bottomLine("Starting game",Alignment::center,bodyPalette);
                    else if(what==GameLaunchWords::Returning || what==GameLaunchWords::Goes) bottomLine("",Alignment::center,bodyPalette);
                    navFooterService();
                },play,stays)) {
                    if(play) break;
                    redraw=true;
                    scanKeys();
                    navModalButtonsBegin(modalEdgeKeys);
                    scrollMotion.suspend(vblankCount);
                    continue;
                }
#ifndef LAUNCH_CARD
                if (protectedText) memcpy(protectedText.get(),FontGraphic::textBuf[false],256*192);
                preparing=true; readinessMessage=false;
                preparationStart=vblankCount;
                GameLaunchPresentation presentation;
                presentation.settled=gameCaseCartridgeSettled;
                presentation.paint=[&](unsigned age,bool waiting,bool committed,bool repaint) {
                    preparationStart=vblankCount-age;
                    readinessMessage=waiting;
                    if(repaint) {showdialogbox=true;dbox_showIcon=false;render();}
                    else animatePreparation();
                };
                navThingsLaunch(false);   // the card is in the hand already
                play=gameLaunchRun(prepareLaunch,presentation);
                if(play) break;
                preparing=false; redraw=true;
                // Drain this physical press before ordinary modal handling.
                scanKeys();
                navModalButtonsBegin(modalEdgeKeys);
#endif
#endif
            } else if(gameCaseTake()) { auto words=[&] { wordsOnly=true; render(); wordsOnly=false; }; gameManualInspect(navManualKey(),gameCaseManualPages(),{[](void *of) { (*static_cast<decltype(words) *>(of))(); },&words}); navModalButtonsBegin(modalEdgeKeys); }
            else if (interiorView == 1 && gameCaseInteriorView() == 2) wordsFrom = vblankCount + 12;   // the piece is on its way first, then the page says what it is
            scrollMotion.suspend(vblankCount);redraw=true;
        }
        if (down & KEY_X) { gameCaseAuto(); snd().playSelect(); }
#ifdef WIDE_TILES
        if (!interiorView && coverRequested) {
            coverRequested = false;
            tilePageTest([] { updateBoxArt(); });
            navModalButtonsBegin(modalEdgeKeys);
            scrollMotion.suspend(vblankCount);
            redraw = true;
        }
#endif
        // Not asked while the row rested: now, once the page and the case stand, or when it is wanted.
        if (backComes && (sides < 0 || !GameCaseDrawn::frontAlone(navCoverKey().c_str()))) { backComes = sides < 0; if (sides == 1 && GameCaseDrawn::is(navCoverKey().c_str())) sides = said.sides = -1; }
        if (sides < 0 && caseHere && !drawnBox && !interiorView && (coverRequested || (!down && dboxStopped && boxArtLoaded && !gameCaseContentsLoading()))) {
            sides = said.sides = gameCoverSides(navCoverKey()); redraw |= !sides;
        }
        if (!interiorView && coverRequested && caseHere && !drawnBox && sides > 0) {
            gameCoverInspect(navCoverKey(), gameCaseBackVisible(), sides);
            navModalButtonsBegin(modalEdgeKeys);
            scrollMotion.suspend(vblankCount);
            redraw = true;
        } else if (!interiorView && ((down & KEY_Y) || HG_GUEST_VALUE(perGameSettingsAsked != 0, false))) {
            // Preserve all compatibility controls and cheats one level deeper.
            gameCaseSetDetails(true); // clear held controls, preserve auto/manual mode
            gameCasePausePaint(true);
#ifdef HOME_GUEST
            // The clipping/launch snapshot has no reader inside Options.
            // The next Details render rebuilds it before any subsequent use;
            // Home's paused-game and transition frames have separate owners.
            protectedText.reset();
#endif
            perGameSettings(filename, found, checked);
            if (NavArtwork::changed()) { boxArtLoaded = false; sides = said.sides = -1; }   // the other box comes over this one; its scans are looked for again
#ifdef HOME_GUEST
            protectedText.reset(new (std::nothrow) u8[256 * 192]);
            if (!protectedText && scrollsItself) { navSheetBodyEnd(); scrollsItself = false; }   // the lines ahead cannot be written any more: from the top, line by line
#endif
            navModalButtonsBegin(modalEdgeKeys);
            showdialogbox = true;
            dbox_showIcon = false;
            keysSetRepeat(18, 6);
            bgOperations(true);
            /* Entrance is awaited by the first complete text publication. */
            scrollMotion.suspend(vblankCount);
            redraw = true;
        } else if (!interiorView || (interiorView==2 && gameCaseSelectedItem()==1)) {
            if (scrollsItself) {
                if (gameCaseInteriorView() == interiorView) navSheetBodyRun(true);
                bodyAhead(held & (KEY_DOWN | KEY_UP) ? 6 : 2);
                const int now = navSheetBodyAt();
                if ((now < maxScroll) != (scroll < maxScroll)) redraw = true;   // "More", or "Back to top"
                else scroll = now;
            } else {
                const int direction = (held & KEY_DOWN ? 1 : 0) - (held & KEY_UP ? 1 : 0);
                const int nextScroll = scrollMotion.update(direction, vblankCount);
                if (nextScroll != scroll) { scroll = nextScroll; redraw = true; }
            }
        }
        // From here to the next look at the keys, the drawing of the box too: B lets the page go in its own refresh.
        navEarlyLeave = !gameCaseInteriorView() && dboxStopped;
        // Details has its own loop. A cold cover may still be queued in the
        // Browse ring; service that bounded job here instead of waiting for a
        // Browse iteration which cannot run until this modal returns.
        if(!boxArtLoaded && !gameCaseUsedCard()) {
            navRingNewIteration(1);
            navRingService();
        }
        updateBoxArt();
        if (!gameCaseBookletRests()) gameManualAhead({}); else if (!redraw) gameManualAhead(navManualKey());
        bgOperations(true);
    }
    gameManualAhead({});
    navEarlyLeave = false;
    navSheetBodyRun(false);
    // Left while the lid was still coming down: it shuts while the page goes, over the row's own words. A press ends the wait.
    if (!play && gameCaseShutting()) {
        showdialogbox = false;
        navPadBackToRow(); navArbiterConditions(navArbiterBrowseConditions());
        tex().drawGameCaseControls(false);
        for (int frame = 0; frame < 48 && gameCaseShutting() && !navInputPending(); ++frame) bgOperations(true);
    }
    navSheetBodyEnd();
    navModalButtonsEnd();
    if (!play) { navPadBackToRow(); navArbiterConditions(navArbiterBrowseConditions()); dpadPause.end(); }   // while the page still goes: what is pressed now is for the row
    // On the row the box stands on, and the game's preview dissolves over it. Where there is none to come, it stays: sent
    // away here, nothing brought it back until another tile was selected. The held game's picture takes its own place back.
    const bool boxStays = !play && !pictureStood && !HG_GUEST_VALUE(false, homeMenuPausedSelection()) && gameCaseStandsHere();
    if (!play && !boxStays && ms().gamePreview && !gamePreviewCaseFallback()) { gameCaseLeave(); boxArtLoaded = false; }
    const bool caseShown = gameCaseEnabled();
    // The held game's picture comes back while the page goes, not over a bare stage after it.
    if (!play && pictureStood) gameCaseSetDetails(false);
    if(play) gameCasePausePaint(true);
    // Launch keeps this panel through the final white fade. Restoring these
    // slots while its pixels are visible makes the typography flash darker.
    // On launch the process ends; normal dismissal restores the theme slots. A start that is refused: gameOverviewLeft.
#ifndef HOME_GUEST
    if (play) { std::copy(originalPalette.begin(), originalPalette.end(), slotsLeft); std::copy(originalObjects.begin(), originalObjects.end(), slotsLeft + 16); stoodForStart = true; }
#endif
    if(!play) {
        showdialogbox = false;
        if (caseShown) tex().drawGameCaseControls(false);   // the page's own hints go with it
        // The row's words wait for the page to have gone, and nothing on the stage moves in that wait: the box turns on, or
        // the held game's picture comes, beside the page first. A press ends it.
        for (int frame = 0; frame < 40 && dboxInFrame && !navInputPending(); ++frame) { if (pictureStood || boxStays) updateBoxArt(); bgOperations(true); }
        clearText();
        updateText(false);
    }
    dbox_showIcon = false;
    // Finish dismissal before the normal title panel is redrawn. A pass can take four frames (Home, drawing the box): once
    // the page is gone there is nothing left to wait for, and the name and the bar stood empty meanwhile.
    if(!play) for (int frame = 0; frame < 12 && dboxInFrame && !navInputPending(); ++frame) { if (pictureStood || boxStays) updateBoxArt(); bgOperations(true); }
    if(!play) for (int i = 0; i < 16; ++i) BG_PALETTE[28 + i] = originalPalette[i];
    if(!play) for (int i = 0; i < 22; ++i) BG_PALETTE[48 + i] = originalObjects[i];
    shouldersRendered = false;
    gameCaseSetDetails(false);
    if (boxStays) gameCaseKeep();
    keysSetRepeat(10, 2);
#if defined(HOME_GUEST) && !defined(NAV_AHEAD)
    delete saidKept; saidKept = nullptr;   // Home has no room to keep it
#endif
    return play;
}
#endif

#ifdef WIDE_TILES
COLD_PAGE_CODE(overview) static void gameOverviewWordsPage(const std::string &filename, std::u16string &title, std::u16string &maker) {
	Said &said = saidOf(filename);
	while (!said.done()) said.next(filename);
	title = said.title; maker = said.maker;
}
COLD_PAGE_CODE(overview) static bool gameOverviewAboutPage(const std::string &filename, std::u16string *line, std::string *text) {
	Said &said = saidOf(filename);
	while (!said.done()) said.next(filename);
	if (line) *line = said.line;
	if (text) {
		*text = said.text;
		const char *const whose = said.source == "GameTDB" ? "GameTDB.com" : said.source == "GameTDB, Nintendo" ? "GameTDB · Nintendo" : said.source == "Wikipedia" ? "Wikipedia · CC BY-SA 4.0" : nullptr;
		if (whose) { *text += '\n'; *text += whose; }
	}
	return !said.text.empty();
}
COLD_GATE bool gameOverviewAbout(const std::string &filename, std::u16string *line, std::string *text) {
	return coldPageEnsure(ColdPageOverview) && gameOverviewAboutPage(filename, line, text);
}
COLD_GATE void gameOverviewWords(const std::string &filename, std::u16string &title, std::u16string &maker) {
	if (const std::string inRow = navFileOpsTitle(CURPOS); !inRow.empty()) {      // as the row writes them, they go from there up into the page; and nothing is read for them
		title = FontGraphic::utf8to16(inRow); maker = FontGraphic::utf8to16(navGameMaker(CURPOS));
	} else if (coldPageEnsure(ColdPageOverview)) gameOverviewWordsPage(filename, title, maker);
}
#endif

#ifndef WIDE_TILES
// Browse calls only this resident gate. The modal's drawing and input loop are
// fetched before they can run; a missing page refuses the press safely.
COLD_GATE bool gameOverview(const std::string &filename, bool *found, bool *checked, const GameLaunchCheck &prepareLaunch, const GameLaunchColours &colours, const GameLaunchStays &stays) {
	if (!coldPageEnsure(ColdPageOverview)) {
		snd().playWrong();
		return false;
	}
	return gameOverviewPage(filename, found, checked, prepareLaunch, colours, stays);
}
#endif

#ifdef NAV_AHEAD
#ifndef HOME_GUEST
COLD_GATE void gameOverviewThemeCame() { if (saidKept) saidKept->forget(); navSheetEarlyHold(NavSheetDetails, nullptr); }   // kept: then its page is loaded
#endif
#ifndef WIDE_TILES
COLD_PAGE_CODE(overview) static void gameOverviewPageAhead(Said &said) {
	static Said *whose; whose = &said;
	static u8 *spare = nullptr;
	if (!dsiFeatures()) return;
	if (!spare && !(spare = new (std::nothrow) u8[256 * 192])) return;
#ifdef HOME_GUEST
	said.cover = navCoverOnCard(said.drawn);   // a step too many for the press itself (Said::Steps), not for a row at rest
#endif
	navFooterAheadContext(NavArb::CtxDetails);
	const u8 *page = navTextAhead([] { drawStanding(*whose, 0, whose->cover, false, spare); }, true);
	navFooterAheadContext(-1);
#ifdef HOME_GUEST
	delete[] spare; spare = nullptr;
#endif
	if (!page || !navSheetEarlyHold(NavSheetDetails, page)) return;
	pageInks(inksKept); said.pageInk = BG_PALETTE[15]; said.pageHeld = true;
}
#endif
// One step of the selected game's page, for a pass of the resting row that has nothing else to do. True: it used the card.
COLD_GATE bool gameOverviewReads(const std::string &filename) {
	return coldPageReady(ColdPageOverview) && !(saidKept && saidKept->slot == CURPOS && saidKept->page == navPageNow() && saidKept->file == filename && saidKept->done() && (saidKept->pageHeld || !dsiFeatures()));
}
COLD_GATE bool gameOverviewAhead(const std::string &filename) {
	if (!coldPageReady(ColdPageOverview)) return false;
	Said &said = saidOf(filename);
	if (!said.done()) { said.next(filename); return true; }
#ifndef WIDE_TILES
	if (!said.pageHeld) { gameOverviewPageAhead(said); return false; }
	if (said.sides < 0 && said.cover && !said.drawn) { said.sides = gameCoverSides(navCoverKey()); return true; }
#endif
	return false;
}
COLD_GATE bool gameOverviewEarlyReady(const std::string &filename) {
	return saidKept && saidKept->pageHeld && saidKept->slot == CURPOS && saidKept->page == navPageNow() && saidKept->pageInk == BG_PALETTE[15] && saidKept->file == filename;
}
COLD_GATE void gameOverviewEarly() {
	for (int i = 0; i < 12; ++i) { inksBefore[i] = BG_PALETTE[28 + i]; BG_PALETTE[28 + i] = inksKept[i]; }
	inksEarly = true;
}
COLD_GATE void gameOverviewEarlyBack() {
	if (inksEarly) for (int i = 0; i < 12; ++i) BG_PALETTE[28 + i] = inksBefore[i];
	inksEarly = false;
}
#endif
#ifndef HOME_GUEST
#ifdef WIDE_TILES
COLD_GATE void gameOverviewLeft() {}           // the page of wide tiles leaves before a start
#else
COLD_GATE void gameOverviewLeft() {
    if (!stoodForStart) return;
    stoodForStart = false;
    showdialogbox = false;
    navPadBackToRow(); navArbiterConditions(navArbiterBrowseConditions());
    tex().drawGameCaseControls(false);
    for (int frame = 0; frame < 60 && dboxInFrame; ++frame) swiWaitForVBlank();
    clearText();
    updateText(false);
    for (int i = 0; i < 16; ++i) BG_PALETTE[28 + i] = slotsLeft[i];
    for (int i = 0; i < 22; ++i) BG_PALETTE[48 + i] = slotsLeft[16 + i];
    if (ms().gamePreview && !gamePreviewCaseFallback()) { gameCaseLeave(); boxArtLoaded = false; }
}
#endif
#endif
