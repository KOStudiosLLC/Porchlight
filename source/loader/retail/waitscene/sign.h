#pragma once
/* POWER was pressed while a game still loads: Home comes when there is a game to hold. Until then a small house of beads
 * stands beside the icon, so that one sees the press was heard; a second press takes it back, and the house goes.
 *
 * It is a layer of its own (BG1 of the first engine), which the scene leaves alone: tiles, map and all its colours lie in
 * bank A's free lines from the first program on, and a step only sets nine colours and how far it has risen. The code of
 * a step lies there too, for the second program (bootloaderi/source/arm9), whose four kilobytes are full: it takes it into
 * the ITCM below the player, as its interrupt. arm9/source/waitScene.c has all of it. */
#define SIGN_STATE  ((vu16 *)0x0600D800)
#define SIGN_MARK   0x4E53
#define SIGN_WHOLE  12                  /* steps until it stands */
#define SIGN_GLOW   8                   /* and so many, up and down, in which it breathes */
#define SIGN_COLOURS 9                  /* the first palette's last ones: the scene has its paper in the others */
#define SIGN_CARRY  ((SignCarry *)0x0600DA00)
#define SIGN_CODE   0x01000100u         /* there it runs, up to WAIT_CODE */
typedef struct {
	u32 bytes;				// of the code, whole words
	u32 irq, wanted;		// where in the ITCM the interrupt begins, and where it finds the address of the wish
	u32 code[];
} SignCarry;
enum { SIGN_ON, SIGN_STEP, SIGN_TIME, SIGN_ROWS };

