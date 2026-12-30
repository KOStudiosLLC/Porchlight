#ifndef CARD_DRIVER_H
#define CARD_DRIVER_H
#include <nds/ndstypes.h>
#include "hbPatch.h"
#include "home_brew.h"
/* Puts the memory card's driver (../dldi) into the place a program keeps for one. disk: sectors of the disk in memory that
 * stands in for the card (ramDisk.h), 0: the card itself, which only a driver on the second processor reaches. filed: not 0:
 * what it reads into an area is noted (../dldi/noted.c). false: the program keeps no place, or none that will do. */
bool cardDriver(const HbImage* m, u32 disk, volatile BrewFiled* filed);
#endif
