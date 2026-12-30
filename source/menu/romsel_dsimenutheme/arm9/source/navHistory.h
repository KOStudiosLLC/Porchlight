#pragma once
#include <stdint.h>
#include <string>
#include "navPlace.h"

namespace NavHistoryPolicy {
constexpr uint32_t QuietVblanks = 120;

// Pure policy kept here so the hardware-facing caller and the host boundary
// test exercise the same quiet-time and safety decision.
inline bool maySave(bool dirty, bool force, uint32_t now, uint32_t activity,
                    bool irqEnabled, bool cardBusy, bool previewBusy,
                    bool previewOwnsTop, bool sfxPriming, bool inputPending,
                    bool cardBudgetTaken) {
    if (!dirty || cardBusy) return false;
    if (force) return true;
    return uint32_t(now - activity) >= QuietVblanks && irqEnabled
        && !previewBusy && !previewOwnsTop && !sfxPriming
        && !inputPending && !cardBudgetTaken;
}
}

void navHistoryInit();
void navHistoryRemember(const std::string &folder, const std::string &name, int index);
void navHistoryActivity();
std::string navHistoryName(const std::string &folder);
std::string navHistoryKept(const std::string &folder);   // the same, asked ahead: a folder without one gets no empty entry
int navHistoryIndex(const std::string &folder, int fallback);
void navHistorySave(bool force = false);
bool navHistoryPending();
// The POWER-tap reply's first-ever thought cloud (navPowerReply.cpp) shows
// once per card: [reply] powerTapSeen=1 in nav-history.ini. Marking it only
// changes memory; navHistorySave() - called at the browser's writeQuiet, in
// place ("r+b", never truncated) - is what writes it. MENU_POWER_TAP_REPLY only.
bool navHistoryReplySeen();
void navHistoryMarkReplySeen();
void navDrawFolderLabel(int y, int width, int slot = -1);
int navFolderLabelTop();   // iconTitle.cpp: its first line on the screen, compactFontHeight() of them
bool navPlaceOfGames();
NavPlace::Kind navPlaceKind();   // where the row in Browse lies
std::string navParentFolderLabel();
std::string navPageLabel();
bool navPageOnBottom();
void navClearHeader();
void navPaintHeader();
void navHeaderAhead(bool on);   // around a title drawn ahead (fontHandler.h, navTextAhead): the header on screen keeps its own place and state

// Whether the current Browse layout has its native status/header surface.
// A carried (reordering) entry counts: the carry is Browse's own control
// surface, and a hook's keys must work in it (owner, 2026-09-22), even
// though today's lift look clears the breadcrumb and footer.
bool navControlHeaderVisible();
void navSetCarrySurface(bool carrying);
