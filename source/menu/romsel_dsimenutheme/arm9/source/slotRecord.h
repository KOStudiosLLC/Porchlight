// What a slot of the page knows of its entry, away from the page: every table getGameInfo() fills, in one piece. (The kind of file, bnrRomType, is set by whoever fills the slot.)
#pragma once
#include <type_traits>
#include "ndsheaderbanner.h"
#define SLOT_FACTS(X) X(gameTid) X(romVersion) X(unitCode) X(headerCRC) X(a7mbk6) X(isValid) X(isCutShort) X(isTwlm) X(isUnlaunch) X(bnrSysSettings) \
	X(bnrWirelessIcon) X(isDSiWare) X(isHomebrew) X(isModernHomebrew) X(requiresRamDisk) X(requiresDonorRom) X(customIcon)
struct SlotRecord {
	sNDSBannerSlot banner;
#define X(table) std::remove_reference_t<decltype(::table[0])> table;
	SLOT_FACTS(X)
#undef X
	bool animated, titled;
	const char16_t *title;      // the catalogue's own, or null: titleAt bytes into the banner; neither: none
	int titleAt;
};
// Both in iconTitle.cpp.
void slotKeep(int slot, SlotRecord &to);
void slotGive(const SlotRecord &from, int slot);      // its animation starts anew, as after reading
