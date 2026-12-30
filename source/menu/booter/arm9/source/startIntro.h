#pragma once
// The Nintendo DSi splash of TWiLight's title program (title/arm9/source/bootsplash.cpp), shown by boot.nds itself, so that what comes
// after it can follow at once. Pictures and sound are the title program's own, read out of its file on the card.
#include <nds.h>
#include "start_direct.h"
bool startIntroThere(const StartIntros *want, bool cardIn);	// false: something of it is missing; the title program shows it as ever
// Out of black screens, until it is over or a button is pressed, and then into these two colours. stays: if nobody pressed one, the
// finished picture is left standing instead; true then. Its banks are A, B, H and I: none is the boot helper's.
bool startIntroShow(u16 upper, u16 lower, bool stays);
