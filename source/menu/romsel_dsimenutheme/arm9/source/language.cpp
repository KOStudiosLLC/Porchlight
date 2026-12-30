#include <nds.h>
#include <stdio.h>
#include <fat.h>
#include <sys/stat.h>
#include <string.h>
#include <unistd.h>
#include <string>

#include "common/twlmenusettings.h"
#include "common/inifile.h"
#include "common/logging.h"
#include "graphics/themePackIo.h"
#include "graphics/fontHandler.h"

#define STRING(what,def) std::string STR_##what;
#include "language.inl"
#undef STRING

/**
 * Get strings from the ini with special processing
 */
std::string getString(CIniFile &ini, const std::string &item, const std::string &defaultValue) {
	std::string out = ini.GetString("LANGUAGE", item, defaultValue);
	// logPrint("%s: %s\n", item.c_str(), out.c_str());
	if (out == "") {
		// Fallback to default string if translated string is blank
		out = defaultValue;
	}

	// Convert "\n" to actual newlines
	for (uint i = 0; i + 1 < out.length(); i++) {
		if (out[i] == '\\') {
			switch(out[i + 1]) {
				case 'n':
				case 'N':
					out = out.substr(0, i) + '\n' + out.substr(i + 2);
					break;
				case 'a':
				case 'A':
					out = out.substr(0, i) + "" + out.substr(i + 2); // U+E000
					break;
				case 'b':
				case 'B':
					out = out.substr(0, i) + "" + out.substr(i + 2); // U+E001
					break;
				case 'x':
				case 'X':
					out = out.substr(0, i) + "" + out.substr(i + 2); // U+E002
					break;
				case 'y':
				case 'Y':
					out = out.substr(0, i) + "" + out.substr(i + 2); // U+E003
					break;
				case 'l':
				case 'L':
					out = out.substr(0, i) + "" + out.substr(i + 2); // U+E004
					break;
				case 'r':
				case 'R':
					out = out.substr(0, i) + "" + out.substr(i + 2); // U+E005
					break;
				case 'd':
				case 'D':
					switch(out[i + 2]) {
						default:
							out = out.substr(0, i) + "" + out.substr(i + 2); // U+E006
							break;
						case 'u':
						case 'U':
							out = out.substr(0, i) + "" + out.substr(i + 3); // U+E079
							break;
						case 'd':
						case 'D':
							out = out.substr(0, i) + "" + out.substr(i + 3); // U+E07A
							break;
						case 'l':
						case 'L':
							out = out.substr(0, i) + "" + out.substr(i + 3); // U+E07B
							break;
						case 'r':
						case 'R':
							out = out.substr(0, i) + "" + out.substr(i + 3); // U+E07C
							break;
						case 'v':
						case 'V':
							out = out.substr(0, i) + "" + out.substr(i + 3); // U+E07D
							break;
						case 'h':
						case 'H':
							out = out.substr(0, i) + "" + out.substr(i + 3); // U+E07E
							break;
					}
				default:
					break;
			}
		} else if (out[i] == '&') {
			if (out.substr(i + 1, 3) == "lrm") {
				out = out.substr(0, i) + "\u200E" + out.substr(i + 4); // Left-to-Right mark
			} else if (out.substr(i + 1, 3) == "rlm") {
				out = out.substr(0, i) + "\u200F" + out.substr(i + 4); // Right-to-Left mark
			}
		}
	}

	return out;
}

/**
 * Initialize translations.
 * Uses the language ID specified in settings.ui.language.
 */
#define STRING(what,def) &STR_##what,
static std::string *const strings[] = {
#include "language.inl"
};
#undef STRING
#ifdef HOME_GUEST
// The menu's list, which the prepared theme brings: Home's own words are its first ones, in the same order.
#define LANGUAGE_ALL
#define STRING(what,def) #what,
static constexpr const char *menuKeys[] = {
#include "language.inl"
};
#undef LANGUAGE_ALL
static constexpr const char *homeKeys[] = {
#include "language.inl"
};
#undef STRING
static constexpr size_t stringsInTheme = sizeof(menuKeys) / sizeof(menuKeys[0]);
static_assert([] {
	for (size_t i = 0; i < sizeof(homeKeys) / sizeof(homeKeys[0]); ++i) {
		const char *a = homeKeys[i], *b = menuKeys[i];
		while (*a && *a == *b) ++a, ++b;
		if (*a != *b) return false;
	}
	return true;
}(), "language.inl: the words only the menu shows have to stand last");
#else
static constexpr size_t stringsInTheme = sizeof(strings) / sizeof(strings[0]);
#endif

#ifndef HOME_GUEST
void langThemeCame(bool newLetters)
{
	themePackRecordStrings(("nitro:/languages/" + ms().getGuiLanguageString() + "/language.ini").c_str(), strings, sizeof(strings) / sizeof(strings[0]));
	if (newLetters) fontHoldFirst(strings, sizeof(strings) / sizeof(strings[0]));
}
#endif

void langInit(void)
{
	logPrint("langInit() ");

	char languageIniPath[64];
	snprintf(languageIniPath, sizeof(languageIniPath), "nitro:/languages/%s/language.ini", ms().getGuiLanguageString().c_str());

	// The strings the normal menu parsed from this same file, from the prepared
	// theme (Home's warm set, graphics/themePack.h), when it has them.
	if (themePackTakeStrings(languageIniPath, strings, sizeof(strings) / sizeof(strings[0]), stringsInTheme)) {
		logPrint("Language from the prepared theme\n");
#ifndef HOME_GUEST
		fontHoldText(strings, sizeof(strings) / sizeof(strings[0]));
#endif
		return;
	}

	// Read only: a string the file does not have is its default, as before,
	// without inserting that default into the file's lines (81 of the 279
	// strings are missing from the English file: every insert moved the lines
	// and the lookup index behind it). The file is never saved, and no string
	// is looked up twice (each STRING is its own variable).
	struct ReadOnlyIni : CIniFile {
		explicit ReadOnlyIni(const std::string &path) : CIniFile(path) { m_bReadOnly = true; }
	} languageini(languageIniPath);

	// Names and defaults in tables and one loop: a line of code for each word was 19 KB, in Home as well.
#define STRING(what,def) {""#what, def},
	static constexpr struct { const char *name, *usual; } words[] = {
#include "language.inl"
	};
#undef STRING
	for (size_t i = 0; i < sizeof(words) / sizeof(words[0]); ++i) *strings[i] = getString(languageini, words[i].name, words[i].usual);
	themePackRecordStrings(languageIniPath, strings, sizeof(strings) / sizeof(strings[0]));
#ifndef HOME_GUEST
	fontHoldText(strings, sizeof(strings) / sizeof(strings[0]));
#endif

	logPrint("Language inited\n");
}
