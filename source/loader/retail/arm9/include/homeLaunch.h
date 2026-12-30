#ifndef HOME_LAUNCH_H
#define HOME_LAUNCH_H
#include "configuration.h"
/* HOME_THEMED: before launch, select the staged Home pack for the TWiLight
 * theme, record its cluster/size for the bootloader, and write the launch
 * record (paused title identity, banner icon/title, Recent) into the in-game
 * menu image tail. Never fails the launch. */
void homeLaunchPrepare(configuration* conf, u8* igmImage, bool eligible);
/* For a game without Home: only what lies behind the return path, so that its restart shows its scene (home_close.h). */
void homeRestartPrepare(char *returnPath, const char *game, long ground);
/* For a DSi-only title: the same for L+R+DOWN+B alone, by the menu's word and without a look at the card. */
void homeBackPrepare(char *returnPath, long ground);
/* After one of the three: the console's restart opens the menu itself, and so Settings or the manual where Home names them (HGA_BOOT_PAGES). */
extern "C" bool homePagesOpen(void);
#endif
