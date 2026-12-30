#pragma once
#include <string>
#include <vector>
#include "navRecent.h"

enum class NavSelectionAction { None, Open, Back, Play, Restore, Remove };   // the last two: in "Deleted" (navUndo.h)
NavSelectionAction navLibrarySelectionAction(int slot = -1);   // of a tile of this page; -1: the selected one
const std::string &navLibraryActionLabel(NavSelectionAction action);

bool navLibraryEnabled();
void navLibraryInit();
bool navLibraryRecent();
bool navLibraryCaseArt();
void navLibraryCaseArtSet(bool on);         // one line of Preferences each, for a page that has them (pages/pageYourDsi.cpp); written with navLibrarySave()
void navLibraryBrowseSet(bool games);
int navLibraryOpensOn(int to = -1);          // Recent, Browse, the last used; -1: only asked
bool navLibraryBrowseChanged();   // since it was last asked, in Preferences
bool navLibraryBrowseNew();                // the same, only asked
int navLibraryGrouping();
#ifndef HOME_GUEST
int navLibraryGenre(const std::string &path, int turn = 0);
#endif
const char *navLibraryGroupLabel();
void navLibraryGroupTurn(int by);
int navLibraryGroupSlide();
void navLibraryGroupCancel();
bool navLibraryBrowseGames();   // Preferences, Browse: the folders with games (navGames.h); else every folder and file on the card
void navLibrarySetRecent(bool recent);
void navLibraryLeaves();                         // not in Home: a page is opened that starts the menu again; the row that stands is on the card
void navLibraryViewOnly(bool recent);
void navLibraryCatchUp();   // the menu: games that Home started itself, on the card
void navLibraryHeld(const std::string &path);   // Home: the row it opens on holds the held game
bool navLibraryHomeRecent(const std::string &path);   // the menu: which row that will be for the game it starts
std::string navLibraryLaunched();               // ... and that game
// Hiding or unhiding an entry in Browse: its history stays stored, but the
// Recent snapshot is rebuilt on next use so the row reflects the card.
void navLibraryOnHide(const std::string &path);
// Home's Switch (homeSwitch.h): Browse, at this SD folder, for this session.
// The Browse/Recent preference is left as it was.
void navLibraryBrowseForLaunch(const std::string &folder);
// The same with no menu around it: the store is read, no row is made.
void navLibraryForLaunch(const std::string &folder);
void navLibraryRememberBrowse();
void navLibrarySave();
bool navLibraryPending();
bool navLibraryNoRoom();   // pending because the card is full
void navLibraryReload();
void navLibraryRecordLaunch(const std::string &name);
// Confirm removal of a history reference; never changes the referenced file.
bool navLibraryRemoveRecent(const std::string &path);
uint32_t navLibraryNoteSeen();   // homeNotes.h: the last note of Home's that the list holds
std::vector<std::string> navLibraryRecentPaths();
const std::vector<NavRecent::Entry> &navLibraryRecentEntries();
// While an entry is carried: what the bar says A and B do with it (the drop
// that will happen, and how to back out). Null words: the bar is Browse's again.
void navLibraryCarryFooter(const char *drop, const char *back, int down = 1);
unsigned navLibraryPrimaryAction();
unsigned navLibraryFooterAction(int x);

// The bottom bar's two page arrows. ONE predicate decides both whether an arrow
// is drawn and whether its corner is a button, for either direction, in Browse
// and in Recent, on a first / middle / last / only page - so a corner with no
// arrow on it can never act. Everything that used to re-test the raw touch
// rectangle asks here instead.
bool navPageArrowLive(bool right);
bool navPageArrowTouched(int px, int py, bool right);
// Menu > Preferences. Reordering is no longer here (X lifts an entry in
// Browse), and a hand-made order is left by choosing another Sort (SELECT).
void navLibraryPreferences();

// Temporarily use the original game's directory/device for native game APIs.
// Browsing Recent never changes Browse's location or a game's save location.
class NavGameLocation {
public:
    explicit NavGameLocation(const std::string &fullPath);
    ~NavGameLocation();
    bool valid() const { return ok; }
    void keepForLaunch() { restore = false; }
private:
    std::string cwd, folder;
    int cursor = 0, page = 0;
    bool device, originalDevice, restore = false, ok = true;
};
