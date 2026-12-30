// The pen in Home: a routine for the SECOND processor (ARM7), though it lies in this program.
//
// The menu's own ARM7 program does not run during Home; the loader's service loop does, and it calls one lent routine
// each round (header.pen7, homeGuestAbi.h section 2). This one asks the touch chip once a picture and leaves one word
// in the keys' line (HomeGuestKeys.pen), which touchRead() in hgService.c makes into a place on the screen.
//
// It runs from the image, which is summed and must stay as it is: no variable of its own, nothing written here. The
// little it has to remember is in its word. The bus is the paused game's: it is used only while no transfer is open,
// each is finished before the return, every wait has an end, and the register and the chip's page go back.
//
// The chip has two faces, and the paused program has chosen one. The DSi's has registers: page 3 is written and read
// back, then another. For the older face these bytes have no start bit and do nothing.
#include <stdint.h>
#include "homeGuestAbi.h"
#include "hgVoice7.h"

#define REG16(a)   (*(volatile uint16_t *)(a))
#define SPICNT     REG16(0x040001C0u)
#define SPIDATA    REG16(0x040001C2u)
#define VCOUNT     REG16(0x04000006u)
#define PEN        (*(volatile uint32_t *)HGA_PEN7)   /* the one word it reads and writes outside the bus (guest_image_check.py ALLOW) */
#define PEN_LINE   128u                /* well before the vertical blank in which Home looks */
#define BUSY       0x0080u
#define HOLD       0x0800u
#define CHIP       0x8200u             /* on, the touch chip; 4 MHz, the DSi's face */
#define CHIP_OLD   0x8201u             /* 2 MHz, the older face */
#define DEAD       0x10000u            /* the bus did not answer: nothing more is asked in this call */

static __attribute__((noinline)) uint32_t one(uint32_t cnt, uint32_t out)
{
	SPICNT = (uint16_t)cnt;
	SPIDATA = (uint16_t)out;
	for (uint32_t n = 0; n < 256; n++)
		if (!(SPICNT & BUSY)) return SPIDATA & 0xFFu;
	return DEAD;
}

// The DSi's face: r is the register's number, twice, and 1 more to read it. What comes back while the number goes out means
// nothing (the emulator says the last answer again): of that byte only a dead bus counts.
static __attribute__((noinline)) uint32_t reg(uint32_t r, uint32_t out)
{
	const uint32_t dead = one(CHIP | HOLD, r) & DEAD;
	return dead | one(CHIP, out);
}
#define PAGE_WRITE 0u
#define PAGE_READ  1u

static __attribute__((noinline)) uint32_t old(uint32_t command)
{
	one(CHIP_OLD | HOLD, command);
	const uint32_t high = one(CHIP_OLD | HOLD, 0), low = one(CHIP_OLD, 0);
	return (high | low) & DEAD ? DEAD : (high & 0x7Fu) << 5 | low >> 3;
}

// Five readings: without the largest and the smallest, the middle of the other three. DEAD: the bus, or they are far apart.
static __attribute__((noinline)) uint32_t oldPlace(uint32_t command)
{
	uint32_t sum = 0, most = 0, least = 0xFFFFu;
	for (uint32_t i = 0; i < 5; i++) {
		const uint32_t v = old(command);
		if (v & DEAD) return DEAD;
		sum += v;
		if (v > most) most = v;
		if (v < least) least = v;
	}
	return most - least > 96u ? DEAD : ((sum - most - least) * 0x5556u) >> 16;
}

#define DOWN(x, y) (HGA_PEN_DOWN | (y) << 12 | (x))

static __attribute__((noinline)) uint32_t oldPen(void)
{
	if (REG16(0x04000136u) & 0x40u) return 0;             // EXTKEYIN: up
	const uint32_t y = oldPlace(0x91u), x = oldPlace(0xD1u);
	old(0x80u);                                           // as the library leaves it: asleep, and it says again when the pen comes down
	return (x | y) & DEAD || REG16(0x04000136u) & 0x40u ? 0 : DOWN(x, y);
}

static __attribute__((noinline)) uint32_t newPen(void)
{
	reg(PAGE_WRITE, 3);
	if ((reg(9u << 1 | 1u, 0) & (0xC0u | DEAD)) == 0x40u) return 0;
	if (reg(14u << 1 | 1u, 0) & (2u | DEAD)) return 0;
	reg(PAGE_WRITE, 0xFC);
	uint32_t place[2] = { 0, 0 }, all = one(CHIP | HOLD, 1u << 1 | 1u) & DEAD;
	for (uint32_t i = 0; i < 10; i++) {                   // five times x, five times y
		const uint32_t high = one(CHIP | HOLD, 0), low = one(i < 9 ? CHIP | HOLD : CHIP, 0);
		const uint32_t v = high << 8 | low;
		all |= v;                                     // (a dead bus stands in the bits above a place)
		place[i >= 5] += v;
	}
	if (all & ~0xFFFu) return 0;                          // not a place: just landed, just lifted
	return DOWN((place[0] * 0xCCCDu) >> 18, (place[1] * 0xCCCDu) >> 18);
}

__attribute__((used)) void hgPen7(uint32_t unused)
{
	(void)unused;
	hgVoice7();                                            // the one other thing Home has for this processor
	const uint32_t was = PEN, late = (VCOUNT & 0x1FFu) >= PEN_LINE ? HGA_PEN_LATE : 0;
	if (!((was ^ late) & HGA_PEN_LATE)) return;           // this half of the picture has been seen
	if (!late) { PEN = was & ~HGA_PEN_LATE; return; }
	const uint32_t bus = SPICNT;
	uint32_t pen = HGA_PEN_NO_BUS;
	if (!(bus & BUSY) && (bus & 0x8800u) != 0x8800u) {
		const uint32_t page = reg(PAGE_READ, 0);
		reg(PAGE_WRITE, 3);
		const uint32_t three = reg(PAGE_READ, 0);
		reg(PAGE_WRITE, 1);
		const uint32_t first = reg(PAGE_READ, 0);
		// The same answer twice is the older face, whatever it is: what is left of a program's last question.
		const uint32_t faces = three == 3 && first == 1 ? 1 : three != first && (three == 3 || first == 1) ? 2 : 0;
		if ((three | first) & DEAD || faces == 2) pen = HGA_PEN_NO_FACE;    // half an answer: nothing is asked in either
		else pen = faces ? newPen() : oldPen();
		if (faces) reg(PAGE_WRITE, page & 0xFFu);
		SPICNT = (uint16_t)bus;
	}
	PEN = pen | HGA_PEN_LATE | ((was + HGA_PEN_ONE) & HGA_PEN_COUNT);
}
