#pragma once
#include <string>
class CIniFile;
// -1 means ordinary INI handling; 0 means an explicit failure; 1 means saved.
int homeSettingsSave(CIniFile &ini, const std::string &path);
bool homeSettingsOverlay(CIniFile &ini, const std::string &path);
#ifndef HOME_GUEST
// The search for a game's options, one read of 16 KB a call, for whoever has time before they are asked for: true while there is
// more of it. The next homeSettingsOverlay of that game goes on from there.
bool homeSettingsAhead(const std::string &path);
#endif
const char *homeSettingsError();
// The kind of the same failure, for whoever has one line for it. Damaged: a record or its copies; Slots: as many games as there is room for have options of their
// own (HGS_STORE_SLOTS), the card itself may be empty; Unsure: written, and nobody can say whether it arrived; Away: this paused game was started without the store.
enum class HomeSettingsFault : unsigned char { None, Card, Damaged, Slots, Unsure, Away };
HomeSettingsFault homeSettingsFault();
void homeSettingsUnread();   // a game's own .ini is there and could not be read: homeSettingsError() says so
void homeSettingsAnew();     // before a game's own .ini is read: what is said from here on is of this read (a flashcard's files are not the store's)
bool homeSettingsCanLeave();
