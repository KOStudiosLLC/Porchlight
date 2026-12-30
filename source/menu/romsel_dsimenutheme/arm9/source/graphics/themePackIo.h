#pragma once
#ifndef __TWILIGHTMENU_THEMEPACKIO__
#define __TWILIGHTMENU_THEMEPACKIO__

// The theme load, in one place for the normal menu and Home ("one
// foundation"): the theme style's own loader, between the prepared-theme
// pack's begin and end (themePack.h says what the pack is and why it is
// never stale).
//   - The normal menu decodes the theme from its files exactly as before and
//     records every texture constructor's result; at the end it rewrites
//     sd:/_nds/nds-bootstrap/home/warm.bin when that differs (Home's warm
//     set: the loader copies it into the arena at game boot, ABI 2.3).
//   - Home (a guest build) reads each texture from the pack instead - the
//     arena's copy, else the card's - when the pack has this key and holds
//     that texture; anything else is decoded from its files as before.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

class Texture;

constexpr uint32_t ThemePackFontTiles = 64 * 1024;   // a font whose letters take more is in the pack without them

uint16_t themePackWord();                         // the settings the pack hangs on
void themeTexturesLoad();                         // the theme style's loader (inside themePackBegin/End)
void themePackNoteChange(const char *path);       // navFsHooks.cpp: a write to this path (sd:/... or fat:/...; null: unknown)

// The prepared start-up window: fonts, then the theme (themeTexturesLoad).
// Everything constructed between these is taken from the pack (Home) or
// recorded into it (the normal menu); the colour table must be loaded first
// (videoSetup), it is part of the key.
void themePackBegin();
void themePackEnd();

#ifndef HOME_GUEST
// Another theme in the running menu (themeLive.h). Every theme that has been shown has its own copy; the current one's is Home's
// (warm.bin), the others lie beside it in themes/. A copy says which files it was made from, names, sizes and times: one that
// was changed on a computer is decoded anew.
enum class ThemeAhead : uint8_t { Nothing, Works, Ready, NoCopy, NoRoom };
void themePackAnew();                                      // the theme that is set, for other settings (photo, font): made or brought the same way, whatever was on its way
void themePackAhead(const std::string &theme);             // this one next: its copy is brought into memory, a step at a time; "": let go
void themePackAheadPhoto(bool shows);                        // before its first step: whether it shows the photo (ThemeConfig::renderPhoto() and the setting)
ThemeAhead themePackAheadStep();                           // at most one folder or 32 KB of the card
ThemeAhead themePackAheadOf(const std::string &theme);     // how far it is with this one
void themePackLive(bool on);                               // the next begin/end belong to a live change
uint16_t themePackAheadColour(const std::string &theme);       // of the copy that is made or ready, with the names of that theme in force (tfn()): themeColour.h; 0: it is not told
uint16_t themePackMadeColour();                            // the same of the one that is being made here, for nothing; 0: not yet, or it was read from the card
bool themePackKeep();                                      // the last change came without a copy: it is made now, in the same steps. false: there is nothing to keep
bool themePackRests();                                     // nothing is being prepared, above or below
uint32_t themePackHeld();                                  // bytes of copies in memory now, read ahead or not yet written
int themePackAheadDoes();                                  // for the notes of a test build
bool themePackGivesWay(bool mayWait);                      // a request was refused (navNoMemory.cpp): true: something was given back
void themePackHurry();                                     // a change is next: no thread of ours works any more, what follows is not shared with the page
void themePackStill(const std::string &theme, void (*each)());             // before the change to it, and after themePackAheadPhoto(): its copy is brought or made to its end, or there is none. each: after every step of that
// For themeMake.cpp.
namespace ThemePack { class Recorder; }
void themePackAdd(ThemePack::Recorder &rec, const Texture &t, const std::string &a, const std::string &b, const std::string &c);
bool themePackAddFont(ThemePack::Recorder &rec, FILE *there, const char *path);   // false: no memory
void themePackInto(ThemePack::Recorder *rec);              // what is recorded goes there; null: as it was
bool themePackRoom();                                      // whatever a theme can ask for at once would fit
void *themePackTry(uint32_t bytes);                        // malloc, and a refusal is nobody's trouble
void themePackSettle();                                    // main thread, nothing moves: a new theme's copy is written, the files change places
void themePackSettleNow();                                 // the same on the way out to a game or a page, when it has not been quiet yet
#endif

// For Texture's and FontGraphic's constructors only.
class FontGraphic;
bool themePackTake(Texture &t, const std::string &a, const std::string &b, const std::string &c);
void themePackRecord(const Texture &t, const std::string &a, const std::string &b, const std::string &c);
bool themePackTakeFont(FontGraphic &f, const char *path);
void themePackRecordFont(const FontGraphic &f, const char *path);
// For langInit only: the translated strings, in language.inl's order. all: so many must be in the pack; the first `count` are taken.
bool themePackTakeStrings(const char *path, std::string *const *strings, size_t count, size_t all);
void themePackRecordStrings(const char *path, std::string *const *strings, size_t count);

// What the last theme load did with the pack (diagnostics: the start-up log,
// the rig reads it from a Home savestate by the symbol themePackLastLoad).
struct ThemePackStats {
	uint32_t mode;          // 0 off, 1 recorded (normal menu), 2 read (Home)
	uint32_t why;           // ThemePackWhy
	uint32_t textures;      // recorded, or taken from the pack
	uint32_t missed;        // Home: textures decoded from their files (not in the pack, or a bad read)
	uint32_t bytes;         // pack payload bytes recorded or read
	uint32_t written;       // normal menu: 1 when the pack was (re)written
};
enum ThemePackWhy : uint32_t {
	ThemePackOk = 0, ThemePackNoRam = 1, ThemePackNoFile = 2, ThemePackBadHeader = 3, ThemePackOtherKey = 4,
	ThemePackSame = 5, ThemePackWriteFailed = 6, ThemePackTooBig = 7, ThemePackFromArena = 8,
};
extern "C" volatile ThemePackStats themePackLastLoad;

#endif
