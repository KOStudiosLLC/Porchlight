/*
	The real card in the slot into the small file it is started from (slot1_file.h).
	The way into the card's data mode is the one of NitroHax and TWiLight Menu++'s slot1launch (Chishm, RocketRobz; GPL).
*/
#include <nds.h>
#include <stdio.h>
#include <string.h>

#include "slot1Take.h"
#include "firm.h"
#include "waitScene.h"
#include "slot1_file.h"

#define SLOW_READ (CARD_ACTIVATE | CARD_nRESET | CARD_CLK_SLOW | CARD_DELAY1(0x1FFF) | CARD_DELAY2(0x3F))
#define PIECE 0x8000u

/* words of the card's header; the four parts of a game: where it stands on the card */
enum { H_CODE = 0xC / 4, H_ARM9_FROM = 0x20 / 4, H_ARM9_SIZE = 0x2C / 4, H_ARM7_FROM = 0x30 / 4, H_ARM7_SIZE = 0x3C / 4,
       H_FILES = 0x40 / 4, H_DATA_MODE = 0x60 / 4, H_KEY_MODE = 0x64 / 4, H_ICON = 0x68 / 4, H_BYTES = 0x80 / 4, H_HALF = 0x90 / 4, H_SUM = 0x15C / 4,
       H_ARM9I_FROM = 0x1C0 / 4, H_ARM9I_SIZE = 0x1CC / 4, H_ARM7I_FROM = 0x1D0 / 4, H_ARM7I_SIZE = 0x1DC / 4, H_CRYPT1 = 0x220 / 4, H_CRYPT2 = 0x228 / 4 };

static u32 own[0x1000 / 4], secure[0x4000 / 4], piece[PIECE / 4];
static u32 secureAt;	/* where on the card the 16 KB stand that only the key exchange gives out */

/* ---- KEY1 ---- */

static u32 keyCode[3], keyBuf[0x1048 / 4];

/* The tables behind the keys of game cards, the DS cards' and the DSi cards'. They are not ours to give: the installer puts both files here from the
   person's own official copy. Without them no card is started from here; everything else works. */
static u8 keyTable[2][sizeof(keyBuf)] ALIGN(4);

static bool keyTables(void) {
	static const char* const from[2] = {"nitro:/encr_data.bin", "nitro:/keys/2.bin"};
	for (int i = 0; i < 2; i++) {
		FILE* f = fopen(from[i], "rb");
		if (!f) return false;
		const bool whole = fread(keyTable[i], 1, sizeof(keyTable[i]), f) == sizeof(keyTable[i]);
		fclose(f);
		if (!whole) return false;
	}
	return true;
}

static u32 keyRound(u32 z) {
	return ((keyBuf[0x012 + (z >> 24)] + keyBuf[0x112 + ((z >> 16) & 0xFF)]) ^ keyBuf[0x212 + ((z >> 8) & 0xFF)]) + keyBuf[0x312 + (z & 0xFF)];
}

static void keyUp(u32* p) {
	u32 x = p[1], y = p[0];
	for (int i = 0; i < 0x10; i++) {
		const u32 z = keyBuf[i] ^ x;
		x = y ^ keyRound(z);
		y = z;
	}
	p[0] = x ^ keyBuf[0x10];
	p[1] = y ^ keyBuf[0x11];
}

static void keyDown(u32* p) {
	u32 x = p[1], y = p[0];
	for (int i = 0x11; i > 1; i--) {
		const u32 z = keyBuf[i] ^ x;
		x = y ^ keyRound(z);
		y = z;
	}
	p[0] = x ^ keyBuf[1];
	p[1] = y ^ keyBuf[0];
}

static void keyApply(void) {
	keyUp(&keyCode[1]);
	keyUp(&keyCode[0]);
	for (int i = 0; i < 0x12; i++) keyBuf[i] ^= __builtin_bswap32(keyCode[i % 2]);
	u32 s[2] = {0, 0};
	for (int i = 0; i < 0x412; i += 2) {
		keyUp(s);
		keyBuf[i] = s[1];
		keyBuf[i + 1] = s[0];
	}
}

static void keySet(const u8* table, int level) {
	const u32 code = own[H_CODE];
	memcpy(keyBuf, table, sizeof(keyBuf));
	keyCode[0] = code;
	keyCode[1] = code / 2;
	keyCode[2] = code * 2;
	keyApply();
	if (level > 1) keyApply();
	if (level > 2) {
		keyCode[1] *= 2;
		keyCode[2] /= 2;
		keyApply();
	}
}

/* ---- the card ---- */

static struct { u32 i, j, k, l, m, n; } word;	/* the numbers the console may choose; any will do */

static void command(u8 what, u8* c, u32 block) {
	const u32 i = what == CARD_CMD_ACTIVATE_SEC ? word.m : word.i, j = what == CARD_CMD_ACTIVATE_SEC ? word.n : word.j;
	if (what != CARD_CMD_SECURE_READ) block = word.l;
	c[7] = what | (block >> 12);
	c[6] = block >> 4;
	c[5] = (block << 4) | (i >> 8);
	c[4] = i;
	c[3] = j >> 4;
	c[2] = (j << 4) | (word.k >> 16);
	c[1] = word.k >> 8;
	c[0] = word.k;
	keyUp((u32*)c);
	word.k++;
}

static void frames(int n) {
	while (n--) swiWaitForVBlank();
}

/* the time the card wants between a command and its repetition, in its header at 6E: units of 256 bus cycles, counted here in display lines (2130) */
static void cardPause(void) {
	for (u32 lines = ((((own[0x6C / 4] >> 16) & 0x3FFF) + 3) * 256) / 2130 + 2; lines; lines--) {
		const u16 now = REG_VCOUNT;
		while (REG_VCOUNT == now);
	}
}

static bool small;	/* its 16 KB come in blocks of 0x200, every command twice */

/* the card starts anew: no power for a while, and its first command */
static int cardAnew(void) {
	sysSetCardOwner(BUS_OWNER_ARM9);
	if (isDSiMode()) {
		if (REG_SCFG_MC & BIT(0)) return SLOT1_EMPTY;
		disableSlot1();
		frames(25);
		enableSlot1();
		frames(15);
	}
	REG_ROMCTRL = 0;
	REG_AUXSPICNT = 0;
	frames(1);
	REG_AUXSPICNT = (CARD_CR1_ENABLE | CARD_CR1_IRQ) << 8;
	REG_ROMCTRL = CARD_nRESET | CARD_SEC_SEED;
	while (REG_ROMCTRL & CARD_BUSY);
	cardParamCommand(CARD_CMD_DUMMY, 0, SLOW_READ | CARD_BLK_SIZE(1), NULL, 0);
	return SLOT1_OK;
}

/* own = the card's header */
static int cardHeader(u32* chip) {
	*chip = cardReadID(CARD_CLK_SLOW);
	while (REG_ROMCTRL & CARD_BUSY);
	if (*chip == 0 || *chip == 0xFFFFFFFF) return SLOT1_EMPTY;
	small = *chip & BIT(31);

	memset(own, 0, sizeof(own));
	cardParamCommand(CARD_CMD_HEADER_READ, 0, SLOW_READ | CARD_BLK_SIZE(1), own, 0x200 / 4);
	if (((u8*)own)[0x12] || own[0x1BC / 4] >> 24) {		/* a header of 4 KB */
		if (small) for (int i = 1; i < 8; i++) cardParamCommand(CARD_CMD_HEADER_READ, i * 0x200, SLOW_READ | CARD_BLK_SIZE(1), own + i * 0x80, 0x200 / 4);
		else cardParamCommand(CARD_CMD_HEADER_READ, 0, SLOW_READ | CARD_BLK_SIZE(4), own, 0x1000 / 4);
	}
	return (u16)(own[H_SUM] >> 16) == swiCRC16(0xFFFF, own, 0x15E) ? SLOT1_OK : SLOT1_UNREAD;
}

/* through the key exchange into the card's data mode, with the DS's key or (dsi) with the DSi's: only then it gives out its DSi half, too.
   secure = the 16 KB of that half that come only here, in clear */
static void cardOpen(bool dsi) {
	const u32 keyMode = own[H_KEY_MODE], dataMode = own[H_DATA_MODE];
	u32 one = CARD_ACTIVATE | CARD_nRESET | (dataMode & (CARD_WR | CARD_CLK_SLOW)) |
		((keyMode & (CARD_CLK_SLOW | CARD_DELAY1(0x1FFF))) + ((keyMode & CARD_DELAY2(0x3F)) >> 16)) | (small ? 0 : CARD_SEC_LARGE);
	const u32 read = (keyMode & (CARD_CLK_SLOW | CARD_DELAY1(0x1FFF) | CARD_DELAY2(0x3F))) | CARD_ACTIVATE | CARD_nRESET | CARD_SEC_EN | CARD_SEC_DAT;
	u8 c[8] ALIGN(4);

	word.i = word.j = word.k = word.l = word.m = word.n = 4;
	if (dsi) keySet(keyTable[1], 1);
	else keySet(keyTable[0], 2);
	c[7] = dsi ? 0x3D : CARD_CMD_ACTIVATE_BF;
	c[6] = word.i >> 4;
	c[5] = (word.i << 4) | (word.j >> 8);
	c[4] = word.j;
	c[3] = word.k >> 16;
	c[2] = word.k >> 8;
	c[1] = word.k;
	c[0] = 4;
	cardPolledTransfer((dataMode & (CARD_WR | CARD_nRESET | CARD_CLK_SLOW)) | CARD_ACTIVATE, NULL, 0, c);

	command(CARD_CMD_ACTIVATE_SEC, c, 0);
	if (small) {
		cardPolledTransfer(one, NULL, 0, c);
		cardPause();
	}
	cardPolledTransfer(one, NULL, 0, c);

	static const u8 seed[8] = {0xE8, 0x4D, 0x5A, 0xB1, 0x17, 0x8F, 0x99, 0xD5};
	REG_ROMCTRL = 0;
	REG_CARD_1B0 = seed[((u8*)own)[0x13] & 7] | (word.n << 15) | (word.m << 27) | 0x6000;
	REG_CARD_1B4 = 0x879B9B05;
	REG_CARD_1B8 = word.m >> 5;
	REG_CARD_1BA = 0x5C;
	REG_ROMCTRL = CARD_nRESET | CARD_SEC_SEED | CARD_SEC_EN | CARD_SEC_DAT;
	one |= CARD_SEC_EN | CARD_SEC_DAT;

	command(CARD_CMD_SECURE_CHIPID, c, 0);
	if (small) {
		cardPolledTransfer(one, NULL, 0, c);
		cardPause();
	}
	cardPolledTransfer(one | CARD_BLK_SIZE(7), NULL, 0, c);

	for (u32 b = 0; b < 4; b++) {
		u32* to = secure + b * 0x400;
		command(CARD_CMD_SECURE_READ, c, 4 + b);
		if (small) {
			cardPolledTransfer(read, NULL, 0, c);
			cardPause();
			for (int i = 0; i < 8; i++) cardPolledTransfer(read | CARD_BLK_SIZE(1), to + i * 0x80, 0x200 / 4, c);
		} else {
			cardPolledTransfer(read | CARD_BLK_SIZE(4) | CARD_SEC_LARGE, to, 0x1000 / 4, c);
		}
	}

	command(CARD_CMD_DATA_MODE, c, 0);
	if (small) {
		cardPolledTransfer(one, NULL, 0, c);
		cardPause();
	}
	cardPolledTransfer(one, NULL, 0, c);
	secureAt = 0x4000;
	if (dsi) {		/* (what is still locked in it is another lock, the same as in a file) */
		secureAt = (own[H_HALF] >> 16) * 0x80000 + 0x3000;
		return;
	}

	/* its first 2 KB are locked once more; behind that lock they begin with 'encryObj', and the console puts E7FFDEFF there */
	if (own[H_ARM9_FROM] != 0x4000 || secure[0] || secure[1]) {
		keySet(keyTable[0], 2);
		keyDown(secure);
		keySet(keyTable[0], 3);
		for (int i = 0; i < 0x200; i += 2) keyDown(secure + i);
	}
	const bool whole = secure[0] == 0x72636E65 && secure[1] == 0x6A624F79;
	for (int i = 0; i < (whole ? 2 : 0x200); i++) secure[i] = 0xE7FFDEFF;	/* a wrong area is destroyed, as by the console itself */
}

static void readCard(u32 from, u32* to, u32 bytes) {
	for (; bytes; from += 0x200, to += 0x80, bytes -= 0x200) {
		if (from - secureAt < 0x4000) memcpy(to, (u8*)secure + (from - secureAt), 0x200);
		else cardParamCommand(CARD_CMD_DATA_READ, from, (own[H_DATA_MODE] & ~CARD_BLK_SIZE(7)) | CARD_ACTIVATE | CARD_nRESET | CARD_BLK_SIZE(1), to, 0x200 / 4);
	}
}

/* a part of the card behind what the file has already; returns where in the file it begins, 0: not written */
static u32 part(FILE* f, u32 from, u32 bytes) {
	const u32 at = ftell(f), off = from & 0x1FF;
	from -= off;
	for (bytes = (bytes + off + 0x1FF) & ~0x1FF; bytes;) {
		const u32 n = bytes < PIECE ? bytes : PIECE;
		readCard(from, piece, n);
		if (fwrite(piece, 1, n, f) != n) return 0;
		from += n;
		bytes -= n;
	}
	return at + off;
}

/* the same card as the last time, with the half that is wanted now? */
static bool standsThere(u32 chip, bool dsi, const char* other) {
	FILE* f = fopen(SLOT1_FILE, "r+b");
	if (!f) return false;
	Slot1Mark m = {0};
	bool same = fseek(f, SLOT1_MARK, SEEK_SET) == 0 && fread(&m, 1, sizeof(m), f) == sizeof(m)
		&& m.magic == SLOT1_MAGIC && m.format == SLOT1_FORMAT && m.chipId == chip && m.dsi >= dsi && m.bytes
		&& fseek(f, SLOT1_HEADER, SEEK_SET) == 0 && fread(piece, 1, 0x1000, f) == 0x1000 && memcmp(piece, own, 0x1000) == 0
		&& fseek(f, 0, SEEK_END) == 0 && (u32)ftell(f) == m.bytes
		&& fseek(f, SLOT1_OTHER, SEEK_SET) == 0 && fread(piece, 1, SLOT1_NAMED, f) == SLOT1_NAMED;
	if (same && strncmp((char*)piece, other, SLOT1_NAMED) != 0) {
		strncpy((char*)piece, other, SLOT1_NAMED);
		same = fseek(f, SLOT1_OTHER, SEEK_SET) == 0 && fwrite(piece, 1, SLOT1_NAMED, f) == SLOT1_NAMED;
	}
	fclose(f);
	return same;
}

int slot1Take(bool dsi, const char* other) {
	u32 chip = 0;
	if (!keyTables()) return SLOT1_NO_KEYS;
	int why = cardAnew();
	if (why == SLOT1_OK) why = cardHeader(&chip);
	if (why != SLOT1_OK) return why;
	dsi = dsi && (((u8*)own)[0x12] & BIT(1)) && own[H_HALF] >> 16 && isDSiMode();
	if (standsThere(chip, dsi, other)) {
		cardOpen(dsi);
		return SLOT1_OK;
	}

	cardOpen(false);
	if (own[H_ICON]) {
		readCard(own[H_ICON] & ~0x1FF, piece, 0x600);
		waitSceneIcon(own, (u8*)piece + (own[H_ICON] & 0x1FF));
	}
	remove(SLOT1_FILE);		/* (written over, the other card's would stay listed on clusters that are free from now on, for as long as this takes) */
	FILE* f = fopen(SLOT1_FILE, "wb");
	if (!f) return SLOT1_FILE_FAILED;
	Slot1Mark mark = {SLOT1_MAGIC, SLOT1_FORMAT, chip, 0, dsi};
	memset(piece, 0, 0x4000);
	memcpy((u8*)piece + SLOT1_MARK, &mark, sizeof(mark));
	memcpy((u8*)piece + SLOT1_HEADER, own, 0x1000);
	strncpy((char*)piece + SLOT1_OTHER, other, SLOT1_NAMED);
	bool good = fwrite(piece, 1, 0x4000, f) == 0x4000;

	static u32 there[0x1000 / 4];		/* the header with the places in the file */
	memcpy(there, own, sizeof(there));
	good = good && (there[H_ARM9_FROM] = part(f, own[H_ARM9_FROM], own[H_ARM9_SIZE] + 12));	/* (12: the linker's mark behind the program) */
	good = good && (there[H_ARM7_FROM] = part(f, own[H_ARM7_FROM], own[H_ARM7_SIZE]));
	if (good && own[H_ICON]) good = (there[H_ICON] = part(f, own[H_ICON], 0x23C0)) != 0;
	if (dsi) {
		good = good && cardAnew() == SLOT1_OK;
		if (good) cardOpen(true);
		good = good && (there[H_ARM9I_FROM] = part(f, own[H_ARM9I_FROM], own[H_ARM9I_SIZE]));
		good = good && (there[H_ARM7I_FROM] = part(f, own[H_ARM7I_FROM], own[H_ARM7I_SIZE]));
		for (int k = H_CRYPT1; k <= H_CRYPT2; k += H_CRYPT2 - H_CRYPT1) {	/* the locked places are whole parts, or their beginnings */
			for (int p = H_ARM9_FROM; p; p = p == H_ARM9_FROM ? H_ARM7_FROM : p == H_ARM7_FROM ? H_ARM9I_FROM : p == H_ARM9I_FROM ? H_ARM7I_FROM : 0) {
				if (own[k] && own[k] == own[p]) there[k] = there[p];
			}
		}
	}
	mark.bytes = ftell(f);
	memset(there + H_FILES, 0, 0x20);		/* (its files and overlays are only on the card) */
	there[H_BYTES] = mark.bytes;
	there[H_SUM] = (u16)there[H_SUM] | (u32)swiCRC16(0xFFFF, there, 0x15E) << 16;
	good = good && fseek(f, 0, SEEK_SET) == 0 && fwrite(there, 1, sizeof(there), f) == sizeof(there);
	good = good && fseek(f, SLOT1_MARK, SEEK_SET) == 0 && fwrite(&mark, 1, sizeof(mark), f) == sizeof(mark);
	return firmClose(f, SLOT1_FILE) == 0 && good ? SLOT1_OK : SLOT1_FILE_FAILED;
}
