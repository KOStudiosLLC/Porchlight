// The menu's own, for the start program too: one copy, one set of checks.
#pragma once
#include "../../../universal/include/common/saveFile.h"
#include "common/cardMount.h"
// Set before the program begins: no save is compared, moved or brought home without it.
namespace SaveFile { inline const bool cardAsked = (cardFailed = cardLost, true); }
