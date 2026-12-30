#ifdef WIDE_TILES
#include "pageWords.h"
#include "../graphics/FontGraphic.h"
std::u16string pageWords(std::string_view utf8) { return FontGraphic::utf8to16(utf8); }
#endif
