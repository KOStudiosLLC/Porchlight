#include "home_game_info.h"
#include "home_protection.h"
#include "home_supervisor.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    const char nds[] = "sd:/roms/nds/Mario & Kirby/Mario Kart DS.nds";
    const char sav[] = "sd:/roms/nds/Mario & Kirby/saves/Mario Kart DS.sav";
    char loaderNds[256], loaderSav[256];
    HomeGuestGameInfo info;
    memset(&info, 0xA5, sizeof(info));
    assert(homeGamePathCopy(loaderNds, sizeof(loaderNds), nds));
    assert(homeGamePathCopy(loaderSav, sizeof(loaderSav), sav));
    assert(homeGameInfoCapture(&info, loaderNds, loaderSav));
    assert(info.magic == HGA_GAME_INFO_MAGIC && info.flags == HGA_GAME_INFO_PATHS);
    assert(!strcmp(info.ndsPath, nds) && !strcmp(info.savPath, sav));
    /* All unused bytes are deterministic; a former long identity cannot leak. */
    for (size_t i = strlen(nds); i < sizeof(info.ndsPath); ++i) assert(info.ndsPath[i] == 0);
    assert(!homeGameInfoCapture(&info, nds, NULL));
    assert(!info.magic && !info.flags && !info.savPath[0]);
    assert(!homeGameInfoCapture(&info, "fat:/game.nds", sav));
    assert(!info.magic && !info.flags && !info.ndsPath[0]);
    assert(!homeGameInfoCapture(&info, "sd:/", sav));
    assert(!homeGameInfoCapture(&info, "", sav));
    char longest[256]; memset(longest, 'x', sizeof(longest));
    memcpy(longest, "sd:/", 4); longest[255] = 0;
    assert(homeGameInfoCapture(&info, longest, sav));
    assert(!strcmp(info.ndsPath, longest));
    longest[255] = 'x';
    assert(!homeGameInfoCapture(&info, longest, sav));
    assert(!info.magic && !info.flags && !info.ndsPath[0]);
    /* A previous valid launch never survives a malformed new one. */
    assert(homeGameInfoCapture(&info, nds, sav));
    assert(!homeGameInfoCapture(&info, NULL, NULL));
    assert(!info.magic && !info.flags && !info.ndsPath[0] && !info.savPath[0]);
    assert(HSV_RES_CACHESNAP + 8u * HSV_CACHESNAP_SLOTS <= HSV_PROTECT_ADDR);
    assert(HSV_GAME_INFO_ADDR + sizeof(info) <= HGA_SCRATCH_BASE + HGA_SCRATCH_BYTES);
    puts("PASS: launch-path capture, exact spelling, limits, invalid/stale identity and arena separation");
}
