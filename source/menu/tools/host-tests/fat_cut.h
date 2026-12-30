// The card for the power-cut tests: the real FatFs (fatfs-r0.14b, the base of devkitPro's libfat) over sectors in memory, stdio
// led onto it, every written sector recorded with the flushes between; and every card a power cut can leave of that.
#pragma once
#include <cerrno>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <array>
#include <functional>
#include <map>
#include <random>
#include <set>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <unordered_map>
#include <vector>
extern "C" {
#include "ff.h"
#include "diskio.h"
}

// --- the card ---
typedef std::array<BYTE, 512> Sector;
typedef std::map<LBA_t, Sector> Card;
struct Event { bool flush; LBA_t at; Sector data; };
static Card under, card;                 // the card as it stood, and what has been written on it since
static std::vector<Event> events;
static bool refuse = false;              // the card takes no more writes
static int flip = 0;                     // the n-th full sector of data from now comes on the card with one wrong bit
static FATFS fs;
static const LBA_t CardSectors = 64u * 1024 * 1024 / 512 * 5;   // 320 MB: FAT32 with 4 KB clusters
extern "C" {
DSTATUS disk_status(BYTE) { return 0; }
DSTATUS disk_initialize(BYTE) { return 0; }
DRESULT disk_read(BYTE, BYTE *b, LBA_t s, UINT n) {
	for (UINT i = 0; i < n; ++i, b += 512) { auto it = card.find(s + i); if (it == card.end() && (it = under.find(s + i)) == under.end()) memset(b, 0, 512); else memcpy(b, it->second.data(), 512); }
	return RES_OK;
}
DRESULT disk_write(BYTE, const BYTE *b, LBA_t s, UINT n) {
	if (refuse) return RES_ERROR;
	for (UINT i = 0; i < n; ++i, b += 512) { Event e; e.flush = false; e.at = s + i; memcpy(e.data.data(), b, 512); if (flip && fs.fs_type && e.at >= fs.database + 140 && !--flip) e.data[77] ^= 4; card[e.at] = e.data; events.push_back(e); }
	return RES_OK;
}
DRESULT disk_ioctl(BYTE, BYTE cmd, void *b) {
	switch (cmd) {
	case CTRL_SYNC: events.push_back(Event{true, 0, {}}); return RES_OK;
	case GET_SECTOR_COUNT: *(LBA_t *)b = CardSectors; return RES_OK;
	case GET_SECTOR_SIZE: *(WORD *)b = 512; return RES_OK;
	case GET_BLOCK_SIZE: *(DWORD *)b = 1; return RES_OK;
	}
	return RES_PARERR;
}
WCHAR ff_oem2uni(WCHAR c, WORD) { return c < 0x80 ? c : 0; }
WCHAR ff_uni2oem(DWORD c, WORD) { return c < 0x80 ? (WCHAR)c : 0; }
DWORD ff_wtoupper(DWORD c) { return (c >= 'a' && c <= 'z') ? c - 0x20 : c; }
}
static void mount() { memset(&fs, 0, sizeof fs); if (f_mount(&fs, "", 1) != FR_OK) { printf("FAIL: the card does not mount\n"); exit(1); } }

// --- stdio on it, as the console's C library has it: a buffer, then FatFs ---
struct Open { FF_FIL fil; };
static std::map<FILE *, Open *> handles;
static bool noOpen = false;
static int setErr(FRESULT r) { errno = r == FR_OK ? 0 : (r == FR_NO_FILE || r == FR_NO_PATH) ? ENOENT : EIO; return r == FR_OK ? 0 : -1; }
static const char *local(const char *p) { const char *c = strchr(p, ':'); return c ? c + 1 : p; }
static int rd(void *c, char *b, int n) { UINT got = 0; return setErr(f_read(&((Open *)c)->fil, b, n, &got)) ? -1 : (int)got; }
static int wr(void *c, const char *b, int n) {
	UINT put = 0; if (setErr(f_write(&((Open *)c)->fil, b, n, &put))) return -1;
	if ((int)put != n) { errno = ENOSPC; return -1; }
	return n;
}
#ifdef __APPLE__
typedef fpos_t Place;
#else
typedef long Place;
#endif
static Place sk(void *c, Place o, int w) {
	FF_FIL *f = &((Open *)c)->fil; const Place to = w == SEEK_SET ? o : w == SEEK_CUR ? (Place)f_tell(f) + o : (Place)f_size(f) + o;
	return setErr(f_lseek(f, (FSIZE_t)to)) ? -1 : (Place)f_tell(f);
}
static int cl(void *c) { const int r = setErr(f_close(&((Open *)c)->fil)); delete (Open *)c; return r; }
static FILE *ff_fopen(const char *path, const char *mode) {
	if (noOpen) { errno = EIO; return NULL; }
	Open *o = new Open;
	const BYTE m = mode[0] == 'w' ? FA_WRITE | FA_CREATE_ALWAYS : strchr(mode, '+') ? FA_READ | FA_WRITE : FA_READ;
	if (setErr(f_open(&o->fil, local(path), m))) { const int e = errno; delete o; errno = e; return NULL; }
#ifdef __APPLE__
	FILE *f = funopen(o, rd, mode[0] == 'r' && !strchr(mode, '+') ? NULL : wr, sk, cl);
#else
	cookie_io_functions_t io = {[](void *c, char *b, size_t n) -> ssize_t { return rd(c, b, (int)n); },
	                            [](void *c, const char *b, size_t n) -> ssize_t { return wr(c, b, (int)n) < 0 ? 0 : (ssize_t)n; },
	                            [](void *c, off64_t *o, int w) { const long r = sk(c, *o, w); if (r < 0) return -1; *o = r; return 0; }, cl};
	FILE *f = fopencookie(o, mode, io);
#endif
	setvbuf(f, NULL, _IOFBF, 1024);
	handles[f] = o; return f;
}
static int ff_fclose(FILE *f) { handles.erase(f); return fclose(f); }
static int ff_truncate(FILE *f, long n) { FF_FIL *x = &handles.at(f)->fil; const FSIZE_t at = f_tell(x); if (setErr(f_lseek(x, n)) || setErr(f_truncate(x))) return -1; return setErr(f_lseek(x, at < (FSIZE_t)n ? at : n)); }
static int ff_stat(const char *p, struct stat *s) { FF_FILINFO i; memset(s, 0, sizeof *s); if (setErr(f_stat(local(p), &i))) return -1; s->st_size = i.fsize; s->st_mode = i.fattrib & AM_DIR ? S_IFDIR : S_IFREG;
	FF_FIL f; if (!(i.fattrib & AM_DIR) && f_open(&f, local(p), FA_READ) == FR_OK) { s->st_ino = f.obj.sclust; f_close(&f); }   // the first cluster, as on the console
	return 0;
}
static int ff_getAttr(const char *p) { FF_FILINFO i; return setErr(f_stat(local(p), &i)) ? -1 : i.fattrib; }
static int ff_setAttr(const char *p, int a) { return setErr(f_chmod(local(p), (BYTE)a, 0xFF)); }
static int ff_remove(const char *p) { return setErr(f_unlink(local(p))); }
static int ff_rename(const char *a, const char *b) { return setErr(f_rename(local(a), local(b))); }

// --- the checks ---
static int failures = 0;
static void check(bool ok, const std::string &what) { printf("%s: %s\n", ok ? "PASS" : "FAIL", what.c_str()); failures += !ok; }
static std::string slurp(const std::string &p) {
	FF_FIL f; std::string s; if (f_open(&f, p.c_str(), FA_READ) != FR_OK) return "(none)";
	char b[4096]; UINT n; while (f_read(&f, b, sizeof b, &n) == FR_OK && n) s.append(b, n);
	f_close(&f); return s;
}
static void put(const std::string &p, const std::string &s) {
	FF_FIL f; UINT n = 0; if (f_open(&f, p.c_str(), FA_WRITE | FA_CREATE_ALWAYS) != FR_OK || f_write(&f, s.data(), s.size(), &n) != FR_OK || n != s.size() || f_close(&f) != FR_OK) { printf("FAIL: cannot set up %s\n", p.c_str()); exit(1); }
}
static void tree(const std::string &dir, std::map<std::string, std::string> &out) {
	FF_DIR d; FF_FILINFO i; if (f_opendir(&d, dir.c_str()) != FR_OK) return;
	while (f_readdir(&d, &i) == FR_OK && i.fname[0]) { const std::string p = dir + "/" + i.fname; if (i.fattrib & AM_DIR) tree(p, out); else out[p] = slurp(p); }
	f_closedir(&d);
}
// Not one free cluster left; the filling itself is never written.
static void fill() {
	DWORD room = 0; FATFS *p; f_getfree("", &room, &p);
	for (int i = 0; room; ++i) {
		DWORD take = room; FF_FIL f; f_open(&f, ("/filler" + std::to_string(i) + ".nds").c_str(), FA_WRITE | FA_CREATE_NEW);
		while (take && f_expand(&f, (FSIZE_t)take * 4096, 1) != FR_OK) take = take > 1 ? take / 2 : 0;
		f_close(&f); f_getfree("", &room, &p);
		if (!take) { printf("FAIL: the card does not get full\n"); exit(1); }
	}
}
static void settle() { for (auto &x : card) under[x.first] = x.second; card.clear(); }   // all of it stands now

// Every card a power cut in these events can leave: what is written on `base` by then. `want`: asked before a card is built.
static void cuts(const Card &base, const std::vector<Event> &ev, std::mt19937 &rng, int choices, const std::function<void(const Card &, size_t)> &f, const std::function<bool()> &want = [] { return true; }) {
	Card sure = base; std::vector<size_t> loose; std::set<std::vector<size_t>> seen;
	auto one = [&](std::vector<size_t> on, size_t at) { if (!seen.insert(on).second || !want()) return; Card c = sure; for (size_t i : on) c[ev[i].at] = ev[i].data; f(c, at); };
	for (size_t k = 0; k <= ev.size(); ++k) {
		one(loose, k);                                                                      // written in order
		if (loose.size() > 1) for (size_t i = 0; i < loose.size(); ++i) { one({loose[i]}, k); auto v = loose; v.erase(v.begin() + i); one(v, k); }
		if (loose.size() > 2) for (int t = 0; t < choices; ++t) { std::vector<size_t> v; for (size_t i : loose) if (rng() & 1) v.push_back(i); one(v, k); }
		if (k == ev.size()) break;
		if (ev[k].flush) { for (size_t i : loose) sure[ev[i].at] = ev[i].data; loose.clear(); seen.clear(); }
		else loose.push_back(k);
	}
}
