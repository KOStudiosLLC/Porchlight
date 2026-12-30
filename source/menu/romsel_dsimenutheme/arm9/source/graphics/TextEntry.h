#pragma once

#include "FontGraphic.h"

class TextEntry {
public:
	bool large;
	bool compact = false;
	u8 scale = 8; // NFTR raster size in eighths; system text stays at 8
	bool selectButton = false;
	// Control text: the system font when it carries the whole string, the
	// theme's font anti-aliased when it does not.  See navSystemFont.h.
	bool control = false;
	int x, y;
	std::u16string message;
	Alignment align;
	FontPalette palette;

	TextEntry(bool large, int x, int y, std::string_view message, Alignment align, FontPalette palette);
	TextEntry(bool large, int x, int y, std::u16string_view message, Alignment align, FontPalette palette);
};
