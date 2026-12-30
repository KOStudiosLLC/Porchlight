// The menu's side of Home's Switch (romsel_dsimenutheme/arm9/source/homeSwitchRules.h):
// reading the request out of the reboot area, consuming it exactly once, and the
// decision the menu makes from it. Driven by home_switch_consumer_test.py, which
// also builds this file against broken copies of the rules (negative controls).
#include "homeSwitchRules.h"
#include <stdio.h>
#include <string.h>
#include <vector>

using namespace HomeSwitch;

static int failures = 0;
static void check(bool ok, const char *what) {
    printf("%s: %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

static const char *kPath = "sd:/roms/nds/Mario & Kirby/New Super Mario Bros. (USA).nds";

static HomeSwitchRequest record(const char *path = kPath) {
    HomeSwitchRequest r;
    memset(&r, 0, sizeof r);
    r.magic = HOME_SWITCH_MAGIC;
    r.version = HOME_SWITCH_VERSION;
    r.bytes = HOME_SWITCH_BYTES;
    r.activeIdentityLo = 0x11111111; r.activeIdentityHi = 0x22222222;
    r.targetIdentityLo = 0x33333333; r.targetIdentityHi = 0x44444444;
    r.targetIndex = 267;
    memcpy(r.activeGameCode, "AP8E", 4);
    memcpy(r.targetGameCode, "A2DE", 4);
    r.pathBytes = (uint16_t)strlen(path);
    memcpy(r.path, path, strlen(path) + 1);
    r.check = homeSwitchCheck(&r);
    return r;
}
static void reseal(HomeSwitchRequest &r) { r.check = homeSwitchCheck(&r); }

// The reboot area as the loader leaves it for a switch: word 0x27 (bits 0-2 and 5)
// after the loader, 0x21 by the time the stock title stage hands over.
static std::vector<uint8_t> area(const HomeSwitchRequest &r, uint32_t word = 0x21, uint32_t rset = Rset) {
    std::vector<uint8_t> a(0x400, 0);
    memcpy(&a[0], &word, 4);
    memcpy(&a[4], &rset, 4);
    memcpy(&a[RecordOffset], &r, sizeof r);
    return a;
}
static uint32_t word0(const std::vector<uint8_t> &a) { uint32_t w; memcpy(&w, &a[0], 4); return w; }
static uint32_t magic(const std::vector<uint8_t> &a) { uint32_t m; memcpy(&m, &a[RecordOffset], 4); return m; }

static Facts goodFacts() {
    Facts f;
    f.lastLaunchKnown = true; memcpy(f.lastLaunchGameCode, "AP8E", 4);
    f.targetExists = true;
    f.targetCodeKnown = true; memcpy(f.targetGameCode, "A2DE", 4);
    return f;
}

int main() {
    check(RecordOffset == 0x100 && sizeof(HomeSwitchRequest) == 256, "the record sits at 0x02000100, 256 bytes (home_switch.h)");

    {   // no start: a Home that had closed its game asks the menu for something (home_then.h)
        const char *const tiles[] = {"sd:/roms/nds/A game.nds/.nds", "sd:/roms/Folder/.nds", "sd:/roms/../.nds", "sd:/x.dsi/.nds"};
        for (const char *tile : tiles) for (int recent = 0; recent < 2; ++recent) for (unsigned what : {HOME_THEN_X, HOME_THEN_START, HOME_THEN_ROW + 5u}) {
            HomeSwitchRequest r = record(tile);
            const uint16_t ground[2] = {0x1234, 0x5678}; uint16_t two[2] = {};
            check(homeThenSet(&r, what, recent, homeThenMark(tile)), "there is room for it");
            homeSwitchPaperSet(&r, ground);
            reseal(r);
            check(homeSwitchValid(&r, "AP8E"), "the loader takes the record as any other");
            check(homeSwitchPaper(&r, two) && two[0] == ground[0] && two[1] == ground[1], "and its colours");
            auto a = area(r);
            Taken t = take(a.data());
            check(t.valid && t.then == what && t.recent == recent && t.mark == homeThenMark(tile) && !strcmp(t.path, tile), "what, view and tile come out as they went in");
            check(!take(a.data()).requested, "once");
        }
        std::string longest = "sd:/" + std::string(HOME_THEN_AT - 8 - 1, 'a') + ".nds";
        HomeSwitchRequest r = record(longest.c_str());
        check(homeThenSet(&r, HOME_THEN_X, 0, 7), "the longest name has room");
        longest.insert(4, "a");
        r = record(longest.c_str());
        check(!homeThenSet(&r, HOME_THEN_X, 0, 7) && !homeThen(&r, nullptr, nullptr), "one more has none");
        auto plain = area(record());
        check(!take(plain.data()).then, "a Switch asks for nothing");
    }

    {   // a start whose launch voice Home has rung itself
        const uint16_t paper[2] = {0x1234, 0x5678}; uint16_t two[2] = {};
        HomeSwitchRequest r = record();
        homeSwitchPaperSet(&r, paper);
        reseal(r);
        auto before = area(r);
        check(!take(before.data()).rang, "a Home that rang nothing says nothing");
        rangSet(&r); reseal(r);
        check(homeSwitchValid(&r, "AP8E") && homeSwitchPaper(&r, two) && two[0] == paper[0] && two[1] == paper[1], "the loader takes it as any other, with its colours");
        auto a = area(r);
        Taken t = take(a.data());
        check(t.valid && t.rang && !t.then && !strcmp(t.path, kPath) && decide(t, goodFacts()) == Outcome::Launch, "the menu hears that it was rung, and starts the game");
        HomeSwitchRequest asks = record("sd:/roms/nds/A game.nds/.nds");
        homeThenSet(&asks, HOME_THEN_X, 0, 7); reseal(asks);
        auto b = area(asks);
        check(!take(b.data()).rang, "a request that is no start has no voice");
        const std::string full = "sd:/" + std::string(HOME_THEN_AT - 8, 'a') + ".nds";
        r = record(full.c_str());
        const HomeSwitchRequest was = r;
        rangSet(&r);
        check(!memcmp(&was, &r, sizeof r) && !rang(r), "a path that needs the room keeps it");
    }

    {   // a good request
        auto a = area(record());
        Taken t = take(a.data());
        check(t.requested && t.valid, "a valid record with bit 5 is taken");
        check(strcmp(t.path, kPath) == 0 && memcmp(t.activeGameCode, "AP8E", 4) == 0 && memcmp(t.targetGameCode, "A2DE", 4) == 0,
              "path and both game codes come out as written");
        check(word0(a) == 0x01, "bit 5 is cleared and bits 0-4 are left as they were");
        check(magic(a) == 0, "the record's magic is cleared");
        check(decide(t, goodFacts()) == Outcome::Launch, "a valid, present, matching target launches");
        Taken again = take(a.data());
        check(!again.requested && decide(again, goodFacts()) == Outcome::None, "exactly once: the same area taken again is an ordinary boot");
        // Home switches again later: bit 5 back on, but the old record's magic is gone.
        uint32_t w = word0(a) | HOME_SWITCH_BOOT_BIT; memcpy(&a[0], &w, 4);
        Taken reused = take(a.data());
        check(reused.requested && !reused.valid, "a consumed record cannot be replayed by a new bit 5 alone");
    }
    {   // the mark of a Close: true once, and only when both words are right
        std::vector<uint8_t> a = area(record(), 0x07);
        check(!takeClosed(a.data()), "a switch's record is not a Close");
        const uint32_t good[3] = {ClosedMark, ~ClosedMark, 0x80008001u};   // and the two colours
        memcpy(&a[RecordOffset], good, 12);
        const auto marked = a;
        check(takeClosed(a.data()) && !takeClosed(a.data()), "the mark of a Close is taken exactly once");
        check(!memcmp(a.data(), marked.data(), RecordOffset) && !memcmp(&a[RecordOffset + 12], &marked[RecordOffset + 12], a.size() - RecordOffset - 12),
              "and nothing but the mark and its colours changes");
        for (int bit = 0; bit < 64; bit++) {
            auto b = marked; b[RecordOffset + bit / 8] ^= 1 << (bit % 8);
            const auto before = b;
            if (takeClosed(b.data()) || b != before) check(false, "a damaged mark is no mark");
        }
        auto on = marked;                                       // boot.nds at power-on: the colours only
        check(!atPowerOn(on.data()), "a Close is no power-on");
        homeCloseIsPowerOn(&on[RecordOffset]);
        check(atPowerOn(on.data()), "boot.nds's mark says power-on");
        uint16_t two[2];
        check(homeClosePaper(&on[RecordOffset], two), "power-on: the colours are there");
        check(!takeClosed(on.data()) && !homeClosePaper(&on[RecordOffset], two), "and no game was closed; the mark is gone all the same");
        check(!atPowerOn(on.data()), "and says so only once");
        memcpy(&on[RecordOffset], good, 12);
        check(takeClosed(on.data()), "a real Close after it counts");
        auto title = marked;                                    // the title program: the colours only, the first start with a new kit
        const uint32_t from = HOME_CLOSE_FROM_TITLE;
        memcpy(&title[RecordOffset + 12], &from, 4);
        check(!atPowerOn(title.data()) && homeClosePaper(&title[RecordOffset], two), "the title program's mark is no power-on; the colours are there");
        auto again = title;
        const uint32_t restart = 0x08;
        memcpy(&again[0], &restart, 4);
        check(!takeRestart(again.data()), "and no restart");
        check(!takeClosed(title.data()) && !homeClosePaper(&title[RecordOffset], two), "and no game was closed; the mark is gone all the same");
        memcpy(&title[RecordOffset], good, 12);
        check(takeClosed(title.data()), "a real Close after that counts");
        auto black = marked;                                    // the start program: its black, on every way through it
        const uint32_t fromTitle = HOME_CLOSE_FROM_TITLE;
        memcpy(&black[RecordOffset + 12], &fromTitle, 4);
        check(homeClosePaper(&black[RecordOffset], two) && !atPowerOn(black.data()), "the start program's colours are there, and it is no power-on");
        check(!takeClosed(black.data()) && !homeClosePaper(&black[RecordOffset], two) && !memcmp(&black[RecordOffset + 12], "\0\0\0\0", 4), "no game was closed, and nothing of it is left");
    }
    {   // a game starts again: "auto-start ROM" with a Close's mark behind it, once
        const uint32_t good[3] = {ClosedMark, ~ClosedMark, 0x80008001u};
        auto a = area(record(), 0x08);
        check(!takeRestart(a.data()), "auto-start alone is main.srldr's restart");
        memcpy(&a[RecordOffset], good, 12);
        const auto marked = a;
        check(!take(a.data()).requested && a == marked, "a restart is no switch");
        check(takeRestart(a.data()) && word0(a) == 0 && !takeRestart(a.data()) && !takeClosed(a.data()), "a restart is taken exactly once, and is no Close");
        auto closed = marked;
        const uint32_t zero = 0;
        memcpy(&closed[0], &zero, 4);
        check(!takeRestart(closed.data()) && takeClosed(closed.data()), "a Close is no restart");
        auto cold = marked;
        memcpy(&cold[4], &zero, 4);
        check(!takeRestart(cold.data()), "without 'RSET' it is nothing");
    }
    {   // no bit 5: nothing is read or written
        auto a = area(record(), 0x07);
        const auto before = a;
        Taken t = take(a.data());
        check(!t.requested && a == before, "without bit 5 (a Close, a cold boot) the area is untouched");
        check(decide(t, goodFacts()) == Outcome::None, "without bit 5 the menu boots as always, even over an intact record");
    }
    {   // bit 5 without 'RSET' (cold-boot garbage)
        auto a = area(record(), 0x21, 0);
        const auto before = a;
        Taken t = take(a.data());
        check(!t.requested && a == before, "bit 5 without 'RSET' is not a request and is left alone");
    }
    {   // corrupt records: requested, invalid, consumed
        struct Case { const char *what; void (*mutate)(HomeSwitchRequest &); bool resealed; };
        const Case cases[] = {
            {"a flipped path byte (check fails)", [](HomeSwitchRequest &r) { r.path[10] ^= 1; }, false},
            {"a flipped check", [](HomeSwitchRequest &r) { r.check ^= 1; }, false},
            {"wrong magic", [](HomeSwitchRequest &r) { r.magic = 0x32575348u; }, true},
            {"wrong version", [](HomeSwitchRequest &r) { r.version = 2; }, true},
            {"wrong size", [](HomeSwitchRequest &r) { r.bytes = 255; }, true},
            {"reserved flags set", [](HomeSwitchRequest &r) { r.flags = 1; }, true},
            {"path length past the field", [](HomeSwitchRequest &r) { r.pathBytes = HOME_SWITCH_PATH_BYTES; }, true},
            {"path not NUL-terminated at its length", [](HomeSwitchRequest &r) { r.pathBytes -= 1; }, true},
            {"not an SD path", [](HomeSwitchRequest &r) { memcpy(r.path, "fat:", 4); }, true},
            {"not an .nds file", [](HomeSwitchRequest &r) { r.path[r.pathBytes - 1] = 'x'; }, true},
            {"a control character in the path", [](HomeSwitchRequest &r) { r.path[12] = '\n'; }, true},
            {"a backslash in the path", [](HomeSwitchRequest &r) { r.path[12] = '\\'; }, true},
            {"target is the closed game", [](HomeSwitchRequest &r) { r.targetIdentityLo = r.activeIdentityLo; r.targetIdentityHi = r.activeIdentityHi; }, true},
            {"all 0xFF", [](HomeSwitchRequest &r) { memset(&r, 0xFF, sizeof r); }, false},
        };
        for (const Case &c : cases) {
            HomeSwitchRequest r = record();
            c.mutate(r);
            if (c.resealed) reseal(r);
            auto a = area(r);
            Taken t = take(a.data());
            char what[160];
            snprintf(what, sizeof what, "corrupt (%s): no launch, bit 5 and magic cleared", c.what);
            check(t.requested && !t.valid && decide(t, goodFacts()) == Outcome::Corrupt && word0(a) == 0x01 && magic(a) == 0, what);
        }
    }
    {   // the decision
        auto a = area(record());
        Taken t = take(a.data());
        Facts f = goodFacts();
        memcpy(f.lastLaunchGameCode, "ASME", 4);
        check(decide(t, f) == Outcome::Stale, "stale: the record closes a game this menu did not launch last");
        f = goodFacts(); f.lastLaunchKnown = false; memcpy(f.lastLaunchGameCode, "ASME", 4);
        check(decide(t, f) == Outcome::Launch, "an unreadable last launch does not block the switch");
        f = goodFacts(); f.targetExists = false;
        check(decide(t, f) == Outcome::Missing, "missing: the target file is not on the card");
        f = goodFacts(); memcpy(f.targetGameCode, "YCHE", 4);
        check(decide(t, f) == Outcome::Changed, "changed: another game sits at the target's path");
        f = goodFacts(); f.targetCodeKnown = false; memcpy(f.targetGameCode, "YCHE", 4);
        check(decide(t, f) == Outcome::Launch, "an unreadable target header does not block the switch");
        f = goodFacts(); f.targetExists = false; memcpy(f.lastLaunchGameCode, "ASME", 4);
        check(decide(t, f) == Outcome::Stale, "stale wins over missing (the record was never this boot's)");
    }
    {   // folder and name
        const std::string p = kPath;
        check(folderOf(p) == "sd:/roms/nds/Mario & Kirby" && nameOf(p) == "New Super Mario Bros. (USA).nds", "folder and file name of a nested game");
        check(folderOf("sd:/game.nds") == "sd:/" && nameOf("sd:/game.nds") == "game.nds", "a game at the card's root keeps the root folder");
    }
    {   // a game of another console: its file does not end in .nds, the record's path has to
        const std::string game = "sd:/roms/gba/Some Game v1.2.gba", kept = recordPath(game);
        auto a = area(record(kept.c_str()));
        Taken t = take(a.data());
        check(t.valid && t.path == game + ".nds" && withoutBehind(t.path) == game, "a GBA game's path goes through the record and comes out as it was");
        check(recordPath(kPath) == kPath, "a DS game's path stays as it is");
        check(withoutBehind("sd:/roms/v1.2/game.nds").empty(), "a folder with a dot in its name is no other console's game");
    }
    {   // the longest path the field holds
        std::string p = "sd:/" + std::string(HOME_SWITCH_PATH_BYTES - 1 - 4 - 4, 'a') + ".nds";
        auto a = area(record(p.c_str()));
        Taken t = take(a.data());
        check(t.valid && strlen(t.path) == HOME_SWITCH_PATH_BYTES - 1 && std::string(t.path) == p,
              "a 211-byte path comes out whole and NUL-terminated");
    }
    printf(failures ? "FAILED: %d\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
