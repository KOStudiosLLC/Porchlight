#include "gameCaseDrawn.h"
#include "navOwnBox.h"
#include "navGameIdentity.h"
#include "gameCover.h"
#include "coldPages.h"
#include "manualHand.h"
#ifdef HOME_GUEST
#include "homeGuestRuntime.h"
#include "homeGuest/homeAhead.h"
#endif
#include "gameCoverView.h"
#include "penWindow.h"
#include "coverPaint.h"
#include "previewMotion.h"
#include "manualTiles.h"
#include "manualPageRaster.h"
#include "gameCase.h"
#include "manualReading.h"
#include "gamePreview.h"
#include "homeRoom.h"
#include "navFolderPop.h"
#include "navRing.h"
#include "navInput.h"
#include "navTrace.h"
#include "graphics/ThemeTextures.h"
#include "graphics/fontHandler.h"
#include "common/twlmenusettings.h"
#include "common/tonccpy.h"
#include "navThings.h"
#include "pageInks.h"
#include "sound.h"
#include <nds.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <vector>
#include <malloc.h>
#ifndef CURPOS
#define CURPOS ms().cursorPosition[ms().secondaryDevice]
#endif
#include <unistd.h>

extern void bgOperations(bool);
extern volatile u32 vblankCount;
extern "C" char *fake_heap_end;
extern u16 *colorTable;
extern std::string navCoverKey();   // fileBrowse.cpp
// Home loads this file when it is wanted (coldPages.h, ColdPageCover); the ways in are the doors in coldTiles.cpp. What Details and the row ask before that stays.
#ifdef COLD_TILES
#define COVER_STAYS __attribute__((section(".text.stays"), noinline))
#else
#define COVER_STAYS
#endif
namespace {
bool active = false;
u16 blankPaper() { return colorTable ? u16(colorTable[0x7FFF] | 0x8000) : u16(0xFFFF); }   // white, as the filter shows it
constexpr auto heading = static_cast<FontPalette>(7);
constexpr auto body = static_cast<FontPalette>(8);
constexpr auto muted = static_cast<FontPalette>(9);
constexpr size_t MaxPixels = 1024 * 1024;

// Collect without SD writes or dynamic allocations inside the modal. The
// normal idle trace flush publishes these after returning to Browse.
struct MemorySample { const char *phase; u32 frame, used, free, loan; };
MemorySample memorySamples[128];
unsigned memoryCount = 0;
struct SheetTiming { u32 frames = 0, maxTicks = 0; uint64_t totalTicks = 0; } sheetTiming;
u32 heapLeft(const struct mallinfo &info) {                    // the allocator's own free blocks and what is left above its top
    const auto top = reinterpret_cast<uintptr_t>(sbrk(0));
    const auto end = reinterpret_cast<uintptr_t>(fake_heap_end);
    return u32(info.fordblks) + (end > top ? u32(end - top) : 0);
}
void sampleMemory(const char *phase, u32 loan = 0) {
    if (!ms().navTrace || memoryCount == 128) return;
    const auto info = mallinfo();
    memorySamples[memoryCount++] = {phase, vblankCount, u32(info.uordblks), heapLeft(info), loan};
}
struct ReaderLifetime {
    ReaderLifetime() { sampleMemory("enter"); }
    ~ReaderLifetime() { sampleMemory("exit"); }
};
constexpr u32 PictureBytes = 256 * 192 * 2, AheadBytes = (16 + 4) * ManualTiles::TilePixels * 2;   // a page as it is seen whole: its two coarser pictures
struct ArtworkLoan {
    // For a manual: the page's own room (its whole file, or where the covers have a small store the few tiles that are seen),
    // and behind that three pictures: the pages before and after it, and what stood on the screen, which it lies before. Then
    // the next page's file, read ahead, and the first page once more, for the way back into the hand. So a manual needs next to nothing of the heap: a large theme leaves hardly 100 KB there.
    // With the page on the lower screen as well (manualReading.h) it is laid out otherwise: the pictures, the first page's, and room for
    // two papers, as large as is to be had, and a page's coarser pictures.
    static constexpr u32 Pictures = 3 * PictureBytes, Cache = (ManualTiles::CacheBytes + 31) & ~31u;
    u32 pool = 0;
    u32 capacity = 0;
    u8 *data = nullptr;
    bool roomy = false, reads = false, keeps = false;      // the pictures are there; the room to read ahead; and the first page's
    explicit ArtworkLoan(bool manual, bool lower) {
        if (manual && lower) for (const u32 one : {u32(64 * 8192), u32(64 * 4608), u32(ManualPaper::Least)}) if ((data = navRingBorrowArt(Pictures + PictureBytes + ManualReading::Bytes + 2 * one + ManualPaper::Least, &capacity))) { capacity = 0; roomy = true; pool = one; return; }
        if (manual) for (const auto &[page, more] : {std::pair<u32, u32>{ManualTiles::MaxPageBytes, AheadBytes + PictureBytes}, {Cache, AheadBytes + PictureBytes}, {Cache, AheadBytes}, {Cache, 0}})
            if ((data = navRingBorrowArt(page + Pictures + more, &capacity))) { capacity = page; roomy = true; reads = more; keeps = more > AheadBytes; return; }
        for (u32 want = ManualTiles::MaxPageBytes; !data && want >= Cache; want -= 64 * 1024) data = navRingBorrowArt(want, &capacity);
    }
    ~ArtworkLoan() { if (data) navRingReturnArt(); }
    u16 *picture(int i) const { return roomy ? reinterpret_cast<u16 *>(data + capacity + i * PictureBytes) : nullptr; }
    u8 *ahead() const { return reads ? data + capacity + Pictures : nullptr; }
    u8 *reading() const { return pool ? data + Pictures + PictureBytes : nullptr; }
    u16 *kept() const { return pool ? reinterpret_cast<u16 *>(data + Pictures) : keeps ? reinterpret_cast<u16 *>(data + capacity + Pictures + AheadBytes) : nullptr; }
};

#ifdef HOME_GUEST
// What the manual's reader takes in Home, once, for as long as it is open. In this order, so that what it cannot do
// without comes first: the top picture it gives back, the tiles any view needs, the page turn's two pictures (without
// them a page is a cut), more tiles. Each stands in a hole of the heap where one is large enough, or in memory not
// touched yet while some of it stays, Least after what a manual cannot do without, Keep after the rest and Ample after more tiles: Home goes
// on needing memory while one is read (hgNew.cpp keeps 96 KB more for what cannot be refused).
struct ReaderRoom {
    static constexpr uint32_t Least = 32u * 1024u, Keep = 64u * 1024u, Ample = 224u * 1024u;
    static constexpr int Most = 3 * ManualTiles::LeastSlots;
    u16 *tile[Most]{};
    int tiles = 0, lent = 0;                                    // lent: the first ones are no part of the heap
    ~ReaderRoom() { for (int i = lent; i < Most; ++i) delete[] tile[i]; }
    void borrow(u8 *at, uint32_t bytes) { for (; at && tiles < Most && bytes >= uint32_t(ManualRoom::Piece); at += ManualRoom::Piece, bytes -= ManualRoom::Piece) tile[tiles++] = reinterpret_cast<u16 *>(at); lent = tiles; }
    static u16 *take(size_t pixels, uint32_t keep, uint32_t hole = Keep) {   // hole: what stays untouched where it stands in a hole, of which it takes nothing
                     // (looked at first: a block that is given back is not untouched any more)
        uint32_t left = 0; const int from = hgHeapSpare(uint32_t(pixels * 2), &left);
        return from == HG_SPARE_NONE || left < (from == HG_SPARE_HOLE ? std::min(keep, hole) : keep) ? nullptr : new (std::nothrow) u16[pixels];
    }
    void grow(int to, uint32_t keep) { while (tiles < to && (tile[tiles] = take(ManualRoom::Piece / 2, keep))) ++tiles; }
};
// No clip runs while a manual is read: the room it keeps (homeRoom.h) holds tiles meanwhile. Only a room that is there already; none is made.
struct ClipLoan {
    u8 *at = nullptr;
    explicit ClipLoan(bool wanted) { if (wanted && gamePreviewGiveRoom() && HomeRoom::room) at = static_cast<u8 *>(HomeRoom::take(HomeRoom::Reader)); }
    ~ClipLoan() { if (at) HomeRoom::give(HomeRoom::Reader); }
    ClipLoan(const ClipLoan &) = delete; ClipLoan &operator=(const ClipLoan &) = delete;
};
#ifdef HOME_GUEST_HW
// No game starts while a manual is read: the next start's launch voice gives up what it has, and the row or that start reads it again. The place it
// always has, which the heap never hands out (hgStartup.c, HG_VOICE_KEEPS), holds tiles meanwhile where they are short.
struct VoiceLoan {
    u8 *at = nullptr;
    VoiceLoan(bool wanted, bool tiles) {
        if (!wanted) return;
        homeAheadGive();
        const HomeGuestBoot *const b = hgBoot();
        const HomeGuestRange *last = nullptr;
        for (u32 i = 0; tiles && i < b->lentCount && i < HGA_LENT_MAX; ++i) if (!last || b->lent[i].end > last->end) last = &b->lent[i];
        if (!last || last->end - last->start < HG_VOICE_KEEPS + 32) return;
        const u32 to = last->end & ~31, from = to - HG_VOICE_KEEPS;
        if ((!b->lend || ((HomeGuestLend)b->lend)(to) >= to) && hgHeapEndsAt(from)) at = reinterpret_cast<u8 *>(from);
    }
    ~VoiceLoan() { if (at) hgHeapEndsAt(0); }
    VoiceLoan(const VoiceLoan &) = delete; VoiceLoan &operator=(const VoiceLoan &) = delete;
};
#endif
// The top picture that comes back when a manual closes stands in the folder's room meanwhile: no folder is on the stage then.
struct FolderLoan {
#if NAV_FOLDER_POP
    u16 *const picture;
    explicit FolderLoan(bool wanted) : picture(wanted ? static_cast<u16 *>(NavFolderPop::lend(256 * 192 * sizeof(u16))) : nullptr) {}
    ~FolderLoan() { if (picture) NavFolderPop::giveBack(); }
    FolderLoan(const FolderLoan &) = delete; FolderLoan &operator=(const FolderLoan &) = delete;
#else
    static constexpr u16 *picture = nullptr;
    explicit FolderLoan(bool) {}
#endif
};
#endif

// centerInk() used to live here, re-centring the control list's marks and
// labels on their own ink boxes after they were printed. It is gone for the
// same reason centerHintInk() is: a mark and a word of different heights cannot
// share a baseline that way. Both are now placed from the font's cap-height
// centre before printing, so there is nothing to correct afterwards.

// A game whose original scans the card can have: they go by its four letters, those of a changed copy by its sum too ("A2DE-2542"). A program's own
// front and back are in it; so is its manual, box or no box.
COVER_STAYS bool inspectable(const std::string &key, bool manual) {
    const char *const id = NavGameIdentity::keptId(key.c_str());      // (no string of its own: what makes one may lie in Home's loaded piece)
    if (ms().macroMode) return false;
    if (GameCaseDrawn::is(id)) return manual ? bool(GameCaseDrawn::booklet(id)) : GameCaseDrawn::pictures(CURPOS) != 0;
    const size_t size = strlen(id);
    return (size == 4 || (size == 9 && id[4] == '-')) && strspn(id, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-") == size;
}
// Of a game in English, what is not there in English is shown as it was made: that goes for a side, and for a page.
COVER_STAYS void coverPath(char *path, size_t size, const std::string &id, bool back) {
    const char *const bare = NavGameIdentity::keptId(id.c_str());
    for (const char *key = id.c_str();; key = bare) {
        NavGameIdentity::keptPath(path, size, ms().secondaryDevice ? "fat" : "sd", "coverart", key, back ? "-back.bin" : "-front.bin");
        if (key == bare || access(path, F_OK) == 0) return;
    }
}
bool flips = false;                          // the cover has both sides: Y turns it over

// Page `page` of a manual, and where it lies: a file of its own, or a part of the program that brings it (ownBox.h). `code`: the game code
// that page has to carry. `open`: its file, if it is open already. The file stands where the page begins.
// Files of their own: from the booklet's own folder, where the packed ones lie, else from where menus from before them look, too (gameCase.cpp, contentsStep).
FILE *manualPage(const std::string &id, int page, FILE *open, ManualPlace &in, const char *&code) {
    in = {};
    if (GameCaseDrawn::is(id.c_str())) { code = "\0\0\0"; return GameCaseDrawn::booklet(id.c_str()).page(page, open, in.from, in.bytes); }
    code = NavGameIdentity::keptId(id.c_str());
    if (open) { rewind(open); return open; }
    char path[128], end[12]; snprintf(end, sizeof end, "/%03d.bin", page);
    for (const char *key = id.c_str();; key = code) {
        for (const char *folder : {"booklets", "manuals"}) {
            NavGameIdentity::keptPath(path, sizeof path, ms().secondaryDevice ? "fat" : "sd", folder, key, end);
            if (FILE *const f = fopen(path, "rb")) return f;
        }
        if (key == code) return nullptr;
    }
}

struct Scan {
    std::unique_ptr<ManualTiles> tiles;
    FILE *file = nullptr, *opened = nullptr;     // opened: this very file is open already
    std::unique_ptr<OwnBox::Reader> own;         // a picture the program brings itself (ownBox.h)
    u16 *pixels = nullptr;
    bool borrowedPixels = false;
    int width = 0, height = 0;
    size_t received = 0, bytes = 0;
    const char *error = nullptr;
    ~Scan() { close(); }
    void close() { tiles.reset(); own.reset(); if (file) fclose(file); file = nullptr; if(!borrowedPixels)free(pixels); pixels = nullptr; borrowedPixels=false; }
    void open(const std::string &id, bool back, int page = -1, const ArtworkLoan *loan = nullptr, bool ahead = false, u16 *const *lent = nullptr, int lentCount = 0, ManualPacked *packed = nullptr) {
        close(); received = bytes = 0; width = height = 0; error = nullptr;
        if (page < 0 && GameCaseDrawn::is(id.c_str())) { openOwn(back, loan); return; }
        ManualPlace in; const char *code = nullptr;
        if (page >= 0) { FILE *const was = opened; opened = nullptr; file = manualPage(id, page, was, in, code); }
        else { char path[128]; coverPath(path, sizeof(path), id, back); file = fopen(path, "rb"); }
        if (!file) { error = page >= 0 ? "This page is missing." : "There's no picture of this side."; return; }
        u8 h[32];
        if(page>=0) {
            if(fread(h,1,32,file)!=32){error="This page is damaged.";close();return;}
            tiles.reset(new(std::nothrow) ManualTiles);
            if(!tiles){error=MANUAL_NO_MEMORY_TEXT;close();return;}
            FILE *input=file;file=nullptr;
            if(ahead)tiles->finest=2;
            tiles->filter=ManualPaper::filter=colorTable;
            if(!tiles->open(input,h,code,page,!loan?nullptr:ahead?loan->ahead():loan->data,!loan?0:ahead?AheadBytes:loan->capacity,lent,lentCount,packed,in)){error=tiles->error;return;}
            width=tiles->width;height=tiles->height;return;
        }
        if (fread(h, 1, 32, file) != 32 || memcmp(h, "TWCI", 4) || h[4] != 1 || h[5] != (page >= 0 ? page : int(back)) || memcmp(h + 8, NavGameIdentity::keptId(id.c_str()), 4)) {
            error = "This picture is damaged."; close(); return;
        }
        width = h[12] | h[13] << 8; height = h[14] | h[15] << 8;
        const u32 storedBytes = h[16] | u32(h[17]) << 8 | u32(h[18]) << 16 | u32(h[19]) << 24;
        if (width < 1 || height < 1 || width > 1024 || height > 1024 || size_t(width) * height > MaxPixels
            || storedBytes != size_t(width) * height * 2) {
            error = "This picture is damaged."; close(); return;
        }
        bytes = storedBytes;
        borrowedPixels = loan && loan->data && loan->capacity>=bytes;
#ifdef HOME_GUEST
        uint32_t left = 0;                                            // only out of what is truly spare, as with a manual (ReaderRoom)
        if (!borrowedPixels && (!hgHeapSpare(uint32_t(bytes), &left) || left < 128u * 1024u)) { error = SCAN_NO_MEMORY_TEXT; close(); return; }
#endif
        pixels = borrowedPixels ? reinterpret_cast<u16 *>(loan->data) : static_cast<u16 *>(malloc(bytes));
        if (!pixels) { error = SCAN_NO_MEMORY_TEXT; close(); }
    }
    // The program's own front or back, its PNG read into the same room; where that is too small, half as large.
    void openOwn(bool back, const ArtworkLoan *loan) {
        const auto side = back ? OwnBox::Side::Back : OwnBox::Side::Front; bool memory = true; int w = 0, h = 0;
        own.reset(new (std::nothrow) OwnBox::Reader);
        if (!own || !own->look(GameCaseDrawn::from(CURPOS)) || !own->size(side, w, h, memory)) { error = !own || !memory ? SCAN_NO_MEMORY_TEXT : "This picture is damaged."; close(); return; }
        for (const bool half : {false, true}) {
            const int W = NavOwnBox::Whole::side(w, half), H = NavOwnBox::Whole::side(h, half); bytes = size_t(W) * H * 2;
            borrowedPixels = loan && loan->data && loan->capacity >= bytes;
            if (borrowedPixels) pixels = reinterpret_cast<u16 *>(loan->data);
            else {
#ifdef HOME_GUEST
                uint32_t left = 0;
                if (!hgHeapSpare(uint32_t(bytes), &left) || left < 128u * 1024u) continue;
#else
                if (!half && bytes > 768 * 1024) continue;       // more than any scan of ours takes
#endif
                pixels = static_cast<u16 *>(malloc(bytes));
            }
            if (pixels) { width = W; height = H; own->whole(pixels, half); return; }
        }
        error = SCAN_NO_MEMORY_TEXT; close();
    }
    bool reads() const { return file || own; }   // a side of a cover, out of its file or out of the program: step() goes on with it
    bool ready() const { return tiles ? (tiles->overviewReady || tiles->readable())&&!error&&!tiles->error : pixels && !reads() && !error; }
    void step() {
        if (own) {
            const auto now = own->lines(8);
            if (now == OwnBox::Reader::Now::Busy) { received = own->share(bytes); return; }
            own.reset();
            if (now != OwnBox::Reader::Now::Done) { error = "This picture is damaged."; close(); }
            else ManualTiles::seen(pixels, bytes / 2, colorTable);
            return;
        }
        if (!file) return;
        // Bounded I/O: service music and B cancellation between every block.
        const size_t amount = std::min(size_t(8192), bytes - received);
        if (fread(reinterpret_cast<u8 *>(pixels) + received, 1, amount, file) != amount) {
            error = "This picture is damaged."; close(); return;
        }
        ManualTiles::seen(pixels + received / 2, amount / 2, colorTable);
        received += amount;
        if (received == bytes) { fclose(file); file = nullptr; }
    }
};

CoverPaint::Place laid;            // what of a cover the upper screen's picture holds (coverPaint.h); scale 0: something else is there
void paint(const Scan &scan, const GameCover::View &v, u16 *staging = nullptr, const u16 *behind = nullptr) {
    const u32 pending = staging ? 0 : ThemeTextures::beginCompose();
    u16 *out = staging ? staging : tex().bgSubShadow();
    if (scan.tiles) { ManualPageRaster::paint(*scan.tiles, v, out, behind, ManualFlight::Shade); if (!staging) laid.scale = 0; }
    else { CoverPaint::Place none; CoverPaint::paint(scan.pixels, scan.width, scan.height, CoverPaint::Place::of(v), out, staging ? none : laid); }
    // Staging never touches or publishes the live display. The sheet composer
    // is the sole publisher until the turn settles or manipulation cancels it.
    if (!staging) {
        tex().queueBgSubCommit();
        navPresentTextNow();                 // the small window that belongs to it, if one is laid
        ThemeTextures::endCompose(pending, 0, 192, false);
    }
}

// Where the page has room for the small map of the picture, and where a pen may take the picture itself. The only place that knows it.
struct Places { PenWindow::Rect map, free; };
constexpr Places places() { return {{20, 67, 82, 70}, {0, 12, 256, 144}}; }
constexpr PenWindow::Rect mapOf(const Scan &scan) { return PenWindow::mapIn(places().map, scan.width, scan.height); }
// The map and its window, drawn into the page's own dots.
void window(const Scan &scan, const GameCover::View &v) {
    const PenWindow::Rect map = mapOf(scan), seen = PenWindow::windowOn(map, v);
    u8 *const page = FontGraphic::textBuf[0]; const u8 faint = 4 * int(muted) + 1, strong = 4 * int(heading) + 3;
    for (int y = 0; y <= map.h; ++y) memset(page + (map.y + y) * 256 + map.x, 0, map.w + 1);
    const auto frame = [&](const PenWindow::Rect &r, u8 ink) {
        memset(page + r.y * 256 + r.x, ink, r.w + 1); memset(page + (r.y + r.h) * 256 + r.x, ink, r.w + 1);
        for (int y = r.y; y <= r.y + r.h; ++y) page[y * 256 + r.x] = page[y * 256 + r.x + r.w] = ink;
    };
    frame(map, faint); frame(seen, strong);
}

void panel(const Scan &scan, const GameCover::View &v, bool back, int page = -1, int pages = 0) {
    clearText();
    char title[64];
    // The number stands on the second line: a theme's sheet may have an ornament in the middle of its upper edge.
    if(page >= 0) { snprintf(title,sizeof(title),"%d / %d",page+1,pages); printSmall(false,20,40,title,Alignment::left,body); snprintf(title,sizeof(title),"Manual"); }
    else snprintf(title,sizeof(title),"%s cover",back?"Back":"Front");
    printLarge(false, 20, 16, title, Alignment::left, heading);
    printSmall(false, 236, 162, "\uE001 Back", Alignment::right, body);
    if(page >= 0) {
        if(page>0) printSmall(false,20,162,"\uE003 Previous",Alignment::left,body);
        if(page+1<pages) printSmall(false,0,162,"\uE000 Next",Alignment::center,body);
    } else if (flips) printSmall(false, 20, 162, "\uE003 Flip", Alignment::left, body);
    if (scan.ready() || (page >= 0 && !scan.error)) {   // a page that is still coming has nothing else to say
        char label[64]; snprintf(label, sizeof(label), "Cover  ·  %d%%", v.scale * 100 / 256);
        if (page >= 0) snprintf(label, sizeof(label), "%d%%", v.scale * 100 / 256);
        printCompact(false, page >= 0 ? 236 : 20, 42, label, page >= 0 ? Alignment::right : Alignment::left, muted);
        // Same axis rule as the control bars, one row per cell instead of one
        // row per bar: the label sits where its font's capitals straddle the
        // cell's middle row, and the mark's own centre row lands on that same
        // row. Nothing is re-centred on its own ink afterwards, so a mark and
        // its label cannot drift apart by half a pixel.
        const char *icons[] = {"\uE006", "\uE004\uE005", "\uE002"};
        const char *labels[] = {"Move", "Zoom", "Fit to screen"};
        for (int i = 0; i < 3; ++i) {
            const int axis = 67 + i * 23 + 10;   // middle row of the 21-row cell
            printSmall(false, 122, axis - smallFontCapCentre(), icons[i], Alignment::left, body);
            printCompact(false, 156, axis - compactFontCapCentre(), labels[i], Alignment::left, body);
        }
        if (page < 0 && !GameCaseDrawn::is(navCoverKey().c_str())) printCompact(false, 20, 141, "GameTDB.com", Alignment::left, muted);   // (a program's own cover is not theirs)
    } else if (scan.error) {
        // Fixed short lines keep failures inside the same readable panel.
        printCompact(false, 20, 57, page >= 0 ? "Can't show this page" : "Can't show this cover", Alignment::left, body);
        std::string text(scan.error);
        int y = 80;
        while (!text.empty()) {
            size_t n = text.size();
            while (n > 1 && calcCompactFontWidth(FontGraphic::utf8to16(text.substr(0, n))) > 210) --n;
            if (n < text.size()) { auto space = text.rfind(' ', n); if (space != std::string::npos && space) n = space; }
            printCompact(false, 20, y, text.substr(0, n), Alignment::left, muted);
            text.erase(0, n); while (!text.empty() && text[0] == ' ') text.erase(0, 1); y += 14;
        }
    } else {
        printCompact(false, 20, 60, "Opening…", Alignment::left, body);
        char label[24];
        const auto bytes=scan.tiles?scan.tiles->fullBytes:scan.bytes;
        const auto received=scan.tiles?scan.tiles->received:scan.received;
        snprintf(label, sizeof(label), "%u%%", bytes ? unsigned(received * 100 / bytes) : 0);
        printCompact(false, 20, 85, label, Alignment::left, muted);
    }
    updateText(false, false);
    fontTextTouched(false);   // the lines below are drawn into textBuf by hand
    auto line = [](int x0, int y0, int x1, int y1, u8 ink) {
        for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x)
            FontGraphic::textBuf[0][y * 256 + x] = ink;
    };
    if (scan.ready() || (page >= 0 && !scan.error && scan.width)) {
        window(scan, v);   // the view's actual bounds, including fit and all edges
    }
    line(20, 155, 236, 155, 4 * int(muted) + 1);
    navPresentText();
}
}

COVER_STAYS bool gameCoverActive() { return active; }
#ifdef WIDE_TILES
COVER_STAYS void gameCoverTakes(bool on) { active = on; }
COVER_STAYS void gameCoverPath(char *path, size_t size, const std::string &id, bool back) { coverPath(path, size, id, back); }
#endif
void gameManualVBlank(bool first) { ManualLower::vblank(first); }
bool gameManualTurns() { return ManualLower::screen.on && ManualLower::screen.leaf; }
void gameManualBeside(int to) { ManualLower::beside(to); }

void gameCoverMemoryReport(void *output) {
    auto f = static_cast<FILE *>(output);
    for (unsigned i=0;i<memoryCount;++i) {
        const auto &s=memorySamples[i];
        fprintf(f,"reader-memory: %s vb=%lu used=%lu free=%lu loan=%lu\r\n",s.phase,
            (unsigned long)s.frame,(unsigned long)s.used,(unsigned long)s.free,(unsigned long)s.loan);
    }
    memoryCount=0;
    if(sheetTiming.frames) {
        fprintf(f,"reader-sheet-compose: frames=%lu total_ticks=%llu max_ticks=%lu clock_hz=33513982 irq_included=1\r\n",
            (unsigned long)sheetTiming.frames,(unsigned long long)sheetTiming.totalTicks,
            (unsigned long)sheetTiming.maxTicks);
        sheetTiming={};
    }
}

// Where the first page lies in its cover (ManualFlight::Finder) is found while the booklet is in the hand, from the page's smallest
// picture, so that its way to the page is known before it leaves. The last manual's answer is kept. Without the room for it, or
// the file: taken for whole.
struct PageLook {
    char id[NavGameIdentity::KeySize]{}; int width = 0, height = 0; ManualFlight::Part part;
    struct Work { ManualTiles tiles; ManualFlight::Finder finder; uint8_t store[4 * ManualTiles::TilePixels * 2]; u16 picture[128 * 128]; bool laid = false; };
    std::unique_ptr<Work> work;
    FILE *file = nullptr;                                        // the page's own, left open for the reader: looking it up takes as long as a picture
    FILE *takeFile(const std::string &name, int page) { FILE *const f = page == 0 && !strncmp(id, name.c_str(), sizeof id - 1) ? file : nullptr; if (f) { file = nullptr; rewind(f); } return f; }
    FILE *first(ManualPlace &in, const char *&code) const { return manualPage(id, 0, nullptr, in, code); }
    // One read or one look; false: there is nothing more to do.
    bool step(const std::string &name) {
        if (name.empty()) { if (work) { work.reset(); id[0] = 0; } if (file) { fclose(file); file = nullptr; } return false; }      // it is not in the hand any more: the room is given back
        GameCaseBooklet booklet;
        if (strncmp(id, name.c_str(), sizeof id - 1)) {
            work.reset(); if (file) fclose(file); file = nullptr; snprintf(id, sizeof id, "%s", name.c_str()); part = {}; width = height = 0;
#ifdef HOME_GUEST
            uint32_t left = 0;
            if (!hgHeapSpare(sizeof(Work), &left) || left < 128u * 1024u) return false;
#else
            if (heapLeft(mallinfo()) < sizeof(Work) + 128u * 1024u) return false;
#endif
            if (!gameCaseBooklet(booklet)) { id[0] = 0; return false; }
            work.reset(new (std::nothrow) Work); if (!work) return false;
            ManualPlace in; const char *code; FILE *const page = first(in, code); u8 h[32];
            if (!page) { work.reset(); return false; }
            work->tiles.finest = 3;
            if (fread(h, 1, 32, page) != 32) { fclose(page); work.reset(); return false; }
            if (!work->tiles.open(page, h, code, 0, work->store, sizeof work->store, nullptr, 0, nullptr, in) || !work->tiles.full) { work.reset(); return false; }
            width = work->tiles.width; height = work->tiles.height; return true;
        }
        if (!work) { ManualPlace in; const char *code; if (!file && width && !(file = first(in, code))) width = 0; return false; }
        if (!gameCaseBooklet(booklet)) { work.reset(); id[0] = 0; return false; }
        auto &tiles = work->tiles;
        if (!tiles.readable()) { if (!tiles.step()) work.reset(); return bool(work); }
        if (!work->laid) {
            const int w = ManualTiles::dimension(width, 3), h = ManualTiles::dimension(height, 3);
            for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) work->picture[y * 128 + x] = tiles.texel(3, x, y);
            work->finder.begin(booklet.front, work->picture, 128, {0, w, 0, h}); work->laid = true; return true;
        }
        work->finder.coverAt(booklet.front);
        if (work->finder.step()) return true;
        part = work->finder.part(); file = work->tiles.file; work->tiles.file = nullptr; work.reset(); return false;
    }
} pageLook;
// What the manual lies before: the open case in the shade, and the shadow of the paper on it, as ManualFlight::compose() leaves them.
__attribute__((target("arm"), noinline)) static void shadeBehind(u16 *out, const u16 *from) {
    const auto lanes = ManualLeaf::lanes(); const u32 *q = reinterpret_cast<const u32 *>(from); u32 *d = reinterpret_cast<u32 *>(out);
    for (int i = 0; i < 128 * 192; ++i) d[i] = ManualLeaf::dimTwo(q[i], ManualFlight::Shade, lanes);
}
__attribute__((noinline)) static void shadeBeside(u16 *picture, const ManualLeaf::Span &s) {
    static ManualFlight::Shadow shadow; shadow.begin();
    for (int y = 0; y < 192; ++y) shadow.row(y, y >= s.top && y < s.bottom ? s.left : 256, y >= s.top && y < s.bottom ? s.right : 0);
    for (int y = 0; y < 192; ++y) shadow.lay(picture + y * 256, y);
}
struct Turns { static int sin(int a) { return sinLerp(a); } static int cos(int a) { return cosLerp(a); } };
static void show(const u16 *picture) {
    const u32 pending = ThemeTextures::beginCompose();
    tonccpy(tex().bgSubShadow(), picture, PictureBytes);
    tex().queueBgSubCommit(); ThemeTextures::endCompose(pending, 0, 192, false);
}

#ifdef WIDE_TILES
struct WordInks {                                                // of the words on the sheet and on the manual's bar, while they can be seen
    static constexpr int First = 4 * int(heading), Many = 12; u16 was[Many];      // (apart: the manual's own way is among the deepest)
    __attribute__((noinline)) WordInks() { u16 inks[Many]; pageInksOf(inks); for (int i = 0; i < Many; ++i) { was[i] = BG_PALETTE[First + i]; BG_PALETTE[First + i] = inks[i]; } }
    __attribute__((noinline)) ~WordInks() { for (int i = 0; i < Many; ++i) BG_PALETTE[First + i] = was[i]; }
};
#endif
static void inspect(const std::string &id, bool back, int pages, GameManualWords words = {}) {
    int page = pages ? 0 : -1;
    if (!inspectable(id, pages > 0)) return;
    // This starts only inside Details, which already silences the preview.
    // Settle its outgoing image before taking exclusive ownership of the top.
    while (gamePreviewOwnsTopScreen()) bgOperations(true);
#ifdef HOME_GUEST
    while (pages > 0 && gamePreviewLeaving()) bgOperations(true);   // to a clip's last picture: its room is wanted (ClipLoan)
#endif
    ReaderLifetime lifetime;
#ifdef HOME_GUEST
    struct CaseLends { bool on = false; ~CaseLends() { if (on) gameCaseReaderGives(); } } caseLends;       // (the first here, so the last to go: the room is free again by then)
#endif
    gameCasePausePaint(true);
    active = true;
#ifdef WIDE_TILES
    const WordInks inks;
#endif
    if (pages) while (pageLook.step(id)) {}                      // a press that came before the look was done: the rest of it, and its room is given back before the reader asks for its own
    // The page lies on the lower screen too where the sheet can make room for it.
    const bool lowerCan = pages && (ms().theme == TWLSettings::EThemeDSi || ms().theme == TWLSettings::ETheme3DS);
    ArtworkLoan loan(pages, lowerCan);
    ManualReading low;
    std::unique_ptr<u16[]> savedOwn;
    u16 *saved = loan.picture(2);
#ifdef COLD_TILES
    const ColdTilesLoan pagesLoan(pages > 0);                      // the pages' place: this picture if it has none, and tiles
    u8 *pagesFree = pagesLoan.at;
#endif
#ifdef GAME_COVER_TEST_NO_ROOM   // TEST IMAGES ONLY (emulator, never a card): the request below is refused every time
    saved = nullptr;
#elif defined(HOME_GUEST)
    const FolderLoan folder(pages > 0 && !saved);
    if (!saved) saved = folder.picture;
#ifdef COLD_TILES
    if (!saved && pagesLoan.bytes >= PictureBytes) { saved = reinterpret_cast<u16 *>(pagesFree); pagesFree += PictureBytes; }
#endif
    if (!saved) { savedOwn.reset(pages ? ReaderRoom::take(256 * 192, ReaderRoom::Least) : new (std::nothrow) u16[256 * 192]); saved = savedOwn.get(); }
#else
    if (!saved) { savedOwn.reset(new (std::nothrow) u16[256 * 192]); saved = savedOwn.get(); }
#endif
    // No room to keep the top picture (inside a game Home's memory can be down to less than a screen's
    // worth here): nothing is opened and the top picture is left alone, but the viewer still comes up and
    // says so in the words it has for it. A press never does nothing.
    const bool room = bool(saved);
    Scan scan, ahead;
    GameCover::View view;
    // The page before the one that is read and the one after it, as pictures: a turn needs both ends of it. Out of the loan;
    // where that is too small, out of the heap if there is room.
    std::unique_ptr<u16[]> own[2];
    u16 *picture[2] = {loan.picture(0), loan.picture(1)}; int pictured[2] = {-1, -1};
#ifdef HOME_GUEST
    const bool covers = loan.capacity >= ArtworkLoan::Cache;
    // The booklet is taken from the case first, with the stage as it is without it: what that lies in is the largest room there is for the pages.
    GameCaseBooklet booklet;
    const bool inHand = pages > 0 && room && gameCaseBooklet(booklet);
    if (inHand) memcpy(saved + StageCompose::StageRow * 256, booklet.bare, GameCaseRaster::Height * 512);
    if (pages > 0 && room && !covers) { gameCaseReaderTakes(); caseLends.on = true; }
    const ClipLoan clip(pages > 0 && room);
    ReaderRoom spare;                                            // where the covers lend no room for the tiles
#ifdef COLD_TILES
    spare.borrow(pagesFree, pagesFree ? pagesLoan.bytes - (pagesFree - pagesLoan.at) : 0);
#endif
    spare.borrow(clip.at, HomeRoom::Bytes);
    std::unique_ptr<u16[]> readingOwn;                           // what the page on the lower screen needs besides
#ifdef HOME_GUEST_HW
    const VoiceLoan voice(room && pages && !covers, spare.tiles < ManualTiles::LeastSlots);
    spare.borrow(voice.at, HG_VOICE_KEEPS);
#endif
    if (room && pages && !covers) spare.grow(ManualTiles::LeastSlots, ReaderRoom::Least);
    if (pages && !loan.roomy && (covers || spare.tiles >= ManualTiles::LeastSlots)) {
        for (auto &one : own) if (&one == own || own[0]) one.reset(ReaderRoom::take(256 * 192, ReaderRoom::Keep, ReaderRoom::Least));
        if (!own[1]) own[0].reset();
        if (room && !covers && own[1] && lowerCan) readingOwn.reset(ReaderRoom::take(ManualReading::Bytes / 2, ReaderRoom::Keep, ReaderRoom::Least));     // before more tiles: a large theme leaves no room for it after them
        if (!covers) spare.grow(readingOwn ? int(ReaderRoom::Most) : int(ManualTiles::Slots), ReaderRoom::Ample);
    }
    u16 *const *lent = pages && !covers ? spare.tile : nullptr; int lentCount = std::min<int>(spare.tiles, ManualTiles::Slots);
#else
    if (!loan.roomy && GAME_COVER_TURN_ROOM(pages)) { own[0].reset(new (std::nothrow) u16[256 * 192]); if (GAME_COVER_TURN_ROOM_AGAIN(pages)) own[1].reset(new (std::nothrow) u16[256 * 192]); }
    u16 *const *lent = nullptr; int lentCount = 0;
#endif
    if (!loan.roomy) for (int i = 0; i < 2; ++i) picture[i] = own[i].get();
    const bool turns = pages && room && picture[0] && picture[1];
#ifdef HOME_GUEST
    const bool flies = turns && inHand;
#else
    GameCaseBooklet booklet;
    const bool flies = turns && gameCaseBooklet(booklet);
#endif
    if (flies) {   // it comes out of the hand: what stands there from here on is the case without it
        constexpr int From = StageCompose::StageRow * 256, Many = GameCaseRaster::Height * 256;
        memcpy(saved, tex().bgSubShadow(), From * 2);
#ifndef HOME_GUEST
        memcpy(saved + From, booklet.bare, Many * 2);
#endif
        memcpy(saved + From + Many, tex().bgSubShadow() + From + Many, PictureBytes - (From + Many) * 2);
    } else if (room) memcpy(saved, tex().bgSubShadow(), PictureBytes);
    const u16 *const behind = flies ? saved : nullptr;           // what the page lies before, in the shade
    enum { Before, After };
    // A turn under way: `leaf` over `under`; `there`: the page that comes is painted already, until then only the corner lifts.
    struct { bool on = false, there = false, sharp = false, unclear = false; int direction = 1, age = 0, nextX = 0, nextY = 0; u16 *leaf = nullptr, *under = nullptr; ManualLeaf::Span span; bool whole = true; } turn;       // whole: more has changed than what the leaf went over
    int shown = page, aheadFor = -1, direction = 1;
    bool pageCut = false;
    const auto paperSpan = [](const Scan &scan, const GameCover::View &view) {
        const auto bounds = ManualPageRaster::bounds(view);
        return scan.tiles ? ManualLeaf::Span{bounds.left, bounds.right, bounds.top, bounds.bottom} : ManualLeaf::Span{};
    };
    std::vector<GameCover::View> positions(std::max(2,pages));
    std::vector<bool> positioned(std::max(2,pages),false);
    const auto viewOf = [&](const Scan &scan, int index) {
        if (positioned[index]) return positions[index];
        GameCover::View v; v.reset(scan.width, scan.height); if (pages) v.fit(); return v;
    };
    // The page of `scan` as a picture.
    const auto paintTo = [&](const Scan &scan, const GameCover::View &v, u16 *to) { paint(scan, v, to, behind); if (behind) shadeBeside(to, paperSpan(scan, v)); };
    u16 *lentWhole[3];
    if (u8 *const at = turns ? loan.reading() : nullptr) {
        for (int i = 0; i < 3; ++i) lentWhole[i] = reinterpret_cast<u16 *>(at + ManualReading::Bytes + i * loan.pool);
        low.lend(at, {lentWhole, 1, int(loan.pool)}, {lentWhole + 1, 1, int(loan.pool)}, {lentWhole + 2, 1, int(ManualPaper::Least)});
    }
#ifdef HOME_GUEST
    else if (turns && readingOwn) {
        const int n = spare.tiles, one = n < 2 * ManualTiles::LeastSlots ? n : int(ManualTiles::LeastSlots);
        low.lend(readingOwn.get(), {spare.tile, one, ManualRoom::Piece}, {spare.tile + one, std::clamp(n - one, 0, one), ManualRoom::Piece}, {spare.tile + 2 * one, std::max(0, n - 2 * one), ManualRoom::Piece});
    }
#endif
    if (low) { lent = low.tops(); lentCount = ManualTiles::LeastSlots; }
    navReaderInputBegin(pages ? page : int(back), pages || flips ? pages : -1, bool(low));
#ifdef WIDE_TILES
    if (pages && !low) showdialogbox = true;                     // no room for the page below: its words lie on the sheet, not over the row
#endif
    bool redraw = true, wasReady = false;
    // The booklet comes from the hand to be read (ManualFlight). `comes`: how far it has come, `over`: how much of the page is seen on it.
    struct { ManualFlight::Quad end; ManualFlight::Part part; ManualLeaf::Span at; float comes = 0; int over = 0; bool whole = false; } flight;
    const auto fly = [&](u16 *to, const u16 *page) {
        const auto a = ManualHand::at(Turns{}, booklet.yaw, booklet.zoom, flight.comes, flight.end, pages);
        const ManualFlight::Picture p{saved, 32 - int((32 - ManualFlight::Shade) * flight.comes + .5f), a.cover, a.far, a.back ? booklet.back : booklet.front,
                                      flight.over ? page : nullptr, flight.at, flight.part, flight.over, flight.comes};
        if (to) { ManualFlight::compose(to, p); return; }
        const u32 pending = ThemeTextures::beginCompose();
        const bool timed = navTrace(); const u32 started = timed ? navTicks() : 0;
        ManualFlight::compose(tex().bgSubShadow(), p);
        if (timed) { const u32 ticks = navTicks() - started; ++sheetTiming.frames; sheetTiming.totalTicks += ticks; sheetTiming.maxTicks = std::max(sheetTiming.maxTicks, ticks); }
        tex().queueBgSubCommit(); ThemeTextures::endCompose(pending, 0, 192, false);
    };
    bool leaves = false, kept = false;
    // The movement is what is seen: everything else waits until it lies there, one thing after the other with a look at the keys between them.
    u32 before = vblankCount;
    const auto since = [&] { const int n = std::clamp<int>(vblankCount - before, 1, 3); before = vblankCount; return n; };
    int age = 0;
    if (flies) {   // it is off before its file is so much as opened
        scan.opened = pageLook.takeFile(id, page);
        view.reset(pageLook.width ? pageLook.width : 725, pageLook.height ? pageLook.height : 800); view.fit();
        const auto bounds = ManualPageRaster::bounds(view); flight.at = {bounds.left, bounds.right, bounds.top, bounds.bottom};
        flight.part = pageLook.part; flight.end = ManualFlight::coverAt(flight.at, flight.part); before = vblankCount;
        flight.comes = ManualFlight::way(age = 1); fly(nullptr, nullptr); bgOperations(true);
    }
    if (room) scan.open(id, back, page, low ? nullptr : &loan, false, lent, lentCount, low.packed());
    else scan.error = pages ? MANUAL_NO_MEMORY_TEXT : SCAN_NO_MEMORY_TEXT;
    sampleMemory("allocated", loan.capacity);
    bool cover = flies && scan.error;                            // page 1 cannot be read: its cover is what there is to see of it
    while (cover && age < ManualFlight::Life) { age += since(); flight.comes = ManualFlight::way(age); fly(nullptr, nullptr); bgOperations(true); }
    if (flies && scan.tiles && !scan.error) {
        view = viewOf(scan, 0); scan.tiles->prepare(view); flight.at = paperSpan(scan, view); flight.end = ManualFlight::coverAt(flight.at, flight.part);
        bool said = false, painted = false;
        while (!leaves && !scan.error) {
            scanKeys(); int asked;
            if (navReaderInputPoll(asked, KEY_B) & KEY_B) { snd().playBack(); leaves = true; break; }   // (the other keys wait for the page)
            const u32 started = vblankCount;
            if (age < ManualFlight::Life) {}                     // only the movement while it moves
            else if (!said && !low) { panel(scan, view, back, page, pages); said = true; }
            else if (!painted && scan.tiles->enough()) { paintTo(scan, view, picture[After]); painted = flight.whole = true; }
            else for (int i = 0; i < 4 && !scan.tiles->enough(); ++i) { if (!scan.tiles->step()) break; snd().updateStream(); if (vblankCount != started) break; }
            if (scan.tiles->error) { scan.error = scan.tiles->error; break; }
            const int elapsed = since(), over = flight.over; age += elapsed; flight.comes = ManualFlight::way(age);
            if (painted) flight.over = std::min(32, over + 5 * elapsed);
            if (age - elapsed < ManualFlight::Life || over != flight.over) fly(nullptr, picture[After]);
            bgOperations(true);
            if (age >= ManualFlight::Life && flight.over == 32) { wasReady = true; scan.tiles->overviewReady = true; redraw = !said; break; }
        }
        if (!leaves && !scan.error && loan.kept()) { memcpy(loan.kept(), picture[After], PictureBytes); kept = true; }
    }
    u32 last = vblankCount;
    int panAge = 0;
    PenWindow::Pen pen; int penX = 0, penY = 0;
    if (low && !leaves) {
        // The manual with its page on the lower screen. Above lies the whole page, always; below it is read.
        int requested = page, stage = 0, by = 0;    // stage: a page that was jumped to is 2: not there yet, 1: there, but not clear
        bool foot = false, failed = false, stale = true, clearer = false, below = false, noted = false; int lastX = -1, lastY = -1;      // noted: the sheet has another text than the booklet's
        const auto shownOf = [&](const u16 *from) { const auto v = viewOf(scan, page); const auto p = paperSpan(scan, v); const auto e = ManualPageRaster::exact(v);
            return ManualPaper::Shown{from, p.left, p.top, std::max(1, p.right - p.left), std::max(1, p.bottom - p.top), e.left - p.left * 256, e.top - p.top * 256, e.right - e.left, e.bottom - e.top}; };
        const auto fail = [&] {
            if (!scan.error) scan.error = scan.tiles && scan.tiles->error ? scan.tiles->error : "";
            if (turn.on) ::show(picture[turn.direction > 0 ? Before : After]); else if (!low.sheet) low.unframe(tex().bgSubShadow()), tex().queueBgSubCommit();
            turn.on = false; stage = 0; failed = noted = true; low.frame.on = false; low.sheet = true; showdialogbox = true; panel(scan, view, false, page, pages);
        };
        low.begin(pages); low.under = words.under; requested = page;
        if (scan.error || !scan.tiles) fail();
        else {
            view = viewOf(scan, 0);
            if (wasReady) low.open(0, scan.width, scan.height, shownOf(tex().bgSubShadow()), false);
            else { scan.tiles->prepare(view); stage = 2; }       // the booklet did not fly (a colour filter, no picture of the case): its page is not above yet
        }
        for (last = vblankCount;;) {
            scanKeys(); int unused;
            const unsigned down = navReaderInputPoll(unused, turn.on || stage == 2 ? ~unsigned(KEY_X) : ~0u), held = navReaderInputHeld() | (keysHeld() & KEY_TOUCH);     // another size waits for the page
            const int elapsed = std::clamp<int>(vblankCount - last, 1, 3); last = vblankCount;
            if (low.leave(down, held, elapsed, turn.on || stage == 2 || failed, requested, foot, by)) { snd().playBack(); break; }
            // The pen on the bar: its knob goes there now, not once the page is read.
            if (low.jumps() && !low.sheet && !turn.on && low.barStale(requested)) { low.bar(requested); if (stage != 2 || low.two) low.show(); }
            if (!turn.on && stage != 2 && requested != page) {
                const int way = requested > page ? 1 : -1, stays = way > 0 ? Before : After, comes = 1 - stays; const bool jump = failed || low.jumps() || std::abs(requested - page) > 1;
                const int goneX = low.viewX(), goneY = low.viewY(); const auto was = low.shown; cover = false;
                if (!jump) { low.unframe(tex().bgSubShadow()); memcpy(picture[stays], tex().bgSubShadow(), PictureBytes); pictured[stays] = stage ? -1 : page; }      // (not yet clear: read again if it is wanted again)
                turn.on = !jump; turn.age = 0; turn.direction = way; turn.there = !jump && pictured[comes] == requested; turn.unclear = false; turn.leaf = picture[Before]; turn.under = picture[After]; turn.whole = true; below = false;
                if (!jump || !low.jumps()) snd().playThing(NavThings::Page);
                stage = jump ? 2 : 0;
                // Its file is open already if it was read ahead; what was read of it then is not wanted again: its picture is there.
                if (ahead.tiles && aheadFor == requested && !ahead.error && !ahead.tiles->error) { scan.opened = ahead.tiles->file; ahead.tiles->file = nullptr; }
                direction = way; page = requested; if (!low.two) low.freeze();
                if (!turn.there) low.next = {};                  // its picture is read first, perhaps where its cells were
                scan.open(id, false, page, nullptr, false, low.tops(), ManualTiles::LeastSlots, low.packed()); ahead.close(); aheadFor = -1; failed = false; stale = true;
                if (scan.error) { fail(); continue; }
                view = viewOf(scan, page); scan.tiles->prepare(view); turn.span = paperSpan(scan, view);
                const auto coming = turn.span; if (way > 0) turn.span = {was.left, was.left + was.width, was.top, was.top + was.height};     // the leaf is the page that goes, or the one that comes back
                turn.nextX = goneX; turn.nextY = goneY;
                if (turn.on && !turn.there) {                    // blank paper until it is read
                    u16 *const to = picture[comes]; pictured[comes] = -1;
                    if (behind) shadeBehind(to, behind); else std::fill_n(to, 256 * 192, u16(RGB15(3, 3, 3) | 0x8000));
                    for (int y = coming.top; y < coming.bottom; ++y) std::fill_n(to + y * 256 + coming.left, coming.right - coming.left, blankPaper());
                    if (behind) shadeBeside(to, coming);
                }
            }
            const u32 started = vblankCount;
            const auto seen = [&] { return low.three ? scan.tiles->coarse() : scan.tiles->enough(); };      // it can be made out: no leaf waits half lifted for more
            const auto fetch = [&] { for (int i = 0; i < 4 && !seen(); ++i) { if (!scan.tiles->step()) break; snd().updateStream(); if (vblankCount != started) break; } return !scan.tiles->error; };
            if (turn.on) {
                const int comes = turn.direction > 0 ? After : Before;
                if (!turn.there) {
                    if (!fetch()) { fail(); continue; }
                    if (seen()) { paintTo(scan, view, picture[comes]); pictured[comes] = scan.tiles->enough() ? page : -1; turn.unclear = pictured[comes] < 0; turn.there = turn.whole = true; turn.age = std::min(turn.age, int(ManualLeaf::Lift)); last = vblankCount; }
                }
                if (turn.there && !below && low.two) { low.open(page, scan.width, scan.height, shownOf(picture[comes]), foot); low.leafBegin(turn.direction, turn.nextX, turn.nextY); below = true; }
                turn.age += elapsed * (turn.there && requested != page ? 2 : 1);
                const int age = std::min(turn.age, turn.there ? int(ManualLeaf::Life) : int(ManualLeaf::Lift)), at = turn.direction > 0 ? age : ManualLeaf::Life - age;
                const u32 pending = ThemeTextures::beginCompose(); const bool timed = navTrace(); const u32 ticks = timed ? navTicks() : 0;
                const auto columns = ManualLeaf::compose(tex().bgSubShadow(), turn.leaf, turn.under, turn.span, at, &low.m->rows, !turn.whole);
                turn.whole = false;
                if (timed) { const u32 took = navTicks() - ticks; ++sheetTiming.frames; sheetTiming.totalTicks += took; sheetTiming.maxTicks = std::max(sheetTiming.maxTicks, took); }
                const int irq = enterCriticalSection(); if (below) low.leafAt(at, turn.direction); ThemeTextures::endComposeRect(pending, 0, 192, columns.left, columns.right, false); leaveCriticalSection(irq);
                if (turn.there && age == ManualLeaf::Life) { turn.on = false; stage = turn.unclear; wasReady = true; shown = page; scan.tiles->overviewReady = true; if (!below) low.open(page, scan.width, scan.height, shownOf(tex().bgSubShadow()), foot); low.show(nullptr, true); lastX = low.viewX(); lastY = low.viewY(); stale = false; }
                if (low.barStale(requested)) low.bar(requested);
                bgOperations(true); continue;
            }
            if (stage) {                                         // jumped to: as soon as anything of it can be seen, and then clear
                // Where there is room for it, first as it can be made out and then clear; the page below comes in the same refresh as the one above.
                const auto there = [&] { return stage == 2 && low.three ? scan.tiles->coarse() : scan.tiles->enough(); };
                for (int i = 0; i < 4 && !there(); ++i) { if (!scan.tiles->step()) break; snd().updateStream(); if (vblankCount != started && stage == 1) break; }
                if (scan.tiles->error) { fail(); continue; }
                if (there()) {
                    const bool first = stage == 2; stage = first && low.three; u16 *const whole = picture[After];
                    paintTo(scan, view, whole); pictured[After] = stage ? -1 : page; wasReady = true; shown = page; scan.tiles->overviewReady = true;
                    if (first) low.open(page, scan.width, scan.height, shownOf(whole), foot); else low.again();
                    if (low.sheet) low.frame.on = false, ::show(whole); else low.show(whole);
                    stale = false; lastX = low.viewX(); lastY = low.viewY();
                }
            }
            if (!failed) {
                if (by) { low.resize(by, scan.width, scan.height); stale = true; }
                if (low.sheet && !stage) { low.uncover(page); stale = false; last = vblankCount; }      // (the page gets clear while the sheet still covers it)
                else if (!low.sheet) {
                    low.move(elapsed); low.give(elapsed);
                    if (stage && !low.two) { if (low.barStale(requested)) low.bar(requested); }                  // its cells are being used for the page above
                    else {
                        if (low.barStale(requested)) low.bar(requested), stale = true;
                        if (stale || low.viewX() != lastX || low.viewY() != lastY) { low.show(); stale = false; }
                    }
                }
                lastX = low.viewX(); lastY = low.viewY();
                // What is left of this refresh goes to the card: the view, the next page as a picture and the place it is begun at, the rest of this one.
                const bool busy = low.busy(held); const int next = page + direction, side = direction > 0 ? After : Before;
                for (int i = 0; i < 4 && !stage; ++i) {
                    if (busy && (vblankCount != started || (REG_VCOUNT > 100 && REG_VCOUNT < 192))) break;
                    // While it moves the picture comes first: in Home, where the page does not fit into memory, a cell of 8 KB in one go cost it every time.
                    int got = low.read(*scan.tiles, true, busy ? 1024 : int(ManualTiles::TilePixels));
                    if (got == 3) {} else if (got == 1) clearer = true; else if (clearer) { clearer = false; stale = true; }      // in one go, as the page above, not piece by piece
                    if (!got && !busy && low.two && next >= 0 && next < pages && low.next.page != next && !low.sheet) {
                        if (aheadFor != next) { ahead.open(id, false, next, nullptr, false, low.tops(), ManualTiles::LeastSlots, low.packed()); aheadFor = next; got = 2; if (ahead.tiles && !ahead.error) ahead.tiles->prepare(viewOf(ahead, next)); }
                        else if (ahead.tiles && !ahead.error && !ahead.tiles->error) {
                            got = 2; const auto v = viewOf(ahead, next); const auto p = paperSpan(ahead, v);
                            if (pictured[side] == next) low.ahead(next, ahead.width, ahead.height, {picture[side], p.left, p.top, std::max(1, p.right - p.left), std::max(1, p.bottom - p.top)});
                            else if (!ahead.tiles->enough()) ahead.tiles->step();
                            else { paintTo(ahead, v, picture[side]); pictured[side] = next; }
                        }
                    }
                    if (!got && low.next.laid && ahead.tiles && ahead.tiles->file && (got = low.readNext(*ahead.tiles)) < 0) {
                        ahead.close(); aheadFor = -1; low.next = {}; low.next.page = next; got = 2;      // the page that is read is whole: the other is read when it is wanted
                    }
                    if (!got) got = low.read(*scan.tiles, false);
                    if (got < 0) { fail(); break; }
                    snd().updateStream(); if (!got || vblankCount != started) break;
                }
            }
            bgOperations(true);
        }
        {   // The way back: the frame goes, the sheet comes over the page with the words it had.
            const int irq = enterCriticalSection(); ManualLower::screen.leaf = false; leaveCriticalSection(irq);
            low.unframe(tex().bgSubShadow()); if (stage) wasReady = false; if (scan.tiles && !scan.error) view = viewOf(scan, page);
            low.cover(); if (noted && words.write) words.write(words.of);      // (called back first: words for a sheet that is not there wait until it is down)
            leaves = false;
        }
    }
    while (!leaves && !low) {
        scanKeys();
        int requested;
        const unsigned down = navReaderInputPoll(requested), held = keysHeld();
        if (down & KEY_B) { snd().playBack(); break; }
        const int elapsed = std::clamp<int>(vblankCount - last, 1, 3); last = vblankCount;
        const int current = pages ? page : int(back);
        if (!turn.on && requested != current) {
            const int way = requested > current ? 1 : -1;
            pen.drop(); view.clamp();
            if (wasReady && scan.ready()) { positions[current] = view; positioned[current] = true; }
            if (turns && wasReady) {
                // The page that is seen goes into the picture on the side it will lie on; the other end of the turn is the one that comes.
                const int stays = way > 0 ? Before : After, comes = 1 - stays;
                memcpy(picture[stays], tex().bgSubShadow(), PictureBytes); pictured[stays] = page;
                turn.on = true; turn.age = 0; turn.direction = way; turn.span = paperSpan(scan, view);
                turn.there = turn.sharp = pictured[comes] == requested;
                turn.leaf = picture[Before]; turn.under = picture[After];
                snd().playThing(NavThings::Page);
            } else if (pages) pageCut = true;            // no room for the turn's two pictures: the page is a cut, and is still heard
            if (pages) page = requested; else back = requested;
            direction = way;
            // Keep the currently visible page while reading the next one.
            // B and newer page requests stay live between bounded I/O blocks.
            if (room) scan.open(id, back, page, &loan, false, lent, lentCount);
            if (ahead.tiles && scan.tiles && aheadFor == page && !scan.error) { scan.tiles->prepare(viewOf(scan, page)); scan.tiles->take(*ahead.tiles); }
            ahead.close(); aheadFor = -1;
            wasReady = false; panAge = 0;
            if (!turn.on) redraw = true;
            else if (scan.tiles) {
                const auto coming = paperSpan(scan, viewOf(scan, page));
                if (way < 0) turn.span = coming;         // the leaf is the page that comes back
                if (!turn.there) {                       // blank paper until it is read
                    const int comes = way > 0 ? After : Before; u16 *const to = picture[comes]; pictured[comes] = -1;
                    if (behind) shadeBehind(to, behind); else std::fill_n(to, 256 * 192, u16(RGB15(3, 3, 3) | 0x8000));
                    for (int y = coming.top; y < coming.bottom; ++y) std::fill_n(to + y * 256 + coming.left, coming.right - coming.left, blankPaper());
                    if (behind) shadeBeside(to, coming);
                }
            }
            sampleMemory("page",loan.capacity);
        }
        if (turn.on) {
            if (scan.error || (scan.tiles && scan.tiles->error)) {      // it cannot be read: the leaf falls back, and the sheet says why
                if (!scan.error) scan.error = scan.tiles->error;
                turn.on = false; show(picture[turn.direction > 0 ? Before : After]); shown = page; redraw = true;
            } else {
                if (!turn.there) {
                    view = viewOf(scan, page); scan.tiles->prepare(view);
                    const u32 started = vblankCount;
                    for (int i = 0; i < 4 && !scan.tiles->enough(); ++i) { if (!scan.tiles->step()) break; snd().updateStream(); if (vblankCount != started) break; }
                    if (scan.tiles->enough() || (turn.age >= 3 * ManualLeaf::Lift && scan.tiles->readable())) {
                        const int comes = turn.direction > 0 ? After : Before;
                        paintTo(scan, view, picture[comes]); pictured[comes] = page; turn.there = true; turn.sharp = scan.tiles->enough();
                        turn.age = std::min(turn.age, int(ManualLeaf::Lift)); last = vblankCount;
                    }
                }
                // Asked for more meanwhile: this one goes faster.
                turn.age += std::max(1, elapsed) * (turn.there && requested != page ? 2 : 1);
                const int age = turn.there ? std::min(turn.age, int(ManualLeaf::Life)) : std::min(turn.age, int(ManualLeaf::Lift));
                const u32 pending = ThemeTextures::beginCompose();
                u16 *const out = tex().bgSubShadow();
                const bool timed = navTrace(); const u32 started = timed ? navTicks() : 0;
                ManualLeaf::compose(out, turn.leaf, turn.under, turn.span, turn.direction > 0 ? age : ManualLeaf::Life - age);
                if (timed) { const u32 ticks = navTicks() - started; ++sheetTiming.frames; sheetTiming.totalTicks += ticks; sheetTiming.maxTicks = std::max(sheetTiming.maxTicks, ticks); }
                tex().queueBgSubCommit(); ThemeTextures::endCompose(pending, 0, 192, false);
                if (turn.there && age == ManualLeaf::Life) {
                    turn.on = false; shown = page; view = viewOf(scan, page); wasReady = true; scan.tiles->overviewReady = true;
                    scan.tiles->prepare(view); redraw = true; if (turn.sharp) panel(scan, view, back, page, pages), redraw = false;
                }
            }
            bgOperations(true);
            continue;
        }
        if(scan.tiles && !scan.error) {
            if(!wasReady) view = viewOf(scan, current);
            scan.tiles->prepare(view);
            const int oldLevel=scan.tiles->paintLevel();
            const u32 started=vblankCount;
            // First what this view needs, then the next page the same way, then the finer pictures of this one for a closer look.
            const int next = page + direction;
            const int side = direction > 0 ? After : Before;
            const bool wants = turns && loan.reads && wasReady && scan.tiles->enough() && !held && next >= 0 && next < pages && pictured[side] != next
                               && !(positioned[next] && positions[next].scale > positions[next].fitScale());
            if (wants) {
                if (aheadFor != next) { ahead.open(id, false, next, &loan, true); aheadFor = next; }
                else if (ahead.tiles && !ahead.error && !ahead.tiles->error) {
                    for (int i = 0; i < 4 && ahead.tiles->readLevel >= ahead.tiles->finest; ++i) { if (!ahead.tiles->step()) break; snd().updateStream(); if (vblankCount != started) break; }
                    if (ahead.tiles->readLevel < ahead.tiles->finest) { const auto v = viewOf(ahead, next); ahead.tiles->prepare(v); paintTo(ahead, v, picture[side]); pictured[side] = next; }
                }
            }
            if (!wants || ahead.error || (ahead.tiles && ahead.tiles->error))
                for(int i=0;i<4;++i){if(!scan.tiles->step())break;snd().updateStream();if(vblankCount!=started)break;}
            redraw |= !wasReady || oldLevel!=scan.tiles->paintLevel();
            if(scan.tiles->error){scan.error=scan.tiles->error;redraw=true;}
        }
        if (scan.error) navReaderInputMoves();                   // nothing is there that could be moved
        if (scan.reads()) {
            const int progress = scan.bytes ? scan.received * 20 / scan.bytes : 0;
            const u32 started = vblankCount;
            for (int chunk = 0; chunk < 4 && scan.reads(); ++chunk) {
                scan.step();
                snd().updateStream();
                if (vblankCount != started) break;
            }
            redraw |= scan.error || scan.ready() || progress != int(scan.received * 20 / std::max(size_t(1), scan.bytes));
        }
        if ((scan.ready() || (scan.tiles && wasReady && !scan.error)) && (!scan.tiles || scan.tiles->readable())) {   // (after a turn its picture stands before its file is read)
            if (!wasReady) {
                view = viewOf(scan, current);
                if(pageCut){pageCut=false;snd().playThing(NavThings::Page);}
                wasReady = true; if(scan.tiles)scan.tiles->overviewReady=true; redraw = true; shown = page;
                sampleMemory("ready",loan.capacity);
            }
            const NavReaderMoves asked = navReaderInputMoves();
            const int dx = asked.x, dy = asked.y, dz = asked.z;
            const auto old = view;
            if (asked.whole) view.fit();
            if (dx || dy) panAge = std::min(24, panAge + elapsed); else panAge = 0;
            const int speed = (3 + panAge / 6) * elapsed * 65536 / view.scale;
            view.x += dx * speed; view.y += dy * speed;
            view.scale += dz * elapsed * 8;
            if (dx || dy || asked.whole) pen.drop();              // the cross has it now
            view.clamp();
            touchPosition at{}; bool down = held & KEY_TOUCH;
            if (down && !touchRead(&at)) { down = pen.on != PenWindow::Pen::Off; at.px = penX; at.py = penY; }      // lifted since the keys were read: where it was
            penX = at.px; penY = at.py;
            pen.step(view, mapOf(scan), places().free, down, penX, penY, elapsed);
            if(scan.tiles)scan.tiles->prepare(view);
            redraw |= old.scale != view.scale;
            const bool moved = old.x != view.x || old.y != view.y;
            if (redraw || moved) {
                cover = false; if (redraw) laid.scale = 0;
                // Only the window has gone elsewhere on the page. Its rows are laid now and seen with the picture above, in the same refresh.
                if (!redraw) { window(scan, view); const auto map = mapOf(scan); navPresentTextRows(map.y, map.y + map.h + 1, true); }
                paint(scan, view, nullptr, behind);
                if (behind) { const u32 pending = ThemeTextures::beginCompose(); shadeBeside(tex().bgSubShadow(), paperSpan(scan, view)); tex().queueBgSubCommit(); ThemeTextures::endCompose(pending, 0, 192, false); }
            }
        }
        if (redraw) { panel(scan, view, back, shown, pages); redraw = false; }
        bgOperations(true);
    }
    if (flies && flight.comes > 0) {
        // It goes back into the hand: from another page the cover comes over that first, as a leaf that is turned back.
        u16 *page0 = picture[After];
        if (!leaves) {
            page0 = picture[Before];
            booklet.yaw = 0; gameCaseBookletFaces();
            flight.end = ManualFlight::coverAt(flight.at, flight.part); flight.comes = 1;
            const bool first = cover || (page == 0 && !turn.on && wasReady && !scan.error);
            if (first && !cover && view.scale > view.fitScale()) {
                const auto from = view; auto whole = view; whole.fit();   // looked at closely: back to the whole page
                for (int k = 1; k <= 4; ++k) {
                    view.x = from.x + (whole.x - from.x) * k / 4; view.y = from.y + (whole.y - from.y) * k / 4; view.scale = from.scale + (whole.scale - from.scale) * k / 4;
                    scan.tiles->prepare(view); paint(scan, view, nullptr, behind); bgOperations(true);
                }
            }
            if (!first) memcpy(picture[After], tex().bgSubShadow(), PictureBytes);
            ManualLeaf::Span leaf = flight.at; flight.over = cover ? 0 : 32;
            if (kept) page0 = loan.kept();
            else if (first) { if (low && !cover) memcpy(page0, tex().bgSubShadow(), PictureBytes); else if (!cover) paintTo(scan, view, page0); }
            else if (pictured[Before] != 0) {                    // the page itself is no longer there: its cover, which may be cut closer
                flight.over = 0; fly(page0, nullptr);
                leaf = {std::max(leaf.left, int(flight.end.x[0] + .5f)), std::min(leaf.right, int(flight.end.x[1] + .5f)), std::max(leaf.top, int(flight.end.y[0] + .5f)), std::min(leaf.bottom, int(flight.end.y[2] + .5f))};
            }
            since();
            for (int gone = 3; !first && gone < ManualLeaf::Life; gone += 2 * since()) {
                const u32 pending = ThemeTextures::beginCompose();
                ManualLeaf::compose(tex().bgSubShadow(), page0, picture[After], leaf, ManualLeaf::Life - gone);
                tex().queueBgSubCommit(); ThemeTextures::endCompose(pending, 0, 192, false);
                bgOperations(true); snd().updateStream();
            }
        }
        // As it came, only shorter: the hand is nearer than it looks.
        const float from = flight.comes; since();
        for (int back = 0; back < ManualFlight::Life - 2;) {
            const int elapsed = since(); back += elapsed; flight.comes = back >= ManualFlight::Life - 2 ? 0 : from * (1 - ManualFlight::way(back)); flight.over = std::max(0, flight.over - 6 * elapsed);
            fly(nullptr, page0); bgOperations(true);
        }
        memcpy(saved, tex().bgSubShadow(), PictureBytes);   // and there it is, as the case will draw it
    }
    if (low) low.end();
    navReaderInputEnd();
    ahead.close(); scan.close();
    if (room) tex().drawTopImage(saved);
    active = false;
    gameCaseSetDetails(true); // release controls held before inspection
    // Caller redraws Details before resuming the case painter.
}

COVER_STAYS unsigned gameCoverSides(const std::string &id) {
    if (!inspectable(id, false)) return 0;
    if (GameCaseDrawn::is(id.c_str())) return GameCaseDrawn::pictures(CURPOS);
    char path[128]; unsigned sides = 0;
    for (const bool back : {false, true}) { coverPath(path, sizeof(path), id, back); if (access(path, F_OK) == 0) sides |= back ? 2 : 1; }
    return sides;
}
// Seen from the side that is towards the player above, or from the only one there is.
void gameCoverInspect(const std::string &id,bool back,unsigned sides){
    if (!sides) return;
    flips = sides == 3; inspect(id, flips ? back : sides == 2, 0);
}
// While the booklet is in the hand and nothing else is wanted: about three thousandths of a second of what reading it needs to know.
void gameManualAhead(const std::string &id) {
    const int line = REG_VCOUNT;
    while (pageLook.step(id) && (REG_VCOUNT + 263 - line) % 263 < 48) {}
}
// A program's own; else in English before as it was made, and a booklet's own folder before caseinside (gameCase.cpp, contentsStep).
COVER_STAYS unsigned gameManualPages(const std::string &id) {
    if (GameCaseDrawn::is(id.c_str())) return GameCaseDrawn::bookletFor(CURPOS).pages;
    const char *const bare = NavGameIdentity::keptId(id.c_str());
    if (*bare) for (const char *key = id.c_str();; key = bare) {
        for (const bool apart : {true, false}) {
            char path[100]; u8 h[32];
            NavGameIdentity::keptPath(path, sizeof(path), ms().secondaryDevice ? "fat" : "sd", apart ? "booklets" : "caseinside", key, apart ? "/case.bin" : ".bin");
            FILE *const f = fopen(path, "rb"); if (!f) continue;
            const bool whole = fread(h, 1, sizeof(h), f) == sizeof(h); fclose(f);
            const unsigned pages = h[14] | unsigned(h[15]) << 8;
            if (whole && !memcmp(h, "TWBI", 4) && h[4] == 1 && h[5] <= 3 && !memcmp(h + 8, NavGameIdentity::keptId(key), 4) && h[12] == 128 && h[13] == 128 && (h[5] & 1) && pages <= ManualPack::MostPages) return pages;
        }
        if (key == bare) break;
    }
    return 0;
}
void gameManualInspect(const std::string &id,unsigned pages,GameManualWords words){if(pages>0&&pages<=ManualPack::MostPages)inspect(id,false,pages,words);}

#ifndef HOME_GUEST
// The manual's page turn needs two pictures of the screen (98,304 bytes each). They are taken only where
// real room stays in the heap afterwards: newlib's malloc asks for each as fresh memory above the break
// (102,400 bytes, rounded to 4,096), and a later request that finds no room there and cannot fail quietly
// restarts the menu without a word. 131,072 bytes are kept: more than the least today's Home keeps with a
// manual open (73,728) and more than the largest must-succeed request measured so far (a long cheat list,
// 77,824). Where room is short neither picture is taken and a page change is a cut. Asked once for both
// (GAME_COVER_TURN_ROOM and ..._AGAIN, gameCover.h): the first picture would change the answer. This sits at the file's
// end and the use above adds no line, so the guest, which keeps its old lines, builds to the same bytes.
extern "C" char *fake_heap_end;
bool gameCoverTurnRoomAnswer = false;
bool gameCoverPageTurnRoom() {
    constexpr long Picture = 102400, Keep = 131072;
    return gameCoverTurnRoomAnswer = fake_heap_end - static_cast<char *>(sbrk(0)) >= 2 * Picture + Keep;
}
#endif
