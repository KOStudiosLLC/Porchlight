#ifndef RAM_DISK_H
#define RAM_DISK_H
#include <nds/ndstypes.h>
#define RAM_DISK 0x02400000u            /* behind the 4 MB that a DS program knows, below the resident part */
/* A small disk in memory with one file for the program on it, ROM.<kind>: for emulators of the DS kind, which look for their
 * game on a memory card that only they have a driver for (cardDriver.h). SNES games lie in a folder, as that emulator wants
 * them, with its settings file beside it if there is one. The game's save, if it has one, is ROM.SRM beside it, and
 * ramDiskKeep and ramDiskCopy each a place of the same size that belongs to no file. Returns the disk's sectors, 0: the file does not fit. */
u32 ramDiskMake(const u32 game[2], const char* kind, const u32 cfg[2], const u32 save[2]);     /* each: cluster, bytes */
extern u32 ramDiskKeep, ramDiskCopy;
#endif
