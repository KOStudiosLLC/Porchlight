// Modern-toolchain note: access()/F_OK (standard newlib POSIX, confirmed
// present in sys/unistd.h) are no longer pulled in transitively here.
#include <unistd.h>
#include "themefilenames.h"
#include "common/twlmenusettings.h"
#include "common/logging.h"
#include "common/systemdetails.h"
#include "common/stringtool.h"
#include <nds.h>
#include <stdio.h>

ThemeFilenames::ThemeFilenames() : ThemeFilenames(ms().dsi_theme) {}
ThemeFilenames::ThemeFilenames(const std::string &dsiTheme) {
	logPrint("tfn()\n");
	std::string systemDirectory;
	std::string systemDirectoryNested;
	switch (ms().theme) {
		case 0:
		default:
			systemDirectory =
				formatString(TFN_SYSTEM_UI_DIRECTORY "%s", 
					"dsi", dsiTheme.c_str());
			systemDirectoryNested = systemDirectory + "/" + dsiTheme.c_str();
			break;
		case 1:
			systemDirectory =
				formatString(TFN_SYSTEM_UI_DIRECTORY "%s", 
					"3ds", ms()._3ds_theme.c_str());
			systemDirectoryNested = systemDirectory + "/" + ms()._3ds_theme.c_str();
			break;
		case 4:
			systemDirectory =
				formatString(TFN_SYSTEM_UI_DIRECTORY "%s", 
					"saturn",  "default");
			systemDirectoryNested = systemDirectory + "/default";
			break;
		case 5:
			systemDirectory =
				formatString(TFN_SYSTEM_UI_DIRECTORY "%s", 
					"hbLauncher",  "default");
			systemDirectoryNested = systemDirectory + "/default";
			break;
	}
	if (!sys().useNitroFS()) {
		// nocashMessage("NNONITROFS");
		// nocashMessage(systemDirectory.c_str());
		_uiDirectory = systemDirectory;
		_fallbackDirectory = systemDirectory;
	} else {
		if (access((systemDirectory + "/theme.ini").c_str(), F_OK) == 0) {
			// nocashMessage("NITROFSOK");
			// nocashMessage(systemDirectory.c_str());
			_uiDirectory = systemDirectory;
		} else if (access((systemDirectoryNested + "/theme.ini").c_str(), F_OK) == 0) {
			// nocashMessage("NITROFSOK");
			// nocashMessage(systemDirectoryNested.c_str());
			_uiDirectory = systemDirectoryNested;
		} else {
			logPrint("tfn(): no theme.ini at %s or %s; using embedded stock skin\n",
			         systemDirectory.c_str(), systemDirectoryNested.c_str());
			switch (ms().theme) {
				case 0:
				default:
					_uiDirectory = TFN_FALLBACK_DSI_UI_DIRECTORY;
					break;
				case 1:
					_uiDirectory = TFN_FALLBACK_3DS_UI_DIRECTORY;
					break;
				case 4:
					_uiDirectory = TFN_FALLBACK_SATURN_UI_DIRECTORY;
					break;
				case 5:
					_uiDirectory = TFN_FALLBACK_HBLAUNCHER_UI_DIRECTORY;
					break;
			}
		}

		switch (ms().theme) {
			case 0:
			default:
				_fallbackDirectory = TFN_FALLBACK_DSI_UI_DIRECTORY;
				break;
			case 1:
				_fallbackDirectory = TFN_FALLBACK_3DS_UI_DIRECTORY;
				break;
			case 4:
				_fallbackDirectory = TFN_FALLBACK_SATURN_UI_DIRECTORY;
				break;
			case 5:
				_fallbackDirectory = TFN_FALLBACK_HBLAUNCHER_UI_DIRECTORY;
				break;
		}
	}
}