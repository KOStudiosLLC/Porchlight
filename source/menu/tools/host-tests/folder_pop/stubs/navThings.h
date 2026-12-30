#pragma once
// What the things on the screen sound like (nitro:/sound/things.bin, made by tools/menu-sounds/build_sounds.py), and
// the menu's small notes. The rules are plain structs with no hardware in them (tools/host-tests/nav_things_test.cpp).
//
// A thing's sound belongs to its MOTION: navThingsService looks, once a frame, at what the case, the sheets and the
// console's level did, and plays the sound in the frame the motion starts. So the regular menu and the Home inside a
// game, whose motions are the same code, sound the same, and a motion that is refused makes no sound.
#include <cstdint>

namespace NavThings {
// build_sounds.py, THINGS: the bank's order.
enum Thing : int8_t { None = -1, CaseOpen, CaseClose, CardOut, CardIn, BookOut, BookIn, Page, CaseStand, FolderOpen,
    FolderClose, SheetIn, SheetOut, NoteLow, NoteHigh, NoteHold, CaseLies, CaseShuts, SlotIn, SlotLatch,
#if defined(EACH) || defined(PLAIN)
    FolderMouth, FolderKnock, FolderEnd, GamePops, GameLands, GameDrops, FolderClick, Count };
#else
    FolderEnd, FolderClick, Count };   // the folder with its games standing in it (navFolderSounds.h)
#endif
constexpr int HomeCount = Count;       // the Home inside a game has them all: a Switch goes into the slot as every start does (navEnding.h)
constexpr int AwayFrames = 20;         // a pass this long: the menu slept; what changed meanwhile is not told
constexpr int Same = 1024;             // a sound at the speed it was made

struct Note { Thing thing; int rate; };
constexpr int up(int semitones) {      // 1024 * 2^(n/12), n -12..12
    constexpr int table[] = {512, 542, 575, 609, 645, 683, 724, 767, 813, 861, 912, 967, 1024, 1085, 1149, 1218, 1290, 1367, 1448, 1534, 1625, 1722, 1824, 1933, 2048};
    return table[semitones + 12];
}
// The volume's seven steps, silence being the eighth: E4 G4 A4 C5 D5 E5 G5.
constexpr int VolumeSteps = 7;
constexpr Note volumeNote(int step) {
    constexpr Note notes[] = {{None, 0}, {NoteLow, up(-5)}, {NoteLow, up(-2)}, {NoteLow, up(0)}, {NoteLow, up(3)}, {NoteHigh, up(-2)}, {NoteHigh, up(0)}, {NoteHigh, up(3)}};
    return notes[step < 0 ? 0 : step > VolumeSteps ? VolumeSteps : step];
}
constexpr int volumeStep(int level, int top = 31) {
    return level <= 0 || top <= 0 ? 0 : level >= top ? VolumeSteps : (level * VolumeSteps + top - 1) / top;
}
// `level`: the console's level now, -1 unread; `ends`: its count of presses that changed nothing. The note is heard at
// the new loudness; at the top a further press says the top note again; at 0 nothing could be heard.
struct VolumeWatch {
    int level = -1, ends = -1;
    int step(int nowLevel, int nowEnds, int frames) {
        const bool known = level >= 0 && nowLevel >= 0 && frames <= AwayFrames;
        const bool tell = known && (nowLevel != level || (ends >= 0 && nowEnds != ends));
        level = nowLevel; ends = nowEnds;
        return tell ? volumeStep(nowLevel) : 0;
    }
};

// Holding to delete: eight notes climbing with the bar, the last just before it is full: G A C D E G A C. Letting go
// simply asks for no more of them.
struct HoldWatch {
    static constexpr int Notes = 8;
    int said = 0;
    int step(int held, int whole) {        // the rate of the note to play now, 0 for none
        if (held <= 0) { said = 0; return 0; }
        const int due = 1 + held * Notes / whole;
        if (due <= said || said >= Notes) return 0;
        constexpr int8_t semitones[Notes] = {-7, -5, -2, 0, 2, 5, 7, 10};
        said = due > Notes ? Notes : due;
        return up(semitones[said - 1]);
    }
};

// The case in Details. view: 0 shut, 1 open, 2 a piece in hand (gameCaseInteriorView); item 0 the booklet, 1 the card.
struct CaseWatch {
    static constexpr int Stands = 10;      // it comes in growing and is down after so many frames
    int view = 0; bool details = false, here = false; int coming = 0;
    Thing step(bool nowDetails, int nowView, int item, bool nowHere, int frames) {
        const bool told = details && nowDetails;
        const int was = view; const bool wasHere = here;
        details = nowDetails; view = nowDetails ? nowView : 0; here = nowHere;
        if (!told) { coming = 0; return None; }
        if (view != was) {
            coming = 0;
            if (view == 2) return item == 1 ? CardOut : BookOut;
            if (was == 2) return item == 1 ? CardIn : BookIn;
            return view == 1 ? CaseOpen : CaseClose;
        }
        if (!here) coming = 0;
        else if (!wasHere) coming = Stands;
        else if (coming > 0 && (coming -= frames) <= 0) { coming = 0; return CaseStand; }
        return None;
    }
};

// The lid's end, a sound of its own: with weight in it the lid lands when it lands, sooner after a further key. `taps`:
// gameCaseLidTaps, one more in the picture that shows it down; -1, a lid that moves as before: at that lid's own time.
// Turned back on its way it is owed only the new end. An end nobody asked for says nothing.
struct LidWatch {
    static constexpr int Lies = 7, Shuts = 6;   // refreshes after the sound of its start: struck one later
    Thing owed = None; int seen = -1, due = 0;
    void starts(Thing thing) {
        if (thing == CaseOpen) { owed = CaseLies; due = Lies; }
        else if (thing == CaseClose) { owed = CaseShuts; due = Shuts; }
    }
    Thing step(int taps, int frames) {
        const bool fell = taps < 0 ? owed != None && (due -= frames) <= 0 : taps != seen;
        seen = taps;
        if (!fell) return None;
        const Thing thing = owed; owed = None; return thing;
    }
};

// A sheet over the menu: let down when it first shows, taken up when it leaves its resting place. It rests once it has
// stood still for a frame (the menu calls it stopped a little longer than it is), and a small shift is no leaving.
struct SheetWatch {
    static constexpr int Leaves = 12;
    bool shown = false, resting = false; int rest = 0, before = -999;
    Thing step(bool inFrame, bool stopped, int y) {
        const bool came = inFrame && !shown, went = resting && (!inFrame || y - rest >= Leaves || rest - y >= Leaves), still = y == before;
        shown = inFrame; before = y;
        if (came) { resting = false; return SheetIn; }
        if (went) { resting = false; return SheetOut; }
        if (inFrame && stopped && still) { resting = true; rest = y; }
        return None;
    }
};
}   // namespace NavThings

// The menu's side (navThings.cpp). Main thread only, but for the two that say so.
void navThingsService();                       // every pass (navFxService calls it)
void navThingsHold(int held, int whole);       // a hold's bar: how far of the whole
void navThingsLaunch(bool fromCase);           // a game was told to start: the press, and the case it comes out of
void navThingsFolderShuts();                   // a folder is left: it is heard shutting as the row above comes back
void navThingsRowChanges();                    // the held row starts to change (right after navTransitionPlay)
void navThingsNotice(uint32_t frame);          // interrupt side: a line of news first shows
void navThingsBrightness();                    // interrupt side: a step, or a press at an end
void navThingsVolumeEnd();                     // interrupt side: a volume press at an end, SELECT not held
void navThingsVolumeStands();                  // interrupt side: the level the next pass finds is no news (Home opens)
