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

#ifndef _NO_SDMMC
#include <stddef.h> // NULL
#include <string.h>
#include <nds/ndstypes.h>
#include <nds/bios.h>
#include <nds/debug.h>

#include "my_sdmmc.h"
#include "my_disc_io.h"

#define DATA32_SUPPORT


static int ndmaSlot = 4;
static bool ndmaSlotLocked = false;
struct mmcdevice handleNAND;
struct mmcdevice handleSD;

void sdmmc_set_ndma_slot(int slot) {
	if (ndmaSlotLocked) return;
	ndmaSlot = slot;
}

void sdmmc_lock_ndma_slot(void) {
	ndmaSlotLocked = true;
}

mmcdevice *getMMCDevice(int drive)
{
	if(drive==0) return &handleNAND;
	return &handleSD;
}

static int get_error(struct mmcdevice *ctx)
{
	return (int)((ctx->error << 29) >> 31);
}


static void set_target(struct mmcdevice *ctx)
{
	sdmmc_mask16(REG_SDPORTSEL,0x3,(u16)ctx->devicenumber);
	setckl(ctx->clk);
	if(ctx->SDOPT == 0)
	{
		sdmmc_mask16(REG_SDOPT,0,0x8000);
	}
	else
	{
		sdmmc_mask16(REG_SDOPT,0x8000,0);
	}
}

#if defined(HOME_HOP) && !defined(LOADERTYPE0) && !defined(KPR_PART)
/* offLight: a held POWER switches the console off, its screens dark already (cardengine_arm7's homeGuestService.c; 0 in every other program). A card that has
 * not answered for three quarters of a second then does not answer any more (a sound one may be busy for half of one): there is no second try, offNow never returns. */
u16 offLight = 0;
extern void offNow(void) __attribute__((weak));
#define CARD_ENDS() do { if (offLight) offNow(); } while (0)
#define CARD_HASTE(n) (offLight && (n) > CARD_PATIENCE / 4 ? CARD_PATIENCE / 4 : (n))
#else
#define CARD_ENDS()
#define CARD_HASTE(n) (n)
#endif

static void sdmmc_send_command_bounded(struct mmcdevice *ctx, u32 cmd, u32 args, u32 pollBudget)
{
	pollBudget = CARD_HASTE(pollBudget);
	const bool getSDRESP = (cmd << 15) >> 31;
	u16 flags = (cmd << 15) >> 31;
	const bool readdata = cmd & 0x20000;
	const bool writedata = cmd & 0x40000;

	if(readdata || writedata)
	{
		flags |= TMIO_STAT0_DATAEND;
	}

	ctx->error = 0;
	u32 polls = pollBudget * 4;              /* so many looks without a block that moves: it stands still, and that is an error too (here a look is a quarter as long) */
    while (sdmmc_read16(REG_SDSTATUS1) & TMIO_STAT1_CMD_BUSY) {
        if (--polls == 0) { stood: CARD_ENDS(); ctx->error = 4 | CARD_STOOD; return; }
    }
	polls = pollBudget;
	sdmmc_write16(REG_SDIRMASK0,0);
	sdmmc_write16(REG_SDIRMASK1,0);
	sdmmc_write16(REG_SDSTATUS0,0);
	sdmmc_write16(REG_SDSTATUS1,0);
	sdmmc_mask16(REG_SDDATACTL32,0x1800,0x400); // Disable TX32RQ and RX32RDY IRQ. Clear fifo.
	sdmmc_write16(REG_SDCMDARG0,args &0xFFFF);
	sdmmc_write16(REG_SDCMDARG1,args >> 16);
	sdmmc_write16(REG_SDCMD,cmd &0xFFFF);

	u32 size = ctx->size;
	const u16 blkSize = sdmmc_read16(REG_SDBLKLEN32);
	u32 *rDataPtr32 = (u32*)ctx->rData;
	u8  *rDataPtr8  = ctx->rData;
	const u32 *tDataPtr32 = (u32*)ctx->tData;
	const u8  *tDataPtr8  = ctx->tData;

	bool rUseBuf = ( NULL != rDataPtr32 );
	bool tUseBuf = ( NULL != tDataPtr32 );

	u16 status0 = 0;
	while(1)
	{
        if (--polls == 0) goto stood;
		volatile u16 status1 = sdmmc_read16(REG_SDSTATUS1);
#ifdef DATA32_SUPPORT
		volatile u16 ctl32 = sdmmc_read16(REG_SDDATACTL32);
		if((ctl32 & 0x100))
#else
		if((status1 & TMIO_STAT1_RXRDY))
#endif
		{
			if(readdata)
			{
				if(rUseBuf)
				{
					sdmmc_ack16(REG_SDSTATUS1, TMIO_STAT1_RXRDY);
					if(size >= blkSize)
					{
						polls = pollBudget;
						#ifdef KPR_PART
						/* whole sectors only: Home's resident part has no room for the rest (home_keeper.h) */
						for(int i = 0; i < blkSize; i += 4)
						{
							u32 data = sdmmc_read32(REG_SDFIFO32);
							if(!((u32)rDataPtr32 & 3)) { *rDataPtr32++ = data; continue; }
							*rDataPtr8++ = data;
							*rDataPtr8++ = data >> 8;
							*rDataPtr8++ = data >> 16;
							*rDataPtr8++ = data >> 24;
						}
						#elif defined(DATA32_SUPPORT)
                        // skip startOffset bytes at the beggining of the read
                        if(ctx->startOffset>0)
                        {
                            u32 skipped=0;
                            for(u32 skipped = 0; skipped < ctx->startOffset; skipped += 4)
                            {
                                sdmmc_read32(REG_SDFIFO32);
                            }
                            u32 remain = ctx->startOffset-skipped;
                            if(remain>0)
                            {
                                u32 data = sdmmc_read32(REG_SDFIFO32);
                                u8 data8[4];
                                u8* pdata8 = data8;
                                *pdata8++ = data;
    							*pdata8++ = data >> 8;
    							*pdata8++ = data >> 16;
    							*pdata8++ = data >> 24;
    							pdata8 = data8;
                                for (int i=0; i<remain; i++)
                                {
                                    pdata8++;
                                }
                                for (int i=0; i<4-remain; i++)
                                {
                                    *rDataPtr8++ = *pdata8++;
                                }
                            }
                        }
                        // copy data
                        u32 copied = 0;
						if(!((u32)rDataPtr32 & 3))
						{
							for(int i = 0; i < blkSize-ctx->startOffset-ctx->endOffset; i += 4)
							{
								*rDataPtr32++ = sdmmc_read32(REG_SDFIFO32);
								copied+=4;
							}
						}
						else
						{
							for(int i = 0; i < blkSize-ctx->startOffset-ctx->endOffset; i += 4)
							{
								u32 data = sdmmc_read32(REG_SDFIFO32);
								*rDataPtr8++ = data;
								*rDataPtr8++ = data >> 8;
								*rDataPtr8++ = data >> 16;
								*rDataPtr8++ = data >> 24;
								copied+=4;
							}
						}
                        // skip endOffset bytes at the end of the read
                        if(ctx->endOffset>0)
                        {
                          u32 remain = blkSize-ctx->startOffset-ctx->endOffset-copied;
                          if(remain)
                          {
                                u32 data = sdmmc_read32(REG_SDFIFO32);
                                u8 data8[4];
                                u8* pdata8 = data8;
                                *pdata8++ = data;
                                *pdata8++ = data >> 8;
                                *pdata8++ = data >> 16;
                                *pdata8++ = data >> 24;
                                pdata8 = data8;
                                for (int i=0; i<remain; i++)
                                {
                                    *rDataPtr8++ = *pdata8++;
                                }
                          }
                          for(u32 skipped=4-remain; skipped < ctx->endOffset; skipped += 4)
                          {
                              sdmmc_read32(REG_SDFIFO32);
                          }
                        }
						#else
                        // startOffset & endOffset NOT IMPLEMENTED in DATA16 mode
                        // copy data : this code seems wrong
						if(!((u32)rDataPtr16 & 1))
						{
							for(u32 i = 0; i < blkSize; i += 4)
							{
								*rDataPtr16++ = sdmmc_read16(REG_SDFIFO);
							}
						}
						else
						{
							for(u32 i = 0; i < blkSize; i += 4)
							{
								u16 data = sdmmc_read16(REG_SDFIFO);
								*rDataPtr8++ = data;
								*rDataPtr8++ = data >> 8;
							}
						}
						#endif
						size -= blkSize;
					}
				}

				sdmmc_mask16(REG_SDDATACTL32, 0x800, 0);
			}
		}
#ifdef DATA32_SUPPORT
		if(!(ctl32 & 0x200))
#else
		if((status1 & TMIO_STAT1_TXRQ))
#endif
		{
			if(writedata)
			{
				if(tUseBuf)
				{
					sdmmc_ack16(REG_SDSTATUS1, TMIO_STAT1_TXRQ);
					if(size >= blkSize)
					{
						polls = pollBudget;
						#ifdef DATA32_SUPPORT
						if(!((u32)tDataPtr32 & 3))
						{
							for(u32 i = 0; i < blkSize; i += 4)
							{
								sdmmc_write32(REG_SDFIFO32, *tDataPtr32++);
							}
						}
						else
						{
							for(u32 i = 0; i < blkSize; i += 4)
							{
								u32 data = *tDataPtr8++;
								data |= (u32)*tDataPtr8++ << 8;
								data |= (u32)*tDataPtr8++ << 16;
								data |= (u32)*tDataPtr8++ << 24;
								sdmmc_write32(REG_SDFIFO32, data);
							}
						}
						#else
						if(!((u32)tDataPtr16 & 1))
						{
							for(u32 i = 0; i < blkSize; i += 2)
							{
								sdmmc_write16(REG_SDFIFO, *tDataPtr16++);
							}
						}
						else
						{
							for(u32 i = 0; i < blkSize; i += 2)
							{
								u16 data = *tDataPtr8++;
								data |= (u16)(*tDataPtr8++ << 8);
								sdmmc_write16(REG_SDFIFO, data);
							}
						}
						#endif
						size -= blkSize;
					}
				}

				sdmmc_mask16(REG_SDDATACTL32, 0x1000, 0);
			}
		}
		if(status1 & TMIO_MASK_GW)
		{
			ctx->error |= 4;
			break;
		}

		if(!(status1 & TMIO_STAT1_CMD_BUSY))
		{
			status0 = sdmmc_read16(REG_SDSTATUS0);
			if(sdmmc_read16(REG_SDSTATUS0) & TMIO_STAT0_CMDRESPEND)
			{
				ctx->error |= 0x1;
			}
			if(status0 & TMIO_STAT0_DATAEND)
			{
				ctx->error |= 0x2;
			}

			if((status0 & flags) == flags)
				break;
		}
	}
	ctx->stat0 = sdmmc_read16(REG_SDSTATUS0);
	ctx->stat1 = sdmmc_read16(REG_SDSTATUS1);
	sdmmc_write16(REG_SDSTATUS0,0);
	sdmmc_write16(REG_SDSTATUS1,0);

	if(getSDRESP != 0)
	{
		ctx->ret[0] = (u32)(sdmmc_read16(REG_SDRESP0) | (sdmmc_read16(REG_SDRESP1) << 16));
		ctx->ret[1] = (u32)(sdmmc_read16(REG_SDRESP2) | (sdmmc_read16(REG_SDRESP3) << 16));
		ctx->ret[2] = (u32)(sdmmc_read16(REG_SDRESP4) | (sdmmc_read16(REG_SDRESP5) << 16));
		ctx->ret[3] = (u32)(sdmmc_read16(REG_SDRESP6) | (sdmmc_read16(REG_SDRESP7) << 16));
	}
}

#if defined(HOME_HOP) && !defined(LOADERTYPE0)
/* 0: a game's reading waits as it always has. A hop (home_hop.h) sets it for each of its own transfers: with the card pulled out it must end. */
u32 hopSdBudget = 0;
#else
#define hopSdBudget 0
#endif
static void sdmmc_send_command(struct mmcdevice *ctx, u32 cmd, u32 args) {
    sdmmc_send_command_bounded(ctx, cmd, args, hopSdBudget ? hopSdBudget : CARD_PATIENCE);      /* (a hop sets its own, shorter: with the card pulled out it must end soon) */
}

static u32 ndmaPolls;                        /* CARD_PATIENCE where nobody sees the blocks move: so many looks for the whole transfer */
#ifdef CARD_AGAIN
/* Beside a game it is looked at only when the game asks, once a millisecond or once a picture: there the pictures are counted too, and it has three seconds
 * again (and one more for each megabyte). Never 0: only a look ends it. */
void my_sdmmc_picture(void) {
	const u32 share = CARD_PATIENCE / 180;
	ndmaPolls = ndmaPolls > share ? ndmaPolls - share : 1;
}
#endif
#define NDMA_CHANNEL ((vu32*)(0x4004104 + 0x1C * ndmaSlot))

static void sdmmc_send_command_nonblocking_ndma(struct mmcdevice *ctx, u32 cmd, u32 args)
{
	*((vu32*)0x4004100) = 0x80020000; //use round robin arbitration method;

	vu32* const channel = NDMA_CHANNEL;
	channel[0] = 0x0400490C;
	channel[1] = (u32)ctx->rData;
	channel[2] = ctx->size / 4;              // in words: after the last one the channel ends by itself (without its interrupt)
	channel[3] = 0x80;
	channel[4] = 0x10;
	channel[6] = 0x88064000;

	ctx->error = 0;
	u32 polls = CARD_PATIENCE + ctx->size / 2;
	while((sdmmc_read16(REG_SDSTATUS1) & TMIO_STAT1_CMD_BUSY) && polls > 1) polls--; //mmc working?
	ndmaPolls = polls;                       /* (at 1 the next look ends it) */
	sdmmc_write16(REG_SDIRMASK0,0);
	sdmmc_write16(REG_SDIRMASK1,0);
	sdmmc_write16(REG_SDSTATUS0,0);
	sdmmc_write16(REG_SDSTATUS1,0);
	sdmmc_mask16(REG_SDDATACTL32,0x1800,0x400); // Disable TX32RQ and RX32RDY IRQ. Clear fifo.
	sdmmc_write16(REG_SDCMDARG0,args &0xFFFF);
	sdmmc_write16(REG_SDCMDARG1,args >> 16);
	sdmmc_write16(REG_SDCMD,cmd &0xFFFF);
	/* Whether it has begun, is under way or has come to its end is seen by sdmmc_check_command_ndma. */
}

/* return true if the command is completed and false if it is still ongoing */
static bool sdmmc_check_command_ndma(struct mmcdevice *ctx, u32 cmd)
{
	const bool getSDRESP = (cmd << 15) >> 31;
    u16 flags = (cmd << 15) >> 31;
	const bool readdata = cmd & 0x20000;
	const bool writedata = cmd & 0x40000;

	if(readdata || writedata)
	{
		flags |= TMIO_STAT0_DATAEND;
	}

    const u16 status1 = sdmmc_read16(REG_SDSTATUS1);

    if(status1 & TMIO_MASK_GW)
	{
		ctx->error |= 4;
	}
	else if((status1 & TMIO_STAT1_CMD_BUSY) || (sdmmc_read16(REG_SDSTATUS0) & flags) != flags)
	{
		if(--ndmaPolls) return false;       // (counted only while it is not done: a game may look at it long after it was)
		CARD_ENDS();
		ctx->error |= 4 | CARD_STOOD;
	}

	ctx->stat0 = sdmmc_read16(REG_SDSTATUS0);
	ctx->stat1 = sdmmc_read16(REG_SDSTATUS1);
	sdmmc_write16(REG_SDSTATUS0,0);
	sdmmc_write16(REG_SDSTATUS1,0);

	if(getSDRESP != 0)
	{
		ctx->ret[0] = (u32)(sdmmc_read16(REG_SDRESP0) | (sdmmc_read16(REG_SDRESP1) << 16));
		ctx->ret[1] = (u32)(sdmmc_read16(REG_SDRESP2) | (sdmmc_read16(REG_SDRESP3) << 16));
		ctx->ret[2] = (u32)(sdmmc_read16(REG_SDRESP4) | (sdmmc_read16(REG_SDRESP5) << 16));
		ctx->ret[3] = (u32)(sdmmc_read16(REG_SDRESP6) | (sdmmc_read16(REG_SDRESP7) << 16));
	}
	/* The controller is done when the card is, the channel when it has brought the last word: that is waited for, some hundred cycles. (After an error it
	 * never is.) */
	vu32* const channel = NDMA_CHANNEL;
	for(u32 n = 0; (channel[6] & BIT(31)) && n < 4096; n++);
	channel[6] = 0x48064000;
	return true;
}

int my_sdmmc_sdcard_writesectors(u32 sector_no, u32 numsectors, const u8 *in)
{
	if(handleSD.isSDHC == 0) sector_no <<= 9;
	set_target(&handleSD);
	sdmmc_write16(REG_SDSTOP,0x100);
#ifdef DATA32_SUPPORT
	sdmmc_write16(REG_SDBLKCOUNT32,numsectors);
	sdmmc_write16(REG_SDBLKLEN32,0x200);
#endif
	sdmmc_write16(REG_SDBLKCOUNT,numsectors);
	handleSD.tData = in;
	handleSD.size = numsectors << 9;
    handleSD.startOffset = 0;
    handleSD.endOffset = 0;
	// if (((u32)in % 4) != 0 || ndmaSlot < 0 || ndmaSlot > 3) {
		sdmmc_send_command(&handleSD,0x52C19,sector_no);
	/* } else { // Large writes cause a softlock?
        //nocashMessage("my_sdmmc_sdcard_writesectors");
        sdmmc_send_command_nonblocking_ndma(&handleSD,0x52C19,sector_no);
        //nocashMessage("command sent");
        while(!sdmmc_check_command_ndma(&handleSD,0x52C19)) {}
        //nocashMessage("command checked");
	} */
	return get_error(&handleSD);
}

#if !defined(LOADERTYPE0) || defined(CARD_AGAIN)
static u32 said;                             /* all that the card has answered to the questions here (home_sdmmc_lost) */
/* Home-only bounded calls; ordinary game SD command timing is unchanged. */
int home_sdmmc_ready(void) {
    set_target(&handleSD);
#ifdef CARD_BY_BLOCKLEN
    /* A title that has found the card by itself has given it another address, which only its own driver knows.
     * SET_BLOCKLEN needs none and is answered with the same status; what the first answer says of a command before it is not ours. */
    sdmmc_send_command_bounded(&handleSD, 0x10410, 512, CARD_ANSWER);
    said |= handleSD.ret[0];
#endif
    for (unsigned attempt = 0; attempt < 128; ++attempt) {
#ifdef CARD_BY_BLOCKLEN
        sdmmc_send_command_bounded(&handleSD, 0x10410, 512, CARD_ANSWER);
#else
        sdmmc_send_command_bounded(&handleSD, 0x1040D, handleSD.initarg << 16, CARD_ANSWER);
#endif
        if (get_error(&handleSD)) {
#ifdef CARD_BY_BLOCKLEN
            if (!(handleSD.error & CARD_STOOD) && (sdmmc_read16(REG_SDSTATUS0) & TMIO_STAT0_SIGSTATE)) continue;    // (it is in the slot: busy, it does not hear SET_BLOCKLEN)
#endif
            return 0;
        }
        const u32 status = handleSD.ret[0];
        said |= status;
        /* Native R1: errors/locked, READY_FOR_DATA and TRAN state. Definitions
         * cross-checked with Linux include/linux/mmc/mmc.h, mmc_ready_for_data. */
        if (status & 0xFFFFA000u) return 0;
        if ((status & 0x1F00u) == 0x0900u) return 1;
    }
    return 0;
}
#if defined(KPR_PART) || defined(CARD_AGAIN)
/* The card may be busy with the blocks it has: half a second for it. */
int home_sdmmc_wait(void) {
    for (int asked = 0; asked < CARD_ASKS; asked++) {
        if (home_sdmmc_ready()) return 1;
        if (handleSD.error & CARD_STOOD) break;
    }
    return 0;
}
/* A transfer that broke off leaves the card sending: until it is stopped it takes no other command, and no second try can succeed. (A card that
 * is not sending does not answer this one; the questions behind it clear that away.) The controller ends by itself at an error and does not
 * stop the card. It is set back first, every time: one that stood still hears nothing until then, and one that ended may keep a block of the
 * broken transfer in its two stores, with which the next one would begin (all of it one block late, with nothing wrong to be seen). */
void home_sdmmc_stop(void) {
    CARD_SLOWER(&handleSD);
    sdmmc_mask16(REG_SDRESET, 1, 0);
    sdmmc_mask16(REG_SDRESET, 0, 1);
    set_target(&handleSD);
    sdmmc_send_command_bounded(&handleSD, 0x1050C, 0, CARD_ANSWER);
    (void)home_sdmmc_ready();
}
/* Did the card keep what was written? Not if it says so itself, once: in its answer to the stop command the controller sent at the end (read from
 * the controller: the transfer may have been the engine's, whose notes are elsewhere), or to a later one, up to the one that says it is done with
 * it all: the controller may report the end while the card is still busy. Nor if it does not get done. "Out of range" (bit 31) is no such word: a
 * card may say that of its last sectors though all is well, and what does lie behind its end it does not take. */
int home_sdmmc_lost(void) {
    said = sdmmc_read16(REG_SDRESP0) | (u32)sdmmc_read16(REG_SDRESP1) << 16;
    return !home_sdmmc_wait() || (said & 0x44388000u);
}
#endif
#if !defined(TWLSDK) && !defined(LOADERTYPE0)	/* the visit records are the DS engines' own: nobody asks for them in a DSi-mode engine */
/* One sector of Home's records, read (0x33C12) or written (0x52C19); if that breaks off, once more. */
int home_sdmmc_record(u32 cmd, u32 sector, u8 *data) {
    for (int tries = 2; tries; tries--) {
        if (home_sdmmc_wait()) {             // (as patient as every other question here: one refused in the middle of Home's settings showed the whole visit in another theme)
            sdmmc_write16(REG_SDSTOP, 0x100);
#ifdef DATA32_SUPPORT
            sdmmc_write16(REG_SDBLKCOUNT32, 1);
            sdmmc_write16(REG_SDBLKLEN32, 0x200);
#endif
            sdmmc_write16(REG_SDBLKCOUNT, 1);
            handleSD.rData = data; handleSD.tData = data; handleSD.size = 512;
            handleSD.startOffset = 0; handleSD.endOffset = 0;
            sdmmc_send_command(&handleSD, cmd, handleSD.isSDHC ? sector : sector << 9);
            if (!get_error(&handleSD) && (cmd != 0x52C19 || !home_sdmmc_lost())) return 1;
        }
        home_sdmmc_stop();
    }
    return 0;
}
#endif

#endif /* !LOADERTYPE0 || CARD_AGAIN */

int my_sdmmc_sdcard_readsector(u32 sector_no, u8 *out, u32 startOffset, u32 endOffset)
{
	if(handleSD.isSDHC == 0) sector_no <<= 9;
	set_target(&handleSD);
	sdmmc_write16(REG_SDSTOP,0x100);
#ifdef DATA32_SUPPORT
	sdmmc_write16(REG_SDBLKCOUNT32,1);
	sdmmc_write16(REG_SDBLKLEN32,0x200);
#endif
	sdmmc_write16(REG_SDBLKCOUNT,1);
	handleSD.rData = out;
	handleSD.size = 1 << 9;
    handleSD.startOffset = startOffset;
    handleSD.endOffset = endOffset;
	sdmmc_send_command(&handleSD,0x33C12,sector_no);
	return get_error(&handleSD);
}

int my_sdmmc_sdcard_readsectors(u32 sector_no, u32 numsectors, u8 *out)
{
	if(handleSD.isSDHC == 0) sector_no <<= 9;
	set_target(&handleSD);
	sdmmc_write16(REG_SDSTOP,0x100);
#ifdef DATA32_SUPPORT
	sdmmc_write16(REG_SDBLKCOUNT32,numsectors);
	sdmmc_write16(REG_SDBLKLEN32,0x200);
#endif
	sdmmc_write16(REG_SDBLKCOUNT,numsectors);
	handleSD.rData = out;
	handleSD.size = numsectors << 9;
    handleSD.startOffset = 0;
    handleSD.endOffset = 0;
	if (((u32)out % 4) != 0 || ndmaSlot < 0 || ndmaSlot > 3) {
		sdmmc_send_command(&handleSD,0x33C12,sector_no);
	} else {
        //nocashMessage("my_sdmmc_sdcard_readsectors");
        sdmmc_send_command_nonblocking_ndma(&handleSD,0x33C12,sector_no);
        //nocashMessage("command sent");
        while(!sdmmc_check_command_ndma(&handleSD,0x33C12)) {}
        //nocashMessage("command checked");
	}
	return get_error(&handleSD);
}

bool my_sdmmc_sdcard_check_command(int cmd)
{
    return sdmmc_check_command_ndma(&handleSD,cmd);
}

int my_sdmmc_sdcard_readsectors_nonblocking(u32 sector_no, u32 numsectors, u8 *out)
{
	if(handleSD.isSDHC == 0) sector_no <<= 9;
	set_target(&handleSD);
	sdmmc_write16(REG_SDSTOP,0x100);
#ifdef DATA32_SUPPORT
	sdmmc_write16(REG_SDBLKCOUNT32,numsectors);
	sdmmc_write16(REG_SDBLKLEN32,0x200);
#endif
	sdmmc_write16(REG_SDBLKCOUNT,numsectors);
	handleSD.rData = out;
	handleSD.size = numsectors << 9;
    handleSD.startOffset = 0;
    handleSD.endOffset = 0;
	if (((u32)out % 4) != 0 || ndmaSlot < 0 || ndmaSlot > 3) {
        // ndmaSlot needs to be valid
        return -1;
	} else {
        //nocashMessage("my_sdmmc_sdcard_readsectors");
        sdmmc_send_command_nonblocking_ndma(&handleSD,0x33C12,sector_no);
        //nocashMessage("command sent");
        /*while(!sdmmc_check_command_ndma(&handleSD,0x33C12)) {}
        nocashMessage("command checked");*/
	}
	return 0x33C12;
}

static u32 sdmmc_calc_size(u8* csd, int type)
{
  u32 result = 0;
  if(type == -1) type = csd[14] >> 6;
  switch(type)
  {
    case 0:
      {
        u32 block_len=csd[9]&0xf;
        block_len=1u<<block_len;
        u32 mult=( u32)((csd[4]>>7)|((csd[5]&3)<<1));
        mult=1u<<(mult+2);
        result=csd[8]&3;
        result=(result<<8)|csd[7];
        result=(result<<2)|(csd[6]>>6);
        result=(result+1)*mult*block_len/512;
      }
      break;
    case 1:
      result=csd[7]&0x3f;
      result=(result<<8)|csd[6];
      result=(result<<8)|csd[5];
      result=(result+1)*1024;
      break;
    default:
      break; //Do nothing otherwise FIXME perhaps return some error?
  }
  return result;
}

void sdmmc_init(void)
{
	//SD
	handleSD.isSDHC = 0;
	handleSD.SDOPT = 0;
	handleSD.res = 0;
	handleSD.initarg = 0;
	handleSD.clk = 0x20; // 523.655968 KHz
	handleSD.devicenumber = 0;

    *(vu16*)(SDMMC_BASE + REG_SDDATACTL32) &= 0xF7FFu;
    *(vu16*)(SDMMC_BASE + REG_SDDATACTL32) &= 0xEFFFu;
#ifdef DATA32_SUPPORT
    *(vu16*)(SDMMC_BASE + REG_SDDATACTL32) |= 0x402u;
#else
    *(vu16*)(SDMMC_BASE + REG_SDDATACTL32) |= 0x402u;
#endif
    *(vu16*)(SDMMC_BASE + REG_SDDATACTL) = (*(vu16*)(SDMMC_BASE + REG_SDDATACTL) & 0xFFDD) | 2;
#ifdef DATA32_SUPPORT
    *(vu16*)(SDMMC_BASE + REG_SDDATACTL32) &= 0xFFFFu;
    *(vu16*)(SDMMC_BASE + REG_SDDATACTL) &= 0xFFDFu;
    *(vu16*)(SDMMC_BASE + REG_SDBLKLEN32) = 512;
#else
    *(vu16*)(SDMMC_BASE + REG_SDDATACTL32) &= 0xFFFDu;
    *(vu16*)(SDMMC_BASE + REG_SDDATACTL) &= 0xFFDDu;
    *(vu16*)(SDMMC_BASE + REG_SDBLKLEN32) = 0;
#endif
    *(vu16*)(SDMMC_BASE + REG_SDBLKCOUNT32) = 1;
    *(vu16*)(SDMMC_BASE + REG_SDRESET) &= 0xFFFEu;
    *(vu16*)(SDMMC_BASE + REG_SDRESET) |= 1u;
    *(vu16*)(SDMMC_BASE + REG_SDIRMASK0) |= TMIO_MASK_ALL;
    *(vu16*)(SDMMC_BASE + REG_SDIRMASK1) |= TMIO_MASK_ALL>>16;
    *(vu16*)(SDMMC_BASE + 0x0fc) |= 0xDBu; //SDCTL_RESERVED7
    *(vu16*)(SDMMC_BASE + 0x0fe) |= 0xDBu; //SDCTL_RESERVED8
    *(vu16*)(SDMMC_BASE + REG_SDPORTSEL) &= 0xFFFCu;
#ifdef DATA32_SUPPORT
    *(vu16*)(SDMMC_BASE + REG_SDCLKCTL) = 0x20;
    *(vu16*)(SDMMC_BASE + REG_SDOPT) = 0x40EE;
#else
    *(vu16*)(SDMMC_BASE + REG_SDCLKCTL) = 0x40; //Nintendo sets this to 0x20
    *(vu16*)(SDMMC_BASE + REG_SDOPT) = 0x40EB; //Nintendo sets this to 0x40EE
#endif
    *(vu16*)(SDMMC_BASE + REG_SDPORTSEL) &= 0xFFFCu;
    *(vu16*)(SDMMC_BASE + REG_SDBLKLEN) = 512;
    *(vu16*)(SDMMC_BASE + REG_SDSTOP) = 0;
}

int SD_Init(void)
{
	// We need to send at least 74 clock pulses.
	set_target(&handleSD);
	swiDelay(0x1980); // ~75-76 clocks

    // card reset
    sdmmc_send_command(&handleSD,0,0);

    // CMD8 0x1AA
    sdmmc_send_command(&handleSD,0x10408,0x1AA);
    u32 temp = (handleSD.error & 0x1) << 0x1E;

    u32 temp2 = 0;
    do {
        do {
            // CMD55
            sdmmc_send_command(&handleSD,0x10437,handleSD.initarg << 0x10);
            // ACMD41
            sdmmc_send_command(&handleSD,0x10769,0x00FF8000 | temp);
            temp2 = 1;
        } while ( !(handleSD.error & 1) );

    } while((handleSD.ret[0] & 0x80000000) == 0);

    if(!((handleSD.ret[0] >> 30) & 1) || !temp)
        temp2 = 0;

    handleSD.isSDHC = temp2;

    sdmmc_send_command(&handleSD,0x10602,0);
    if (handleSD.error & 0x4) return -1;

    sdmmc_send_command(&handleSD,0x10403,0);
    if (handleSD.error & 0x4) return -1;
    handleSD.initarg = handleSD.ret[0] >> 0x10;

    sdmmc_send_command(&handleSD,0x10609,handleSD.initarg << 0x10);
    if (handleSD.error & 0x4) return -1;

    handleSD.total_size = sdmmc_calc_size((u8*)&handleSD.ret[0],-1);
    handleSD.clk = 1;
    setckl(1);

    sdmmc_send_command(&handleSD,0x10507,handleSD.initarg << 0x10);
    if (handleSD.error & 0x4) return -1;

    // CMD55
    sdmmc_send_command(&handleSD,0x10437,handleSD.initarg << 0x10);
    if (handleSD.error & 0x4) return -1;

    // ACMD42
    sdmmc_send_command(&handleSD,0x1076A,0x0);
    if (handleSD.error & 0x4) return -1;

    // CMD55
    sdmmc_send_command(&handleSD,0x10437,handleSD.initarg << 0x10);
    if (handleSD.error & 0x4) return -7;

    handleSD.SDOPT = 1;
    sdmmc_send_command(&handleSD,0x10446,0x2);
    if (handleSD.error & 0x4) return -8;

    sdmmc_send_command(&handleSD,0x1040D,handleSD.initarg << 0x10);
    if (handleSD.error & 0x4) return -9;

    sdmmc_send_command(&handleSD,0x10410,0x200);
    if (handleSD.error & 0x4) return -10;
#ifdef CARD_AGAIN
    handleSD.clk = CARD_CLOCK;
#else
    handleSD.clk |= 0x200;
#endif

	return 0;
}

int my_sdmmc_get_cid(bool isNand, u32 *info)
{
	struct mmcdevice *device;
	if(isNand)
		device = &handleNAND;
	else
		device = &handleSD;

	set_target(device);
	// use cmd7 to put sd card in standby mode
	// CMD7
	{
		sdmmc_send_command(device,0x10507,0);
		//if((device->error & 0x4)) return -1;
	}

	// get sd card info
	// use cmd10 to read CID
	{
		sdmmc_send_command(device,0x1060A,device->initarg << 0x10);
		//if((device->error & 0x4)) return -2;

		for( int i = 0; i < 4; ++i ) {
			info[i] = device->ret[i];
		}
	}

	// put sd card back to transfer mode
	// CMD7
	{
		sdmmc_send_command(device,0x10507,device->initarg << 0x10);
		//if((device->error & 0x4)) return -3;
	}

	return 0;
}
#endif