#include "homeTile.h"
#ifdef HOME_GUEST_HW
#include <nds.h>
#include <memory>
#include <new>
#include "../graphics/launchCard.h"
#include "../graphics/launchTile.h"
using namespace LaunchTile;
extern volatile u32 vblankCount;
namespace {
enum Way : u8 { Lies, Gives, Up, Away, Down };
volatile Way way = Lies; volatile bool gone = false, drawn = false; volatile int t; u32 pressVb;
}
int launchCardTile() { return way != Gives ? 0 : TileGives[std::min<u32>(2, vblankCount - pressVb)]; }
bool launchCardGone() { return gone; }
void launchCardPiece(int which, int x, int y, int flip, const glImage *image) { if (way == Gives && image) piece[which] = {s16(x), s16(y), flip, *image}; }
void launchCardVBlank() {
	if (way == Up) {
		if (++t > FlyLow) { lowOff(); way = Away; } else if (drawn) lowAt(t);
		gone = true;
	} else if (way == Down) {
		if (t > FlyFrom) { t = std::max(FlyFrom, t - 2); if (drawn) lowAt(t); }
		else if (gone) gone = false;                          // the row has it with the next picture
		else { lowOff(); way = Lies; }
	}
}
void homeTilePress() { piece[0].image.width = piece[1].image.width = 0; pressVb = vblankCount; gone = drawn = false; way = Gives; }
bool homeTileLeaves(bool dark, int at) {
	if (way != Gives) return true;
	if (!piece[0].image.width && at < FlyLow) return false;
	std::unique_ptr<u8[]> room(new (std::nothrow) u8[TileRoom]);
	drawn = room && tileMake(room.get(), dark);
	t = std::max(FlyFrom - 1, at); way = Up;                  // without a picture of it (another theme's tile) only its place empties
	return true;
}
void homeTileComes() { if (way == Up || way == Away) { t = std::min(int(t), FlyLow + 1); way = Down; } else if (way == Gives) way = Lies; }
bool homeTileLies() { return way == Lies; }
void homeTileOver() { const int irq = enterCriticalSection(); if (way > Gives) lowOff(); way = Lies; gone = false; leaveCriticalSection(irq); }
#else
void homeTilePress() {}
bool homeTileLeaves(bool, int) { return true; }
void homeTileComes() {}
bool homeTileLies() { return true; }
void homeTileOver() {}
#endif
