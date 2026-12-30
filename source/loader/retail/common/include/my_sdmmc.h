#ifndef SDMMC_H
#define SDMMC_H

#ifndef _NO_SDMMC
/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * Copyright (c) 2014-2015, Normmatt
 *
 * Alternatively, the contents of this file may be used under the terms
 * of the GNU General Public License Version 2, as described below:
 *
 * This file is free software: you may copy, redistribute and/or modify
 * it under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 2 of the License, or (at your
 * option) any later version.
 *
 * This file is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General
 * Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see http://www.gnu.org/licenses/.
 */

#include <stdint.h>
#include <nds/ndstypes.h>

#define SDMMC_BASE                (0x04004800)

#define REG_SDCMD                 (0x00)
#define REG_SDPORTSEL             (0x02)
#define REG_SDCMDARG              (0x04)
#define REG_SDCMDARG0             (0x04)
#define REG_SDCMDARG1             (0x06)
#define REG_SDSTOP                (0x08)
#define REG_SDBLKCOUNT            (0x0a)

#define REG_SDRESP0               (0x0c)
#define REG_SDRESP1               (0x0e)
#define REG_SDRESP2               (0x10)
#define REG_SDRESP3               (0x12)
#define REG_SDRESP4               (0x14)
#define REG_SDRESP5               (0x16)
#define REG_SDRESP6               (0x18)
#define REG_SDRESP7               (0x1a)

#define REG_SDSTATUS0             (0x1c)
#define REG_SDSTATUS1             (0x1e)

#define REG_SDIRMASK0             (0x20)
#define REG_SDIRMASK1             (0x22)
#define REG_SDCLKCTL              (0x24)

#define REG_SDBLKLEN              (0x26)
#define REG_SDOPT                 (0x28)
#define REG_SDFIFO                (0x30)

#define REG_SDDATACTL             (0xd8)
#define REG_SDRESET               (0xe0)
#define REG_SDPROTECTED           (0xf6) //bit 0 determines if sd is protected or not?

#define REG_SDDATACTL32           (0x100)
#define REG_SDBLKLEN32            (0x104)
#define REG_SDBLKCOUNT32          (0x108)
#define REG_SDFIFO32              (0x10C)

#define REG_CLK_AND_WAIT_CTL      (0x138)
#define REG_RESET_SDIO            (0x1e0)

#define TMIO_STAT0_CMDRESPEND     (0x0001)
#define TMIO_STAT0_DATAEND        (0x0004)
#define TMIO_STAT0_CARD_REMOVE    (0x0008)
#define TMIO_STAT0_CARD_INSERT    (0x0010)
#define TMIO_STAT0_SIGSTATE       (0x0020)
#define TMIO_STAT0_WRPROTECT      (0x0080)
#define TMIO_STAT0_CARD_REMOVE_A  (0x0100)
#define TMIO_STAT0_CARD_INSERT_A  (0x0200)
#define TMIO_STAT0_SIGSTATE_A     (0x0400)
#define TMIO_STAT1_CMD_IDX_ERR    (0x0001)
#define TMIO_STAT1_CRCFAIL        (0x0002)
#define TMIO_STAT1_STOPBIT_ERR    (0x0004)
#define TMIO_STAT1_DATATIMEOUT    (0x0008)
#define TMIO_STAT1_RXOVERFLOW     (0x0010)
#define TMIO_STAT1_TXUNDERRUN     (0x0020)
#define TMIO_STAT1_CMDTIMEOUT     (0x0040)
#define TMIO_STAT1_RXRDY          (0x0100)
#define TMIO_STAT1_TXRQ           (0x0200)
#define TMIO_STAT1_ILL_FUNC       (0x2000)
#define TMIO_STAT1_CMD_BUSY       (0x4000)
#define TMIO_STAT1_ILL_ACCESS     (0x8000)

#define TMIO_MASK_ALL             (0x837F031D)

#define TMIO_MASK_GW              (TMIO_STAT1_ILL_ACCESS | TMIO_STAT1_CMDTIMEOUT | TMIO_STAT1_TXUNDERRUN | TMIO_STAT1_RXOVERFLOW | \
                                   TMIO_STAT1_DATATIMEOUT | TMIO_STAT1_STOPBIT_ERR | TMIO_STAT1_CRCFAIL | TMIO_STAT1_CMD_IDX_ERR)

#define TMIO_MASK_READOP          (TMIO_STAT1_RXRDY | TMIO_STAT1_DATAEND)
#define TMIO_MASK_WRITEOP         (TMIO_STAT1_TXRQ | TMIO_STAT1_DATAEND)

/* The engines that stay beside a game and carry its saves, and the stages that bring a game in: a transfer that fails is done again (my_sd.c). */
#if defined(ARM7) && defined(TWOCARD) && !defined(KPR_PART)
#define CARD_AGAIN
#endif
/* How long a transfer may stand without a block that moves, in looks at the controller: some three seconds (a card may be busy with itself for half of one). The
 * controller can stop for ever without a word: with this that is an error like any other, and the transfer is done again. Counted in the finished programs, a
 * look takes 60 to 100 cycles of 33.5 MHz in fast memory and four times as many in main memory, where Home's resident part lies. */
#ifdef KPR_PART
#define CARD_PATIENCE  0x60000
#else
#define CARD_PATIENCE  0x180000
#endif
#define CARD_ANSWER    (CARD_PATIENCE / 6)   /* the same for a command without data: half a second */
#define CARD_STOOD     8                     /* in mmcdevice.error, beside 4: it was that, and no word of the controller's */
/* The card's clock once it is set up. HCLK/2 = 16.76 MHz: every card takes 25, and the console's own programs drive it so. At HCLK/4, which this was
 * (the driver comes from a machine whose HCLK is twice ours), the line alone needs 4,168 of the 33.5 MHz clocks for a sector. The first transfer that breaks
 * off brings HCLK/4 back until the program ends: so this is only for those who do a transfer again. */
#define CARD_CLOCK     0x200
#define CARD_SLOWER(d) (*(vu8*)&(d)->clk = 1)
/* In DSi mode a title may have found the card by itself and given it another address: asked without one there. */
#if defined(KPR_PART) || (defined(CARD_AGAIN) && (defined(TWLSDK) || !defined(HOME_GUEST)))
#define CARD_BY_BLOCKLEN
#define CARD_ASKS      50                    /* times 128 questions, half a second: so long a card may be busy after a write that broke off; it does not hear this question then */
#else
#define CARD_ASKS      200                   /* the same: here it answers, and sooner */
#endif

#ifdef __cplusplus
extern "C" {
#endif

	typedef struct mmcdevice {
		u8* rData;
		const u8* tData;
		u32 size;
        u32 startOffset;
        u32 endOffset;        
		u32 error;
		u16 stat0;
		u16 stat1;
		u32 ret[4];
		u32 initarg;
		u32 isSDHC;
		u32 clk;
		u32 SDOPT;
		u32 devicenumber;
		u32 total_size; //size in sectors of the device
		u32 res;
	} mmcdevice;

	void sdmmc_set_ndma_slot(int slot);
	void sdmmc_lock_ndma_slot(void);

	void sdmmc_init();
	int my_sdmmc_sdcard_readsector(u32 sector_no, u8 *out, u32 startOffset, u32 endOffset);
	int my_sdmmc_sdcard_readsectors(u32 sector_no, u32 numsectors, u8 *out);
	int sdmmc_sdcard_writesector(u32 sector_no, const u8 *in);
	int my_sdmmc_sdcard_writesectors(u32 sector_no, u32 numsectors, const u8 *in);

	int my_sdmmc_nand_readsectors(u32 sector_no, u32 numsectors, u8 *out);
	int my_sdmmc_nand_writesectors(u32 sector_no, u32 numsectors, const u8 *in);
    
    // ndmaSlot needs to be valid
    int my_sdmmc_sdcard_readsectors_nonblocking(u32 sector_no, u32 numsectors, u8 *out);
    bool my_sdmmc_sdcard_check_command(int cmd);
    void my_sdmmc_picture(void);     // once a picture, while such a transfer is under way beside the game

	int my_sdmmc_get_cid(bool isNand, u32 *info);

	mmcdevice *getMMCDevice(int drive);

	int Nand_Init();
	int SD_Init();

#ifdef __cplusplus
};
#endif

//---------------------------------------------------------------------------------
static inline u16 sdmmc_read16(u16 reg) {
//---------------------------------------------------------------------------------
	return *(volatile u16*)(SDMMC_BASE + reg);
}

//---------------------------------------------------------------------------------
static inline void sdmmc_write16(u16 reg, u16 val) {
//---------------------------------------------------------------------------------
	*(volatile u16*)(SDMMC_BASE + reg) = val;
}

//---------------------------------------------------------------------------------
static inline u32 sdmmc_read32(u16 reg) {
//---------------------------------------------------------------------------------
	return *(volatile u32*)(SDMMC_BASE + reg);
}

//---------------------------------------------------------------------------------
static inline void sdmmc_write32(u16 reg, u32 val) {
//---------------------------------------------------------------------------------
	*(volatile u32*)(SDMMC_BASE + reg) = val;
}

//---------------------------------------------------------------------------------
static inline void sdmmc_mask16(u16 reg, const u16 clear, const u16 set) {
//---------------------------------------------------------------------------------
	u16 val = sdmmc_read16(reg);
	val &= ~clear;
	val |= set;
	sdmmc_write16(reg, val);
}

//---------------------------------------------------------------------------------
/* Takes flags of the two status words back. A 1 leaves a flag as it is, so only these go: a word that is read, changed and written back also takes an
 * error that came in between, and the transfer it ended is then waited for for ever. */
static inline void sdmmc_ack16(u16 reg, const u16 flags) {
//---------------------------------------------------------------------------------
	sdmmc_write16(reg, (u16)~flags);
}

static inline void setckl(u32 data)
{
	sdmmc_write16(REG_SDCLKCTL, data & 0xFF);
	sdmmc_write16(REG_SDCLKCTL, 1u<<8 | (data & 0x2FF));
}
#endif

#endif // SDMMC_H
