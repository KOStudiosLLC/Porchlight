// Notes from Home (common/homeNotes.h): Home's side through the loader's own record writer, and the menu's side, on one store
// file. The two ini files are a struct each, whose save can fail or never happen.
#include <algorithm>
#include <cassert>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <new>
#include <string>
#include <vector>
#include <unistd.h>
#include "homeGuestRuntime.h"
#include "homeGuestAbi.h"
#include "home_settings_service.h"
#include "common/homeSettingsStoreFormat.h"
#include "common/homeSettingsRecord.h"
#include "common/startedByHome.h"

namespace Home {
#define HOME_GUEST
#include "../../universal/source/common/homeNotes.cpp"
#undef HOME_GUEST
static void close() { notes.clear(); known = false; highest = 0; freeSlot = -1; }
}
#undef HOME_NOTES_H
namespace Menu {
static int emptied = -1;                            // the power goes after so many places; -1: it does not
static size_t put(const void *p, size_t n, size_t m, FILE *f) { return emptied == 0 ? 0 : (emptied -= emptied > 0, fwrite(p, n, m, f)); }
#define fwrite put
#include "../../universal/source/common/homeNotes.cpp"
#undef fwrite
static void off() { notes.clear(); known = false; highest = 0; freeSlot = -1; }
}

static HomeGuestBoot boot;
static HsvSettingsMap map;
static HgsRecordWork work;
static unsigned cut = 512, reads;
static bool gone = false;                           // the card is out
static int at(uint32_t lba, uint8_t *in, const uint8_t *out) {
    if (gone) return 0;
    FILE *f = fopen(HGS_STORE_FILE, "r+b");
    assert(f && !fseek(f, long(lba - 1000) * 512, SEEK_SET));
    const size_t n = in ? fread(in, 1, 512, f) : fwrite(out, 1, cut, f);
    fclose(f);
    return n == 512;
}
static HgsRecordIo io = {nullptr, [](void *, uint32_t l, uint8_t *p) { ++reads; return at(l, p, nullptr); },
    [](void *, uint32_t l, const uint8_t *p) { return at(l, nullptr, p); }, [](void *) { return int(!gone); }};
extern "C" const HomeGuestBoot *hgBoot() { return &boot; }
extern "C" uint32_t hgSettingsRecord(unsigned op, unsigned slot, void *r) {
    if (!boot.settingsRecords) return HGA_SD_WRITES_OFF;
    assert(op == HGS_SD_COMMIT && slot >= 240);
    memcpy(work.candidate, r, 512);
    return hgsCommitRecord(&map, slot, &work, &io);
}
extern "C" const uint8_t *hgSettingsRead(unsigned index, unsigned count) {
    static uint8_t batch[HGS_SD_READ_MAX * 512];
    if (!boot.settingsRecords || count > HGS_SD_READ_MAX) return nullptr;
    for (unsigned i = 0; i < count; ++i) if (!at(1000 + index + i, batch + i * 512, nullptr)) return nullptr;
    return batch;
}

struct Settings { uint32_t note = 0; std::string folder[2] = {"null", "null"}; int preview = 1, sfx = 2; };
struct Library { uint32_t note = 0; int start = 0, caseArt = 1, browseAll = 0; std::vector<std::string> recent = {"sd:/a.nds", "sd:/b.nds", "sd:/c.nds"}; };
static Settings settings; static Library library;   // as they are on the card
template <class F> static void over(F side, Settings &s, Library &l) {
    std::vector<std::string> gone;
    side(s, l, gone);
    for (auto &p : gone) l.recent.erase(std::remove(l.recent.begin(), l.recent.end(), p), l.recent.end());
}
struct HomeOpen {
    Settings s = settings; Library l = library;
    HomeOpen() { Home::close(); over([](Settings &s, Library &l, auto &g) { s.note = Home::HomeNotes::overSettings(s.note, s.folder, s.preview, s.sfx); l.note = Home::HomeNotes::overLibrary(l.note, l.start, l.caseArt, l.browseAll, g); }, s, l); }
};
struct MenuOn {
    Settings s = settings; Library l = library;
    MenuOn() { Menu::off(); over([](Settings &s, Library &l, auto &g) { s.note = Menu::HomeNotes::overSettings(s.note, s.folder, s.preview, s.sfx); l.note = Menu::HomeNotes::overLibrary(l.note, l.start, l.caseArt, l.browseAll, g); }, s, l); }
    void save(bool one = true, bool two = true, int places = -1) {
        if (two) library = l;
        if (one) settings = s;
        Menu::emptied = places;
        if (one && two) Menu::HomeNotes::empty(s.note, l.note);
        Menu::emptied = -1;
    }
};
static bool none() { Menu::off(); return !Menu::HomeNotes::waiting(); }
namespace H = Home::HomeNotes;
static bool in(const Library &l, const char *p) { return std::find(l.recent.begin(), l.recent.end(), p) != l.recent.end(); }

int main() {
    char temp[] = "/tmp/home-notes-XXXXXX";
    assert(mkdtemp(temp) && !chdir(temp));
    std::filesystem::create_directories("sd:/_nds/TWiLightMenu/gamesettings");
    boot.settingsRecords = 256; work.enabled = 1; map.magic = HGS_MAP_MAGIC;
    for (unsigned i = 0; i < 512; ++i) map.sectors[i] = 1000 + i;
    map.crc = hgsMapCrc(&map);

    { MenuOn m; assert(none()); m.save(); }          // no store at all: an older installation
    { std::vector<char> zero(HGS_STORE_BYTES); FILE *f = fopen(HGS_STORE_FILE, "wb"); assert(fwrite(zero.data(), 1, zero.size(), f) == zero.size()); fclose(f); }

    // Kept; Home shows it again when it is opened next; taken over once; then the places are empty and a newer choice stands.
    { HomeOpen h; assert(H::keep({2, 0, 1, 0, 0}) && H::keepFolder(0, "sd:/Games/New: ä") == true && H::keepGone("sd:/b.nds")); }
    { HomeOpen h; assert(h.l.start == 2 && !h.l.caseArt && h.l.browseAll && !h.s.preview && !h.s.sfx && h.s.folder[0] == "sd:/Games/New: ä" && h.s.folder[1] == "null" && !in(h.l, "sd:/b.nds")); }
    { MenuOn m; assert(m.l.start == 2 && !m.l.caseArt && m.l.browseAll && !m.s.preview && !m.s.sfx && m.s.folder[0] == "sd:/Games/New: ä" && m.l.recent.size() == 2); assert(Menu::HomeNotes::waiting()); m.save(); assert(none()); }
    { MenuOn m; m.l.start = 1; m.s.folder[0] = "null"; m.l.recent.push_back("sd:/b.nds"); m.save(); }
    { MenuOn m; assert(m.l.start == 1 && m.s.folder[0] == "null" && in(m.l, "sd:/b.nds")); }

    // Two changes one after the other, in one Home and in the next: the last one counts, of folders by their order, not their place.
    { HomeOpen h; assert(H::keep({0, 1, 0, 1, 2}) && H::keep({2, 1, 0, 0, 2}) && H::keepFolder(0, "sd:/A") && H::keepFolder(0, "sd:/B") && H::keepFolder(0, "sd:/A")); }
    { HomeOpen h; assert(h.s.folder[0] == "sd:/A" && h.l.start == 2 && H::keepFolder(0, "null") && H::keepFolder(1, "fat:/X") && H::keep({1, 1, 0, 1, 2})); }
    { MenuOn m; assert(m.s.folder[0] == "null" && m.s.folder[1] == "fat:/X" && m.l.start == 1 && m.s.preview == 1); }      // power off before anything is saved
    { MenuOn m; assert(m.s.folder[1] == "fat:/X" && m.l.start == 1); m.save(true, false); }                                // only one of the two files
    { MenuOn m; assert(m.l.start == 1); m.s.folder[1] = "null"; m.save(true, false); }                                      // a newer choice in that one
    { MenuOn m; assert(m.s.folder[1] == "null" && m.l.start == 1); assert(!none()); m.save(true, true, 2); assert(!none()); } // power off while the places are emptied
    { MenuOn m; m.l.start = 0; m.save(true, true, 0); }                                                                    // no place can be emptied; a newer choice
    { MenuOn m; assert(m.l.start == 0 && m.s.folder[1] == "null"); }
    { HomeOpen h; assert(h.l.start == 0); assert(H::keep({2, 1, 0, 1, 2})); }                                                  // a new note is newer than what the files have seen
    { MenuOn m; assert(m.l.start == 2 && m.s.folder[1] == "null"); m.save(); assert(none()); }
    { HomeOpen h; assert(H::keep({1, 1, 0, 1, 2})); }                                                                         // also with every place empty
    { MenuOn m; assert(m.l.start == 1); m.save(); }

    // A menu without its library (another theme) takes the settings' half only: the notes stay for the one that has it.
    { HomeOpen h; assert(H::keep({2, 1, 0, 0, 0})); }
    { MenuOn m; assert(m.s.preview == 0); settings = m.s; Menu::HomeNotes::empty(m.s.note, 0); assert(!none()); }
    { MenuOn m; assert(m.l.start == 2); m.save(); assert(none()); }

    // Off in the middle of the write, and a pulled card: what was kept before stays, and it is said.
    { HomeOpen h; assert(H::keep({2, 1, 0, 1, 2})); cut = 300; assert(!H::keep({0, 1, 0, 1, 2})); cut = 512; }
    { HomeOpen h; assert(h.l.start == 2); gone = true; assert(!H::keep({0, 1, 0, 1, 2})); assert(!H::can()); gone = false; assert(H::keep({0, 1, 0, 1, 2})); }
    { MenuOn m; assert(m.l.start == 0); m.save(); }

    // Removed and played again: it is there. Removed after that: it is not.
    { HomeOpen h; assert(H::keepGone("sd:/a.nds")); H::playedAgain("sd:/a.nds"); H::playedAgain("sd:/c.nds"); }
    { HomeOpen h; assert(in(h.l, "sd:/a.nds")); assert(H::keepGone("sd:/c.nds") && H::keepGone("sd:/a.nds")); }
    { MenuOn m; assert(!in(m.l, "sd:/a.nds") && !in(m.l, "sd:/c.nds")); m.save(); assert(none()); }

    // A waiting game closed over a program that can not wait: this stay of it in this place, for Home and the menu, until the notes are taken over; no other one.
    { HomeOpen h; assert(!H::shutPlace(3, 7, 0x3123)); assert(H::keepShut(3, 7, 0x3123)); assert(H::shutPlace(3, 7, 0x3123) && !H::shutPlace(3, 8, 0x3123) && !H::shutPlace(2, 7, 0x3123) && !H::shutPlace(3, 7, 0)); }
    { HomeOpen h; assert(H::shutPlace(3, 7, 0x3123)); assert(H::keepShut(7, 0xFFFFFFFF, 0xFFFFFFFF) && H::shutPlace(7, 0xFFFFFFFF, 0xFFFFFFFF)); }
    { MenuOn m; assert(Menu::HomeNotes::shutPlace(3, 7, 0x3123) && !Menu::HomeNotes::shutPlace(3, 6, 0x3123)); m.save(); assert(none()); assert(!Menu::HomeNotes::shutPlace(3, 7, 0x3123)); }

    // Closed after it was played: when, for Home and the menu, until the notes are taken over; counts above 20736 as well; the last word on a game counts; six places stay free.
    { HomeOpen h; assert(H::keepPlayed("sd:/b.nds", 5) && H::keepPlayed("sd:/c.nds", 9) && H::keepPlayed("sd:/b.nds", 11)); }
    { HomeOpen h; std::vector<HomeStarted::Visit> v; H::closedOnes(library.note, 4, v); assert(v.size() == 2 && v[0].path == "sd:/c.nds" && v[0].turn == 9 && v[1].path == "sd:/b.nds" && v[1].turn == 11); assert(in(h.l, "sd:/b.nds")); }
    { MenuOn m; std::vector<HomeStarted::Visit> v; Menu::HomeNotes::closedOnes(0, 4, v); assert(v.size() == 2 && v[1].turn == 11); v.clear(); Menu::HomeNotes::closedOnes(m.l.note, 4, v); assert(v.empty()); m.save(); assert(none()); }
    { HomeOpen h; assert(H::keepPlayed("sd:/b.nds", 41480)); std::vector<HomeStarted::Visit> v; H::closedOnes(0, 41470, v); assert(v.size() == 1 && v[0].turn == 41480); }
    { HomeOpen h; int n = 0; while (H::keepPlayed("sd:/" + std::to_string(n) + ".nds", 41481 + n)) ++n; assert(n == 9 && H::keepPlayed("sd:/b.nds", 41500) && H::keep({2, 1, 0, 1, 2})); }
    { MenuOn m; assert(m.l.start == 2); m.save(); assert(none()); }

    // Games' settings may have some of the last places. Full, or a path no note can hold: refused, nothing lost.
    for (unsigned s : {254u, 241u}) { int32_t v[29] = {0}; uint8_t r[512]; assert(hgsRecordBuild(r, "Game.nds", 1, 1, v)); assert(at(1000 + s * 2, nullptr, r)); }
    { HomeOpen h; assert(!H::keepFolder(0, "sd:/" + std::string(250, 'x'))); int n = 0; while (H::keepGone("sd:/" + std::to_string(n) + ".nds")) ++n; assert(n == 14); assert(H::keepGone("sd:/3.nds")); }
    { MenuOn m; m.save(); assert(none()); }
    { uint8_t r[512]; for (unsigned s : {254u, 241u}) assert(at(1000 + s * 2, r, nullptr) && hgsRecordKeyEq(r, "Game.nds")); }
    boot.settingsRecords = 0; { HomeOpen h; assert(!H::can() && !H::keep({1, 1, 0, 1, 2})); }
    std::filesystem::current_path("/"); std::filesystem::remove_all(temp);
    puts("PASS notes from Home: kept, shown, taken over once, power off at each step, pulled card, order, full store");
}
