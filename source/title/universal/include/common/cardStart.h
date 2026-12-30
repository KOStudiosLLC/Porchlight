#pragma once
// A real card in the slot, started through nds-bootstrap like a game from the memory card: Home is there for its game, too.
// nds-bootstrap leaves the game as it is on the card. One that it cannot start so it hands on, with a restart of the console
// through Unlaunch, to slot1launch.srldr, the program that starts the cards otherwise.
class CIniFile;

const char *cardStartLoader();                           // the nds-bootstrap that can do it; NULL: the card goes the other way
void cardStartSettings(CIniFile &ini, const char *code); // what it has to know for the card with this game code, and nothing left of the last game's
bool cardStartedSo(CIniFile &ini);                       // the last start was one of these, and the settings are still there

// The console's own menu from the memory card (the copy of the system that hiya.dsi starts), through nds-bootstrap: then Home is there
// over it and over what is started in it. What nds-bootstrap cannot do goes the way it went.
const char *systemMenuLoader();                          // the nds-bootstrap that can do it; NULL: hiya.dsi
void systemMenuSettings(CIniFile &ini);
#define CARD_START_FILE "sd:/_nds/nds-bootstrap/slot1.nds"   // what nds-bootstrap keeps of the last card: header, programs, icon
