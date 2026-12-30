// A packed game of another console (.lz77.smc and others, nds_bootstrap_loader.c): the file is unpacked to a fixed place in memory.
// include: universal/include
// sources: universal/source/lodepng/lodepng.cpp
// cut: universal/source/nds_loader/nds_bootstrap_loader.c packedGameRead
#include "card.h"
#include "pictures.h"
#include <memory>
#include <nds.h>
#include "cut/packedGameRead.inc"
const unsigned headerBytes = 16;
void seeds(const Add &add) {
	add(Pictures::packed(Card::Bytes().pattern(3000))); add(Card::Bytes().u32(0x10 | 200 << 8).u8(0x7F).u8('a').u8(0xF0).u8(0).u8(0xF0).u8(0).u8(0xF0).u8(0).u8(0xF0).u8(0).fill(40, 0xFF));
	add(Card::Bytes().u32(0xFFFFFF10).fill(100)); add(Card::Bytes().u32(0x10));
}
void one(const uint8_t *data, size_t size) {
	Card::put("sd:/roms/a.lz77.smc", data, size);
	constexpr u32 Room = 4096, Most = 3000;
	std::unique_ptr<u8[]> packed(new u8[Room]), game(new u8[Most]);
	if (packedGameRead("sd:/roms/a.lz77.smc", packed.get(), Room, game.get(), Most)) Card::touch(game.get(), data[1] | data[2] << 8 | data[3] << 16);
}
