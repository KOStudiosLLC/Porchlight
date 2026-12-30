#pragma once
struct TWLSettings { int folderSound = 0; enum { EThemeDSi }; int theme = EThemeDSi; bool macroMode = false, secondaryDevice = false; int cursorPosition[2] = {}, pagenum[2] = {}; };
inline TWLSettings &ms() { static TWLSettings s; return s; }
#define CURPOS (ms().cursorPosition[ms().secondaryDevice])
