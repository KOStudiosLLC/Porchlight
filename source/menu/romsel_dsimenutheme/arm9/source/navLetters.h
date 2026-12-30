#pragma once
// THE PICTURE OF A LETTER FOLDER ("A - C", "M", "Other"): its letters in white on a colour of its own, 32 x 32 like any other tile's
// picture. The first letter has the colour, so a folder keeps it when the ones before it change. No pink: that is the frame's.
#include <string>

// tiles: 512 bytes, 8 x 8 dots each, two dots a byte; palette: 16 colours, the first one clear.
void navLetterDraw(const std::string &name, unsigned char *tiles, unsigned short *palette);
// The same when `name` is a letter of the row Browse stands in. False: it is not, nothing is written.
bool navLetterPicture(const char *name, unsigned char *tiles, unsigned short *palette);
bool navLetterIs(const char *name);
