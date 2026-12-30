// The upper screen of the large cover's page (coverPage.h): the cover's own scan, some 768 x 680 dots, seen close. In the menu only.
// Nobody sees it come: what stands above, clip or box, stays until the first look at the front is whole, and goes over into that. The first look is read
// while the game's page is open. Then all of the scan is read, and when nothing moves the other side, so that Y turns both screens in one refresh.
#pragma once
#include <string>
struct CoverPage;
void coverLooks(const std::string &key, unsigned sides);      // the game's page stands and has read all else it needs: the first look is wanted
void coverLooksOn(unsigned began);                            // once a pass that began in this refresh, after the clip above has had the card: a piece of it, if there is time
bool coverAbove(CoverPage &page, void (*each)() = nullptr);   // until B. Then what stood above comes again; true: only its picture, a clip has to be asked for. each: once a pass, whatever else the main loop owes meanwhile
void coverLooksAway();                                        // the game's page closes
