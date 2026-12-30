#ifndef PERGAMESETTINGS_H
#define PERGAMESETTINGS_H

#include <string>

extern bool perGameSettingsButtons;

extern bool perGameSettings_directBoot;	// Homebrew only
extern int perGameSettings_dsiMode;
extern int perGameSettings_dsPhatColors;
extern int perGameSettings_language;
extern int perGameSettings_region;
extern int perGameSettings_ramDiskNo;
extern int perGameSettings_boostCpu;
extern int perGameSettings_boostVram;
extern int perGameSettings_cardReadDMA;
extern int perGameSettings_asyncCardRead;
extern int perGameSettings_bootstrapFile;
extern int perGameSettings_wideScreen;
extern int perGameSettings_expandRomSpace;
extern int perGameSettings_dsiwareBooter;
extern int perGameSettings_useBootstrap;
extern int perGameSettings_fcGameLoader;
extern int perGameSettings_fcGameLoaderCheat;
extern int perGameSettings_saveRelocation;
extern int perGameSettings_remappedKeys[12];

extern char fileCounter[8];

void loadPerGameSettings(std::string filename);
bool savePerGameSettings(std::string filename);
int getSaveNo (std::string filename);
bool checkIfShowAPMsg (std::string filename);
bool perGameSettingsAhead (const std::string &filename);   // a piece of the search for them; true: there is more
void dontShowAPMsgAgain (std::string filename);
void saveOnSdCardFromNowOn (std::string filename);
bool checkIfShowRAMLimitMsg (std::string filename);
void dontShowRAMLimitMsgAgain (std::string filename);
bool checkIfDSiMode (std::string filename);
// What the page does by itself as soon as it stands: 1 nothing more, 2 its cheats. A Home that had closed its game asks the whole menu
// for them (home_then.h). In Home: what the page wants of the whole menu when it has gone.
extern unsigned char perGameSettingsAsked;
void perGameSettings(std::string filename, bool* dsiBinariesFound, bool* dsiBinariesChecked);
// Which lines the game under the pointer has, by the numbers of perGameSettings.cpp (perGameOp): bit n is line n. Call loadPerGameSettings(filename) first: some
// lines hang on what is set there. Built in with WIDE_TILES only. Nothing is changed and nothing drawn; it reads the head of the game's file. false: that cannot be opened.
struct PerGameLines {
	unsigned shown = 0;       // today's page shows them
	unsigned forbidden = 0;   // they are missing there only because the loader's list of games forbids them (2, 3, 5, 12, 16)
	bool cheats = false;      // cheats are offered for this game: retail games, and the DSiWare that the loader starts
};
bool perGameLines(const std::string &filename, PerGameLines &to);
std::string getSavExtension(void);
std::string getPubExtension(void);
std::string getPrvExtension(void);
std::string getBnrExtension(void);
std::string getImgExtension(int number);



#include "defaultSettings.h"
#undef DEFAULT_DSI_MODE
// What a game without a wish of its own runs in. A DS game with a DSi half: as a DS game, wherever Home can hold it: only so can it wait for another one (quick swap), and
// Home over a program that owns all of the DSi's memory has never opened on a console yet (26 Dec: Mini-Land Mayhem stood still). "Run in" on its page: DSi mode, as before.
int defaultDsiMode();
#define DEFAULT_DSI_MODE defaultDsiMode()

#endif //PERGAMESETTINGS_H
