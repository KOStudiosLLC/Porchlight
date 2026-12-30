#pragma once
// "Updates" in the settings: whether Porchlight looks for a new version of itself, what is waiting and what is new in it.
// The page only reads what the menu has left on the card (updatesPage.cpp); the updates program fetches, and the start of Porchlight changes over.
class SettingsGUI;
void updatesAddPage(SettingsGUI &gui);
void updatesKeep(void);     // when the settings are saved
