#pragma once
// Nothing is asked that can be undone. A game that is deleted goes to its card's "Deleted" (navFileOpsNotes.h) and the bar offers the way
// back: B, until the next other key, which does what it always does. So it is after a move, a drop into a folder or onto a game, and a new name. "Deleted" stands at the end of the first row while something is in it;
// there A puts a game back and X asks before it is gone for good, in the row itself. Nothing is started from in there.
//
// The browse loop (fileBrowse.cpp) calls this; everything it decides is in navUndo.cpp. Home has it where it writes to the card itself (HOME_WRITES).
#include <string>
#include <vector>
#include "navFileOpsMenu.h"
#include "navFileOpsRows.h"
#include "navFolderOrderStore.h"
#include "dirEntry.h"

namespace NavUndo {
#if !defined(HOME_GUEST) || HOME_WRITES
// ---- The offer
NavFileOps::Outcome remove(const std::string &folder, const std::string &name, const std::string &title, bool &forGood);   // forGood: it has to be asked first
bool pressed(unsigned keys);                       // a pass of the row with a new key: true, it is B and brings back what the last change did
NavFileOps::Outcome back(std::string &select);     // ... that change. select: the entry it stands on afterwards
std::string nameBefore();                          // it was a new name: the one before it, known before the card is asked. Else empty
void queued(const NavFileOps::Plan &plan, NavFileOps::Rows<DirEntry> &rows, NavFolderOrder::Store &orders);   // rows: as they stand before it; a game comes back to its place in them
void ordering(const std::string &folder, NavFolderOrder::Store &orders);           // the order of a folder's row is about to be laid anew ...
void ordered();                                    // ... and lies on the card
bool backOrder(NavFolderOrder::Store &orders);     // B, and it was that: the order before is in force again. The row is laid by who shows it
void published(const NavFileOps::Plan *done);      // the row shows what was done; null: it was read again, or it could not be done
bool makesRoom(NavFileOps::Outcome &out);          // a calm moment of the row: a 61st game lies in "Deleted" and its deletion can no longer be undone; out takes the oldest away
bool leaves();                                     // what was just done took the last game out of "Deleted", which is open: it closes by itself with a B of its own
bool quietly();                                    // the change that runs, or was the last, is that: nobody pressed a key for it
const std::u16string &line();                      // over the title, in place of the folder's name: "MARIO KART DS deleted"
const std::u16string &word();                      // of the bar: "Undo", empty when nothing is offered
inline bool offered() { return !word().empty(); }

// ---- "Deleted"
bool here();                                       // Browse stands in it
bool at(const std::string &folder);                // is it this one, or one in it
void listed(std::vector<DirEntry> &row);           // a list was read or changed: is it that folder's? The card's own gets it at its end
void stands(std::vector<DirEntry> &row);           // the row of the folders with games: at its end
NavFileOps::Outcome restore(const DirEntry &game, const std::string &title);                // where it came from
bool removes(const std::string &title);            // "Delete forever?": true, A was held for it

// ---- The question, for who draws
bool asks();                                       // it stands
bool counts();                                     // and A counts: the word for it is in the bar and in the key
int sinks();                                       // how far the tile has gone down under A
#else
inline NavFileOps::Outcome remove(const std::string &, const std::string &, const std::string &, bool &) { return {}; }
inline bool pressed(unsigned) { return false; }
inline NavFileOps::Outcome back(std::string &) { return {}; }
inline std::string nameBefore() { return {}; }
inline void queued(const NavFileOps::Plan &, NavFileOps::Rows<DirEntry> &, NavFolderOrder::Store &) {}
inline void ordering(const std::string &, NavFolderOrder::Store &) {}
inline void ordered() {}
inline bool backOrder(NavFolderOrder::Store &) { return false; }
inline void published(const NavFileOps::Plan *) {}
inline bool makesRoom(NavFileOps::Outcome &) { return false; }
inline constexpr bool quietly() { return false; }
inline constexpr bool leaves() { return false; }
inline const std::u16string &line() { static const std::u16string none; return none; }
inline const std::u16string &word() { return line(); }
inline constexpr bool offered() { return false; }
inline constexpr bool here() { return false; }
inline bool at(const std::string &) { return false; }
inline void listed(std::vector<DirEntry> &) {}
inline void stands(std::vector<DirEntry> &) {}
inline bool removes(const std::string &) { return false; }
inline constexpr bool asks() { return false; }
inline constexpr bool counts() { return false; }
inline constexpr int sinks() { return 0; }
#endif
}
