#pragma once
bool startWaitRuns(void);	// the porch came along from boot.nds and moves (startPorch.cpp)
void porchLetGo(void);		// somebody wants the screens: it goes out into black
void startDirect(void);		// the menu, as boot.nds opens it; comes back if something speaks against it (booter/arm9/source/startDirect.cpp)
