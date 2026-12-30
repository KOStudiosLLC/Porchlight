#!/usr/bin/env python3
"""The mark a Close leaves for the menu (home_close.h): the actual ways out of a game in
cardengine.c, compiled with a fake reboot area, the power chip replaced by a jump out.

  python3 tools/home_close_test.py <new output folder>

Close leaves the mark and no switch; Switch leaves its record and no mark; every other way
out leaves neither, also when an unread mark stood in the area before. Only a Close opens the
menu itself, and only when the loader left its path; the rules for that. A game's restart opens it
too, with "auto-start", the mark and the colours, when the loader left all of these. No device writes."""
from pathlib import Path
import re, subprocess, sys
root = Path(__file__).resolve().parents[1]
out = Path(sys.argv[1]); out.mkdir(parents=True, exist_ok=False)
c = (root/'retail/cardenginei/arm7/source/cardengine.c').read_text()
boot = (root/'retail/bootloaderi/source/arm7/main.arm7.c').read_text()
nine = (root/'retail/arm9/source/main.cpp').read_text()

def body(start, stop):
    at = c.index(start); return c[at:c.index(stop, at)]
src = body('#include "home_close.h"', '// Alternative to swiWaitForVBlank()') \
    + body('static void rebootGame(void) {', 'COLD void reset(const bool downloadedSrl) {') \
    + body('void forceGameReboot(void) {', '#ifdef TWLSDK\n/* static void initMBK_dsiMode') \
    + body('#if defined(HOME_SWITCH) && !defined(TWLSDK)\n#include "home_pack.h"', 'void dumpRam(void) {')
src = src.replace('#include "home_pack.h"\n', '')
src = re.sub(r'0x0200([0-9A-Fa-f]{4})\b', r'(area + 0x\1u)', src)      # the reboot area is an array here

# The two places that clear a mark nobody read: a retail game's start and the loader's own start.
reset = boot[boot.index('static void resetMemory_ARM7(void) {'):]
assert 'memset_addrs_arm7(0x02000000, 0x02000400);' in reset[:reset.index('\n}\n')]
start = nine[nine.index('int main(int argc, char** argv) {'):]
assert 0 < start.index('homeCloseMarkClear((void*)0x02000000);') < start.index('loadFromSD(')

prefix = r'''
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#define HOME_SWITCH 1
#include "home_switch.h"
typedef uint32_t u32; typedef uint16_t u16; typedef uint8_t u8;
static _Alignas(16) uint8_t ram[0x1000]; static uintptr_t area;
static HomeSwitchRequest slot;
#undef HOME_SWITCH_HANDOFF
#define HOME_SWITCH_HANDOFF (area + 0x100u)
#define HOME_SWITCH_BASE ((uintptr_t)&slot)
#define BIT(n) (1u << (n))
#define CHECK(x) do { if(!(x)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);exit(1);} } while(0)
static u32 sharedAddr[8]; static int consoleModel; static int srParamsFile;
static u32 REG_IME, REG_IE, REG_IF, REG_AUXIE, REG_AUXIF;
static struct { char gameCode[4]; } header = { { 'A', 'M', 'C', 'E' } }, *ndsHeader = &header;
static jmp_buf reset; static int resets;
static void toncset(void *p, int v, size_t n) { memset(p, v, n); }
static void tonccpy(void *d, const void *s, size_t n) { memcpy(d, s, n); }
static void IPC_SendSync(int x) { (void)x; }
static void fileWrite(const char *b, int *f, u32 at, u32 n) { (void)b; (void)f; (void)at; (void)n; }
static _Alignas(16) uint8_t engine[0x10000]; static uintptr_t ce7;
static const char unlaunchAutoLoadID[12] = { 'A','u','t','o','L','o','a','d','I','n','f','o' };
static u16 swiCRC16(u32 crc, const void *p, u32 n) {
    const uint8_t *b = p; for (; n--; ++b) { crc ^= *b; for (int i = 0; i < 8; ++i) crc = (crc >> 1) ^ (crc & 1 ? 0xA001u : 0); } return (u16)crc; }
static u32 srBackendId[2] = { 0x4E455354, 0x00030015 }, srFrontendId[2] = { 0x53524C41, 0x00030004 };
static void waitFrames(int n) { (void)n; }
static void unloadInGameMenuBody(void) {}
static void rebootConsole(void) { ++resets; longjmp(reset, 1); }
'''
main = r'''
void unloadInGameMenu(void) { unloadInGameMenuBody(); }
static u32 word(unsigned at) { u32 v; memcpy(&v, ram + at, 4); return v; }
/* the record Unlaunch reads names this file, and nothing after its end */
static bool opens(const char *path) {
    const uint8_t *r = ram + 0x800; const size_t n = strlen(path); u16 v;
    memcpy(&v, r + 0xE, 2);
    if (memcmp(r, unlaunchAutoLoadID, 12) || v != swiCRC16(0xFFFF, r + 0x10, 0x3F0)) return false;
    for (size_t i = 0; i < 0x208 / 2; ++i) { memcpy(&v, r + 0x38 + 2 * i, 2); if (v != (i < n ? (u16)path[i] : 0)) return false; }
    return true;
}
/* the title record the system menu reads, for the launcher or for the game's own restart */
static bool title(const u32 *id) {
    u32 w[8]; memcpy(w, ram + 0x300, 32);
    return w[0] == 0x434E4C54u && (w[1] & 0xFFFFu) == 0x1801u && (w[1] >> 16) == swiCRC16(0xFFFF, ram + 0x308, 0x18) &&
        !w[2] && !w[3] && w[4] == id[0] && w[5] == id[1] && w[6] == 0x17u && !w[7];
}
#define FIRST "sdmc:/_nds/TWiLightMenu/main.srldr"
#define MENU  "sdmc:/_nds/TWiLightMenu/dsimenu.srldr"
static bool direct;                                      /* the loader left the menu's path */
static bool again;                                       /* the menu can start a game again, and this one has a scene */
static long ground;                                      /* the menu's own colours, from its ini; -1: none */
static bool mark(void) { return word(0x100) == 0x534C4348u && word(0x104) == 0xACB3BCB7u; }
static const u16 scene[2] = { 0x7F32, 0x7AB0 };
/* a new game: its own bytes in the area, or a mark that some program left unread */
static void fresh(bool stale) {
    area = (uintptr_t)ram; memset(ram, 0xA5, sizeof(ram)); homeSwitchPending = homeGuestReleased = false; resets = 0;
    if (stale) { homeCloseMarkSet(ram); CHECK(mark()); }
    ce7 = (uintptr_t)engine; memset(engine, 0xA5, sizeof(engine)); memset(engine + 0xF400, 0, 0x100);
    strcpy((char *)engine + 0xF400, HOME_CLOSE_RETURN_PATH);
    if (direct) {
        strcpy((char *)engine + 0xF400 + HOME_CLOSE_MENU_OFFSET, "sdmc:" HOME_CLOSE_MENU_FILE);
        homeWayWords((u32 *)(engine + 0xF400 + HOME_RESTART_OFFSET), again ? scene : NULL, ground);
    }
    memset(&slot, 0, sizeof(slot));
    slot.magic = HOME_SWITCH_MAGIC; slot.version = HOME_SWITCH_VERSION; slot.bytes = HOME_SWITCH_BYTES;
    slot.targetIdentityLo = 7; memcpy(slot.activeGameCode, "AMCE", 4); memcpy(slot.targetGameCode, "AXYZ", 4);
    strcpy(slot.path, "sd:/roms/a.nds"); slot.pathBytes = (u16)strlen(slot.path); slot.check = homeSwitchCheck(&slot);
}
/* the colours Unlaunch shows */
static u32 shown(void) { return word(0x814); }
/* the mark, what the menu reads behind it and what Unlaunch shows are the same two colours, or none and white */
static bool marked(const u16 *want) {
    u16 two[2]; const int there = homeClosePaper(ram + HOME_CLOSE_OFFSET, two);
    if (!mark() || !opens(MENU)) return false;
    for (unsigned i = 0x10C; i < 0x300; ++i) if (ram[i]) return false;
    return want ? there && two[0] == want[0] && two[1] == want[1] && shown() == (want[0] | (u32)want[1] << 16) : !there && shown() == 0x7FFF7FFFu;
}
#define LEAVES(call) do { if (!setjmp(reset)) { call; CHECK(!"came back"); } CHECK(resets == 1); } while (0)
static void put(uint8_t *p, u32 v) { memcpy(p, &v, 4); }
static void menuHeader(uint8_t *h) {
    static const unsigned part[4] = { 0x20, 0x30, 0x1C0, 0x1D0 };
    memset(h, 0, 0x200); memcpy(h, "TWLMENUPP", 9); memcpy(h + 12, "SRLA01", 6); h[0x12] = 2; h[0x1E] = 1;
    for (unsigned i = 0; i < 4; ++i) { put(h + part[i], 0x4000 + i * 0x1000); put(h + part[i] + 12, 0x1000); }
}
static void sealed(uint8_t *h) { const u16 c = swiCRC16(0xFFFF, h, 0x15E); memcpy(h + 0x15E, &c, 2); }
static void rules(void) {
    static const HomeCloseSettings good = { 0, 0, 0, 0, 1, 1 }; HomeCloseSettings s;
    for (int theme = -1; theme < 9; ++theme) { s = good; s.theme = theme; CHECK(homeCloseSettingsAllow(&s) == (theme == 0 || theme == 1 || theme == 4 || theme == 5)); }
    s = good; s.mainMenu = 1;    CHECK(!homeCloseSettingsAllow(&s));
    s = good; s.cartridge = 1;   CHECK(!homeCloseSettingsAllow(&s));
    s = good; s.limited = 2;     CHECK(!homeCloseSettingsAllow(&s));
    s = good; s.languageSet = 0; CHECK(!homeCloseSettingsAllow(&s));
    s = good; s.regionSet = 0;   CHECK(!homeCloseSettingsAllow(&s));
    uint8_t h[0x200];
    menuHeader(h); sealed(h); CHECK(homeCloseMenuAllows(h, 0x8000));
    CHECK(!homeCloseMenuAllows(h, 0x7FFF)); CHECK(!homeCloseMenuAllows(h, 0x1FF)); CHECK(!homeCloseMenuAllows(h, 0)); /* cut short */
    for (unsigned bit = 0; bit < 0x160 * 8; ++bit) { h[bit / 8] ^= (u8)(1u << (bit % 8)); CHECK(!homeCloseMenuAllows(h, 0x8000)); h[bit / 8] ^= (u8)(1u << (bit % 8)); }
    menuHeader(h); h[0x1E] = 0;           sealed(h); CHECK(!homeCloseMenuAllows(h, 0x8000)); /* a menu that is not built for it */
    menuHeader(h); h[0] = 'X';            sealed(h); CHECK(!homeCloseMenuAllows(h, 0x8000));
    menuHeader(h); h[0x0C] = 'X';         sealed(h); CHECK(!homeCloseMenuAllows(h, 0x8000));
    menuHeader(h); h[0x12] = 0;           sealed(h); CHECK(!homeCloseMenuAllows(h, 0x8000));
    menuHeader(h); put(h + 0x1DC, 0);     sealed(h); CHECK(!homeCloseMenuAllows(h, 0x8000));
    menuHeader(h); put(h + 0x2C, 0xFFFFF000u); sealed(h); CHECK(!homeCloseMenuAllows(h, 0x8000));
}
int main(void) {
    static HomeSwitchRequest request;
    CHECK(!strcmp(HOME_CLOSE_RETURN_PATH, FIRST) && !strcmp("sdmc:" HOME_CLOSE_MENU_FILE, MENU));
    CHECK(sizeof FIRST <= HOME_CLOSE_MENU_OFFSET && HOME_CLOSE_MENU_OFFSET + sizeof MENU <= HOME_RESTART_OFFSET && HOME_RESTART_OFFSET + 16 <= 256);
    rules();
    static const u16 own[2] = { 0x7774, 0x7BDC };
    for (int model = 0; model < 3; model += 2) for (int stale = 0; stale < 2; ++stale) for (int menu = 0; menu < 3; ++menu) {
        consoleModel = model; direct = menu; ground = menu == 2 ? own[0] | (long)own[1] << 16 : -1;
        const u16 *want = menu == 2 ? own : NULL;
        fresh(stale); LEAVES(homeGuestSwitchTake(NULL));                       /* Close */
        CHECK(model ? ram[0x800] == 0xA5 : opens(menu ? MENU : FIRST)); CHECK(title(srFrontendId));
        CHECK(mark()); CHECK(word(0) == 7u && word(4) == 0x54455352u);         /* an ordinary return, no switch bit */
        CHECK(!homeSwitchValid((const HomeSwitchRequest *)(ram + 0x100), NULL));
        for (unsigned i = 0x108; i < 0x300; ++i) CHECK(!ram[i]);
        homeCloseMarkClear(ram); CHECK(!mark() && !word(0x100));
        fresh(stale); request = slot; LEAVES(homeGuestSwitchTake(&request));   /* Switch */
        CHECK(!mark() && (word(0) & HOME_SWITCH_BOOT_BIT) && homeSwitchValid((const HomeSwitchRequest *)(ram + 0x100), "AMCE"));
        CHECK(model || opens(menu ? MENU : FIRST));
        homeCloseMarkClear(ram); CHECK(homeSwitchValid((const HomeSwitchRequest *)(ram + 0x100), "AMCE")); /* clears nothing else */
        fresh(stale); LEAVES((void)homeSwitchTake());                          /* the older Home's Switch */
        CHECK(!mark() && (word(0) & HOME_SWITCH_BOOT_BIT) && homeSwitchValid((const HomeSwitchRequest *)(ram + 0x100), "AMCE") && (model || opens(menu ? MENU : FIRST)));
        for (int asked = 0; asked < 2; ++asked) {                              /* the key combination, the in-game menu's way out */
            fresh(stale); LEAVES(returnToLoader(asked)); CHECK(word(0) == 7u && word(4) == 0x54455352u && title(srFrontendId));
            if (model || !menu) CHECK(!mark() && !word(0x100) && (model || opens(FIRST)));
            else CHECK(marked(want));
        }
        fresh(stale); LEAVES(forceGameReboot());     CHECK(!mark() && !word(0x100) && opens(FIRST) && title(srBackendId) && word(0) == 8u);
    }
    for (int stale = 0; stale < 2; ++stale) {                                  /* a restart that shows its scene */
        consoleModel = 0; direct = again = true; ground = stale ? 0 : own[0] | (long)own[1] << 16;   /* black is a colour too */
        static const u16 black[2] = { 0, 0 };
        fresh(stale); LEAVES(forceGameReboot());
        CHECK(marked(scene) && word(0) == HOME_RESTART_BIT && word(4) == 0x54455352u && title(srBackendId));
        fresh(stale); LEAVES(returnToLoader(false)); CHECK(marked(stale ? black : own) && !(word(0) & HOME_RESTART_BIT));
        fresh(stale); LEAVES(homeGuestSwitchTake(NULL)); CHECK(mark() && !(word(0) & HOME_RESTART_BIT) && opens(MENU));
        again = false;
    }
    fresh(false); slot.check ^= 1u; CHECK(!homeSwitchTake() && !resets && !mark()); /* refused: nothing written */
    for (unsigned bit = 0; bit < 64; ++bit) { fresh(true); ram[0x100 + bit / 8] ^= (u8)(1u << (bit % 8)); CHECK(!homeCloseMarkThere(ram)); }
    puts("PASS Close, L+R+DOWN+B and the in-game menu's way out leave the mark; Switch, an ordinary game restart and a refusal do not, a stale mark goes; the ways to the menu, and a restart with its scene's colours, open the menu itself if the loader left its path");
}
'''
mutants = [
    ('menu-without-its-path', 'if (words[0] && (', 'if (('),
    ('mark-over-a-switch', 'if (way != WAY_HOME) {', '{'),
    ('mark-over-the-older-switch', 'homeGuestReleased || homeSwitchPending ?', 'homeGuestReleased ?'),
    ('white-behind-the-mark', 'mark[2] = words[way];', ''),
    ('white-from-unlaunch', 'if (words[way]) colours = words[way] & 0x7FFF7FFF;', ''),
    ('black-for-no-colour', 'if (words[way]) colours =', 'colours ='),
    ('the-other-colours', 'enum { WAY_AGAIN = 2, WAY_BACK = 3,', 'enum { WAY_AGAIN = 3, WAY_BACK = 2,'),
    ('path-runs-on', 'for (int i = 0; filename[i]; i++)', 'for (int i = 0; i < 256; i++)'),
    ('id-of-the-other', 'front ? srFrontendId : srBackendId', 'front ? srBackendId : srFrontendId'),
    ('no-mark', '	} else if (homeGuestReleased) {', '	} else if (homeGuestReleased && 0) {'),
    ('on-every-way-out', '	} else if (homeGuestReleased) {', '	} else {'),
    ('beside-a-switch', '	} else if (homeGuestReleased) {', '	} if (homeGuestReleased) {'),
    ('area-kept', 'void returnToLoader(bool reboot) {\n	toncset((u32*)(area + 0x0000u), 0, 0x400);', 'void returnToLoader(bool reboot) {\n'),
    ('restart-kept', 'static void rebootGame(void) {\n	toncset((u32*)(area + 0x0000u), 0, 0x400);', 'static void rebootGame(void) {\n'),
    ('restart-without-its-words', ' && (way != WAY_AGAIN || words[WAY_AGAIN])', ''),
]
for name, old, new in [('real', '', '')] + mutants:
    if old: assert src.count(old) == 1, name
    f = out/(name+'.c'); f.write_text(prefix + (src.replace(old, new) if old else src) + main); exe = out/name
    subprocess.run(['cc', '-std=c11', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter', '-fsanitize=address,undefined',
                    '-fno-sanitize-recover=all', '-I'+str(root/'retail/common/include'), str(f), '-o', str(exe)], check=True)
    r = subprocess.run([str(exe)], capture_output=True, text=True); (out/(name+'.log')).write_text(r.stdout+r.stderr)
    if name == 'real': assert r.returncode == 0, r.stderr
    else: assert r.returncode != 0 and 'FAIL ' in r.stderr, (name, r.stdout, r.stderr)
    print(name, r.returncode, (r.stdout+r.stderr).strip())
