#ifndef CONFIGURATION_H
#define CONFIGURATION_H

//#include <limits.h> // ARG_MAX
#include <nds/ndstypes.h>

typedef struct configuration {
    bool debug;
	bool dsiWramAccess;
	int b4dsMode;
	int loaderType;
	char* ndsPath;
	char* appPath;
	char* savPath;
	char* prvPath;
	char* bnrPath;
	char bannerSavPath[64];
	bool useSdk20Donor;
	bool useSdk5DonorAlt;
	char* donor20Path;
	char* donor5Path;
	char* donor5PathAlt;
	char* donorTwl0Path;
	char* donorTwlPath;
	char* donorTwlOnly0Path;
	char* donorTwlOnlyPath;
	char* quitPath;
	long menuGround; // home_close.h
	// char* cleanDonorPath;
	// char* gbaPath;
	// char* gbaSavPath;
	char* apPatchPath;
	char* apPatchPostCardReadPath;
	char* dsi2dsSavePatchPath;
	u32 ndsBootstrapCluster;
	u32 donorFileSize;
	u32 donorFileOffset;
	u32 romSize;
	u32 saveSize;
	// u32 gbaRomSize;
	// u32 gbaSaveSize;
	u32 wideCheatSize;
	u32 apPatchOffset;
	u32 apPatchSize;
	u32 apPatchPostCardReadOffset;
	u32 apPatchPostCardReadSize;
	u32 mobiclipStartOffset;
	u32 mobiclipEndOffset;
	u32 dsi2dsSavePatchOffset;
	u32 dsi2dsSavePatchSize;
	u32 cheatSize;
	u32 musicsSize;
	u32 dataToPreloadAddr[4];
	u32 dataToPreloadSize[4];
	// u32 dataToPreloadFrame;
	u32 asyncDataAddr[2];
	u32 asyncDataSize[2];
	u8 language;
	char* guiLanguage;
	s8 region; // SDK 5
	bool useRomRegion;
	bool sdNand; // SDK 5
	bool dsiWareSlot1Mode; // SDK 5
	u8 dsiMode; // SDK 5
	u8 isDSiWare; // SDK 5
	u8 valueBits;
	u8 valueBits2;
	u8 valueBits3;
	u8 valueBits4;
	u8 donorSdkVer;
	u8 patchMpuRegion;
	u32 patchMpuSize;
	u32 dldiPatchBinaryOffset;
	u8 consoleModel;
	// int colorMode;
	u8 romRead_LED;
	u8 dmaRomRead_LED;
	u8 remappedKeys[12];
	int asyncCardRead;
	bool cardReadDMA;
	bool boostCpu;
	bool boostVram;
	bool soundFreq;
	bool forceSleepPatch;
	bool volumeFix;
	bool preciseVolumeControl;
	bool logging;
	bool initDisc;
	bool sdFound;
	bool bootstrapOnFlashcard;
	bool gameOnFlashcard;
	bool saveOnFlashcard;
	bool macroMode;
	bool sleepMode;
	u16 hotkey;
	u16 screenSwapHotkey;
	bool specialCard;
	bool phatColors;
	char* manualPath;
	bool saveRelocation;
	u16 cacheBlockSize;
#ifdef HOME_THEMED
	u32 homePackCluster;
	u32 homePackBytes;
#endif
#ifdef HOME_GUEST
	u32 homeGuestCluster; /* sd:/_nds/nds-bootstrap/home/guest.hgi, 0 = none */
	u32 homeGuestBytes;
	u32 homeWarmCluster;  /* sd:/_nds/nds-bootstrap/home/warm.bin, 0 = none */
	u32 homeWarmBytes;
	u32 homePiecesCluster; /* sd:/_nds/nds-bootstrap/home/pieces.bin, 0 = none */
	u32 homePiecesBytes;
	u32 homeSettingsCluster;
	u32 homeTraceCluster, homeTraceNext;
#ifdef HOME_HUD
	u32 homeHudOffset, homeHudBytes; /* nitro:/homehud.bin, 0 = none */
	u32 homeHudLook[3];              /* HOME_LEVELS_KEY (home_close.h) */
#endif
#ifdef HOME_KEEPER
	u32 homeKeeperOffset, homeKeeperBytes; /* nitro:/homekeeper.bin, 0 = none */
	u32 homePlain;                         /* HOME_PLAIN_KEY (home_close.h), 0 = not known */
	bool homebrew;                         /* HOMEBREW = 1: a homebrew program (homebrew.cpp) */
	char* homebrewArg;                     /* HOMEBREW_ARG: its one argument behind its own path, or empty */
	char* homebrewDisk;                    /* RAM_DRIVE_PATH: a file it gets as a disk in memory, or empty */
	char* homebrewSave;                    /* HOMEBREW_SAVE: where that game's battery save lies on the card, or empty (brewSave.cpp) */
#endif
#endif
} configuration;

#define HOME_START_KEPT 1	// loadFromSD: this start is handed on as an earlier one was (homeNote.cpp)
#endif // CONFIGURATION_H