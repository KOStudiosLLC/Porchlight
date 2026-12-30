#pragma once
#include <cstdint>
#include <functional>
#include "graphics/launchCard.h"      // LAUNCH_CARD

using GameLaunchService = std::function<bool()>;
using GameLaunchCheck = std::function<bool(const GameLaunchService &)>;
using GameLaunchColours = std::function<bool(uint16_t *)>;      // the two the game's own scene begins in; false: it has none

// Each source view supplies its lead-in and painting. Compatibility, B capture,
// the insertion commitment and the one seating cue have one owner.
struct GameLaunchPresentation {
    std::function<void(unsigned age, bool waiting, bool committed, bool repaint)> paint;
    std::function<void()> advance;
    std::function<bool()> settled;
    std::function<void()> cancelLead;
    std::function<bool()> returning;
};
#ifndef LAUNCH_CARD
bool gameLaunchRun(const GameLaunchCheck &checks, const GameLaunchPresentation &view);
#endif

// `colours`: asked once the checks are through; the game's own two, or false: the start ends in white.
// The same from Details, with the card in the hand. False: this build has the old start. `play`: it is final; else it lies in
// the hand again. The page says what its hints are: Cancel, Again (after a question), Returning, Home (the upper screen's too), Starting, Goes (a game that waits: nothing starts, no words).
enum class GameLaunchWords { Cancel, Again, Returning, Home, Starting, Goes };
// A game that waits (homeWaits.cpp) goes on under its own picture (graphics/launchStill.h), and no card goes in. `waits`: is this one of them? Asked first. `picture`:
// asked once the checks are through; 0: it starts as every other after all, and the checks are not made again (`checked`).
struct GameLaunchStays { std::function<bool()> waits; std::function<unsigned()> picture; std::function<void()> checked, sure; };      // sure: it goes on, nobody calls it back any more; what every start writes down is written while the colour still opens
bool gameLaunchFromHand(const GameLaunchCheck &checks, const GameLaunchColours &colours, const std::function<void(GameLaunchWords)> &words, bool &play, const GameLaunchStays &stays = {});
bool gameLaunchFromHandOverRow(const GameLaunchCheck &checks, const GameLaunchColours &colours);     // the row stands below, with its title: its bar says what the keys do. true: it is final
bool gameLaunchFromCarousel(const GameLaunchCheck &checks, const std::function<bool(uint16_t *)> &colours, const GameLaunchStays &stays = {});
