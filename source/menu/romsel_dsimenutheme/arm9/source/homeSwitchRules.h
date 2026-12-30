#pragma once
// The menu's side of Home's Switch, as pure rules (no libnds, no card): the
// console code in homeSwitch.cpp and tools/host-tests/home_switch_consumer_test
// run exactly these.
//
// Home's loader leaves a confirmed switch in the reboot area it already owns
// (home_switch.h, a byte-for-byte copy of nds-bootstrap's): bit 5 of the word at
// 0x02000000 and a 256-byte record at 0x02000100. The stock title stage passes
// both through to this menu untouched (CONTRACT.md in the Home switch lane).
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <string>
#include "home_close.h"
#include "home_then.h"
#include "home_switch.h"
#include "navListing.h"

namespace HomeSwitch {

// A file that is no DS program: a game of another console, which the menu starts in an emulator.
inline bool otherConsole(const std::string &path) { return NavListing::rowIconType(path.c_str()) != 0; }
// The record holds only paths that end in .nds (homeSwitchValid, which the loader asks too): such a game goes into it with
// that behind its name. This side takes it off again; a file that really has the whole name comes first.
constexpr char Behind[] = ".nds";
inline std::string recordPath(const std::string &path) { return otherConsole(path) ? path + Behind : path; }
inline std::string withoutBehind(const std::string &path) {
    const std::string own = path.substr(0, path.size() - (sizeof(Behind) - 1));
    return otherConsole(own) && own.rfind('.') != own.npos && own.rfind('.') > own.rfind('/') ? own : std::string();
}

constexpr uint32_t RebootAreaBase = 0x02000000u;
constexpr uint32_t RecordOffset = HOME_SWITCH_HANDOFF - RebootAreaBase;   // 0x100
constexpr uint32_t RebootAreaBytes = RecordOffset + HOME_SWITCH_BYTES;
constexpr uint32_t Rset = 0x54455352u;   // 'RSET' at 0x02000004: the word is a reboot word

// Home has rung the launch voice of this start itself: 'V' and its complement, where a request that is no start has its 'T' (home_then.h).
// A path that needs the room has none: Home leaves the voice to the menu then.
inline void rangSet(HomeSwitchRequest *r) {
    if (r->pathBytes >= HOME_THEN_AT) return;
    r->path[HOME_THEN_AT] = 'V'; r->path[HOME_THEN_AT + 1] = char(~'V');
}
inline bool rang(const HomeSwitchRequest &r) { return r.pathBytes < HOME_THEN_AT && r.path[HOME_THEN_AT] == 'V' && r.path[HOME_THEN_AT + 1] == char(~'V'); }

struct Taken {
    bool requested = false;   // bit 5 was set: a switch was asked for
    bool valid = false;       // and the record is complete and self-consistent
    char path[HOME_SWITCH_PATH_BYTES] = {};
    char activeGameCode[4] = {};
    char targetGameCode[4] = {};
    unsigned then = 0;        // not a start: what the menu is to do with that tile (home_then.h)
    int recent = 0;           // and in which view
    uint32_t mark = 0;        // and which tile
    bool rang = false;        // a start whose launch voice has been heard
};

// Read the request and consume it, once. With bit 5 set (and 'RSET'), bit 5 and
// the record's magic are cleared whatever the record holds, so no later boot -
// after a crash, a reset or a failed launch - acts on it again. Without bit 5
// nothing is read or written.
inline Taken take(uint8_t *area) {
    Taken t;
    uint32_t word, rset;
    memcpy(&word, area, 4);
    memcpy(&rset, area + 4, 4);
    if (rset != Rset || !(word & HOME_SWITCH_BOOT_BIT)) return t;
    t.requested = true;
    word &= ~HOME_SWITCH_BOOT_BIT;
    memcpy(area, &word, 4);
    HomeSwitchRequest r;
    memcpy(&r, area + RecordOffset, sizeof(r));
    const uint32_t cleared = 0;
    memcpy(area + RecordOffset + offsetof(HomeSwitchRequest, magic), &cleared, 4);
    if (!homeSwitchValid(&r, nullptr)) return t;
    t.valid = true;
    memcpy(t.path, r.path, (size_t)r.pathBytes + 1u);
    memcpy(t.activeGameCode, r.activeGameCode, 4);
    memcpy(t.targetGameCode, r.targetGameCode, 4);
    t.then = homeThen(&r, &t.recent, &t.mark);
    t.rang = rang(r);
    return t;
}

// Home closed its game and this menu is the next thing to run: the loader leaves this mark where a switch's record
// would be (its CONTRACT: on that way only, never with a switch). True once; the mark is cleared.
constexpr uint32_t ClosedMark = 0x534C4348u;   // 'HCLS', then its complement
inline bool takeClosed(uint8_t *area) {
    uint32_t mark[4];
    memcpy(mark, area + RecordOffset, sizeof(mark));
    if (mark[0] != ClosedMark || mark[1] != ~ClosedMark) return false;
    const bool colours = mark[3] == HOME_CLOSE_POWER_ON || mark[3] == HOME_CLOSE_FROM_TITLE;   // boot.nds or the title program left the colours alone: no game was closed
    memset(area + RecordOffset, 0, colours ? 16 : 12);          // the colour behind it was for the first instruction (homePaper.c)
    return !colours;
}

// The console has just been switched on: boot.nds opened this menu itself, with the start's scene or without. Asked before takeClosed(),
// which clears it. A start through the title program says another word.
inline bool atPowerOn(const uint8_t *area) {
    uint32_t mark[4];
    memcpy(mark, area + RecordOffset, sizeof(mark));
    return mark[0] == ClosedMark && mark[1] == ~ClosedMark && mark[3] == HOME_CLOSE_POWER_ON;
}

// The game this menu started last starts again and opened this menu for it (home_close.h): "auto-start ROM", with a Close's
// mark behind it. True once; both are cleared.
inline bool takeRestart(uint8_t *area) {
    uint32_t word, rset;
    memcpy(&word, area, 4);
    memcpy(&rset, area + 4, 4);
    if (rset != Rset || !(word & HOME_RESTART_BIT) || !takeClosed(area)) return false;
    word &= ~HOME_RESTART_BIT;
    memcpy(area, &word, 4);
    return true;
}

enum class Outcome {
    None,      // no request: an ordinary boot
    Launch,    // start the target through the menu's own launch
    Corrupt,   // bit 5 set, record damaged
    Stale,     // a valid record that does not close the game this menu launched last
    Missing,   // the target file is not there
    Changed,   // the file there is not the game Home showed
};

// What the menu knows once its settings and the card are up. A code that could
// not be read is "unknown" and never blocks a switch on its own.
struct Facts {
    bool lastLaunchKnown = false;
    char lastLaunchGameCode[4] = {};
    bool targetExists = false;
    bool targetCodeKnown = false;
    char targetGameCode[4] = {};
};

inline Outcome decide(const Taken &t, const Facts &f) {
    if (!t.requested) return Outcome::None;
    if (!t.valid) return Outcome::Corrupt;
    if (f.lastLaunchKnown && memcmp(f.lastLaunchGameCode, t.activeGameCode, 4) != 0) return Outcome::Stale;
    if (!f.targetExists) return Outcome::Missing;
    if (f.targetCodeKnown && memcmp(f.targetGameCode, t.targetGameCode, 4) != 0) return Outcome::Changed;
    return Outcome::Launch;
}

inline const char *outcomeName(Outcome o) {
    switch (o) {
    case Outcome::None: return "none";
    case Outcome::Launch: return "launch";
    case Outcome::Corrupt: return "corrupt";
    case Outcome::Stale: return "stale";
    case Outcome::Missing: return "missing";
    case Outcome::Changed: return "changed";
    }
    return "?";
}

// "sd:/roms/nds/A/b.nds" -> folder "sd:/roms/nds/A", name "b.nds"; a game at the
// root keeps the root "sd:/". The path is already valid (sd:/...).
inline std::string folderOf(const std::string &path) {
    const size_t slash = path.rfind('/');
    return slash <= 3 ? path.substr(0, 4) : path.substr(0, slash);
}
inline std::string nameOf(const std::string &path) {
    return path.substr(path.rfind('/') + 1);
}

} // namespace HomeSwitch
