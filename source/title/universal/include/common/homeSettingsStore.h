#pragma once
#include <string>
class CIniFile;
// -1 means ordinary INI handling; 0 means an explicit failure; 1 means saved.
int homeSettingsSave(CIniFile &ini, const std::string &path);
bool homeSettingsOverlay(CIniFile &ini, const std::string &path);
const char *homeSettingsError();
void homeSettingsUnread();   // a game's own .ini is there and could not be read: homeSettingsError() says so
void homeSettingsAnew();     // before a game's own .ini is read: what is said from here on is of this read (a flashcard's files are not the store's)
bool homeSettingsCanLeave();
