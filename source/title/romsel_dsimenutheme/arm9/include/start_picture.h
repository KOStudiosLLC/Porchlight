#ifndef START_PICTURE_H
#define START_PICTURE_H
/* Only in builds with START_PICTURE. boot.nds begins the scene of the start (porch.h) before it opens the menu itself, and the menu
 * goes on with it until its own first page stands. Where the scene lives, chosen so that nobody needs the place until then:
 *   lower screen (first engine):  tiles and maps in block D from its middle on (0x06030000..0x0603BFFF): the menu's second text
 *                                 page, and until the menu has it the words for each line from 0x06020000 on; sprites in block B: the menu's picture of the page, which waits in main memory
 *   upper screen (second engine): block H (0x06200000) and block I, its sprites
 * Block C is the boot helper's own on the way and the menu's upper picture afterwards; A, E, F, G are the menu's.
 * The helper leaves display, colours and video memory alone (startHand.cpp makes it so); the first 16 KB of main memory stay
 * too, and the mark for the menu lies there. The scene itself stands at PORCH_PLACE (porchPlace.h). */
#include <nds.h>
#define PORCH_NDS
#include "porchPlace.h"
#define START_PICTURE_MARK ((vu32 *)0x02000200)         /* 'PICT', its complement */
#define START_PICTURE_WORD 0x54434950u
#define START_THROUGH_WORD 0x55524854u                  /* 'THRU' in the same place: for the title program (title/arm9/source/startPorch.cpp), which hands the scene on. The menu, or an older title program, sees no scene then */
static inline int startThroughMarked(void) {
	return START_PICTURE_MARK[0] == START_THROUGH_WORD && START_PICTURE_MARK[1] == ~START_THROUGH_WORD
		&& PORCH_HAND->word == PORCH_WORD && PORCH_HAND->check == ~PORCH_WORD;
}
static inline int startPictureMarked(void) {
	return *(vu32 *)0x02000004 == 0x54455352u && START_PICTURE_MARK[0] == START_PICTURE_WORD && START_PICTURE_MARK[1] == ~START_PICTURE_WORD
		&& PORCH_HAND->word == PORCH_WORD && PORCH_HAND->check == ~PORCH_WORD;
}
static inline void startPictureBanks(void) {
	VRAM_B_CR = 0x8A;                                       /* the first engine's sprites, 0x06420000 */
	VRAM_D_CR = 0x89;                                       /* its layers, 0x06020000 */
	VRAM_H_CR = 0x81;                                       /* the second engine's layers */
	VRAM_I_CR = 0x82;                                       /* and sprites */
	REG_POWERCNT = 0x0203 | (REG_POWERCNT & 0xC);           /* the first engine below, as in the menu */
}
#endif
