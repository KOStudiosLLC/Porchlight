#pragma once
// porchDoor.h - between the menu and porchUpdates.twl.cpp. That file lies in memory only a DSi has, and is brought there only when the menu starts as a DSi program.
// So nobody calls it directly: porchDoor.cpp has the functions of porchUpdates.h, looks once whether it is there, and does nothing if not. Then there are no updates.
extern "C" {
extern const unsigned porchHere;
void porchTwlPass(int); void porchTwlSpare(void); void porchTwlStart(void); int porchTwlAsks(void); void porchTwlQuestion(void);
int porchTwlRests(void); int porchTwlLidDue(void); const char *porchTwlLid(int); int porchTwlOnTrial(void); int porchTwlGoesIn(int); int porchTwlOther(int);
}
constexpr unsigned kPorchHere = 0x54434850;
#ifndef PORCH_DOOR
#define porchUpdatesPass porchTwlPass
#define porchUpdatesSpare porchTwlSpare
#define porchUpdatesStart porchTwlStart
#define porchUpdatesAsks porchTwlAsks
#define porchUpdatesQuestion porchTwlQuestion
#define porchUpdatesRests porchTwlRests
#define porchUpdatesLidDue porchTwlLidDue
#define porchUpdatesLid porchTwlLid
#define porchUpdatesOnTrial porchTwlOnTrial
#define porchUpdatesGoesIn porchTwlGoesIn
#define porchUpdatesOther porchTwlOther
#endif
