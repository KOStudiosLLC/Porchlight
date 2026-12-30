/*---------------------------------------------------------------------------------

	Touch screen control for the ARM7

	Copyright (C) 2005 - 2010
		Michael Noland (joat)
		Jason Rogers (dovoto)
		Dave Murphy (WinterMute)

	This software is provided 'as-is', without any express or implied
	warranty.  In no event will the authors be held liable for any
	damages arising from the use of this software.

	Permission is granted to anyone to use this software for any
	purpose, including commercial applications, and to alter it and
	redistribute it freely, subject to the following restrictions:

	1.	The origin of this software must not be misrepresented; you
			must not claim that you wrote the original software. If you use
			this software in a product, an acknowledgment in the product
			documentation would be appreciated but is not required.
	2.	Altered source versions must be plainly marked as such, and
			must not be misrepresented as being the original software.
	3.	This notice may not be removed or altered from any source
			distribution.

---------------------------------------------------------------------------------*/

#include <nds/touch.h>

// Reading the pen is the library's: touchStartServer() on this side, touchRead() on the ARM9's. The codec's own reading that stood
// here had no caller any more.

//---------------------------------------------------------------------------------
void my_touchInit() {
//---------------------------------------------------------------------------------

	// ARM9 reads the pen through the library's own server (touchStartServer), which has to be set up by the library's own start,
	// in DSi mode too: it loads the console's calibration. The codec's own start alone (my_cdcTouchInit) left that at nothing, and
	// every touch came as 0, 0: always so on a console, whose start leaves the chip in DSi mode.
	touchInit();
}
