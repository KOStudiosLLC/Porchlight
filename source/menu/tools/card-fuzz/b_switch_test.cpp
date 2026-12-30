// The first program's change from one version to the other (booter/arm9/source/porchSwitch.h), which reads the card's own table before
// anything else runs: on a card whose table, folders or mark are damaged it has to come to an end, soon, and stay in its own memory.
// The file: what is held and how far the update is, then pieces of five bytes: which part of the card, where in it, the new value.
// sources: tools/host-tests/fatfs-r0.14b/ff.c
// include: tools/host-tests/fatfs-r0.14b tools/host-tests booter/arm9/source
#include "fatcard.h"
#include "porchSwitch.h"
using namespace PorchSwitch;
const unsigned headerBytes = 12;
enum Part { Boot, Table, Root, Nds, Menu, Update, In_, Old_, MarkA, MarkB, NamesA, NamesB, Chain, FarRing, Parts };
static const char *const Files[] = {"/BOOT.NDS", "/_nds/a.srldr", "/_nds/b.srldr", PORCH_UPDATE "/mark.bin", PORCH_UPDATE "/in/00.NEW", PORCH_UPDATE "/in/01.NEW",
	PORCH_UPDATE "/old/00.OLD", PORCH_UPDATE "/old/01.OLD", PORCH_UPDATE, PORCH_UPDATE "/in", PORCH_UPDATE "/old", "/_nds"};
constexpr int FilesN = sizeof Files / sizeof *Files;
static uint32_t cluster[FilesN], partAt[Parts], reads;
static uint32_t sectorOf(uint32_t c) { return (uint32_t)(fs.database + (LBA_t)fs.csize * (c - 2)); }
static uint32_t clusterOf(const char *path) {
	FF_DIR d; FF_FIL f; uint32_t c = 0;
	if (f_opendir(&d, path) == FR_OK) { c = d.obj.sclust; f_closedir(&d); } else if (f_open(&f, path, FA_READ) == FR_OK) { c = f.obj.sclust; f_close(&f); }
	return c;
}
static const Disk disk = {
	[](void *, uint32_t s, uint32_t n, void *to) { ++reads; Card::must(reads < 6000, "the start does not come to an end"); return cardRead(0, (BYTE *)to, s, n) == RES_OK; },
	[](void *, uint32_t s, const void *from) { const bool ok = cardWrite(0, (const BYTE *)from, s, 1) == RES_OK; events.clear(); return ok; }, nullptr};
static void with() {
	FatCard::folder(PORCH_UPDATE "/in"); FatCard::folder(PORCH_UPDATE "/old");
	for (int i = 0; i < 8; ++i) put(Files[i], std::string(i == 3 ? kMarkBytes : 9000 + i * 100, i == 3 ? '\0' : char('a' + i)));
	put("/a.sav", std::string(9000, 's'));
	for (int i = 0; i < FilesN; ++i) cluster[i] = clusterOf(Files[i]);
	const uint32_t mark = sectorOf(cluster[3]);
	const uint32_t at[] = {0, (uint32_t)fs.fatbase, sectorOf(fs.dirbase), sectorOf(cluster[11]), sectorOf(clusterOf("/_nds/TWiLightMenu")), sectorOf(cluster[8]), sectorOf(cluster[9]), sectorOf(cluster[10]),
		mark, mark + kMarkSecond / 512, mark + kNamesAt / 512, mark + (kMarkSecond + kNamesAt) / 512};
	memcpy(partAt, at, sizeof at);
	Volume v(disk); Switch s(v);
	Card::must(v.mount() && s.open(), "the test's own card is not good");
	memset(&s.names, 0, sizeof s.names);
	s.names.count = 2; strcpy(s.names.file[0].path, Files[1]); strcpy(s.names.file[1].path, Files[2]);
	s.r.starter = kVersion;
	Card::must(s.putNames() && s.save() && s.hand(3, 2, 1), "the test's own update is not good");
}
static void word(uint32_t sector, uint32_t at, uint16_t value) {
	BYTE b[512];
	sector += at / 512; at = at % 512 & ~1u;
	cardRead(0, b, sector, 1); put16(b + at, value); cardWrite(0, b, sector, 1); events.clear();
}
static void link(uint32_t from, uint32_t to) { word((uint32_t)fs.fatbase, from * 4, (uint16_t)to); word((uint32_t)fs.fatbase, from * 4 + 2, (uint16_t)(to >> 16)); }
void seeds(const Add &add) {
	for (int far = 0; far < 5; ++far) for (int held : {0, 1}) {
		const std::string head = {char(held), char(far)};
		add(head);
		add(head + std::string{Chain, 3, 0, 3, 0}); add(head + std::string{Chain, 4, 0, 4, 0}); add(head + std::string{Chain, 9, 0, 8, 0});   // round and round
		for (int f : {3, 4, 6, 8, 9, 10, 11}) add(head + std::string{FarRing, char(f), 0, 0, 0});
		add(head + std::string{MarkA, 16, 0, 3, 9}); add(head + std::string{Table, 60, 0, 1, 0});
	}
}
void one(const uint8_t *data, size_t size) {
	if (size < 2) return;
	FatCard::fresh(with);
	Card::Aside mine;
	for (int start = 0; start < data[1] % 5; ++start) {        // so far the update has come
		reads = 0;
		Volume v(disk); Switch s(v);
		if (v.mount() && s.open() && s.load()) { s.start(start == 3); if (start == 1) s.stands(); }
	}
	bool seal = false;
	for (size_t i = 2; i + 5 <= size && i < 200; i += 5) {
		const int part = data[i] % Parts, where = data[i + 1] | data[i + 2] << 8, value = data[i + 3] | data[i + 4] << 8;
		if (part == Chain) link(cluster[where % FilesN], cluster[value % FilesN]);
		else if (part == FarRing) { const uint32_t c = cluster[where % FilesN]; link(c, 70000 + where / FilesN); link(70000 + where / FilesN, c); }
		else word(partAt[part], where % 1024, value);
		seal |= (part == MarkA || part == MarkB) && value >> 15;
	}
	if (seal) for (int part : {MarkA, MarkB}) {      // a mark that says so itself, with a sum that is right
		alignas(4) BYTE b[1024];
		cardRead(0, b, partAt[part], 2); recordSeal((Record *)b); cardWrite(0, b, partAt[part], 2); events.clear();
	}
	reads = 0;
	Volume *const v = (Volume *)calloc(1, sizeof(Volume)); new (v) Volume(disk);
	Switch *const s = (Switch *)calloc(1, sizeof(Switch)); new (s) Switch(*v);
	if (v->mount()) { if (s->open() && s->load()) s->start(data[0] & 1); else s->none(); }
	free(s); free(v);
}
