
#include <nds.h>
#include <string>
#include "common/startedByHome.h"
#include "common/twlmenusettings.h"

#pragma once
#ifndef _DSIMENUPP_BTSRP_SETTINGS_H_
#define _DSIMENUPP_BTSRP_SETTINGS_H_

/**
 * Multi use class for DSiMenuPlusPlus INI file.
 *
 * Try not to change settings that are not related to the current theme.
 */
class BootstrapSettings
{
public:
	const char *bootstrapinipath = BOOTSTRAP_INI;

	enum TROMReadLED
	{
		ELEDSame = -1,
		ELEDNone = 0,
		ELEDWifi = 1,
		ELEDPower = 2,
		ELEDCamera = 3
	};

public:
	BootstrapSettings();
	~BootstrapSettings();

public:
	void loadSettings();
	bool couldRead() const { return !unread; }
	bool saveSettings();   // false: what was chosen is not on the card

public:
	int b4dsMode;
	bool debug;
	bool logging;
	int romreadled;
	int dmaromreadled;
	bool preciseVolumeControl;
	TWLSettings::TSoundFreq soundFreq;
	bool sdNand;
	TWLSettings::TConsoleModel consoleModel;
	int bootstrapHotkey;
	int screenSwapHotkey;
	TWLSettings::TSaveRelocation saveRelocation;
	std::vector<StartedByHome> startedByHome;   // the games that Home started itself, the last one first: the menu has not noted them yet
	int playedBefore = -1;   // the count of the places (homePlaces.h) up to which the menu has noted what was played; -1: no menu has said so

private:
	bool unread = false;   // the file is there and could not be read: nothing is saved over it

};

typedef singleton<BootstrapSettings> bootstrapSettings_s;
inline BootstrapSettings &bs() { return bootstrapSettings_s::instance(); }

#endif //_DSIMENUPP_BTSRP_SETTINGS_H_
