// Compare the selected case and label with the ones shown during Close or Switch.
// Each face has its own colour. The graphics hardware and the fallback renderer
// are not needed to see whether the right file and the right pixels were used.
#include <algorithm>
#include "card.h"
using u8 = uint8_t;
using u16 = uint16_t;
constexpr int FacePixels = 128 * 128;
constexpr size_t FaceBytes = FacePixels * 2, SleeveBytes = 2 * FaceBytes + 16 * 128 * 2;
constexpr size_t ContentsBytes = FaceBytes * 3;
static struct { bool secondaryDevice; } settings;
static auto &ms() { return settings; }
namespace GameCaseDrawn {
enum class Whose { Menu };
static bool is(const char *) { return false; }
static void path(char *, size_t, const char *) { require(false, "unrequested drawn case"); }
static const char *keyFor(int) { return "-"; }
static void shutCase(Whose) {}
static bool inside(u16 *, u16 *, int, Whose) { return false; }
}
namespace NavGameIdentity { constexpr int KeySize = 40; }
enum class Kept { Inside };
static const char *navGameKey(int, Kept) { return "AX01"; }
static const char *selectedKey() { return "AX01"; }
static struct { char id[5] = "AX01"; } current;
static int CURPOS, vblankCount, cardVb, contentsRevision, contentsFlags, manualPages;
static struct { void invalidate() {} } trayCache;
static bool details = true, store = true, labelAlone, insideDrawn, sheetWanted;
static bool fallbackLoading, fallbackReady, fallbackAttempted, sheetReady;
static FILE *asset, *contentsFile;
static char contentsId[NavGameIdentity::KeySize];
static size_t contentsRead, fallbackRead;
static u16 contents[3 * FacePixels];
static void openFallbackLabel() { fallbackAttempted = true; }
#include "fat_cut_on.h"
#include "caseMenu.inc"
namespace Ending {
static FILE *file;
static u8 *into;
static size_t left;
#include "caseEnding.inc"
}
#include "fat_cut_off.h"

static const std::string path = "/_nds/TWiLightMenu/";
static bool readInMenu(bool label) {
    if (label) {
        contentsId[0]=0;
        contentsStep();
        int steps = 0;
        while (contentsFile) {
            contentsStep();
            require(++steps <= 12, "at most 12 parts of a case interior");
        }
        if (!(contentsFlags & 2) || contentsRead != ContentsBytes) return false;
        require(contents[0] == 0x3131 && contents[FacePixels] == 0x3232 &&
                contents[2 * FacePixels] == 0x3333, "the three case faces");
        return true;
    }
    asset = ff_fopen((path+"caseart/AX01.bin").c_str(), "rb");
    if (!asset) return false;
    u8 h[32];
    std::vector<u8> body(SleeveBytes);
    bool good = artHeader(h, "AX01") && fread(body.data(), 1, body.size(), asset) == body.size();
    require(!ff_fclose(asset), "close menu case");
    asset = nullptr;
    if (good) require(body.front() == '1' && body[FaceBytes] == '2' && body.back() == '3', "menu sides");
    return good;
}
static bool readAtClose(bool label) {
    std::vector<u8> pixels(label ? FaceBytes : SleeveBytes);
    if (!Ending::openArt(label ? "caseinside" : "caseart", label ? "TWBI" : "TWCB", "AX01",
                         label ? 2 : 1, label ? 2 * FaceBytes : 0, pixels.data(), pixels.size())) return false;
    int r = 0;
    for (int n=0; n<6 && !r; ++n) r=Ending::readOn();
    require(r && !Ending::file, "close or switch finishes a case");
    if (r < 0) return false;
    require(pixels.front() == (label ? '3' : '1') && pixels.back() == '3' &&
            (label || pixels[FaceBytes] == '2'), "close uses selected face");
    return true;
}
static std::string fixture(bool label) {
    std::string s(32,0);
    s.replace(0,4,label ? "TWBI" : "TWCB");
    s[4]=1;
    s[5]=label ? 3 : 7;
    s.replace(8,4,"AX01");
    s[12]=s[13]=128;
    s[14]=label ? 1 : 16;
    return s + std::string(FaceBytes,'1') + std::string(FaceBytes,'2') +
        std::string(label ? FaceBytes : 16 * 128 * 2,'3');
}
int main() {
    blankCard();
    for (auto d : {"/_nds","/_nds/TWiLightMenu","/_nds/TWiLightMenu/caseart","/_nds/TWiLightMenu/caseinside"})
        require(f_mkdir(d) == FR_OK, "case directory");
    put("/other.sav", "unrelated");
    settle();
    for (bool label : {false,true}) {
        const auto file = path + (label ? "caseinside" : "caseart") + "/AX01.bin";
        const auto good = fixture(label);
        for (std::string mode : {"good", "absent", "empty", "directory", "header only", "interrupted", "other title",
                                 "other version", "other size", "unknown flags", "wrong layout", "good again"}) {
            auto s = good;
            if (mode == "empty") s.clear();
            if (mode == "header only") s.resize(32);
            if (mode == "interrupted") s.pop_back();
            if (mode == "other title") s[11] = '2';
            if (mode == "other version") s[4] = 2;
            if (mode == "other size") s[12] = 64;
            if (mode == "unknown flags") s[5] = label ? 7 : 15;
            if (mode == "wrong layout") s[14] = label ? 255 : 8;
            resetCard();
            if (mode == "directory") require(f_mkdir(file.c_str()) == FR_OK, "artwork folder");
            else if (mode != "absent") put(file, s);
            events.clear();
            const bool want = mode == "good" || mode == "good again";
            const bool a = readInMenu(label), b = readAtClose(label);
            check(a == want && b == want, std::string(label ? "label " : "sleeve ") + mode +
                  ", menu=" + std::to_string(a) + " close=" + std::to_string(b));
            require(handles.empty() && events.empty() && slurp("/other.sav") == "unrelated", "pure read");
        }
    }
    return failures != 0;
}
