#pragma once
// The menu's own files: its fonts, pictures, sounds and fallback theme live
// in its NitroFS (dsimenu.srldr). Without them every texture is empty and the
// first icon upload reads through NULL, which this toolchain turns into a data
// abort. Checked once at start, before anything is loaded from them.

// True when the menu's NitroFS is mounted. No file is read: the check costs
// nothing on a normal start.
bool menuOwnFilesFound(void);

// A plain text screen saying which file is missing; never returns.
// POWER still leaves, as on every other dead end.
void menuOwnFilesMissingScreen(void);
