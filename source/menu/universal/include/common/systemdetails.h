#pragma once
#ifndef __SYSTEM_DETAILS__
#define __SYSTEM_DETAILS__
#include "common/singleton.h"
#include <fat.h>
#include <stdio.h>
#include "nitrofs.h"
#include <nds.h>

class SystemDetails
{
public:
	SystemDetails();
	~SystemDetails() {}

	enum ESDStatus {
		SDOk = 0,
		SDEjected = 1,
		SDInserted = 2 
	};

	bool dsiWramAccess() { return _dsiWramAccess; }
	bool dsiWramMirrored() { return _dsiWramMirrored; }
#ifdef HOME_GUEST
	void colourMemoryIs(bool there) { _dsiWramAccess = there; }	// what the menu found and left for Home, which cannot look beside a game
#endif
	bool arm7SCFGLocked() { return _arm7SCFGLocked; }
	bool scfgSdmmcEnabled() { return _scfgSdmmcEnabled; }
	bool isRunFromSD() { return _isRunFromSD; }
	bool isRegularDS() { return _isRegularDS; }
	bool fatInitOk() { return _fatInitOk; }
	bool useNitroFS() { return _nitroFsInitOk; }
	bool isDSPhat() { return (_isRegularDS && _isDSPhat); }
	bool isDSLite() { return (_isRegularDS && !_isDSPhat); }
	bool hasRegulableBacklight() { return _hasRegulableBacklight; }
	bool i2cBricked() { return _i2cBricked; }
	bool dsDebugRam() { return _dsDebugRam; }
	void initFilesystem(const char *runningPath);
	// From here on every change to a card is refused (EROFS) before anything of it is written; reading goes on. For the rest
	// of this run: the menu on a card that needs a check.
	void cardsReadOnly();
	bool cardsAreReadOnly();   // also when the card stopped taking writes by itself
	int onTheCardToo(const char *path, int result);   // result, or -1 when the card did not take the change
	void initArm7RegStatuses();
	int batteryStatus();
	int volumeStatus();
	// Volume-button presses at an end (nothing changed), modulo 16: arm7status.h VOLEND.
	int volumeEndPresses();
	ESDStatus sdStatus();

private:
	bool _dsiWramAccess;
	bool _dsiWramMirrored;
	bool _arm7SCFGLocked;
	bool _scfgSdmmcEnabled;
	bool _isRunFromSD;
	bool _isRegularDS;
	bool _isDSPhat;
	bool _hasRegulableBacklight;
	bool _i2cBricked;
	bool _dsDebugRam;
	bool _fatInitOk;
	bool _fifoOk;
	bool _nitroFsInitOk;
	bool _cardsReadOnly = false;
};

typedef singleton<SystemDetails> systemDetails_s;

inline SystemDetails &sys() { return systemDetails_s::instance(); }
// All that the card library still holds in memory goes to the SD card (FatFs lies on a store of sectors that writes when it likes, or when a file is closed).
void cardStoreOut();
#endif
