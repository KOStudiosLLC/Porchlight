#pragma once
// navSelectMenuItems.h - which items the SELECT menu shows, in which order, and
// where the list sits (fileBrowse.cpp selectMenu()). Pure, so the host test
// (tools/host-tests/select_menu_leave_test.py) runs the menu's own list.
//
// SystemMenu is the one way out to the console's own menu, always first:
// "Leave to DSi Menu" (HUD spec decision D1, approved by the owner on
// 2026-09-22: a POWER tap is answered by the menu itself instead of leaving
// it), "3DS HOME Menu" on a 3DS. Until 25 Dec 2026 there were two, one under
// the other: that one, and "DSi Menu". On a card with a copy of the console's
// menu they did the same; on any other the first one was a bare restart, which
// may end in this menu again.
#include <cstdint>
#include <initializer_list>
#include "home_then.h"

namespace NavSelectMenu {

enum Op : int8_t { SystemMenu = 0, Settings = 1, Device = 2, GbaMode = 3, Manual = 4, Preferences = 6, Back = 7, Sort = 8, Theme = 9, Paused = 10 };
static_assert(HOME_THEN_ROW + Settings == HOME_THEN_SETTINGS && HOME_THEN_ROW + Manual == HOME_THEN_MANUAL, "home_then.h names two rows for the loader");

// The facts selectMenu() reads, sampled once when the menu opens.
struct Console {
    bool homeGuest = false;         // the same list, different owners for its actions
    bool homeStayed = false;        // whose game is closed: every row, and the whole menu does what is chosen (home_then.h)
    bool homeWrites = false;         // Home puts things on the card itself, also while a game waits (HOME_WRITES)
    bool kiosk = false;              // ms().kioskMode
    bool dsiFeatures = false;        // dsiFeatures()
    bool bothSdAndFlashcard = false; // bothSDandFlashcard()
    bool flashcardFound = false;     // flashcardFound()
    bool regularDs = false;          // sys().isRegularDS()
    bool slotGbaFlashcard = false;   // io_dldi_data->disc.features & FEATURE_SLOT_GBA
    bool gbar2 = false;              // ms().gbaBooter == TWLSettings::EGbaGbar2
    bool oneScreen = false;          // ms().macroMode: Preferences needs both screens
    int paused = 0;                  // so many games are paused, and others than the one Home stands over: the choice between them (quickSwapPage.h)
    bool sorts = false;              // Browse is up: the order of its games is chosen from here (navOrder.h)
    bool themes = false;             // another theme can come from here (navThemeLine.h)
};

constexpr int MaxItems = 6;          // selectMenu()'s assignedOp[]
struct Items {
    int8_t op[MaxItems] = {-1, -1, -1, -1, -1, -1};
    int count = 0;
    int iconY = 96;                  // selIconYpos: the first row's top
    int lastCursor() const { return count - 1; }   // maxCursors
    int themeRow() const { for (int i = 0; i < count; ++i) if (op[i] == Theme) return i; return -1; }   // its name turns with left and right
    int valueRow() const { return count && op[count - 1] == Sort ? count - 1 : -1; }   // the line whose value changes under the bar
};

inline Items items(const Console &c) {
    Items it;
    auto set = [&](std::initializer_list<int> ops, int rowsUp) {
        it.count = 0;
        for (int o : ops) it.op[it.count++] = int8_t(o);
        it.iconY = 96 - 14 * rowsUp;
    };
    if (c.kiosk) {
        if (c.dsiFeatures && (c.bothSdAndFlashcard || !c.flashcardFound)) set({SystemMenu, Device, Manual}, 3);
        else if (!c.regularDs) set({SystemMenu, Manual}, 2);
        else if (c.slotGbaFlashcard) set({Device, Manual}, 2);
        else if (c.gbar2) set({Manual}, 2);
        else set({GbaMode, Manual}, 2);
    } else {
        if (c.dsiFeatures && (c.bothSdAndFlashcard || !c.flashcardFound)) set({SystemMenu, Settings, Device, Manual}, 4);
        else if (!c.regularDs) set({SystemMenu, Settings, Manual}, 3);
        else if (c.slotGbaFlashcard) set({Settings, Device, Manual}, 3);
        else if (c.gbar2) set({Settings, Manual}, 3);
        else set({Settings, GbaMode, Manual}, 3);
    }
    if (c.homeGuest && c.paused && it.count < MaxItems) {      // others are paused than the one Home stands over: the way to them is the first line
        for (int i = it.count++; i > 0; --i) it.op[i] = it.op[i - 1];
        it.op[0] = Paused; it.iconY -= 14;
    }
    if (c.themes && it.count + c.sorts < MaxItems) it.op[it.count++] = Theme;
    if (c.sorts && it.count < MaxItems) it.op[it.count++] = Sort;   // last: every other line keeps its place in Recent and in Browse
    return it;
}

}  // namespace NavSelectMenu
