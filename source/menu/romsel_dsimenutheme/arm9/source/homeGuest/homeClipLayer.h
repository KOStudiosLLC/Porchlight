// THE CLIP'S LAYER IN HOME, AFTER A CLOSE. In the menu a clip that goes lies on the second engine's free layer (BG2), and the
// screen's own mixer lets the stage through it (graphics/clipFade.cpp). Home has its top picture as sprites and no layer on: a
// layer needs rotation words and window edges that nobody can read back, and a held game would find them changed. After a Close
// no game is held and nothing is ever put back, so from then on Home does as the menu does, over its twelve sprites.
// This is the only file in Home that writes those words (tools/home-guest/guest_image_check.py), and each call does nothing
// before homeMenuStayed().
#pragma once
#ifdef HOME_GUEST_HW
#include <nds.h>
#include "../graphics/clipOnto.h"
bool homeClipLayerMay();                                     // the first thread, as a clip comes: the layer and its memory (block H) are Home's
bool homeClipLayerBuild(int page, const u16 *colours);       // the clip's page as the layer's picture, unseen
void homeClipLayerShow(unsigned of32);                       // in a blank, before the picture: that much of it, and as large as the menu has it then
void homeClipLayerOnto(const ClipOnto::At &at, unsigned of32);     // the same on its way onto its box, in that part of the screen
void homeClipLayerOff();                                     // in a blank: no layer, the menu's own colours back
const u16 *homeClipLayerText();                              // those colours while the clip's are in the hardware; or none
#endif
