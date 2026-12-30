// Full cover scans and tiled booklet pages for a made-up ID. Check actual RGB555
// pixels and a second selection, without mounting an image or needing an LCD.
#include <algorithm>
#include "card.h"
#include "gameCoverView.h"
using u8 = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
static struct { bool secondaryDevice; } settings;
static auto &ms() { return settings; }
static bool low;
static bool hgHeapPlanFits(const u32 *, int, u32 *left) { *left = low ? 256 : 1024 * 1024; return true; }
struct ArtworkLoan {
    u8 *data;
    u32 capacity;
    u8 *ahead() const { require(false, "not using the second page address"); return nullptr; }
};
#include "fat_cut_on.h"
#include "manualTiles.h"
#include "manualPaper.h"
static const u16 *colorTable;   // no colour filter chosen
#include "detailsScan.inc"
#ifdef HOME_GUEST
bool homeMenuStayed() { return false; }   // Home over a paused game
#endif
#include "fat_cut_off.h"

static void number(std::string &s, int at, uint32_t n, int count = 4) {
    for (int i = 0; i < count; ++i) s.at(at + i) = (n >> (8 * i)) & 255;
}
static std::string header(const char *format, int side, int w, int h) {
    std::string s(32, 0);
    s.replace(0, 4, format);
    s[4] = 1;
    s[5] = side;
    s.replace(8, 4, "AX01");
    number(s, 12, w, 2);
    number(s, 14, h, 2);
    return s;
}
static std::string cover(bool back, int w, int h, u16 colour) {
    std::string s = header("TWCI", back, w, h);
    number(s, 16, w * h * 2);
    s.resize(32 + w * h * 2);
    for (size_t i = 32; i < s.size(); i += 2) number(s, i, colour, 2);
    return s;
}
static std::string page(int index) {
    // Two tiles wide at level 0, then one each at levels 1..3.
    std::string s = header("TWMT", index, 65, 33);
    for (int i = 0; i < 4; ++i) {
        number(s, 16 + 4 * i, s.size());
        s.append(8192, char(0x91 + i));
        if (!i) s.append(8192, char(0xa5));
    }
    return s;
}
static bool read(Scan &scan, int page, bool back, ArtworkLoan *loan, u16 colour, int w, int h) {
    scan.open("AX01", back, page, loan);
    if (scan.tiles && !scan.error) {
        GameCover::View view;
        view.width = 65; view.height = 33; view.scale = 256; view.x = 32 * 256; view.y = 16 * 256;
        scan.tiles->prepare(view);
        int steps = 0;
        while (scan.tiles->step()) require(++steps <= 5, "five tiles finish");
    } else if (!scan.error) {
        size_t steps = 0;
        while (scan.file) {
            scan.step();
            require(++steps <= (scan.bytes + 8191) / 8192 + 1, "cover finishes");
        }
    }
    const bool ok = scan.ready();
    if (ok) {
        require(scan.width == w && scan.height == h, "expected size");
        if (page < 0) {
            require(scan.pixels && scan.bytes == size_t(w*h*2) &&
                    std::all_of(scan.pixels, scan.pixels + w*h, [=](u16 p){return p==colour;}),
                    "correct side and colours");
        } else {
            require(scan.tiles && scan.tiles->sample(0,0) == 0x9191 && scan.tiles->sample(64,32) == 0xa5a5,
                    "two different manual tiles in one view");
        }
    } else require(scan.error || (scan.tiles && scan.tiles->error), "missing input declined");
    scan.close();
    require(handles.empty() && events.empty() && slurp("/other.sav") == "progress", "closed and no write");
    return ok;
}
static std::string leaf(int n, bool back) {
    return std::string("/_nds/TWiLightMenu/") +
        (n < 0 ? (back ? "coverart/AX01-back.bin" : "coverart/AX01-front.bin") : "manuals/AX01/001.bin");
}
int main(int argc, char **argv) {
    blankCard();
    for (auto d : {"/_nds", "/_nds/TWiLightMenu", "/_nds/TWiLightMenu/coverart",
                   "/_nds/TWiLightMenu/manuals", "/_nds/TWiLightMenu/manuals/AX01"})
        require(f_mkdir(d) == FR_OK, "artwork tree");
    put("/other.sav", "progress");
    settle();
    std::vector<u16> room(65536);
    ArtworkLoan loan{reinterpret_cast<u8 *>(room.data()), u32(room.size()*2)};
    Scan scan;
    for (int n : {-1,1}) {
        const auto file = leaf(n,false);
        for (std::string mode : {"complete","absent","folder","zero","partial","first block","wrong id",
                                 "wrong side","unknown version","wrong length","partial pixels","complete again"}) {
            resetCard();
            std::string data = n < 0 ? cover(false,65,127,0x81f0) : page(n);
            if (mode == "zero") data.clear();
            if (mode == "partial") data.resize(15);
            if (mode == "first block") data.resize(32 + 8192);
            if (mode == "wrong id") data[11] = '9';
            if (mode == "wrong side") ++data[5];
            if (mode == "unknown version") ++data[4];
            if (mode == "wrong length") ++data[16];
            if (mode == "partial pixels") data.pop_back();
            if (mode == "folder") require(f_mkdir(file.c_str()) == FR_OK, "folder where the scan would be");
            else if (mode != "absent") put(file,data);
            events.clear();
            bool want = mode == "complete" || mode == "complete again";
            for (ArtworkLoan *space : {static_cast<ArtworkLoan*>(nullptr), &loan}) {
                bool ok = read(scan,n,false,space,0x81f0,65,n<0 ? 127 : 33);
                require(ok == want, (n < 0 ? "scan " : "page ") + mode);
            }
            if (mode == "folder") require(folder(file), "folder untouched");
            else if (mode != "absent") require(slurp(file) == data, "input unchanged");
        }
    }
#ifdef HOME_GUEST
    resetCard();
    put(leaf(-1,true),cover(true,32,16,0x821f));
    events.clear();
    low = true;
    require(!read(scan,-1,true,nullptr,0x821f,32,16), "decline a new heap allocation");
    require(read(scan,-1,true,&loan,0x821f,32,16), "same scan works in borrowed space");
    low = false;
#endif
    std::puts("PASS cover and manual, both memory paths, 24 card fixtures");
    return samples(argc, argv, "covers and pages", [&](auto &rng, unsigned i) {
        resetCard();
        const int w = 1 + rng()%180, h = 1 + rng()%164;
        const u16 colour = 0x8000 | (rng() % 0x8000);
        const bool back = i % 2 == 0;
        put(leaf(-1,back),cover(back,w,h,colour));
        put(leaf(1,false),page(1));
        events.clear();
        require(read(scan,-1,back,i%3 ? &loan : nullptr,colour,w,h), "valid cover");
        require(read(scan,1,false,i%3 ? nullptr : &loan,0,65,33), "different view after a cover");
    });
}
