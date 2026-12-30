#pragma once
// The way back into the held game out of Home, as the camera takes it (homeWayBack.cpp).
enum class WayBack { Short, Whole, Turned };      // no memory for it: nothing has moved; the game's picture fills the upper screen, and the page below is out of sight; turned round (homeWayStands)
// The first thread's. onCard: the held game's card is the one above, and rests. turns: set in a vertical blank, the picture takes its large place from where it is, and quick swap is to open.
WayBack homeWayBack(bool onCard, bool tap, const volatile bool &turns);
// After Turned: the held game's framed picture stands large above, on the screen itself; Home's own picture waits in the held copy. Quick swap takes both over (topSpritesStay);
// whoever does not, calls homeWayOver, and Home's own is back.
constexpr int WayBackLarge[6] = {128, 88, 168, 126, 4, 34};      // its middle and size, the white around it and below
extern bool homeWayStands;
void homeWayOver();
