/* hgService.c on the host: what readers of the pad see at a visit with the page at once (homeGuestAbi.h section 6f), a word of the pad a blank. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "stubs.h"
#include "homeGuestAbi.h"
#include "homeGuestRuntime.h"
void hgServiceInit(const HomeGuestBoot *boot);
void hgVBlankIsr(void);

unsigned REG_IME = 1;
volatile u32 __hg_vblank_count;
static HomeGuestKeys pad;
void *hostKeys = &pad;
HgFixedCopy __hg_fixed;            /* the console's calibration: two crosses, x and y as the chip gives them, x and y on the screen */
static HomeGuestBoot boot;
static u16 seen, was, got[64];     /* what a reader sees; what it saw as pressed, in its order */
static int many;
static bool power = true;           /* POWER leads back, too (not where two taps open the choice between the open games) */
static bool back, held;            /* the way back was asked; the page stands (nothing is asked any more) */
const HomeGuestBoot *hgBoot(void) { return &boot; }

void hgVBlankHook(void) {
	HomeGuestKeys k;
	assert(hgServiceKeySample(&k));
	seen = k.held;
	const u16 down = seen & ~was;
	if (down && many < 64) got[many++] = down;
	was = seen;
	if (!held && hgServicePageBack(power)) back = true;
}
static void blank(u16 keys) { pad.seq += 2; pad.samples++; pad.held = keys; hgVBlankIsr(); }
static void pen(int n, u32 x, u32 y) { while (n--) { pad.pen = ((pad.pen + HGA_PEN_ONE) & HGA_PEN_COUNT) | x | y << 12 | (x ? HGA_PEN_DOWN : 0); blank(0); } }
static void blanks(int n, u16 keys) { while (n--) blank(keys); }
static void tap(u16 key) { blanks(4, key); blanks(4, 0); }
static void page(void) { hgServicePageOver(); held = true; }
/* The loader's part of the list, then Home's first moment. The pad may be what the last word says, or have gone on. */
static void visit(int flags, int n, const u16 *words, u16 home) {
	memset(&boot, 0, sizeof(boot));
	boot.abiMinor = 9; boot.keysAddress = HGA_KEYS7; boot.flags = flags; boot.pageSum = 0x1234 | HGA_PAGE_BACK;
	boot.pageKeys[0] = (u16)n;
	for (int i = 0; i < n; i++) boot.pageKeys[1 + i] = words[i];
	pad.homeKeys = home; pad.held = n ? words[n - 1] : 0; pad.samples = 7; pad.seq = 2;
	was = seen = 0; many = 0; back = held = false;
	hgServiceInit(&boot);
}
#define VISIT(home, ...) do { const u16 w[] = {__VA_ARGS__}; visit(HGA_BOOT_PAGE, (int)(sizeof(w) / 2), w, home); } while (0)
#define NEED(what) do { if (!(what)) { printf("line %d, not so: %s\n", __LINE__, #what); return 1; } } while (0)
enum { A = 1, B = 2, SEL = 4, STA = 8, RI = 16, LE = 32, UP = 64, DN = 128, R = 256, L = 512, X = 1024, Y = 2048, PEN = HGA_KEY_TOUCH, LID = HGA_KEY_LID, POWER = HGA_KEY_POWER };

int main(void) {
	/* No page: as ever. A key of the game is nobody's until it was up once; everything else is there at once. */
	{ const u16 w[] = {0}; visit(0, 1, w, 0); pad.held = A; hgServiceInit(&boot); }
	blank(A); blanks(3, A | RI); NEED(seen == RI && many == 1 && !back);      /* (the first new sample says what the game's are) */
	blank(0); blank(A); NEED(seen == A);

	/* The page stands: nothing is seen, all is kept, and comes in its order once the page itself is there. */
	VISIT(0, 0, RI, 0);
	tap(RI); tap(X); NEED(many == 0 && seen == 0 && !back);
	page(); blanks(40, 0);
	NEED(many == 3 && got[0] == RI && got[1] == RI && got[2] == X && seen == 0 && !back);
	blank(Y); NEED(seen == Y);                                      /* after its last word the pad is the pad */

	/* Three blanks each: a reader once in two blanks misses none. */
	VISIT(0, 0, RI, 0, RI, 0); page();
	{ u16 want[12] = {RI, RI, RI, 0, 0, 0, RI, RI, RI, 0, 0, 0}; for (int i = 0; i < 12; i++) { blank(0); NEED(seen == want[i]); } }

	/* What is pressed while the list is let out waits behind it; what is still down then stays down, without a gap. */
	VISIT(0, 0, RI, 0, RI, 0); page();
	blanks(2, 0); blanks(60, Y);
	NEED(many == 3 && got[2] == Y && seen == Y);

	/* A key of the game: nobody's, for as long as it is held, and on its first way up. */
	VISIT(0, R, R | RI, R);
	NEED(!back); page(); blanks(20, R);
	NEED(many == 1 && got[0] == RI && seen == 0);
	blank(0); blank(R); NEED(seen == R);
	VISIT(0, R, 0, R, 0); page(); blanks(20, 0); NEED(many == 1 && got[0] == R);      /* let go and pressed again: that one is the page's */

	/* POWER once more, before Home ran and after. */
	VISIT(0, 0, POWER, 0); blank(0); NEED(back);
	VISIT(0, 0); blank(0); NEED(!back); blank(POWER); NEED(back);
	power = false;
	VISIT(0, 0, POWER, 0); blank(0); NEED(!back); blank(POWER); blank(0); NEED(!back); tap(A); NEED(back);
	VISIT(0, 0, POWER, 0); tap(RI); tap(A); NEED(!back); page(); blanks(40, 0); NEED(many == 2 && got[0] == RI && got[1] == A);
	power = true;

	/* The keys that open Home: held they say nothing, let go and pressed once more they do. */
	VISIT(L | DN | SEL, L | DN | SEL); blanks(5, L | DN | SEL); NEED(!back);
	blank(L); blank(L | DN | SEL); NEED(!back);                     /* not let go of all of them */
	blank(0); blank(L | SEL); NEED(!back); blank(L | DN | SEL); NEED(back);

	/* B: back to the game from "Recently played", wherever that row was moved. */
	VISIT(0, 0, B); blank(0); NEED(back);
	VISIT(0, 0, RI, 0, LE, 0, B, 0); blank(0); NEED(back);
	VISIT(0, 0, RI, 0, DN, 0, B, 0); blank(0); NEED(!back);         /* out of the row down led to */
	VISIT(0, 0, B); boot.pageSum = 0x1234; blank(0); NEED(!back);   /* a page on which it goes up */
	page(); blanks(20, 0); NEED(!back && many == 1 && got[0] == B);
	VISIT(0, 0, A); boot.pageSum = 0x1234; blank(0); NEED(back);    /* the held game's tile is chosen there too */
	VISIT(0, 0, X, 0, B, 0); blank(0); NEED(!back);                 /* out of what X opened */
	VISIT(0, 0, B | X); blank(0); NEED(!back);
	VISIT(0, B, B); blank(B); NEED(!back); blank(0); blank(B); NEED(back);   /* the game's B first has to go up */

	/* A, and START, which says the same: the held game's tile, if nothing came before it. */
	VISIT(0, 0, A); blank(0); NEED(back);
	VISIT(0, 0, STA); blank(0); NEED(back);
	VISIT(0, 0, DN, 0, STA, 0); blank(0); NEED(!back);
	VISIT(0, 0, RI, 0, A, 0); blank(0); NEED(!back);
	VISIT(0, 0, A | RI); blank(0); NEED(!back);
	page(); blanks(20, 0); NEED(!back && got[0] == (A | RI));

	/* The page is there: from now on the menu itself decides. */
	VISIT(0, 0, RI); page(); blanks(3, 0); blank(B); NEED(!back && !hgServicePageBack(true));

	/* A view opens over the row: what still waits is not for it, and what is down has to be let go of first. */
	VISIT(0, 0, RI, 0, A, 0, A, 0, A, 0); page();
	for (int i = 0; i < 40 && !(seen & A); i++) blank(0);
	NEED(seen == A && many == 2); hgServiceKeysForget(); blanks(60, 0); NEED(many == 2 && seen == 0);
	blank(A); NEED(seen == A && many == 3);                         /* pressed now, it is what it says */
	VISIT(0, 0, X, 0); page(); blanks(2, A); NEED(seen == X); hgServiceKeysForget();
	blanks(40, A); NEED(seen == 0 && many == 1); blank(A | B); NEED(seen == B); blank(0); blank(A); NEED(seen == A);
	/* One that opens while the picture still stands, a notice of the menu's own: it can be answered. */
	VISIT(0, 0, RI, 0); hgServiceKeysForget(); blank(0); NEED(seen == 0); blank(A); NEED(seen == A && !back);
	/* Without a list nothing is taken away: a key held down stays held. */
	VISIT(0, 0, RI); page(); blanks(30, RI); NEED(seen == RI); hgServiceKeysForget(); blank(RI); NEED(seen == RI);

	/* The lid is no key: it is seen always, and is not in the list. The pen is not in it either. */
	VISIT(0, 0); blank(LID | PEN); NEED(seen == LID && !back); blank(0);
	page(); blank(0); NEED(seen == 0 && many == 1);

	/* More than the list holds: its end is what is held now, nothing behind it is touched. */
	VISIT(0, 0);
	for (int i = 0; i < 50; i++) { blank(RI); blank(0); }
	blanks(2, Y); page(); blanks(200, Y);
	NEED(seen == Y && !back);
	blank(0); NEED(seen == 0);

	/* A list nobody wrote, and one that cannot be: the pad is the pad when the page is there. */
	visit(HGA_BOOT_PAGE, 0, NULL, 0); blank(0); page(); blanks(5, 0); blank(A); NEED(seen == A);
	{ static u16 w[31]; visit(HGA_BOOT_PAGE, 31, w, 0); boot.pageKeys[0] = 900; hgServiceInit(&boot); blank(0); page(); blanks(5, 0); blank(A); NEED(seen == A); }

	/* A loader that knows nothing of it. */
	{ const u16 w[] = {0, RI}; visit(HGA_BOOT_PAGE, 2, w, 0); boot.abiMinor = 8; hgServiceInit(&boot); pad.held = 0; blank(0); blank(X); NEED(seen == X); }

	/* THE PEN. One word a blank, as hgPen7.c leaves it. Down since before the visit it is the game's until it was lifted; then it is Home's. */
	{ const u16 c[4] = {0x200, 0x300, 0xE00, 0xD00}; memcpy(__hg_fixed.personalData + 0x58, c, 4); memcpy(__hg_fixed.personalData + 0x5E, c + 2, 4);
	  __hg_fixed.personalData[0x5C] = 0x20; __hg_fixed.personalData[0x5D] = 0x20; __hg_fixed.personalData[0x62] = 0xE0; __hg_fixed.personalData[0x63] = 0xA0; }
	TouchData at;
	visit(0, 0, NULL, 0); NEED(!touchRead(&at)); pen(5, 0x800, 0x800); NEED(!touchRead(&at) && !hgServicePenDown());
	pen(1, 0, 0); pen(1, 0x800, 0x800); NEED(hgServicePenDown() && touchRead(&at) && at.px == 127 && at.py == 95);
	pen(1, 0x200, 0x300); NEED(touchRead(&at) && at.px == 31 && at.py == 31);      /* the crosses themselves, counted from 1 */
	pen(1, 0xFFF, 0xFFF); NEED(touchRead(&at) && at.px == 254 && at.py == 191);    /* never off the screen */
	pen(1, 0, 0); NEED(!touchRead(&at) && !hgServicePenDown());
	/* Nobody writes any more: after eight blanks it is up, whether the pad is read or not. */
	pen(1, 0x800, 0x800); blanks(7, 0); NEED(hgServicePenDown()); blank(0); NEED(!hgServicePenDown() && !touchRead(&at));
	/* While the page's list runs nobody has it, and one that comes down in it counts only when it was lifted. */
	VISIT(0, 0, RI, 0); pen(1, 0, 0); pen(3, 0x800, 0x800); NEED(!touchRead(&at)); page();
	pen(40, 0x800, 0x800); NEED(!touchRead(&at) && !hgServicePenDown()); pen(1, 0, 0); pen(1, 0x800, 0x800); NEED(touchRead(&at));
	/* On the page's picture the first tap is kept with its place, and comes once the page is there, before any key that was pressed after it. */
	int taps = 0;
	VISIT(0, 0); pen(1, 0, 0); pen(3, 0x800, 0x800); pen(2, 0, 0); pen(4, 0x200, 0x300); pen(1, 0, 0); blank(A); blank(0); NEED(!touchRead(&at) && !back && many == 0); page();
	for (int i = 0; i < 5; i++) { pen(1, 0, 0); if (touchRead(&at)) { taps++; NEED(at.px == 127 && at.py == 95 && many == 0); } }
	NEED(taps == 3); for (int i = 0; i < 20; i++) { pen(1, 0, 0); NEED(!touchRead(&at)); } NEED(many == 1 && got[0] == A);
	/* After a key nobody knows what it was meant for: it is not kept. The game's own pen never is. */
	VISIT(0, 0, RI, 0); pen(1, 0, 0); pen(3, 0x800, 0x800); pen(1, 0, 0); page(); for (int i = 0; i < 20; i++) { pen(1, 0, 0); NEED(!touchRead(&at)); } NEED(many == 1 && got[0] == RI);
	VISIT(0, 0); pen(9, 0x800, 0x800); page(); for (int i = 0; i < 20; i++) { pen(1, 0, 0); NEED(!touchRead(&at)); }
	/* A question nobody has seen yet is not answered by it, nor by the pen that still lies there. */
	VISIT(0, 0); pen(1, 0, 0); pen(3, 0x800, 0x800); page(); pen(1, 0x800, 0x800); NEED(touchRead(&at)); hgServiceKeysForget(); NEED(!touchRead(&at)); pen(9, 0x800, 0x800); NEED(!touchRead(&at));
	pen(1, 0, 0); pen(1, 0x800, 0x800); NEED(touchRead(&at)); hgServiceKeysForget(); NEED(touchRead(&at));      /* (no list any more: as with a key, nothing is taken away) */
	/* The next visit begins anew: what lies there is the game's again. */
	visit(0, 0, NULL, 0); pen(3, 0x800, 0x800); NEED(!touchRead(&at) && !hgServicePenDown());
	/* No calibration, no place. A keys' line that is somewhere else has no pen. */
	visit(0, 0, NULL, 0); pen(1, 0, 0); pen(1, 0x800, 0x800); memset(&__hg_fixed, 0, sizeof(__hg_fixed)); NEED(!touchRead(&at) && hgServicePenDown());
	visit(0, 0, NULL, 0); boot.keysAddress = 0x02AE8000; hgServiceInit(&boot); pen(1, 0, 0); pen(1, 0x800, 0x800); NEED(!hgServicePenDown());
	return 0;
}
