// Full media + changes in two different sectors. Simulate unplugging after each
// completed 512-byte write. Remount, let the real reader do its normal recovery,
// and require the file to be exactly the old or new version. No physical drive.
// Without room for the copy it is saved all the same, or a full card would start no game: only there a cut may leave half of each.
#include "card.h"
#include "common/inifile.h"
#include "fat_cut_on.h"
#include "common/inifile.cpp"
#include "fat_cut_off.h"

static const char *const path = "sd:/_nds/TWiLightMenu/settings.ini";
static const char *const logName = "/_nds/TWiLightMenu/ini-save.jnl";
static void startup() {
    require(handles.empty(), "close all streams across restarts");
    mount();
    iniCopySeen[0] = iniCopySeen[1] = false;
}
static std::string settings(int n, size_t padding) {
    const std::string tick = std::to_string(n);
    return "[screen]\r\nA = " + tick + "\r\nTitle = " + std::string(padding, 't') + "\r\nB = " + tick + "\r\n";
}
static void change(CIniFile &ini) {
    ini.SetInt("screen", "A", 2);
    ini.SetInt("screen", "B", 2);
}
static void exercise(int capacity, size_t padding, bool grow = false) {
    const auto before = settings(1, padding), after = settings(2, padding + (grow ? 5 : 0));
    resetCard();
    put(local(path), before);
    if (capacity >= 0) put(logName, std::string(capacity, '\0'));
    fill();
    DWORD left; FATFS *volume;
    require(f_getfree("", &left, &volume) == FR_OK && !left, "no free clusters");
    const Card base = card;
    startup();
    CIniFile edit(path);
    change(edit);
    if (grow) edit.SetString("screen", "Title", std::string(padding + 5, 't'));
    events.clear();
    const bool saved = edit.SaveIniFile(path);
    const auto trace = events;
    const Card end = card;
    const bool room = capacity > 0 && (capacity + 4095) / 4096 * 4096 >=
                      int(after.size() + sizeof(IniCopyHead) + strlen(path));
    int mixed = 0, other = 0, writes = 0;
    size_t first = 0;
    Card partial = base;
    auto replay = [&]() {
        card = partial;
        startup();
        CIniFile boot(path);
        auto got = slurp(local(path));
        if (boot.Unread() || (got != before && got != after)) {
            if (!mixed++) first = writes;
        }
        if (slurp("/sibling.sav") != "leave alone") ++other;
    };
    replay();
    for (const auto &e : trace) {
        if (e.flush) continue;
        partial[e.at] = e.data;
        ++writes;
        replay();
    }
    std::printf("journal=%d B, settings=%zu B, saved=%d, cuts=%d, mixed=%d, first=%zu, other=%d\n",
                capacity, before.size(), saved, writes + 1, mixed, first, other);
    check((!mixed || !room) && !other, "a restart always has a consistent pair of settings and the other save");
    card = end;
    startup();
    CIniFile fresh(path);
    check(!fresh.Unread() && slurp(local(path)) == after && saved,
          "a full card saves settings that fit in their own place");
    require(f_unlink("/test-reserve") == FR_OK, "make space again on test card");
    check(edit.SaveIniFileModified(path) && slurp(local(path)) == after && slurp("/sibling.sav") == "leave alone",
          "same change works after making room");
}
int main() {
    blankCard();
    require(f_mkdir("/_nds") == FR_OK && f_mkdir("/_nds/TWiLightMenu") == FR_OK, "create settings folder");
    put("/sibling.sav", "leave alone");
    put("/test-reserve", std::string(16384, 'x'));
    settle();
    exercise(-1, 481);  // first save on this card
    exercise(0, 481);   // last start could create the name only
    exercise(1, 481);   // enough within the already held cluster
    exercise(1, 4096);  // new settings no longer fit there
    exercise(8192, 4096);
    exercise(-1, 481, true);
    return failures != 0;
}
