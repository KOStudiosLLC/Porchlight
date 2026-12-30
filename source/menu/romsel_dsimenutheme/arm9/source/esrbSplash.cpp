#include <nds.h>
#include <stdio.h>
#include <stdlib.h>
#include <new>

#include "common/twlmenusettings.h"
#include "common/systemdetails.h"
#include "common/flashcard.h"
#include "common/tonccpy.h"
#include "common/inifile.h"
#include "common/logging.h"
#include "fileBrowse.h"
#include "graphics/fontHandler.h"
#include "graphics/ThemeTextures.h"
#include "common/lodepng.h"
#include "ndsheaderbanner.h"
#include "language.h"
#include "common/firmFile.h"

#include "dsGameInfoMap.h"
#include "graphics/launchStill.h"

static void noEsrbSplash(void) {
	remove(sys().isRunFromSD() ? "sd:/_nds/nds-bootstrap/esrb.bin" : "fat:/_nds/nds-bootstrap/esrb.bin");
}

// The picture as the loader wants it, from a PNG with a palette; null if there is no memory for it. It is decoded as it
// is stored: turned into 32-bit colours first it took two blocks of 192 KB, and the menu does not have them at a launch.
static u16 *esrbPicture(const char *path) {
	unsigned char *png = NULL, *image = NULL;
	size_t pngSize = 0;
	unsigned width = 0, height = 0;
	u16 *picture = NULL;
	lodepng::State state;
	state.decoder.color_convert = 0;
	const bool read = lodepng_load_file(&png, &pngSize, path) == 0 && lodepng_decode(&image, &width, &height, &state, png, pngSize) == 0;
	free(png);
	const LodePNGColorMode &color = state.info_png.color;
	if (read && width == 256 && height == 192 && color.colortype == LCT_PALETTE && (color.bitdepth == 4 || color.bitdepth == 8))
		picture = new (std::nothrow) u16[256 * 192];
	if (picture) for (int i = 0; i < 256 * 192; i++) {
		const unsigned c = color.bitdepth == 8 ? image[i] : (image[i >> 1] >> (i & 1 ? 0 : 4)) & 15;
		const unsigned char *rgba = color.palette + 4 * c;
		picture[i] = c < color.palettesize ? rgba[0]>>3 | (rgba[1]>>3)<<5 | (rgba[2]>>3)<<10 | BIT(15) : BIT(15);
	}
	free(image);
	return picture;
}

void createEsrbSplash(void) {
	if (launchStillOn() || !ms().esrbRatingScreen || isHomebrew[CURPOS] || (gameTid[CURPOS][3] != 'E' && gameTid[CURPOS][3] != 'O' && gameTid[CURPOS][3] != 'T' && gameTid[CURPOS][3] != 'W')) {
		noEsrbSplash();
		return;
	}

	char gameTid3[4] = {0};
	for (int i = 0; i < 3; i++) {
		gameTid3[i] = gameTid[CURPOS][i];
	}

	std::string rating, descriptors;
	bool onlineNotice = false;
	{
		CIniFile esrbInfo("nitro:/ESRB.ini"); // all games' lines: not kept while the picture is made
		rating = esrbInfo.GetString(gameTid3, "Rating", "");
		descriptors = esrbInfo.GetString(gameTid3, "Descriptors en", "");
		onlineNotice = esrbInfo.GetInt(gameTid3, "Online", 0);
	}
	if (rating == "") {
		noEsrbSplash();
		return;
	}

	bool sideways = false;
	if ((rating == "E" || rating == "EC" || rating == "RP") && descriptors == "") {
		// Search for games starting sideways
		// TODO: If the list gets large enough, switch to bsearch().
		for (unsigned int i = 0; i < sizeof(sidewaysGameList)/sizeof(sidewaysGameList[0]); i++) {
			if (memcmp(gameTid[CURPOS], sidewaysGameList[i], 3) == 0) {
				// Found match
				sideways = true;
				break;
			}
		}
	}

	char esrbImagePath[64];
	if (rating == "E" && descriptors == "") {
		sprintf(esrbImagePath, "nitro:/graphics/ESRB/E-%s.png", sideways ? "side" : "nodesc"); 
	} else if (rating == "EC" || rating == "RP") {
		sprintf(esrbImagePath, "nitro:/graphics/ESRB/%s%s.png", rating.c_str(), sideways ? "-side" : ""); 
	} else {
		sprintf(esrbImagePath, "nitro:/graphics/ESRB/%s.png", rating.c_str()); 
	}
	logPrint("ESRB Rating: %s\n", rating.c_str());
	logPrint("ESRB Descriptors: %s\n", descriptors.c_str());

	DC_FlushAll();

	u16* bmpImageBuffer = esrbPicture(esrbImagePath);
	if (!bmpImageBuffer) {
		logPrint("ESRB picture: not made\n");
		noEsrbSplash(); // the game starts without it
		return;
	}

	if (descriptors != "") {
		int descriptorLines = 1;
		int descriptorYpos = 80;
		char descriptorList[6][32] = {{0}};

		int currentChar = 0;
		for (int i = 0; i < 256; i++) {
			if (descriptors[i] == 0) {
				break;
			} else if (descriptors[i] == ',') {
				descriptorLines++;
				currentChar = 0;
				if (descriptors[i+1] == ' ') {
					i++;
				}
			} else {
				descriptorList[descriptorLines-1][currentChar] = descriptors[i];
				currentChar++;
			}
		}

		bool dsFont = false;
		for (int i = 0; i < descriptorLines; i++) {
			dsFont = strlen(descriptorList[i]) > 21;
			if (dsFont) {
				descriptorYpos += 2;
				break;
			}
		}

		esrbDescFontInit(dsFont);

		descriptorYpos -= ((descriptorLines > 4) ? 6 : 8)*(descriptorLines-1);

		clearText();
		for (int i = 0; i < descriptorLines; i++) {
			printSmall(false, 100, descriptorYpos, descriptorList[i]);
			descriptorYpos += (descriptorLines > 4) ? 12 : 16;
		}
		updateTextImg(bmpImageBuffer, false);
		clearText();

		esrbDescFontDeinit();
	}

	mkdir(sys().isRunFromSD() ? "sd:/_nds/nds-bootstrap" : "fat:/_nds/nds-bootstrap", 0777);

	const char *path = sys().isRunFromSD() ? "sd:/_nds/nds-bootstrap/esrb.bin" : "fat:/_nds/nds-bootstrap/esrb.bin";
	FILE *file = fopen(path, "wb");
	if (onlineNotice) {
		toncset32(bmpImageBuffer, 0x494C4E4F, 1); // 'ONLI'
	}
	fwrite(bmpImageBuffer, sizeof(u16), 256*192, file);
	firmFile(file, path);
	fclose(file);

	delete[] bmpImageBuffer;
}
