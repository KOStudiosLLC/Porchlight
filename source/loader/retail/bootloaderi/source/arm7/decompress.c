/*
	Copyright (C) 2008 somebody
	Copyright (C) 2009 yellow wood goblin
	This program is free software: you can redistribute it and/or modify
	it under the terms of the GNU General Public License as published by
	the Free Software Foundation, either version 3 of the License, or
	(at your option) any later version.
	This program is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
	GNU General Public License for more details.
	You should have received a copy of the GNU General Public License
	along with this program. If not, see <http://www.gnu.org/licenses/>.
*/
#include "loader_scratch.h"
#include <nds/ndstypes.h>
#include <nds/memory.h> // tNDSHeader
#include "nds_header.h"
#include "module_params.h"
#include "unpatched_funcs.h"
#include "decompress.h"
#include "debug_file.h"
#include "locations.h"
#include "tonccpy.h"

#define RAW_MAXIM     0x00FFFFFF // 3-bytes length, 16MB - 1

extern bool dsiModeConfirmed;

static unsigned char* encr_data = (unsigned char*)BLOWFISH_LOCATION;

/*static void decompressLZ77Backwards(u8* addr, u32 size) {
	u32 len = *(u32*)(addr + size - 4) + size;
	
	if(len == size) {
		size -= 12;
	}
		
	len = *(u32*)(addr + size - 4) + size;
	
	//byte[] Result = new byte[len];
	//Array.Copy(Data, Result, Data.Length);

	u32 end = *(u32*)(addr + size - 8) & 0xFFFFFF;

	u8* result = addr;

	int Offs = (int)(size - (*(u32*)(addr + size - 8) >> 24));
	int dstoffs = (int)len;
	while (true) {
		u8 header = result[--Offs];
		for (int i = 0; i < 8; i++) {
			if ((header & 0x80) == 0) {
				result[--dstoffs] = result[--Offs];
			} else {
				u8 a = result[--Offs];
				u8 b = result[--Offs];
				int offs = (((a & 0xF) << 8) | b) + 2;//+ 1;
				int length = (a >> 4) + 2;
				do {
					result[dstoffs - 1] = result[dstoffs + offs];
					dstoffs--;
					length--;
				} while (length >= 0);
			}

			if (Offs <= size - end) {
				return;
			}

			header <<= 1;
		}
	}
}*/

u32 iUncompressedSize = 0;
u32 iUncompressedSizei = 0;
static u32 iFixedAddr = 0;
static u32 iFixedData = 0;

// Unpacks in place, from the end down as the game's own start does: the packed bytes end below ADDR2 and begin at ADDR3, what they give ends below ADDR1_END.
static void unpackDown(u8* ADDR1_END, u8* ADDR2, u8* ADDR3) {
	while (!(ADDR2 <= ADDR3)) {
		u32 marku8 = *(--ADDR2);
		//ADDR2-=1;
		int count = 8;
		while (true) {
			count--;
			if (count < 0)
				break;
			if (0 == (marku8 & 0x80)) {
				*(--ADDR1_END) = *(--ADDR2);
			} else {
				int u8_r12 = *(--ADDR2);
				int u8_r7 = *(--ADDR2);
				u8_r7 |= (u8_r12 << 8);
				u8_r7 &= ~0xf000;
				u8_r7 += 3; // how far above what is written now its copy lies
				int left = (u8_r12 >> 4) + 3;
				u8 *to = ADDR1_END;
				ADDR1_END -= left;
				// Main RAM takes as long for a byte as for a halfword: as much at a time as the distance allows
				if ((u8_r7 & 3) == 0) {
					while (left > 0 && ((u32)to & 3)) {
						to--;
						*to = to[u8_r7];
						left--;
					}
					for (; left >= 4; left -= 4) {
						to -= 4;
						*(u32 *)to = *(u32 *)(to + u8_r7);
					}
				} else if ((u8_r7 & 1) == 0) {
					if ((u32)to & 1) {
						to--;
						*to = to[u8_r7];
						left--;
					}
					for (; left >= 2; left -= 2) {
						to -= 2;
						*(u16 *)to = *(u16 *)(to + u8_r7);
					}
				}
				for (; left > 0; left--) {
					to--;
					*to = to[u8_r7];
				}
			}
			marku8 <<= 1;
			if (ADDR2 <= ADDR3) {
				break;
			}
		}
	}
}

static u32 decompressBinary(u8 *aMainMemory, u32 aCodeLength, u32 aMemOffset) {
	u8 *ADDR1 = NULL;
	u8 *ADDR1_END = NULL;
	u8 *ADDR2 = NULL;
	u8 *ADDR3 = NULL;

	u8 *pBuffer32 = (u8 *)(aMainMemory);
	u8 *pBuffer32End = (u8 *)(aMainMemory + aCodeLength);

	while (pBuffer32 < pBuffer32End) {
		if (0xDEC00621 == *(u32 *)pBuffer32 && 0x2106C0DE == *(u32 *)(pBuffer32 + 4)) {
			ADDR1 = (u8 *)(*(u32 *)(pBuffer32 - 8));
			iFixedAddr = (u32)(pBuffer32 - 8);
			iFixedData = *(u32 *)(pBuffer32 - 8);
			*(u32 *)(pBuffer32 - 8) = 0;
			break;
		}
		pBuffer32 += 4;
	}
	if (0 == ADDR1) {
		iFixedAddr = 0;
		return 0;
	}

	u32 A = *(u32 *)(ADDR1 + aMemOffset - 4);
	u32 B = *(u32 *)(ADDR1 + aMemOffset - 8);
	ADDR1_END = ADDR1 + A;
	ADDR2 = ADDR1 - (B >> 24);
	B &= ~0xff000000;
	ADDR3 = ADDR1 - B;
	u32 uncompressEnd = ((u32)ADDR1_END) - ((u32)aMainMemory);

	unpackDown(ADDR1_END + aMemOffset, ADDR2 + aMemOffset, ADDR3 + aMemOffset);
	return uncompressEnd;
}

static u32 decompressIBinary(u8* start, u32 size) {
	const u32 more = *(u32*)(start + size - 4);
	const u32 ending = start[size - 5];
	const u32 packed = *(u32*)(start + size - 8) & 0x00FFFFFF;
	if (!more) {
		dbg_printf("WARNING: not coded binary!\n");
		return size;
	}
	if (ending < 0x08 || ending > 0x0B || size <= ending || packed > size) {
		dbg_printf("Bad header\n");
		return size;
	}
	if (size + more > RAW_MAXIM || size + more < size) {
		dbg_printf("Bad decoded length\n");
		return 0;
	}
	unpackDown(start + size + more, start + size - ending, start + size - packed);
	return size + more;
}

static bool a9Decompressed = false;
static bool a9iDecompressed = false;

void ensureBinaryDecompressed(const tNDSHeader* ndsHeader, module_params_t* moduleParams, ltd_module_params_t* ltdModuleParams, bool arm9iToo) {
	if (a9Decompressed) return;

	unpatchedFunctions* unpatchedFuncs = (unpatchedFunctions*)UNPATCHED_FUNCTION_LOCATION;

	if (moduleParams->compressed_static_end && ((moduleParams->compressed_static_end/512)*512 == ((((u32)ndsHeader->arm9destination)+ndsHeader->arm9binarySize)/512)*512 || *(u32*)moduleParams->compressed_static_end == 0xDEC00621)) {
		// Compressed
		dbg_printf("arm9 is compressed\n");
		unpatchedFuncs->compressedFlagOffset = (u32*)((u32)moduleParams+0x14);
		unpatchedFuncs->compressed_static_end = moduleParams->compressed_static_end;
		//decompressLZ77Backwards((u8*)ndsHeader->arm9destination, ndsHeader->arm9binarySize);
		iUncompressedSize = decompressBinary((u8*)ndsHeader->arm9destination, ndsHeader->arm9binarySize, 0);
		moduleParams->compressed_static_end = 0;
	} else {
		// Not compressed
		dbg_printf("arm9 is not compressed\n");
		iUncompressedSize = ndsHeader->arm9binarySize;
	}
	a9Decompressed = true;

	if (!arm9iToo || a9iDecompressed) return;
	if (ndsHeader->unitCode > 0 && dsiModeConfirmed) {
		if (ltdModuleParams->compressed_static_end) {
			// Compressed
			dbg_printf("arm9i is compressed\n");
			unpatchedFuncs->iCompressedFlagOffset = (u32*)((u32)ltdModuleParams+0xC);
			unpatchedFuncs->ltd_compressed_static_end = ltdModuleParams->compressed_static_end;
			u32 arm9ioffset = *(u32*)0x02FFE1C8;
			iUncompressedSizei = decompressIBinary((unsigned char*)arm9ioffset, *(unsigned int*)0x02FFE1CC);
			ltdModuleParams->compressed_static_end = 0;
		} else {
			// Not compressed
			dbg_printf("arm9i is not compressed\n");
			iUncompressedSizei = *(u32*)0x02FFE1CC;
		}
	}
	a9iDecompressed = true;
}

#ifdef LOADERTYPE0
LoaderCryptoCheatScratch loaderCryptoCheatScratch;
#else
u32 card_hash[0x412];
#endif

u32 lookup(u32 *magic, u32 v)
{
	u32 a = (v >> 24) & 0xFF;
	u32 b = (v >> 16) & 0xFF;
	u32 c = (v >> 8) & 0xFF;
	u32 d = (v >> 0) & 0xFF;

	a = magic[a+18+0];
	b = magic[b+18+256];
	c = magic[c+18+512];
	d = magic[d+18+768];

	return d + (c ^ (b + a));
}

void encrypt(u32 *magic, u32 *arg1, u32 *arg2)
{
	u32 a,b,c;
	a = *arg1;
	b = *arg2;
	for (int i=0; i<16; i++)
	{
		c = magic[i] ^ a;
		a = b ^ lookup(magic, c);
		b = c;
	}
	*arg2 = a ^ magic[16];
	*arg1 = b ^ magic[17];
}

void decrypt(u32 *magic, u32 *arg1, u32 *arg2)
{
	u32 a,b,c;
	a = *arg1;
	b = *arg2;
	for (int i=17; i>1; i--)
	{
		c = magic[i] ^ a;
		a = b ^ lookup(magic, c);
		b = c;
	}
	*arg1 = b ^ magic[0];
	*arg2 = a ^ magic[1];
}

void update_hashtable(u32* magic, u8 arg1[8])
{
	for (int j=0;j<18;j++)
	{
		u32 r3=0;
		for (int i=0;i<4;i++)
		{
			r3 <<= 8;
			r3 |= arg1[(j*4 + i) & 7];
		}
		magic[j] ^= r3;
	}

	u32 tmp1 = 0;
	u32 tmp2 = 0;
	for (int i=0; i<18; i+=2)
	{
		encrypt(magic,&tmp1,&tmp2);
		magic[i+0] = tmp1;
		magic[i+1] = tmp2;
	}
	for (int i=0; i<0x400; i+=2)
	{
		encrypt(magic,&tmp1,&tmp2);
		magic[i+18+0] = tmp1;
		magic[i+18+1] = tmp2;
	}
}

u32 arg2[3];

void init2(u32 *magic, u32 a[3])
{
	encrypt(magic, a+2, a+1);
	encrypt(magic, a+1, a+0);
	update_hashtable(magic, (u8*)a);
}

void init1(u32 cardheader_gamecode)
{
	tonccpy(card_hash, encr_data, 4*(1024 + 18));
	arg2[0] = *(u32 *)&cardheader_gamecode;
	arg2[1] = (*(u32 *)&cardheader_gamecode) >> 1;
	arg2[2] = (*(u32 *)&cardheader_gamecode) << 1;
	init2(card_hash, arg2);
	init2(card_hash, arg2);
}

// ARM9 decryption check values
#define MAGIC30		0x72636E65
#define MAGIC34		0x6A624F79

/*
 * decrypt_arm9
 */
bool decrypt_arm9ntr(const tDSiHeader* dsiHeader)
{
	// Decrypt NDS secure area
	u32 *p = (u32*)dsiHeader->ndshdr.arm9destination;

	if (p[0] == 0 || (p[0] == 0xE7FFDEFF && p[1] == 0xE7FFDEFF)) {
		toncset(encr_data, 0, 0x1048);
		return false;
	}

	u32 cardheader_gamecode = *(u32*)dsiHeader->ndshdr.gameCode;

	init1(cardheader_gamecode);
	decrypt(card_hash, p+1, p);
	arg2[1] <<= 1;
	arg2[2] >>= 1;	
	init2(card_hash, arg2);
	decrypt(card_hash, p+1, p);

	if (p[0] == MAGIC30 && p[1] == MAGIC34)
	{
		*p++ = 0xE7FFDEFF;
		*p++ = 0xE7FFDEFF;
	}
	else p+=2;
	u32 size = 0x800 - 8;
	while (size > 0)
	{
		decrypt(card_hash, p+1, p);
		p += 2;
		size -= 8;
	}

	toncset(encr_data, 0, 0x1048);
	return true;
}

bool decrypt_arm9(const tDSiHeader* dsiHeader)
{
	bool result = decrypt_arm9ntr(dsiHeader);

	return result;
}