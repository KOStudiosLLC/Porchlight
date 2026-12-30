// Harness for home_display_compose_test.py: the top screen (the menu's sub
// engine) as the Home display backend rendered it before the compositor
// (hgVideo.c at the base commit, included as old_render.inc) and as it renders
// it now (hgCompose.c, with hgVideo.c's view() as new_view.inc), on the same
// virtual display state.
//
//   harness synthetic N SEED   N random menu-like top-screen states
//   harness state FILE         one state dumped from a rig savestate (the order below)
// Prints "diff <case> <pixels> [x y old new]" per case; exit 0 when every case
// is identical, 1 otherwise.
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hgCompose.h"
#include "hgGl2d.h"

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int16_t s16;
typedef int32_t s32;

#include "virtual_video.inc"   // HgVirtualVideo and the HG_*_BYTES of the base homeGuestVideo.h

volatile HgVirtualVideo __hg_vv;
u16 __hg_palette[1024];
u16 __hg_oam[1024];
u16 __hg_bg_main[HG_BG_MAIN_BYTES / 2];
u16 __hg_bg_sub[HG_BG_SUB_BYTES / 2];
u16 __hg_obj_main[HG_OBJ_BYTES / 2];
u16 __hg_obj_sub[HG_OBJ_BYTES / 2];

void hgFill16(u16 value, void *dst, u32 bytes)
{
	u16 *d = (u16 *)dst;
	for (u32 n = bytes / 2; n; n--)
		*d++ = value;
}

#include "old_render.inc"
#include "new_view.inc"

static u16 s_old[256 * 192], s_new[256 * 192];

static int compareTop(const char *name)
{
	const Engine e = engine(true);
	render(&e, s_old);
	HgEngineView v;
	view(true, &v);
	hgComposeFrame(&v, s_new);
	int bad = 0, fx = -1, fy = -1;
	for (int i = 0; i < 256 * 192; i++)
		if (s_old[i] != s_new[i]) {
			if (!bad) { fx = i % 256; fy = i / 256; }
			bad++;
		}
	if (bad)
		printf("diff %s %d at %d,%d old %04X new %04X\n", name, bad, fx, fy, s_old[fy * 256 + fx], s_new[fy * 256 + fx]);
	else
		printf("same %s\n", name);
	return bad != 0;
}

static u32 s_seed;
static u32 rnd(void)
{
	s_seed = s_seed * 1103515245u + 12345u;
	return s_seed >> 8;
}

// A top screen as the menu sets it up (ThemeTextures::videoSetup, navHudLayer):
// mode 3, BG3 a 16-bit bitmap at base 0 with priority 3, sprites in bank I with
// 1D 128-byte mapping (and the bitmap mapping bits), all at priority 0 (the
// status bar, notices, the POWER reply) plus the volume pill, a bitmap sprite.
static void synthetic(int k)
{
	memset((void *)&__hg_vv, 0, sizeof(__hg_vv));
	__hg_vv.dispcntSub = 0x10000 | 3 | (1u << 11) | (1u << 12) | (1u << 4) | (2u << 20) | (1u << 6) | (1u << 22);
	__hg_vv.bgcntSub[3] = 0x4084 | 3;
	if (k % 3) {                        // the matrix bgInitSub gives it (a zero matrix: set up another way)
		__hg_vv.bg3paSub = 0x100;
		__hg_vv.bg3pdSub = 0x100;
	}
	for (int i = 0; i < 1024; i++)
		__hg_palette[i] = (u16)rnd();
	for (u32 i = 0; i < HG_BG_SUB_BYTES / 2; i++)
		__hg_bg_sub[i] = (u16)(rnd() | ((rnd() % 7) ? 0x8000 : 0));
	for (u32 i = 0; i < HG_OBJ_BYTES / 2; i++)
		__hg_obj_sub[i] = (u16)(rnd() & ((rnd() % 4) ? 0xFFFF : 0x0F0F));
	u16 *oam = __hg_oam + 512;
	for (int i = 0; i < 128; i++) {
		const u32 kind = rnd() % 10;
		u16 a0 = (u16)(rnd() & 0xFF), a1 = (u16)(rnd() & 0x1FF), a2 = (u16)(rnd() & 0x3FF);
		a0 |= (u16)((rnd() % 3) << 14);           // shape
		a1 |= (u16)((rnd() & 3) << 14);           // size
		a1 |= (u16)(rnd() & 0x3000);              // flips
		if (rnd() & 1) a0 |= 0x2000;              // 256 colours
		a2 |= (u16)((rnd() & 15) << 12);          // palette
		if (kind < 3) a0 |= 0x0200;               // hidden
		else if (kind == 3) a0 |= 0x0100;         // affine (drawn by neither)
		else if (kind == 4) a0 |= 3 << 10;        // bitmap (the volume pill; drawn by neither)
		else if (kind == 5) a0 |= 1 << 10;        // semi-transparent (no blend: BLDCNT B is 0)
		oam[i * 4] = a0;
		oam[i * 4 + 1] = a1;
		oam[i * 4 + 2] = a2;                      // priority 0, as every top-screen sprite of the menu
	}
}

int main(int argc, char **argv)
{
	if (argc >= 4 && !strcmp(argv[1], "synthetic")) {
		const int n = atoi(argv[2]);
		s_seed = (u32)strtoul(argv[3], NULL, 0);
		int bad = 0;
		for (int k = 0; k < n; k++) {
			synthetic(k);
			char name[32];
			snprintf(name, sizeof(name), "synthetic-%d", k);
			bad |= compareTop(name);
		}
		return bad;
	}
	if (argc >= 3 && !strcmp(argv[1], "state")) {
		FILE *f = fopen(argv[2], "rb");
		if (!f)
			return 2;
		size_t got = fread((void *)&__hg_vv, 1, sizeof(__hg_vv), f);
		got += fread(__hg_palette, 1, sizeof(__hg_palette), f);
		got += fread(__hg_oam, 1, sizeof(__hg_oam), f);
		got += fread(__hg_bg_sub, 1, sizeof(__hg_bg_sub), f);
		got += fread(__hg_obj_sub, 1, sizeof(__hg_obj_sub), f);
		fclose(f);
		if (got != sizeof(__hg_vv) + sizeof(__hg_palette) + sizeof(__hg_oam) + sizeof(__hg_bg_sub) + sizeof(__hg_obj_sub))
			return 2;
		printf("state dispcntSub %08X bgcntSub3 %04X bg3paSub %d\n", (unsigned)__hg_vv.dispcntSub,
		       (unsigned)__hg_vv.bgcntSub[3], (int)__hg_vv.bg3paSub);
		return compareTop(argv[2]);
	}
	fprintf(stderr, "usage: harness synthetic N SEED | harness state FILE\n");
	return 2;
}
