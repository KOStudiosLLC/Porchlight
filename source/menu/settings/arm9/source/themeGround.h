#pragma once
// A theme has just been chosen: the menu that comes next opens out of ITS colour, not out of the one that opened this page.
// Found beside the page, which answers all the while: a read a pass, the unpacking on a thread below it.
void themeGroundBegin();        // before the page: the theme that opened it
void themeGroundStep();         // at every pass of the page's loop
void themeGroundSoon();         // the page is about to close: a moment for a theme chosen just now
void themeGroundEnd();          // no thread is left, before another program is loaded
