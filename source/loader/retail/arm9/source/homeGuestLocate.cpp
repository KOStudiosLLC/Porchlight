/*
 * Guest Home (HOME_GUEST=1): find the guest image the bootloader installs
 * into the Home arena. The front end only checks what it can cheaply (an HGI1
 * header whose size matches the file) and passes the file's first cluster
 * and size; the bootloader reads it, checks the CRC-32, and installs its
 * built-in stand-in guest when the file is absent or bad.
 * Contract: retail/common/include/homeGuestAbi.h (section 2).
 */
#ifdef HOME_GUEST
#include <cstdio>
#include <cstring>
#include <cerrno>
#include <sys/stat.h>
#include <nds.h>
#include <unistd.h>
#include "home_settings_store.h"
#include "home_trace.h"

#include "configuration.h"
#include "firm.h"
#include "homeGuestAbi.h"
#ifdef HOME_HUD
#include "home_hud.h"
#endif
#ifdef HOME_KEEPER
#include "home_keeper.h"
#endif
#if defined(HOME_HUD) || defined(HOME_KEEPER)
#include "nitrofs.h"
#endif

/* Allocate once before launching the game. Home itself never allocates or
 * changes FAT/directory sectors. An existing malformed store is not replaced. */
static u32 settingsStorePrepare(void) {
    struct stat st;
    if (stat(HGS_STORE_FILE, &st) != 0) {
        if (errno != ENOENT) return 0;
        firmFolder("sd:/_nds/TWiLightMenu/gamesettings");
        const char *tmp = HGS_STORE_FILE ".new";
        FILE *f = fopen(tmp, "wb");
        if (!f) return 0;
        const unsigned char zero[512] = {0};
        bool ok = true;
        for (unsigned i = 0; i < HGS_STORE_SECTORS && ok; ++i)
            ok = fwrite(zero, 1, sizeof zero, f) == sizeof zero;
        firmFile(f, tmp);
        ok = ok && fflush(f) == 0 && fsync(fileno(f)) == 0;
        if (fclose(f) != 0) ok = false;
        if (!ok || rename(tmp, HGS_STORE_FILE) != 0) return 0;
        if (stat(HGS_STORE_FILE, &st) != 0) return 0;
    }
    return S_ISREG(st.st_mode) && st.st_size == HGS_STORE_BYTES && st.st_ino >= 2 ? st.st_ino : 0;
}
#ifdef HOME_KEEPER
/* The newest line of the visit ring by halving: the lines lie in turn, so from the first one on each is one more than the one before it, up to the newest.
 * Ten sectors instead of 512, for a program with the resident part (home_keeper.h): nothing else of the ring matters to it. 0: not to be told this way. */
static u32 traceLine(FILE *f, unsigned slot) {
    static u32 p[128];
    return fseek(f, slot * 512, SEEK_SET) || fread(p, 1, 512, f) != 512 || !hgtValid(p, slot) ? ~0u : p[2];
}
static u32 traceNext(FILE *f) {
    const u32 first = traceLine(f, 0);
    if (first >= 0xfffff000u) return 0;
    if (!first) return 1;
    unsigned in = 0, out = HGS_STORE_SECTORS;
    while (out - in > 1) {
        const unsigned half = (in + out) / 2;
        unsigned at = half;
        u32 line = traceLine(f, at);
        while (line == ~0u && at + 1 < out) line = traceLine(f, ++at); // a damaged one tells nothing
        if (line == first + at) in = at; else out = half;
    }
    const u32 last = first + in;
    return last + 1 + (traceLine(f, last & 511) == ~0u);
}
#endif
// Preallocate before game launch only. Reject unrelated or truncated files.
// Each sector is independent. A torn tail cannot destroy adjacent sessions.
static void tracePrepare(configuration *conf, const char *romTid) {
    struct stat st;
    static u32 block[8][128];
    if (stat(HGT_FILE, &st)) {
        if (errno != ENOENT) return;
        const char *tmp = HGT_FILE ".new";
        if (stat(tmp, &st) == 0 || errno != ENOENT) return;
        FILE *f = fopen(tmp,"wb");
        if (!f) return;
        bool ok = true;
        memset(block,0,sizeof block);
        for (unsigned i=0; i<HGS_STORE_SECTORS && ok; i+=8) {
            for (unsigned j=0;j<8;j++) {
                block[j][0]=HGT_MAGIC;
                block[j][1]=i+j;
                block[j][127]=hgtCheck(block[j]);
            }
            ok=fwrite(block,1,sizeof block,f)==sizeof block;
        }
        firmFile(f, tmp);
        ok = ok && !fflush(f) && !fsync(fileno(f));
        if (fclose(f) || !ok || rename(tmp,HGT_FILE) || stat(HGT_FILE,&st)) return;
    }
    if (!S_ISREG(st.st_mode) || st.st_size != HGS_STORE_BYTES || st.st_ino < 2) return;
    FILE *f=fopen(HGT_FILE,"rb");
    if (!f) return;
#ifdef HOME_KEEPER
    if (!romTid && (conf->homeTraceNext = traceNext(f))) {
        conf->homeTraceCluster = st.st_ino;
        fclose(f);
        return;
    }
#endif
    u32 last=0, valid=0, damaged=HGS_STORE_SECTORS;
    bool stopped=false;
    for (unsigned i=0;i<HGS_STORE_SECTORS;i+=8) {
        if (fread(block,1,sizeof block,f)!=sizeof block) { fclose(f); return; }
        for (unsigned j=0;j<8;j++) {
            const u32 *p=block[j];
            if (!hgtValid(p,i+j)) { damaged=i+j; continue; }
            ++valid;
            if (p[2]>last) last=p[2];
            if (p[2] && (p[5]==HGT_LOST || (p[5]==HGT_EARLY && romTid && !memcmp(&p[3],romTid,4)))) stopped=true;
        }
    }
    fclose(f);
    if (valid >= HGS_STORE_SECTORS-1 && last < 0xfffff000u) {
        // A start of this game stopped while Home got ready before it, or any start right after: that is left out, as long as the line is here.
        if (stopped) conf->valueBits4 |= BIT(2);
        conf->homeTraceCluster=st.st_ino;
        conf->homeTraceNext=last+1+((last & 511)==damaged);
    }
}
#if defined(HOME_SOUND_TEST) && HOME_SOUND_TEST
/* The sound route's test kit starts its own small program in place of Home
 * and leaves Home's files on the card alone (no warm set is loaded). */
#undef HGA_GUEST_FILE
#define HGA_GUEST_FILE "sd:/_nds/nds-bootstrap/home/soundtest.hgi"
#endif
#if defined(HOME_HW_STANDIN) && HOME_HW_STANDIN
/* The first console visit of the hardware session starts its stand-in in place
 * of Home and leaves Home's files on the card alone (no warm set is loaded). */
#undef HGA_GUEST_FILE
#define HGA_GUEST_FILE "sd:/_nds/nds-bootstrap/home/hwstandin.hgi"
#endif
bool homeGuestThere(void) {
	struct stat info;
	return stat(HGA_GUEST_FILE, &info) == 0 && S_ISREG(info.st_mode) && info.st_ino >= 2;
}
#ifdef HOME_HOP
/* A game that waits holds the loader's part and Home's supervisor as they were in its start: it comes back only while the two files are the same ones. */
int homeSoftware(const char* loader, unsigned software[2]) {
	const char* const file[2] = { loader, HGA_GUEST_FILE };
	struct stat info;
	for (int i = 0; i < 2; ++i) {
		if (!file[i] || stat(file[i], &info)) return 0;
		software[i] = ((unsigned)info.st_size * 0x9E3779B1u) ^ (unsigned)info.st_mtime;
	}
	return 1;
}
#endif
#ifdef HOME_KEEPER
/* Where the resident part for a program that owns all of main memory, and Home's supervisor, are in the loader's own file (home_keeper.h). */
void homeKeeperLocate(configuration* conf) {
	conf->homeKeeperOffset = conf->homeKeeperBytes = 0;
	if (FILE* p = std::fopen("nitro:/homekeeper.bin", "rb")) {
		if (!std::fseek(p, 0, SEEK_END)) { // (nothing of it is read here: it lies at the end of three megabytes, the way there takes two pictures)
			conf->homeKeeperBytes = (u32)std::ftell(p);
			conf->homeKeeperOffset = offsetOfOpenedNitroFile;
		}
		std::fclose(p);
	}
}
#endif
/* romTid: 0 for a program with the resident part, which gets no Home before it starts */
void homeGuestLocate(configuration* conf, const char* romTid) {
	conf->homeTraceCluster = conf->homeTraceNext = 0;
	conf->homeSettingsCluster = 0;
	conf->homeGuestCluster = 0;
	conf->homeGuestBytes = 0;
	conf->homePiecesCluster = conf->homePiecesBytes = 0;
#ifdef HOME_HUD
	// The supervisor and the level pill: where they are in the loader's own file; the bootloader reads and checks them.
	conf->homeHudOffset = conf->homeHudBytes = 0;
	if (FILE* p = std::fopen("nitro:/homehud.bin", "rb")) {
		HsvHudImage pill;
		if (std::fread(&pill, 1, sizeof pill, p) == sizeof pill && pill.magic == HSV_HUD_MAGIC) {
			conf->homeHudOffset = offsetOfOpenedNitroFile;
			conf->homeHudBytes = pill.fileBytes;
		}
		std::fclose(p);
	}
#endif
	struct stat info;
	if (stat(HGA_GUEST_FILE, &info) != 0 || !S_ISREG(info.st_mode) || info.st_ino < 2) return;
	if (info.st_size < (off_t)sizeof(HomeGuestHeader) || info.st_size > (off_t)HGA_GUEST_MAX_BYTES || (info.st_size & 3)) return;
	FILE* f = std::fopen(HGA_GUEST_FILE, "rb");
	if (!f) return;
	HomeGuestHeader h;
	const bool read = std::fread(&h, 1, sizeof h, f) == sizeof h;
	std::fclose(f);
	if (!read || h.magic != HGA_GUEST_MAGIC || h.headerBytes != sizeof(HomeGuestHeader) ||
	    h.imageBytes != (uint32_t)info.st_size) return;
	conf->homeGuestCluster = info.st_ino;
	conf->homeGuestBytes = (u32)info.st_size;
	if (conf->sdFound && !conf->gameOnFlashcard && !conf->saveOnFlashcard)
		conf->homeSettingsCluster = settingsStorePrepare();
	if (conf->homeSettingsCluster) tracePrepare(conf, romTid);

	// The warm set (ABI 2.3, section 2a): only where it is and how long; the
	// bootloader decides whether it fits after the image, and the guest what
	// is in it.
	conf->homeWarmCluster = 0;
	conf->homeWarmBytes = 0;
#if (defined(HOME_SOUND_TEST) && HOME_SOUND_TEST) || (defined(HOME_HW_STANDIN) && HOME_HW_STANDIN)
	return;
#endif
	struct stat pieces;	// (homeGuestAbi.h 2a2)
	if (stat(HGA_PIECES_FILE, &pieces) == 0 && S_ISREG(pieces.st_mode) && pieces.st_ino >= 2
	 && pieces.st_size > (off_t)sizeof(HomeGuestPieces) && pieces.st_size <= (off_t)HGA_PIECES_BYTES && !(pieces.st_size & 3)) {
		conf->homePiecesCluster = pieces.st_ino;
		conf->homePiecesBytes = (u32)pieces.st_size;
	}
	struct stat warm;
	if (stat(HGA_WARM_FILE, &warm) != 0 || !S_ISREG(warm.st_mode) || warm.st_ino < 2) return;
	if (warm.st_size <= 0 || warm.st_size > (off_t)(HGA_WARM_LIMIT - HGA_GUEST_BASE)) return;
	conf->homeWarmCluster = warm.st_ino;
	conf->homeWarmBytes = (u32)warm.st_size;
}
#endif
