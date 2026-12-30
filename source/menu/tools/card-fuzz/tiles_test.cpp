// What a folder's tile and its front show (navFolderContents.cpp, navFolderPreview.cpp): the folder's own files and the catalogue's
// .idx on the card. Whatever stands in them, an answer comes, its pictures are whole, and no more than three things are in it.
// The file: 0 a game's header and banner, 1 the .idx (2: its sums put right), one byte for its name, two for nothing; the bytes.
// sources: romsel_dsimenutheme/arm9/source/navFolderContents.cpp romsel_dsimenutheme/arm9/source/navFolderPreview.cpp
// include: romsel_dsimenutheme/arm9/source romsel_dsimenutheme/arm9/include universal/include
#include "card.h"
#include "navFolderContents.h"
#include "navFolderPreview.h"
#include "navCatalogue.h"
#include <memory>
#include <strings.h>
#include <fcntl.h>
using Card::Bytes;
const unsigned headerBytes = 4 + 192;
static const char *const Names[] = {"One.nds", "Two.md", "..nds", "\xE2\x82.nds", "Three.argv", "four", ".nds"};
static std::string game(unsigned at, unsigned version) {
	Bytes b; b.fill(0x68).u32(at); b.fill(at > 0x6C && at < 5000 ? at - 0x6C : 0x200); b.u16(version).fill(30).pattern(544).fill(2000, 1); return b;
}
static void sums(std::string &b) {
	NavCatalogueFormat::Header h;
	if (b.size() < sizeof h) return;
	memcpy(&h, &b[0], sizeof h); h.idxBytes = b.size();
	for (size_t at = h.tableOffset, i = 0; i < h.entryCount && at <= b.size() && b.size() - at >= NAVCAT_ENTRY_BYTES; ++i, at += NAVCAT_ENTRY_BYTES) {
		const uint32_t c = NavCatalogueFormat::crc32((const u8 *)&b[at], NAVCAT_ENTRY_BYTES - 4); memcpy(&b[at + NAVCAT_ENTRY_BYTES - 4], &c, 4);
	}
	h.crc32 = NavCatalogueFormat::crc32((const u8 *)&b[48], b.size() - 48); memcpy(&b[0], &h, sizeof h);
}
static std::string idx(int count) {
	NavCatalogueFormat::Header h = {}; NavCatalogueFormat::Entry e = {};
	memcpy(h.magic, "TWLCAT\0\0", 8); h.version = NAVCAT_VERSION; h.entryCount = count; h.entryStride = NAVCAT_ENTRY_BYTES; h.artWidth = NAVCAT_ART_W; h.artHeight = NAVCAT_ART_H;
	h.artRecordBytes = NAVCAT_ART_FIELD_BYTES; h.tableOffset = 64; h.stringPoolOffset = 64 + count * 128; h.iconPoolOffset = h.stringPoolOffset + 64;
	std::string b((const char *)&h, sizeof h);
	e.titleOffset = e.artOffset = e.f0Offset = e.primeOffset = NAVCAT_NO_OFFSET; e.nameOffset = h.stringPoolOffset; e.iconOffset = h.iconPoolOffset; e.iconKind = NAVCAT_ICON_STATIC; e.sizeLo = game(300, 1).size(); e.mtime = 1000000000;
	for (int i = 0; i < count; ++i) b.append((const char *)&e, sizeof e);
	b += std::string("One.nds\0", 8) + std::string(56, 0) + std::string(NAVCAT_ICON_DSI_BYTES, 'i'); sums(b); return b;
}
void seeds(const Add &add) {
	for (int name = 0; name < 7; ++name) add(std::string{0, char(name), 0, 0} + game(300, name % 2 ? 1 : 0x103));
	add(std::string{0, 0, 0, 0} + game(0xFFFFFFF0u, 1)); add(std::string{0, 0, 0, 0} + game(0x7FFFFFF0u, 1)); add(std::string{0, 1, 0, 0} + std::string(300, 0) + "SEGA");
	for (int count : {1, 5}) for (int kind : {1, 2}) add(std::string{char(kind), 0, 0, 0} + idx(count));
}
void one(const uint8_t *data, size_t size) {
	if (size < 4) return;
	std::string bytes((const char *)data + 4, size - 4);
	const std::string name = std::string("sd:/f/") + (data[0] % 3 ? "One.nds" : Names[data[1] % 7]);
	static std::string catalogue;
	if (data[0] % 3 == 2) sums(bytes);
	const std::string own = data[0] % 3 ? game(300, 1) : bytes;
	Card::put(name, own);
	struct timespec t[2] = {{1000000000, 0}, {1000000000, 0}}; utimensat(AT_FDCWD, name.c_str(), t, 0);
	if (data[0] % 3) {
		uint32_t h = 2166136261u; for (const char *c = "/f"; *c; ++c) { h ^= (uint8_t)*c; h *= 16777619u; }
		char path[64]; snprintf(path, sizeof path, "sd:/cat/f_%08lx.idx", (unsigned long)h); Card::put(catalogue = path, bytes);
	}
	static const std::vector<std::string_view> kinds = {".nds", ".argv", ".md"};
	static uint32_t turn = 0;
	NavFolderContents::begin(0, 1, ++turn, "sd:/f", "sd:/cat", data[1] & 8, true, kinds);
	const NavFolderContents::Sample *s = nullptr;
	for (int i = 0; i < 300 && !(s = &NavFolderContents::tick(0, 1, turn))->ready; ++i) {}
	Card::must(s->ready, "the folder's front never knows what is in it");
	Card::must(s->count >= 0 && s->count <= 3 && s->given <= s->count, "more things than the front has places");
	NavFolderContents::cancel();

	NavFolderPreview::Source source; source.attributes = [](const char *) { return 0; }; NavFolderPreview::setSource(source);
	NavFolderPreview::Policy policy; policy.extensions = kinds.data(); policy.extensionCount = kinds.size(); policy.showHidden = data[1] & 8;
	const uint8_t *icon = nullptr;
	NavFolderPreview::forgetCache(); NavFolderPreview::resetPage();
	bool done = NavFolderPreview::queue(0, "sd:/f", 1, 0, policy, &icon);
	for (int i = 0; i < 300 && !done; ++i) { const auto r = NavFolderPreview::service(true); done = r.changed; if (r.icon) Card::touch(r.icon, NavFolderPreview::IconBytes); }
	Card::must(done && NavFolderPreview::itemCount(0) <= 2, "the tile never knows what is in it");
	NavFolderPreview::cancel();
	unlink(name.c_str()); if (!catalogue.empty()) { unlink(catalogue.c_str()); catalogue.clear(); }
}
