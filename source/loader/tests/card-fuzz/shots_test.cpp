// The player's screenshots (screenshots.tar): cut off anywhere, not read, or a read that fails in the middle. None may be lost.
// The file under test says: 4 bytes how long the tar is, how many pictures are in it, which fault, after how many reads or writes.
// sources: tests/card-fuzz/whole.cpp tests/card-fuzz/cardio.cpp retail/arm9/source/conf_sd.cpp retail/arm9/source/pck_load.cpp retail/arm9/source/homeLaunch.cpp retail/arm9/source/homeAssets.cpp
// sources: retail/arm9/source/homeGuestLocate.cpp retail/arm9/source/homebrew.cpp retail/arm9/source/brewSave.cpp retail/arm9/source/lzx.c retail/arm9/source/lzss.c retail/arm9/source/blz.c retail/arm9/source/u128_math.c
// sources: retail/arm9/libeasysave/source/ini/refresh.cpp retail/arm9/libeasysave/source/ini/fetch.cpp retail/arm9/libeasysave/source/ini/set.cpp retail/arm9/libeasysave/source/ini/flush.cpp
// include: tests/card-fuzz/shim/console retail/arm9/source retail/arm9/include retail/arm9/include/flashcard retail/arm9/include/polarssl retail/arm9/include/twltool retail/arm9/include/gm9i
// include: retail/arm9/include/nand retail/arm9/libeasysave/include retail/common/include $LIBNDS
// flags: -DWHOLE_NDS -DHOME_CATALOGUE_IO=1 -DHOME_THEMED -DHOME_GUEST -DHOME_HUD=1 -DHOME_KEEPER=1 -DNO_CARDID -DDEFAULT_CARD_READ_DMA -Diprintf=printf -Dsniprintf=snprintf -fno-sanitize=nonnull-attribute
// link: $CARDIO
#include "whole.h"
const unsigned headerBytes = 7;
enum { Whole = 0x4BCC00, Place = 0x18400, Good = 0, Unread, OneRead, Writes, Kinds };
static const char Tar[] = "sd:/_nds/nds-bootstrap/screenshots.tar";
void seeds(const Add &add) {
	Card::fields = 0; Card::cuts = 1;   // (the bytes only say what the file of the screenshots is like)
	for (unsigned size : {0u, 1u, 0x200u, 0x201u, 0x18400u, 0x18601u, 0x20000u, unsigned(Whole) / 2, unsigned(Whole) - 1, unsigned(Whole), Whole + 0x400u})
		for (int pictures : {0, 1, 25, 50}) for (int kind = 0; kind < Kinds; ++kind) add(Card::Bytes().u32(size).u8(pictures).u8(kind).u8(0));
	for (int n = 0; n < 160; n += 3) add(Card::Bytes().u32(Whole).u8(7).u8(OneRead).u8(n));
}
static std::string tar(size_t size, int pictures) {
	static std::string head(0x200, 'h'), none(Place - 0x200, 0), one;
	if (one.empty()) { one.resize(Place - 0x200); for (size_t in = 1; in < one.size(); ++in) one[in] = char(in * 31); one[0] = 'B'; }
	std::string t;
	t.reserve(Whole + 0x1000);
	for (int i = 0; i < 50 && t.size() < size; ++i) { t += head; t += i < pictures ? one : none; if (i < pictures) t[i * Place + 0x201] = char(i); }
	t.resize(size, 0);
	return t;
}
void one(const uint8_t *data, size_t size) {
	wholeCard();
	if (size < 7) return;
	uint32_t length; memcpy(&length, data, 4); length %= Whole + 0x1000;
	const std::string was = tar(length, data[4]);
	Card::put(Tar, was);
	CardIo::start(); CardIo::on = false;
	if (data[5] % Kinds == Unread) CardIo::unread = Tar;
	if (data[5] % Kinds == OneRead) { CardIo::readsGood = data[6]; CardIo::readsBad = 1; }
	if (data[5] % Kinds == Writes) { CardIo::unwritten = Tar; }
	const End how = wholeStart();
	const std::string now = Card::slurp(Tar);
	Card::must(now.size() >= was.size(), "the file of the screenshots is gone or shorter");
	for (size_t at = 0x200; at < was.size(); at += Place) if (memcmp(&now[at], &was[at], std::min<size_t>(Place - 0x200, was.size() - at))) Card::fault("a screenshot is not as it was");
	if (how != STARTED || data[5] % Kinds == OneRead || !whole.to.screenshots) return;
	Card::must(now.size() >= Whole, "the next screenshot would be written behind the end of the file");
	int free = 0;
	while (free < 50 && now[free * Place + 0x200] == 'B') ++free;
	Card::must(whole.shot == free, "the next screenshot would go over one that is there");
}
