// The prepared-theme pack's glue: Texture's constructor, the card, the key
// (themePack.h for the format and the rules that keep it true).
#include "themePackIo.h"
#include "themePack.h"
#include "Texture.h"
#include "FontGraphic.h"
#include "../themeLive.h"
#include "ThemeTextures.h"
#include "themeColour.h"
#include "themefilenames.h"
#include "common/twlmenusettings.h"
#include "common/systemdetails.h"
#include "common/logging.h"
#include "myDSiMode.h"
#include "gamePreview.h"
#include "homeSwitch.h"
#include "homePaper.h"
#include "themefilenames.h"
#include "themeMake.h"
#include "../navDirWalk.h"
#include "../navTrace.h"
#include "../navCatalogue.h"
#include <nds.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/iosupport.h>
#include <dirent.h>
#include <errno.h>
#include <unistd.h>
#include <malloc.h>
#include "common/firmFile.h"
#ifdef HOME_GUEST
#include "homeGuestRuntime.h"
#endif

extern u16 *colorTable;

extern "C" volatile ThemePackStats themePackLastLoad = {0, 0, 0, 0, 0, 0};

// Texture's fields, for the pack only (Texture befriends this).
struct ThemePackAccess {
	// Entry.type's high bits: whether the constructor left a palette / a
	// texture buffer (a zero-length one is not the same as none).
	static constexpr uint32_t kHasPalette = 1u << 31, kHasTexture = 1u << 30;

	static ThemePack::TexState state(const Texture &t)
	{
		ThemePack::TexState s;
		s.type = (uint32_t)t._type | (t._palette ? kHasPalette : 0u) | (t._texture ? kHasTexture : 0u);
		s.paletteLength = t._paletteLength;
		s.texLength = t._texLength;
		s.texCmpLength = t._texCmpLength;
		s.texWidth = t._texWidth;
		s.texHeight = t._texHeight;
		s.palette = t._palette.get();
		s.paletteWords = t._palette ? t._paletteLength : 0u;
		s.texture = t._texture.get();
		// the constructor's own allocation: make_unique<u16[]>(n) with this n
		s.textureWords = !t._texture ? 0u : (t._type == TextureType::CompressedGrf ? (t._texCmpLength >> 1) : t._texLength);
		return s;
	}

	static bool fill(Texture &t, const ThemePack::Entry &e, ThemePack::Reader &rd)
	{
		unique_ptr<u16[]> palette, texture;
		if (e.type & kHasPalette)
			palette = std::make_unique<u16[]>(e.paletteWords);
		if (e.type & kHasTexture) {
#ifdef HOME_GUEST
			// 32-byte aligned, so the card's reads go straight into it (the
			// file puts a big texture on a page, themePack.h). In a guest
			// operator new[] and delete[] are malloc and free (hgNew.cpp), so
			// the unique_ptr's delete[] frees a memalign block correctly.
			u16 *p = (u16 *)memalign(32, (e.textureWords ? e.textureWords : 1u) * sizeof(u16));
			if (!p)
				return false;
			texture.reset(p);
#else
			texture = std::make_unique<u16[]>(e.textureWords);
#endif
		}
		if (!rd.read(e, palette.get(), texture.get()))
			return false;
		t._palette = std::move(palette);
		t._texture = std::move(texture);
		t._paletteLength = (u8)e.paletteWords;
		t._texLength = e.texLength;
		t._texCmpLength = e.texCmpLength;
		t._texWidth = e.texSize & 0xFFFFu;
		t._texHeight = e.texSize >> 16;
		t._type = (TextureType)(e.type & ~(kHasPalette | kHasTexture));
		return true;
	}

	// A font's tables (FontGraphic's constructor after its reads): an entry of
	// type kFont, its bytes the widths (3 a tile), the character map (a u16 a
	// tile) and, for a small font loaded whole, its tiles. A big font's tiles
	// are never kept: they are read from the file as they are drawn, by Home
	// (the tile cache) and by the normal menu (FontTilePieces).
	static constexpr uint32_t kFont = 0x0F0000u, kFontTiles = 1u;
	static constexpr uint32_t kFontTilesMax = ThemePackFontTiles;

	static bool fontWords(const FontGraphic &f, bool tiles, uint32_t &words)
	{
		if (f.tileAmount <= 0 || !f.fontWidths || !f.fontMap)
			return false;
		const uint32_t n = (uint32_t)f.tileAmount;
		const uint32_t bytes = ((3u * n + 1u) & ~1u) + 2u * n + (tiles ? ((f.tileSize * n + 1u) & ~1u) : 0u);
		words = bytes / 2u;
		return true;
	}

	static void recordFont(ThemePack::Recorder &rec, uint64_t path, const FontGraphic &f)
	{
		const bool tiles = !f.useTileCache && f.fontTiles && (uint32_t)f.tileSize * (uint32_t)f.tileAmount <= kFontTilesMax;
		uint32_t words = 0;
		if (!fontWords(f, tiles, words))
			return;
		const uint32_t n = (uint32_t)f.tileAmount;
		const std::unique_ptr<uint16_t[]> data(new (std::nothrow) uint16_t[words]());
		if (!data)
			return;                               // not in the pack: read from its file, as before
		uint8_t *p = (uint8_t *)data.get();
		memcpy(p, f.fontWidths, 3u * n);
		p += (3u * n + 1u) & ~1u;
		memcpy(p, f.fontMap, 2u * n);
		p += 2u * n;
		if (tiles)
			memcpy(p, f.fontTiles, (uint32_t)f.tileSize * n);
		ThemePack::TexState s;
		s.type = kFont | (tiles ? kFontTiles : 0u);
		s.texLength = n;
		s.texCmpLength = (uint32_t)f.tileOffset | ((uint32_t)f.tileWidth << 8) | ((uint32_t)f.tileHeight << 16);
		s.texWidth = f.tileSize;
		s.texHeight = f.questionMark;
		s.texture = data.get();
		s.textureWords = words;
		rec.add(path, s);
	}

	static bool takeFont(FontGraphic &f, const ThemePack::Entry &e, ThemePack::Reader &rd)
	{
		if ((e.type & ~kFontTiles) != kFont || e.paletteWords || e.texLength == 0)
			return false;
		const bool tiles = (e.type & kFontTiles) != 0;
		const uint32_t n = e.texLength;
		const u16 tileSize = (u16)(e.texSize & 0xFFFFu);
		if (!f.useTileCache && !tiles && tileSize * n <= FontTileBlocks::Smallest)
			return false;                        // a whole font needs its tiles; the pack has only its tables
		const uint32_t want = (((3u * n + 1u) & ~1u) + 2u * n + (tiles ? ((tileSize * n + 1u) & ~1u) : 0u)) / 2u;
		if (e.textureWords != want)
			return false;
		std::unique_ptr<u16[]> data(new u16[e.textureWords]);        // (not cleared: every word of it is read)
		if (!rd.read(e, nullptr, data.get()))
			return false;
		uint8_t *p = (uint8_t *)data.get();
		f.tileOffset = (u8)(e.texCmpLength & 0xFFu);
		f.tileWidth = (u8)((e.texCmpLength >> 8) & 0xFFu);
		f.tileHeight = (u8)((e.texCmpLength >> 16) & 0xFFu);
		f.tileSize = tileSize;
		f.tileAmount = (int)n;
		f.questionMark = (u16)(e.texSize >> 16);
		f.packed = data.release();                               // the tables stay where they were read to
		f.fontWidths = p;
		p += (3u * n + 1u) & ~1u;
		f.fontMap = (u16 *)p;
		p += 2u * n;
		if (f.useTileCache) {
			f.fontTiles = new u8[tileSize * (n > tileCacheCount ? tileCacheCount : n)];   // as the constructor makes it
		} else if (tiles) {
			f.fontTiles = p;
		} else {
			f.pieces.begin(fileno(f.file), f.tileOffset, tileSize, n);
			f.pieces.pool = f.fontTiles = new u8[f.pieces.poolBytes()];
		}
		return true;
	}
};

namespace {

enum Mode : uint32_t { Off = 0, Record = 1, Take = 2 };
Mode s_mode = Off;
ThemePack::Recorder *s_rec = nullptr;
ThemePack::Reader s_reader;
ThemePack::Source *s_source = nullptr;
FILE *s_file = nullptr;
void *s_packed = nullptr;                             // a packed file from the card, whole, while it is read
// The menu writes the pack packed (themePack.h) when it is larger than this: a smaller one is read as quickly as it is, and
// unpacking it would only cost Home's start its two pictures. ~0u: always as it was before; both kinds are read either way.
#ifndef THEME_PACK_PACKED
#define THEME_PACK_PACKED (256u << 10)
#endif
uint64_t s_key = 0, s_content = 0;                    // s_content: only a pack with this content, 0: any
bool s_writing = false;

// The pack is Home's warm set (homeGuestAbi.h 2.3 section 2a): the loader
// copies this file into the arena after the guest image at game boot, so Home
// reads it from memory; the card's copy is the fallback.
std::string packDir() { return std::string(sys().isRunFromSD() ? "sd:" : "fat:") + "/_nds/nds-bootstrap/home"; }
std::string packPath() { return packDir() + "/warm.bin"; }
std::string newPath() { return packDir() + "/warm.tmp"; }   // while it is written

// What changes a texture's pixels without changing its paths (themePack.h rule 3), and whose pictures they are: another theme's
// copy would be taken for this one's and nothing in it be found.
uint64_t packKey(const std::string &theme = ms().dsi_theme)
{
	const uint32_t head[3] = {ThemePack::kVersion, (uint32_t)ms().theme, colorTable ? 1u : 0u};
	uint64_t h = ThemePack::fnv(ThemePack::kSeed, head, sizeof head);
	h = ThemePack::fnv(h, theme.c_str(), theme.size() + 1);
	if (colorTable) {
		ThemePack::Sum s;
		s.bytes(colorTable, 0x10000);
		const uint64_t v = s.value();
		h = ThemePack::fnv(h, &v, sizeof v);
	}
	return h;
}

// Whether the pack of this start is still the next one's, when that one follows a page (homePaper.h): every setting that
// takes part in a path. What the colour table holds is in the key.
} // namespace
static uint64_t settingsHash(const std::string &dsiTheme)
{
	uint64_t h = ThemePack::kSeed;
	for (const std::string &s : {dsiTheme, ms()._3ds_theme, ms().font, ms().getGuiLanguageString()})
		h = ThemePack::fnv(h, s.c_str(), s.size() + 1);
	const int more[] = {(int)ms().theme, ms().showPhoto ? 2 : 0 /* 1: the copies without the plain wallpaper, until December 2026 */, ms().macroMode, (int)ms().getGuiLanguage(), ms().useThemeFont, ms().powerLedColor};
	return ThemePack::fnv(h, more, sizeof more);
}
static uint64_t settingsSum() { return settingsHash(ms().dsi_theme); }
uint16_t themePackWord()
{
	const uint64_t h = settingsSum();
	return (uint16_t)(h ^ h >> 16 ^ h >> 32 ^ h >> 48) & 0x7FFF;
}
namespace {
#ifndef HOME_GUEST
// Whether an ordinary start may take the pack as well. A note beside it holds the pack's content and a sum over all it was made
// from: every file of the theme and its fonts by name, size, time and place on the card, the settings that choose among them, and
// what of this menu takes part: its decoders and its own pictures (THEME_MAKERS, the Makefile). The same sum: the same pictures,
// also after an update, which brings another menu but no other theme. Its words may be others: at its first start they come out of
// the menu and not out of the pack, and the pack is put together again. Anything else, or a folder that cannot
// be read to its end: they are decoded, as after a change on a computer. A start notes only what the one before it had decoded
// alike: a picture the card gave wrongly once is not kept.
struct Note {
	uint32_t magic = 0x3154424Eu, size = sizeof(Note);      // "NBT1"
	uint64_t from = 0, content = 0, build = 0;              // build: the menu whose words two starts read alike; 0: only one has
};
Note s_note;                                          // what the card has; from 0: nothing
uint64_t s_from = 0;
bool s_new = false;                                   // a picture that was not in the pack

std::string notePath() { return packDir() + "/warm.sum"; }

// A folder and the folders in it. readdir() drops the size and the time the device hands over with each name, and stat() would
// walk the folder again for every file.
bool folderSum(uint64_t &h, const std::string &path, bool inside)
{
	DIR *const dir = opendir(path.c_str());
	const uint32_t there = dir != nullptr;
	h = ThemePack::fnv(h, &there, sizeof there);
	if (!dir)
		return true;
	const devoptab_t *const device = devoptab_list[dir->dirData->device];
	bool good = device && device->dirnext_r;
	std::vector<std::string> folders;
	while (good) {
		struct stat st = {};
		char *const name = dir->fileData.d_name;
		errno = 0;
		_REENT->deviceData = device->deviceData;
		if (device->dirnext_r(_REENT, dir->dirData, name, &st) != 0) {
			good = errno == ENOENT;
			break;
		}
		if (!strcmp(name, ".") || !strcmp(name, ".."))
			continue;
		// st_ino: its first cluster. Files out of one archive often have one time, and pictures of one shape one size.
		const uint32_t file[4] = {(uint32_t)st.st_size, (uint32_t)st.st_mtime, (uint32_t)S_ISDIR(st.st_mode), (uint32_t)st.st_ino};
		h = ThemePack::fnv(ThemePack::fnv(h, name, strlen(name) + 1), file, sizeof file);
		if (inside && S_ISDIR(st.st_mode))
			folders.push_back(path + "/" + name);
	}
	closedir(dir);
	for (size_t i = 0; good && i < folders.size(); ++i)
		good = folderSum(h, folders[i], false);
	return good;
}

// Which menu this is.
uint64_t thisBuild()
{
	static const char build[] = __DATE__ " " __TIME__;      // the commit's time (SOURCE_DATE_EPOCH)
	struct stat st = {};
	stat((std::string(sys().isRunFromSD() ? "sd:" : "fat:") + "/_nds/TWiLightMenu/dsimenu.srldr").c_str(), &st);
	const uint32_t file[2] = {(uint32_t)st.st_size, (uint32_t)st.st_mtime};
	return ThemePack::fnv(ThemePack::fnv(ThemePack::kSeed, build, sizeof build), file, sizeof file);
}

// 0: cannot be told.
uint64_t madeFrom()
{
	const std::string card = std::string(sys().isRunFromSD() ? "sd:" : "fat:") + "/_nds/TWiLightMenu/";
	const uint32_t more[] = {THEME_MAKERS, (uint32_t)ms().consoleModel, sys().isRegularDS()};
	uint64_t h = ThemePack::fnv(settingsSum(), more, sizeof more);
	for (const std::string &path : {std::string(tfn().uiDirectory()), card + "extras/fonts/" + ms().font, card + "extras/fonts/Default"}) {
		h = ThemePack::fnv(h, path.c_str(), path.size() + 1);
		if (path.compare(0, 6, "nitro:") != 0 && !folderSum(h, path, true))
			return 0;
	}
	return h ? h : 1;
}

bool notedAsSame()
{
	FILE *const f = fopen(notePath().c_str(), "rb");
	if (!f)
		return false;
	const Note want;
	Note n;
	if (fread(&n, 1, sizeof n, f) == sizeof n && n.magic == want.magic && n.size == want.size)
		s_note = n;
	fclose(f);
	return s_note.from && (s_from = madeFrom()) == s_note.from;
}

// The pack with this content is on the card now. written: this start wrote it, so its words came from the card once. If that read
// failed, they are the built-in English ones: the next start gathers them again.
void noteDown(uint64_t content, bool written)
{
	if (!s_from)
		s_from = madeFrom();
	const uint64_t build = written ? 0 : thisBuild();
	if (!s_from || (s_note.from == s_from && s_note.content == content && s_note.build == build))
		return;
	Note n;
	n.from = s_from;
	n.content = content;
	n.build = build;
	FILE *const f = fopen(notePath().c_str(), "wb");
	if (!f)
		return;
	const bool ok = fwrite(&n, 1, sizeof n, f) == sizeof n;
	firmFile(f, notePath().c_str());
	if (fclose(f) != 0 || !ok)
		unlink(notePath().c_str());
}
#endif

#ifndef HOME_GUEST
// ---- a copy for every theme ----
std::string copyDir() { return packDir() + "/themes"; }
std::string copyPath(const std::string &theme)
{
	const uint64_t h = settingsHash(theme);
	char name[16];
	snprintf(name, sizeof name, "/%08lx.bin", (unsigned long)(uint32_t)(h ^ h >> 32));
	return copyDir() + name;
}
std::string s_warmIs;                                 // whose copy warm.bin is (its path beside the others); "": not known
bool s_live = false;                                  // begin() and end() belong to a live change
bool s_unsettled = false;                             // a live change since the files last changed places
std::string s_asked;                                  // the pictures the theme on screen has asked for, by name (themeWishAdd)
bool s_asks = false;                                  // it is asking now
bool s_photo = false;                                 // the one that is prepared shows the photo (themePackAheadPhoto)
bool s_inAhead = false;                               // themePackAheadStep() works on what themePackGivesWay() would take away

// The files a theme is made of: every name, size and time below its folder, sounds aside; the letters it may use instead of its
// own; and the menu's own program, whose pictures stand in for what a theme does not bring. A folder a step, one that is not there
// counts as that. 0: not to be told.
class Stamp {
public:
	explicit Stamp(const std::string &theme)
	{
		const std::string top = ThemeFilenames(theme).uiDirectory();
		if (top.compare(0, 6, "nitro:") != 0) todo.push_back(top);
		struct stat st;
		const std::string card = std::string(sys().isRunFromSD() ? "sd:" : "fat:") + "/_nds/TWiLightMenu/", own = card + "dsimenu.srldr";
		todo.push_back(card + "extras/fonts/Default");
		if (ms().font != "Default" && !ms().font.empty()) todo.push_back(card + "extras/fonts/" + ms().font);
		if (stat(own.c_str(), &st) == 0) more(st.st_size, st.st_mtime);
		else bad = true;
	}
	Stamp(const Stamp &) = delete;
	~Stamp() { if (dir) closedir(dir); }
	bool step()                                       // some 3 ms; false: that was all
	{
		if (bad || (!dir && todo.empty())) return false;
		const uint32_t from = navTicks();
		if (!dir) {
			at = todo.back();
			todo.pop_back();
			dir = opendir(at.c_str());
			h = ThemePack::fnv(h, at.c_str(), at.size() + 1);
			if (!dir) { more(0, 0); return !todo.empty(); }
		}
		NavDirWalk walk(dir, false);
		NavDirWalk::Extra x;
		while (const dirent *e = walk.next(x)) {
			if (e->d_name[0] == '.') continue;
			if (e->d_type == DT_DIR) {
				if (strcasecmp(e->d_name, "sound") && todo.size() < 24) todo.push_back(at + "/" + e->d_name);
				continue;
			}
			struct stat st;
			if (!x.time && !x.size) {
				if (stat((at + "/" + e->d_name).c_str(), &st) != 0) { bad = true; break; }
				x.size = st.st_size; x.time = st.st_mtime;
			}
			h = ThemePack::fnv(h, e->d_name, strlen(e->d_name) + 1);
			more(x.size, x.time);
			if (navTicksToUs(navTicks() - from) >= 3000) return true;
		}
		closedir(dir);
		dir = nullptr;
		return !bad && !todo.empty();
	}
	uint32_t value() const { const uint32_t v = (uint32_t)(h ^ h >> 32); return bad ? 0u : v ? v : 1u; }
private:
	void more(uint32_t size, uint32_t time) { const uint32_t w[2] = {size, time}; h = ThemePack::fnv(h, w, sizeof w); }
	std::vector<std::string> todo;
	std::string at;                                   // the folder that is open
	DIR *dir = nullptr;
	uint64_t h = ThemePack::kSeed;
	bool bad = false;
};
uint32_t stampOf(const std::string &theme) { Stamp s(theme); while (s.step()) {} return s.value(); }

// Recording a live change holds the new pictures twice, and a refused request of the theme's own would be the menu's end. So the
// recording is the one that gives way: whatever a theme can still ask for at once has to fit beside it after every piece.
extern "C" void *__real__malloc_r(struct _reent *, size_t);   // not counted when refused (navNoMemory.cpp): only tries
bool roomToGoOn()
{
	void *room[5];
	int n = 0;
	while (n < 5 && (room[n] = __real__malloc_r(_REENT, 256 * 192 * 2 + 64))) ++n;
	for (int i = 0; i < n; ++i) free(room[i]);
	return n == 5;
}
void recordingGivesWay()
{
	if (!s_live || !s_rec || roomToGoOn()) return;
	themeDid("record gave way", s_rec->bytes() >> 10);
	delete s_rec;
	s_rec = nullptr;
	s_mode = Off;
}

std::string partPath() { return copyDir() + "/new.tmp"; }   // a copy while it is written

void foldersMade()
{
	mkdir((std::string(sys().isRunFromSD() ? "sd:" : "fat:") + "/_nds/nds-bootstrap").c_str(), 0777);
	mkdir(packDir().c_str(), 0777);
	mkdir(copyDir().c_str(), 0777);
}

struct Ahead {
	std::string theme;
	ThemeAhead state = ThemeAhead::Nothing;
	std::unique_ptr<Stamp> stamp;
	FILE *f = nullptr;
	uint8_t *data = nullptr;
	uint32_t bytes = 0, have = 0;
	std::unique_ptr<ThemeMaker> maker, leaving;       // leaving: nobody wants that one any more, but its thread has not finished
	uint32_t is = 0;                                  // the stamp of the copy being made
	uint16_t own = 0;                                 // its colour, if it was made here
	bool put = false;                                 // the new copy is on its way to the card
	bool keeps = false;                               // it is the theme on screen: out of s_rec (themePackKeep), or it came before its copy was written
	std::string then;                                 // wanted meanwhile, and next
	bool whole() const { return state == ThemeAhead::Ready || (put && !keeps); }   // the change can have it; the card may still be getting it
	void drop()
	{
		if (put) { if (f) fclose(f); f = nullptr; unlink(partPath().c_str()); }
		gone();
	}
	// Its memory only, and what there is of the file stays: this one is called from inside a request for memory (themePackGivesWay),
	// so nothing in here may ask for any or touch the card's folders. RV/tests/main-stack counts the way through it.
	void gone()
	{
		if (f) fclose(f);
		put = keeps = false; own = 0;
		if (maker && !maker->idle() && !leaving) leaving = std::move(maker);
		maker.reset();
		free(data);
		f = nullptr; data = nullptr; bytes = have = 0;
		stamp.reset(); theme.clear(); then.clear(); state = ThemeAhead::Nothing;
	}
} s_ahead;
#endif

void stats(uint32_t mode, uint32_t why)
{
	themePackLastLoad.mode = mode;
	themePackLastLoad.why = why;
}

// A packed file in memory; false: it is not what was written, or for another theme.
bool takePacked(const void *data, uint32_t bytes)
{
	ThemePack::PackedSource *const packed = new ThemePack::PackedSource(data, bytes, gamePreviewLz4Frame);
	s_source = packed;
	if (packed->open() && s_reader.open(*s_source, s_key)) {
		s_mode = Take;
		return true;
	}
	delete s_source;
	s_source = nullptr;
	return false;
}

// The card's copy; false: there is none for this theme (stats say why).
bool takeFromCard()
{
	s_file = fopen(packPath().c_str(), "rb");
	if (!s_file)                        // the power went between the old one's end and the new one's name: the new one is whole
		s_file = fopen(newPath().c_str(), "rb");
	if (!s_file) {
		stats(Off, ThemePackNoFile);
		return false;
	}
	setvbuf(s_file, NULL, _IONBF, 0);   // the entries' reads go straight into the textures' buffers
	s_source = new ThemePack::FileSource(s_file);
	ThemePack::Header h;
	uint32_t packed = 0;
	if (!ThemePack::peek(s_file, h, &packed)) {
		stats(Off, ThemePackBadHeader);
	} else if (h.key != s_key || (s_content && h.content != s_content)) {
		stats(Off, ThemePackOtherKey);
	} else if (packed) {                // in one go, whole sectors into an aligned buffer: the card's fastest way
		delete s_source;
		s_source = nullptr;
		s_packed = memalign(32, (packed + 511u) & ~511u);
		const bool there = s_packed && fseek(s_file, 0, SEEK_SET) == 0 && fread(s_packed, 1, (packed + 511u) & ~511u, s_file) == packed;
		fclose(s_file);
		s_file = nullptr;
		if (there && takePacked(s_packed, packed)) {
			stats(Take, ThemePackOk);
			return true;
		}
		free(s_packed);
		s_packed = nullptr;
		stats(Off, ThemePackBadHeader);
		return false;
	} else if (!s_reader.open(*s_source, s_key)) {
		stats(Off, ThemePackBadHeader);
	} else {
		s_mode = Take;
		stats(Take, ThemePackOk);
		return true;
	}
	delete s_source;
	s_source = nullptr;
	fclose(s_file);
	s_file = nullptr;
	return false;
}

void begin()
{
#ifndef HOME_GUEST
	s_asked.clear();
	s_asks = true;
#endif
	themePackLastLoad.mode = Off;
	themePackLastLoad.why = ThemePackOk;
	themePackLastLoad.textures = themePackLastLoad.missed = themePackLastLoad.bytes = themePackLastLoad.written = 0;
	s_key = packKey();
#ifdef HOME_GUEST
	// The arena's copy first (nothing to read from the card), then the file.
	const HomeGuestBoot *b = hgBoot();
	if (b && b->abiMinor >= 3u && b->warmAddress && b->warmBytes && ThemePack::PackedSource::is((const void *)(uintptr_t)b->warmAddress, b->warmBytes)) {
		if (takePacked((const void *)(uintptr_t)b->warmAddress, b->warmBytes)) {
			stats(Take, ThemePackFromArena);
			return;
		}                              // a game wrote into it, or it is another theme's: the card's copy
	} else if (b && b->abiMinor >= 3u && b->warmAddress && b->warmBytes) {
		s_source = new ThemePack::MemorySource((const void *)(uintptr_t)b->warmAddress, b->warmBytes);
		if (s_reader.open(*s_source, s_key)) {
			s_mode = Take;
			stats(Take, ThemePackFromArena);
			return;
		}
		delete s_source;
		s_source = nullptr;
	}
	takeFromCard();
#else
	if (s_live) {
		delete s_rec;                    // the last theme's was never written: no matter, it is decoded again when it is chosen
		s_rec = nullptr;
		if (s_ahead.whole() && s_ahead.theme == ms().dsi_theme && takePacked(s_ahead.data, s_ahead.bytes)) {
			stats(Take, ThemePackFromArena);
			return;
		}
		s_ahead.drop();
		if (!roomToGoOn()) {
			stats(Off, ThemePackNoRam);
			return;
		}
		s_rec = new ThemePack::Recorder;
		s_mode = Record;
		stats(Record, ThemePackOk);
		return;
	}
	// Straight after Home, or after the Settings or the manual with nothing changed that names a file of the pack: it is
	// what the last start checked or made, and the card has not left the console since. Any other start looks at the theme's
	// folders first, or a theme changed on a computer would never be seen.
	if ((homeSwitchFollowsHome() && !homeSwitchFromPage()) || homePaperKept(themePackWord())) {
		if (takeFromCard()) {
			s_warmIs = copyPath(ms().dsi_theme);
			return;
		}
	} else if (dsiFeatures() && notedAsSame()) {
		s_content = s_note.content;
		const bool taken = takeFromCard();
		s_content = 0;
		if (taken) {
			s_warmIs = copyPath(ms().dsi_theme);
			if (s_note.build != thisBuild())
				s_rec = new ThemePack::Recorder;        // the first start after an update: gathered again as it is taken
			return;
		}
	}
	// The recording holds a copy of every texture until the end (about half a
	// MiB for the DSi theme): only with the DSi's RAM, where Home exists.
	if (!dsiFeatures()) {
		stats(Off, ThemePackNoRam);
		return;
	}
	s_rec = new ThemePack::Recorder;
	s_mode = Record;
	stats(Record, ThemePackOk);
#endif
}

void end()
{
#ifndef HOME_GUEST
	s_asks = false;
#endif
	const bool taken = s_mode == Take;
	if (taken) {
		s_reader.close();
		delete s_source;
		s_source = nullptr;
		if (s_file)
			fclose(s_file);
		s_file = nullptr;
		free(s_packed);
		s_packed = nullptr;
		s_mode = Off;
#ifndef HOME_GUEST
		if (s_live) {
			if (s_ahead.put) s_ahead.keeps = true;   // the card gets the rest of it now (themePackAheadStep)
			else s_ahead.drop();
		}
#endif
		logPrint("themePack: %lu textures from the pack (%lu bytes), %lu decoded\n", (unsigned long)themePackLastLoad.textures,
		         (unsigned long)themePackLastLoad.bytes, (unsigned long)themePackLastLoad.missed);
		if (!s_rec)
			return;
	} else if (s_mode != Record) {
		return;
	}
	s_mode = Off;
#ifndef HOME_GUEST
	if (s_live) return;                 // written when nothing moves (themePackSettle)
#endif
	ThemePack::Recorder *rec = s_rec;
	s_rec = nullptr;
	if (rec->overflow()) {
		stats(Record, ThemePackTooBig);
		delete rec;
		return;
	}
	const uint64_t content = rec->content();
	uint32_t plain = 0;
	rec->table(&plain);
	const bool small = plain <= THEME_PACK_PACKED;
	const std::string path = packPath();
	FILE *old = fopen(path.c_str(), "rb");
	bool good = false;                  // the one that is there holds this very theme, only not in the form we write
	if (old) {
		ThemePack::Header h;
		uint32_t packed = 0;
		good = ThemePack::peek(old, h, &packed) && h.key == s_key && h.content == content && h.count == rec->count();
		fclose(old);
		if (good && !packed == small) {
			stats(Record, ThemePackSame);
#ifndef HOME_GUEST
			noteDown(content, false);
			s_warmIs = copyPath(ms().dsi_theme);
#endif
			delete rec;
			return;
		}
	}
	// Written whole under another name, then renamed: a pack cut short by a
	// power-off is never under the pack's name.
	const std::string tmp = newPath();
	mkdir((std::string(sys().isRunFromSD() ? "sd:" : "fat:") + "/_nds/nds-bootstrap").c_str(), 0777);
	mkdir(packDir().c_str(), 0777);
	s_writing = true;
	bool ok = false;
#ifndef HOME_GUEST
	const uint32_t stamp = stampOf(ms().dsi_theme);
#else
	const uint32_t stamp = 0;
#endif
	FILE *f = fopen(tmp.c_str(), "wb");
	if (f) {
		ok = !small && rec->writePacked(f, s_key, stamp);
		if (!ok) {                      // the plain one: as before
			firmFile(f, tmp.c_str());
			fclose(f);
			f = fopen(tmp.c_str(), "wb");
			ok = f && rec->write(f, s_key, stamp);
		}
		if (f)
			firmFile(f, tmp.c_str());
		ok = f && (fclose(f) == 0) && ok;
		if (ok || !good)
			unlink(path.c_str());
		ok = ok && rename(tmp.c_str(), path.c_str()) == 0;
		if (!ok)
			unlink(tmp.c_str());
	}
	s_writing = false;
#ifndef HOME_GUEST
	s_warmIs = ok ? copyPath(ms().dsi_theme) : "";
	if (ok && taken && !s_new)                      // its pictures are the noted ones
		noteDown(content, true);
#endif
	themePackLastLoad.written = ok ? 1u : 0u;
	stats(Record, ok ? ThemePackOk : ThemePackWriteFailed);
	logPrint("themePack: %s (%lu textures, %lu bytes)\n", ok ? "written" : "write failed", (unsigned long)rec->count(),
	         (unsigned long)themePackLastLoad.bytes);
	delete rec;
}

} // namespace

bool themePackTake(Texture &t, const std::string &a, const std::string &b, const std::string &c)
{
#ifndef HOME_GUEST
	if (s_asks) themeWishAdd(s_asked, a, b, c);
#endif
	if (s_mode != Take)
		return false;
	const ThemePack::Entry *e = s_reader.next(ThemePack::pathHash(a, b, c));
	if (e && ThemePackAccess::fill(t, *e, s_reader)) {
		if (s_rec)
			s_rec->add(ThemePack::pathHash(a, b, c), ThemePackAccess::state(t));
		themePackLastLoad.textures = themePackLastLoad.textures + 1;
		themePackLastLoad.bytes = themePackLastLoad.bytes + (e->paletteWords + e->textureWords) * 2u;
		return true;
	}
	themePackLastLoad.missed = themePackLastLoad.missed + 1;
#ifdef THEME_TRIAL
	navLogNote(("theme file: " + a.substr(a.size() > 100 ? a.size() - 100 : 0)).c_str());
#endif
	return false;
}

void themePackRecord(const Texture &t, const std::string &a, const std::string &b, const std::string &c)
{
	if (!s_rec)
		return;
#ifndef HOME_GUEST
	s_new = true;
#endif
	const ThemePack::TexState s = ThemePackAccess::state(t);
	s_rec->add(ThemePack::pathHash(a, b, c), s);
#ifndef HOME_GUEST
	recordingGivesWay();
#endif
	themePackLastLoad.textures = themePackLastLoad.textures + 1;
	themePackLastLoad.bytes = themePackLastLoad.bytes + (s.paletteWords + s.textureWords) * 2u;
}

void themeTexturesLoad()
{
	if (ms().theme == TWLSettings::EThemeHBL)
		tex().loadHBTheme();
	else if (ms().theme == TWLSettings::EThemeSaturn)
		tex().loadSaturnTheme();
	else if (ms().theme == TWLSettings::ETheme3DS)
		tex().load3DSTheme();
	else
		tex().loadDSiTheme();
	tex().loadIconUnknownTexture();   // the row wants it at any time; every other icon is loaded where it is used
#ifndef HOME_GUEST
	// The wallpaper without the photo, on which cases and folders stand. It is no wish of every theme's: ThemeMaker knows who has it.
	const bool asks = s_asks;
	s_asks = false;
	if (ms().theme == TWLSettings::EThemeDSi && !ms().macroMode) tex().loadPlainTop();
	s_asks = asks;
#else
	if (ms().theme == TWLSettings::EThemeDSi && !ms().macroMode && ms().showBoxArt != 0) tex().loadPlainTop();   // out of the prepared theme: from its file it is a quarter of a second
#endif
}

// The translated strings (langInit's result): an entry of type kStrings, its
// bytes each string's length (u32) and bytes, 4-byte aligned, in language.inl's
// order. Keyed by the language file's path (the language is in it).
namespace {
constexpr uint32_t kStrings = 0x0F0010u;
}

bool themePackTakeStrings(const char *path, std::string *const *strings, size_t count, size_t all)
{
	if (s_mode != Take || !path || s_rec)       // s_rec: another menu's words
		return false;
	const ThemePack::Entry *e = s_reader.next(ThemePack::pathHash("strings", path, ""));
	bool ok = false;
	if (e && e->type == kStrings && e->texLength == all && !e->paletteWords) {
		std::unique_ptr<u16[]> data = std::make_unique<u16[]>(e->textureWords ? e->textureWords : 1u);
		if (s_reader.read(*e, nullptr, data.get())) {
			const uint8_t *p = (const uint8_t *)data.get(), *end = p + e->textureWords * 2u;
			std::vector<std::string> got;
			got.reserve(count);
			for (size_t i = 0; i < count; ++i) {
				uint32_t n;
				if (end - p < 4)
					break;
				memcpy(&n, p, 4);
				p += 4;
				if ((uint32_t)(end - p) < n)
					break;
				got.emplace_back((const char *)p, n);
				p += (n + 3u) & ~3u;
				if (p > end)
					break;
			}
			if (got.size() == count) {
				for (size_t i = 0; i < count; ++i)
					*strings[i] = std::move(got[i]);
				ok = true;
				themePackLastLoad.textures = themePackLastLoad.textures + 1;
				themePackLastLoad.bytes = themePackLastLoad.bytes + e->textureWords * 2u;
			}
		}
	}
	if (!ok)
		themePackLastLoad.missed = themePackLastLoad.missed + 1;
	return ok;
}

void themePackRecordStrings(const char *path, std::string *const *strings, size_t count)
{
	if (!s_rec || !path)
		return;
	std::vector<uint8_t> blob;
	for (size_t i = 0; i < count; ++i) {
		const uint32_t n = (uint32_t)strings[i]->size();
		const size_t at = blob.size();
		blob.resize(at + 4 + ((n + 3u) & ~3u), 0);
		memcpy(blob.data() + at, &n, 4);
		memcpy(blob.data() + at + 4, strings[i]->data(), n);
	}
	std::vector<uint16_t> words(blob.size() / 2);
	if (!blob.empty())
		memcpy(words.data(), blob.data(), blob.size());
	ThemePack::TexState s;
	s.type = kStrings;
	s.texLength = (uint32_t)count;
	s.texture = words.data();
	s.textureWords = (uint32_t)words.size();
	s_rec->add(ThemePack::pathHash("strings", path, ""), s);
	themePackLastLoad.textures = themePackLastLoad.textures + 1;
}

void themePackBegin() { begin(); }
void themePackEnd() { end(); }

#ifndef HOME_GUEST
void themePackLive(bool on) { s_live = on; s_unsettled = true; }

void themePackAhead(const std::string &theme)
{
	if (s_ahead.keeps) {                              // the last theme's copy is written first
		s_ahead.then = theme == ms().dsi_theme ? "" : theme;
		return;
	}
	if (s_ahead.theme == theme) return;
	s_ahead.drop();
	if (theme.empty() || theme == ms().dsi_theme) return;
	s_ahead.theme = theme;
	s_ahead.state = ThemeAhead::Works;
}
void themePackAnew()
{
	s_ahead.drop();
	s_ahead.theme = ms().dsi_theme;
	s_ahead.state = ThemeAhead::Works;
}
bool themePackKeep()
{
	if (!s_unsettled || !s_rec || s_mode != Off || s_ahead.leaving || s_ahead.state == ThemeAhead::Works || s_ahead.state == ThemeAhead::Ready) return false;
	s_ahead.drop();
	s_ahead.theme = ms().dsi_theme;
	s_ahead.state = ThemeAhead::Works;
	return s_ahead.keeps = true;
}
uint16_t themePackMadeColour() { return s_ahead.maker ? s_ahead.maker->colour() : s_ahead.own; }
uint16_t themePackAheadColour(const std::string &theme)
{
	Ahead &a = s_ahead;
	if (a.theme != theme || s_mode != Off) return 0;
	if (const uint16_t made = themePackMadeColour(); made || !a.whole()) return made;
	struct Inside { Inside() { s_inAhead = true; } ~Inside() { s_inAhead = false; } } inside;
	ThemePack::PackedSource packed(a.data, a.bytes, gamePreviewLz4Frame);
	ThemePack::Reader rd;
	if (!packed.open() || !rd.open(packed, packKey(theme))) return 0;
	// As ThemeTextures::loadBackgrounds() asks for them.
	const uint64_t names[2] = {s_photo ? ThemePack::pathHash(TFN_BG_TOPPHOTOBG, TFN_BG_TOPBG, TFN_FALLBACK_BG_TOPPHOTOBG) : ThemePack::pathHash(TFN_BG_TOPBG, TFN_FALLBACK_BG_TOPBG, ""),
	                           ThemePack::pathHash(TFN_BG_BOTTOMBG, TFN_FALLBACK_BG_BOTTOMBG, "")};
	ThemeColour c;
	bool all = true;
	for (int i = 0; all && i < 2; ++i) {
		const ThemePack::Entry *const e = rd.next(names[i]);
		void *const room = e ? themePackTry((e->textureWords + e->paletteWords) * 2u + 1024u) : nullptr;   // or it is told when the theme has come
		free(room);
		Texture picture(nullptr, 0);
		all = room && ThemePackAccess::fill(picture, *e, rd) && ThemeTextures::mainColourAdd(c, picture);
	}
	rd.close();
	return all ? c.colour() : 0;
}
ThemeAhead themePackAheadOf(const std::string &theme)
{
	const Ahead &a = s_ahead;
	if (a.keeps) return !theme.empty() && a.then == theme ? ThemeAhead::Works : ThemeAhead::Nothing;
	return a.theme != theme ? ThemeAhead::Nothing : a.whole() ? ThemeAhead::Ready : a.state;
}

void themePackAdd(ThemePack::Recorder &rec, const Texture &t, const std::string &a, const std::string &b, const std::string &c)
{
	rec.add(ThemePack::pathHash(a, b, c), ThemePackAccess::state(t));
}
bool themePackAddFont(ThemePack::Recorder &rec, FILE *there, const char *path)
{
	const std::unique_ptr<FontGraphic> f(new (std::nothrow) FontGraphic(there));
	if (!f) return false;
	const size_t was = rec.count();
	ThemePackAccess::recordFont(rec, ThemePack::pathHash("font", path, ""), *f);
	return rec.count() != was;
}
void themePackInto(ThemePack::Recorder *rec)
{
	static ThemePack::Recorder *wasRec = nullptr;
	static Mode was = Off;
	if (rec) { wasRec = s_rec; was = s_mode; s_rec = rec; s_mode = Record; }
	else { s_rec = wasRec; s_mode = was; }
}
bool themePackRoom() { return roomToGoOn(); }
void *themePackTry(uint32_t bytes) { return __real__malloc_r(_REENT, bytes); }

void themePackHurry()
{
	s_ahead.leaving.reset();                          // waits for its thread
	if (s_ahead.maker) s_ahead.maker->hurry();
}
void themePackStill(const std::string &theme, void (*each)())
{
	Ahead &a = s_ahead;
	for (;;) {
		if ((a.keeps ? a.then : a.theme) != theme) themePackAhead(theme);   // the last one's is written first
		if (a.state != ThemeAhead::Works || a.whole()) break;
		themePackHurry();
		themePackAheadStep();
		each();
	}
	if (a.theme != theme || !a.whole()) a.drop();
}
void themePackAheadPhoto(bool shows) { s_photo = shows; }
int themePackAheadDoes()                              // 1 stamp 2 read; 10 and up: the maker's phase; 30 the new copy goes to the card
{
	const Ahead &a = s_ahead;
	return a.maker ? 10 + a.maker->does() : a.put ? 30 : a.f ? 2 : 1;
}

// Only what would make the next change quicker. mayWait: the caller holds nothing the thread below could want (the heap's lock).
bool themePackGivesWay(bool mayWait)
{
	Ahead &a = s_ahead;
	if (s_live || s_inAhead || (!a.maker && !a.leaving && !a.data && !(s_rec && s_mode == Off))) return false;
	const auto works = [&a] { return (a.maker && !a.maker->idle()) || (a.leaving && !a.leaving->idle()); };
	if (works() && !mayWait) return false;
	themeDid("gave way", mayWait);
	while (works()) swiWaitForVBlank();
	a.leaving.reset();
	if (a.maker || a.data) {
		std::string theme = std::move(a.theme);       // (nothing is asked for in here)
		a.gone();
		a.theme = std::move(theme);
		a.state = ThemeAhead::NoRoom;                 // until somebody wants another one
	}
	if (s_rec && s_mode == Off) { delete s_rec; s_rec = nullptr; }
	return true;
}

ThemeAhead themePackAheadStep()
{
	Ahead &a = s_ahead;
	struct Inside { Inside() { s_inAhead = true; } ~Inside() { s_inAhead = false; } } inside;
	if (a.leaving && a.leaving->idle()) a.leaving.reset();
	if (a.state != ThemeAhead::Works) return a.state;
	auto ends = [&a](ThemeAhead how) {
		if (a.f) fclose(a.f);
		a.f = nullptr;
		a.stamp.reset();
		if (how != ThemeAhead::Ready) { free(a.data); a.data = nullptr; }
		if (a.keeps) {                                // it is on screen: nobody waits for it
			delete s_rec;
			s_rec = nullptr;
			const std::string then = std::move(a.then);
			a.drop();
			if (then.empty()) return how;
			a.theme = then;
			return a.state = ThemeAhead::Works;
		}
		return a.state = how;
	};
	if (a.maker) {
		const ThemeMaker::State s = a.maker->step();
		if (s == ThemeMaker::State::Works) return a.state;
		if (s == ThemeMaker::State::Whole) a.data = a.maker->take(a.bytes), a.own = a.maker->colour();
		a.maker.reset();
		if (s != ThemeMaker::State::Whole) return ends(s == ThemeMaker::State::NoRoom ? ThemeAhead::NoRoom : ThemeAhead::NoCopy);
		a.put = true;
		return a.state;
	}
	if (a.put) {
		// The file is closed after each piece: a game may be started, or the power go, at any time. What is left then is a whole
		// file under the working name, and the next copy begins with it anew.
		const uint32_t n = std::min<uint32_t>(16384u, a.bytes - a.have);
		FILE *f = fopen(partPath().c_str(), a.have ? "ab" : "wb");
		if (!f && !a.have) {                          // the first copy on this card
			foldersMade();
			f = fopen(partPath().c_str(), "wb");
		}
		if (f) setvbuf(f, NULL, _IONBF, 0);
		bool ok = f && fwrite(a.data + a.have, 1, n, f) == n;
		if (f) ok = fclose(f) == 0 && ok;
		a.have += n;
		if (ok && a.have < a.bytes) return a.state;
		a.put = false;                                // not written: it serves this once
		const std::string mine = copyPath(a.theme);
		if (ok) unlink(mine.c_str());
		if (!ok || rename(partPath().c_str(), mine.c_str()) != 0) unlink(partPath().c_str());
		else if (a.keeps && s_warmIs == mine) s_warmIs.clear();   // Home's is the older one
		return ends(ThemeAhead::Ready);
	}
	auto make = [&a] {                                // there is no copy of it, or of another state of it
		if (a.leaving) return false;                  // (its memory comes first)
		if (a.f) fclose(a.f);
		a.f = nullptr;
		a.stamp.reset();
		if (a.keeps) {
			if (!s_rec || s_rec->overflow()) return true;     // then there is none
			a.maker.reset(new (std::nothrow) ThemeMaker(std::move(*s_rec), s_key, a.is));
			delete s_rec;
			s_rec = nullptr;
		} else a.maker.reset(new (std::nothrow) ThemeMaker(a.theme, s_asked, s_photo, packKey(a.theme), a.is));
		return true;
	};
	if (!a.f) {
		if (!a.stamp) { a.stamp = std::make_unique<Stamp>(a.theme); return a.state; }
		if (a.stamp->step()) return a.state;
		const uint32_t stamp = a.is = a.stamp->value();
		if (!stamp) return ends(ThemeAhead::NoCopy);
		const std::string mine = copyPath(a.theme);   // the theme that was just left: Home still has its copy (themePackSettle)
		a.f = fopen((s_unsettled && s_warmIs == mine ? packPath() : mine).c_str(), "rb");
		if (!a.f) return make() && !a.maker ? ends(ThemeAhead::NoRoom) : a.state;
		setvbuf(a.f, NULL, _IONBF, 0);
		ThemePack::Header h;
		if (!ThemePack::peek(a.f, h, &a.bytes) || !a.bytes || h.key != packKey(a.theme) || h.stamp != stamp) {
			fclose(a.f);
			a.f = nullptr; a.bytes = 0;
			return make() && !a.maker ? ends(ThemeAhead::NoRoom) : a.state;
		}
		if (a.keeps) return ends(ThemeAhead::NoCopy);   // the one that is there will do
		a.data = (uint8_t *)memalign(32, (a.bytes + 511u) & ~511u);
		if (!a.data) return ends(ThemeAhead::NoRoom);
		return fseek(a.f, 0, SEEK_SET) == 0 ? a.state : ends(ThemeAhead::NoCopy);
	}
	const uint32_t whole = (a.bytes + 511u) & ~511u, n = std::min<uint32_t>(16384u, whole - a.have);
	const uint32_t got = fread(a.data + a.have, 1, n, a.f);
	a.have += got;
	if (a.have >= a.bytes) return ends(ThemeAhead::Ready);
	return got == n ? a.state : ends(ThemeAhead::NoCopy);
}

bool themePackRests()
{
	if (s_ahead.leaving && s_ahead.leaving->idle()) s_ahead.leaving.reset();      // themePackAheadStep() is not asked while the other card is in front
	return s_ahead.state != ThemeAhead::Works && !s_ahead.leaving;
}
uint32_t themePackHeld() { return (s_rec ? s_rec->bytes() : 0u) + (s_ahead.maker ? s_ahead.maker->held() : 0u) + (s_ahead.data ? (s_ahead.bytes + 511u) & ~511u : 0u); }

// Home takes warm.bin: it has to be the theme that is shown. Two new names, nothing is copied; the power going in between leaves
// warm.bin missing or another theme's, and either is known by its key and its paths: Home and the next start decode.
void themePackSettle()
{
	if (!s_unsettled) return;
	struct Inside { Inside() { s_inAhead = true; } ~Inside() { s_inAhead = false; } } inside;
	const std::string mine = copyPath(ms().dsi_theme), warm = packPath();
	s_unsettled = false;
	s_writing = true;
	foldersMade();
	if (s_rec) {
		ThemePack::Recorder *const rec = s_rec;
		s_rec = nullptr;
		const uint32_t stamp = rec->overflow() ? 0u : stampOf(ms().dsi_theme);
		const std::string tmp = newPath();
		FILE *const f = stamp ? fopen(tmp.c_str(), "wb") : nullptr;
		bool ok = f && rec->writePacked(f, s_key, stamp);
		if (f) ok = fclose(f) == 0 && ok;
		if (ok) {
			if (s_warmIs == mine) s_warmIs.clear();
			unlink(mine.c_str());
			ok = rename(tmp.c_str(), mine.c_str()) == 0;
		}
		if (!ok) unlink(tmp.c_str());
		delete rec;
	}
	if (s_warmIs != mine) {
		if (s_warmIs.empty()) unlink(warm.c_str());
		else { unlink(s_warmIs.c_str()); rename(warm.c_str(), s_warmIs.c_str()); }
		s_warmIs = rename(mine.c_str(), warm.c_str()) == 0 ? mine : "";
	}
	s_writing = false;
}
// The menu is left for a game or a page before it was quiet enough. A copy that is not written yet stays out: that would take a second.
void themePackSettleNow()
{
	if (!s_unsettled || s_rec) return;
	const bool fresh = s_ahead.keeps;      // then the one that is on the card, if there is one, was made of older files: Home must not get it
	s_ahead.drop();
	if (fresh) s_unsettled = false;
	else themePackSettle();
}
#endif

// Fonts are keyed apart from textures ("font" before the path).
bool themePackTakeFont(FontGraphic &f, const char *path)
{
	if (s_mode != Take || !path)
		return false;
	const ThemePack::Entry *e = s_reader.next(ThemePack::pathHash("font", path, ""));
	if (e && ThemePackAccess::takeFont(f, *e, s_reader)) {
		themePackLastLoad.textures = themePackLastLoad.textures + 1;
		themePackLastLoad.bytes = themePackLastLoad.bytes + e->textureWords * 2u;
		if (s_rec)
			ThemePackAccess::recordFont(*s_rec, ThemePack::pathHash("font", path, ""), f);
		return true;
	}
	themePackLastLoad.missed = themePackLastLoad.missed + 1;
	return false;
}

void themePackRecordFont(const FontGraphic &f, const char *path)
{
	if (!s_rec || !path)
		return;
	const uint32_t before = (uint32_t)s_rec->count();
	ThemePackAccess::recordFont(*s_rec, ThemePack::pathHash("font", path, ""), f);
	if (s_rec->count() != before)
		themePackLastLoad.textures = themePackLastLoad.textures + 1;
}

// A write under a theme folder or the colour tables: the pack may no longer be
// what those files decode to, so it goes (themePack.h rule 2). The pack's own
// writes, and everything else, leave it.
void themePackNoteChange(const char *path)
{
	if (!s_writing && ThemePack::pathAffectsPack(path)) {
#ifndef HOME_GUEST
		s_ahead.drop();
		s_warmIs.clear();
#endif
		unlink(packPath().c_str());
	}
}
