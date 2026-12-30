#pragma once
bool startPictureWhole(void);		// the scene as it was packed: nothing of it is damaged
int startPictureNumber(int last);	// which scene this start shows: never the last one's kind
void startPictureSet(int number);	// unpacked and begun; every step is somebody else's
void startPictureShow(int number, u32 theme, u32 length);	// the last start's, for the menu
