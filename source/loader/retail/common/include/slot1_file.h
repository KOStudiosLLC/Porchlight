/*
	A real card in the slot, started like a game from the memory card (NDS_PATH = slot1:).

	The loader starts programs from files. What is loaded of a game at its start (its header, both programs, its icon) goes from the card
	into a small file, and the card stays as the console hands it to a game: in its data mode, the stream's seeds set. The game then reads
	the rest, and its save chip, from the card itself; none of its card code is changed.

	In the file the parts stand one behind the other, and the header at its beginning says where. The card's own header, the one the game
	has to find in memory, stands at SLOT1_HEADER.

	A card that is no usual game (many a flash card has such a game's header) cannot be started so. Then the console restarts into the
	program that has started cards until now; the menu names it (SLOT1_OTHER_PATH), and it stands in the file, too.
*/
#ifndef SLOT1_FILE_H
#define SLOT1_FILE_H

#define SLOT1_NAME   "slot1:"
#define SLOT1_FILE   "sd:/_nds/nds-bootstrap/slot1.nds"
#define SLOT1_SAVE   "sd:/_nds/nds-bootstrap/slot1.sav"	/* never written: the game's save is on its card. Home wants a name */
#define SLOT1_MARK   0x2000u
#define SLOT1_HEADER 0x3000u
#define SLOT1_MAGIC  0x31544C53u	/* 'SLT1' */
#define SLOT1_FORMAT 3u
#define SLOT1_OTHER  0x2100u	/* that program's name for Unlaunch, SLOT1_NAMED bytes; empty: there is none */
#define SLOT1_NAMED  0x80u

typedef struct {
	unsigned long magic, format;
	unsigned long chipId;		/* what the card answers when asked for its number */
	unsigned long bytes;		/* of the whole file; 0: not finished */
	unsigned long dsi;		/* its DSi half is there, too */
} Slot1Mark;

/* What Unlaunch looks for in main memory after a restart of the console: the file it is to open, on white screens */
static inline void slot1OtherWay(const char* name) {
	volatile unsigned short* const record = (volatile unsigned short*)0x02000800;
	const char* const id = "AutoLoadInfo";
	for (int i = 0; i < 0x200; i++) record[i] = 0;
	for (int i = 0; i < 6; i++) record[i] = id[i * 2] | id[i * 2 + 1] << 8;
	record[0x0C / 2] = 0x3F0;	/* so much of it is in the sum */
	record[0x10 / 2] = 3;		/* open the file, in these colours */
	record[0x14 / 2] = record[0x16 / 2] = 0x7FFF;
	for (int i = 0; name[i] && i < (int)SLOT1_NAMED; i++) record[0x38 / 2 + i] = name[i];
	record[0x0E / 2] = swiCRC16(0xFFFF, (void*)(record + 0x10 / 2), 0x3F0);
}

#endif
