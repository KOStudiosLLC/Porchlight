/* Memory (only what the menu leaves alone until its first page; lamp-tree: start_picture.h):
 *   lower screen, first engine: tiles 0x06030000, one word a line for channel 0 0x06036700 (three times over: a refresh without a turn shows the same again), maps 0x06037000..0x0603BFFF; sprites block B, 0x06420000
 *   upper screen, second engine: block H: tiles 0x06200000, beam's map 0x06203800, the moon's picture 0x06204000, maps 0x06207000; sprites block I
 * Lower layers: 0 leaves, and from the railing's edge down the railing; 1 trees; 2 near hill, mist, house; 3 sky and far hill.
 * Upper layers: 0 the lamp's shade; 1 its neck; 2 the moon at twice its size; 3 the beam.
 * A step shows the picture that is ready (little work, all of it in the vertical blank) and then makes the next one in main memory: however long that takes, no picture is seen half done. */
#include "porch.h"
#ifndef PORCH_HOST
#pragma GCC target ("arm")
#endif
#include "porchData.h"
#include "porchTouch.h"
#include "tugKnobs.h"
#ifdef PORCH_HOST
void *porchMem(u32);
#define AT16(a) ((u16 *)porchMem(a))
#define AT32(a) ((u32 *)porchMem(a))
#else
#define AT16(a) ((volatile u16 *)(a))
#define AT32(a) ((volatile u32 *)(a))
#endif
#define R16(a) (*AT16(a))
#define R32(a) (*AT32(a))
enum { Lower = 0x04000000, Upper = 0x04001000, LineWords = 0x06036700, LineCopies = 3, LowMoth = (sizeof lowerSprites + 255) / 256, LowBeads = LowMoth + 8, UpMoth = (sizeof upperSprites + 63) / 64, UpBeads = UpMoth + 32, LowKnob = LowBeads + TUG_BEADS };
static const Start *S;
static int n, pull, fly;                // refreshes since the first picture; when the pull begins; how many refreshes after the click the camera may set out
typedef char tilesEndBeforeTheLines[sizeof lowerTiles <= 0x6700 ? 1 : -1];
static u16 ground[2];
static Moth bug; static MothSeen its; static int pen[3], penOn, penOwn, hurry, waited, alone, rim, lastX, sitLook = 3;      // the pen, and whose it is; the moth (moth.h)
static u32 want, cellIs, mothIs[2], beadIs[2][TUG_BEADS];      // what the moth's and the beads' drawings show: made anew only when it changes
static Tug hand; static TugSeen held; static int inHand, knobDrawn, peeks;   // the string in the player's hand (tug.h)
static int used[2], moment, fresh;
#ifdef PORCH_UPPER_ONLY
static int upperOnly;
#else
#define upperOnly 0
#endif
#ifdef PORCH_GOES_ON
#define FIRST 0
#define TWINKLE(i) 0
#else
#define FIRST W.first
#define TWINKLE(i) (W.wind > 20 && (n + 37 * (i)) % (67 + 9 * (i)) < 6)
#define TEXT_COLOUR (27 | 28 << 5 | 26 << 10)
#define TEXT_GROUND mapGround
#define TEXT_SHADE (3 | 4 << 5 | 8 << 10)
static const u16 mapGround = 7 | 9 << 5 | 17 << 10;     // the railing's own colour behind the line
#endif
static struct Next {                    // the picture that is ready
	u32 regs[2][28];                    // both engines from the display word to the brightness
	u32 shown[2][28], shownTo;          // the same of the picture that is on
	u32 moth[2][512], bead[2][TUG_BEADS][8], knob[5][40], moon[96][32], lines[192];
	u16 oam[2][512], out[1024], pal[4][256];      // colours: lower layers, lower sprites, upper layers, upper sprites
	u8 from[96], to[96], cell[64][64];  // what of each of the moon's rows is new; the moth being drawn, in dots
	u32 beadsDue[2], lineTo; u8 mothDue[2], coloursDue, moonDue, linesDue, rowsDue, knobDue;
}
#ifdef PORCH_GOES_ON                    // in the menu the memory is only lent
*N_;
#define NEXT (*N_)
const int porchBytes = sizeof(struct Next);
void porchMemory(void *m) { N_ = m; }
#else
N_;
#define NEXT N_
#endif
#define oam NEXT.oam
#define pal NEXT.pal
#define cell NEXT.cell
#define Q16(a) (((u16 *)NEXT.regs[(a) >> 12 & 1])[((a) & 0xFFF) / 2])
#define Q32(a) (NEXT.regs[(a) >> 12 & 1][((a) & 0xFFF) / 4])
static u8 moonFrom[96], moonTo[96]; static int moonWas[3];

static int part(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }      // downwards
static int near_(int a, int b) { return part(2 * a + b, 2 * b); }                    // to the nearest
static int root(u32 v) { u32 r = 0, b = 1u << 30; while (b > v) b >>= 2; while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; } return r; }
static void copy(u32 to, const void *from, int bytes) { const u16 *f = from; int i; for (i = 0; i < bytes / 2; i++) AT16(to)[i] = f[i]; }
static void zero(u32 to, int bytes) { int i; for (i = 0; i < bytes / 4; i++) AT32(to)[i] = 0; }

void porchPen(int down, int x, int y) {      // one pen: whoever is nearer has it, until it is up
	const int kx = (inHand ? part(held.x[0] + 2, 4) : 173) - x, ky = (inHand ? held.y[0] : IDLE_Y) + 15 - 236 - y, its_ = mothPen(&bug, down, x, y + 236, kx * kx + ky * ky);
	pen[0] = down && !its_; pen[1] = x; pen[2] = y; penOn = pen[0] && (penOn || (kx * kx + ky * ky < 44 * 44));
}
#ifdef PORCH_HOST
int porchMoth(int *x, int *y, int *mode) { *x = bug.x / 64; *y = bug.y / 64; *mode = bug.mode * 10 + bug.stage; return bug.seen; }
#endif
int porchChirp(void) { const int v = bug.sound; bug.sound = 0; return v; }
int porchSounds(int *back) {
	if (alone && n - 1 == pull + CLICK_AT) return *back = 0, 110;       // it did not come in time: the string by itself, late
	*back = alone && n - 1 == pull + CLICK_AT + 6 ? 80 : inHand ? held.back : 0; return inHand ? held.click : 0;
}
int porchTaken(void) { if (mothComes(&bug)) { waited += !waited; return 1; } return hand.clicks > 0; }
void porchNow(void) { hurry = 1; porchPull(1); }
void porchPull(int in) { if (pull > n + in) pull = n + in; }

// What the pen has done so far, for the next program: as it stood before the picture that is made but not yet shown.
static const PorchTouch *came;
#ifndef PORCH_GOES_ON
static PorchTouch stood;
static void stand(void) {
	stood.hand = hand; stood.bug = bug; stood.pull = pull; stood.lastX = lastX; stood.penOn = penOn; stood.penOwn = penOwn; stood.waited = waited; stood.alone = alone; stood.rim = rim; stood.peeks = peeks < 200 ? peeks : 200; stood.inHand = inHand; stood.pen[0] = pen[0]; stood.pen[1] = pen[1]; stood.pen[2] = pen[2]; stood.knobX = held.x[0]; stood.knobY = held.y[0];
}
void porchTouchKeep(PorchTouch *t) { *t = stood; }
#endif
void porchCame(const PorchTouch *t) { came = t; }

static u16 mixed(u16 c, u16 g, int q);
#ifndef PORCH_GOES_ON
// ---- while something goes in (startWait.cpp): how much of the word is lit, a line on the railing, more wind, a breath in the dark word. All of it is gone again, or stands in the pictures' memory, when the menu goes on
enum { WordX = 8, TextAt = 256, ShadeAt = TextAt + 32, TextY = 128, ShadeY = 150, TextColour = 256 + 16 * BANK_LOW_name1 + 7, Slow = 32 };
static struct { int lit, litTo, litAt, wind, windTo, breath, breathTo, ink, inkTo, inkUntil, first, how, howAt, page; const u32 *line, *lineNext; } W;
int porchWaits(int how, int at) { W.how = how; W.howAt = at; return n; }
static void litColumn(int x);
void porchLight(int columns, int at) { W.litTo = columns; W.litAt = at; if (!at && !upperOnly) while (W.lit < columns) litColumn(WordX + W.lit++); }      // 0: at once, the screens are black
void porchLine(const u32 *dots, int until) { W.lineNext = dots; W.inkUntil = until; }
static void litColumn(int x) {      // the same dots in the bank's lit colours, 10 to 15
	static const u8 nine[10] = {0, 10, 11, 11, 12, 13, 13, 14, 15, 15}; const int i = x >> 6; const u32 at = 0x06420000 + nameAt[i] * 256 + (x >> 3 & 7) * 32 + (x >> 2 & 1) * 2; const int left = 4 * (x & 3); int y;
	for (y = 0; y < 64; y++) { const u32 to = at + (y >> 3) * 256 + (y & 7) * 4; const u16 v = R16(to); const int c = v >> left & 15; if (c && c < 10) R16(to) = (u16)(v ^ ((c ^ (i ? c + 9 : nine[c])) << left)); }
}
static void waitShown(void) {       // in the blank
	int k;
	for (k = 0; k < 4 && W.lit < W.litTo && n > W.litAt; k++) litColumn(WordX + W.lit++);
	if (W.line != W.lineNext && !W.ink) { W.line = W.lineNext; W.page = W.line && W.inkUntil == PORCH_PAGE; for (k = 0; k < 256 && W.page; k++) R32(0x06420000 + ShadeAt * 256 + 4 * k) = 0x99999999; if (W.line) for (k = 0; k < 2048; k++) R32(0x06420000 + TextAt * 256 + 4 * k) = W.line[k]; }
}
static u16 mixed(u16 c, u16 g, int q);
static int waitColours(int on) {    // what of the colours moves; 1: something has
	static int was[2]; int k, b, now[2];
	if (n >= W.howAt) { W.windTo = W.how & 1 ? Slow : 0; W.breathTo = W.how & 2 ? Slow : 0; }
	W.wind += (W.windTo > W.wind) - (W.windTo < W.wind); W.breath += (W.breathTo > W.breath) - (W.breathTo < W.breath);
	W.inkTo = W.line && W.line == W.lineNext && n < W.inkUntil ? 8 : 0; W.ink += (W.inkTo > W.ink) - (W.inkTo < W.ink);
	if (on) return 0;
	now[0] = W.breath * (4096 - sine[(n * 256 / 130 + 64) & 255]) >> 13; now[1] = W.wind | W.ink << 8 | (W.wind ? (n >> 2) << 16 : 0);      // 0..32: how far the dark word has come up
	if (now[0] == was[0] && now[1] == was[1]) return 0;
	was[0] = now[0]; was[1] = now[1];
	for (b = 0; b < 3; b++) { const int at = 256 + 16 * (BANK_LOW_name0 + b); for (k = 1; k < (b ? 7 : 10); k++) { static const u8 nine[10] = {0, 0, 1, 1, 2, 3, 3, 4, 5, 5}; pal[1][at - 256 + k] = mixed(colours[at + k], colours[at + 10 + (b ? k - 1 : nine[k])], now[0] * 11 >> 5); } }
	pal[1][TextColour - 256] = mixed(TEXT_GROUND, TEXT_COLOUR, W.ink * 4); pal[1][TextColour - 255] = mixed(TEXT_SHADE, 20 | 22 << 5 | 28 << 10, W.ink * 4); pal[1][TextColour - 254] = 1 | 1 << 5 | 3 << 10;
	for (k = 31; k < 39; k++) { const int light = W.wind * (4096 + sine[(n * 256 / 210 + 9 * (k - 31)) & 255]) >> 13; pal[2][k] = mixed(colours[512 + k], 26 | 30 << 5 | 31 << 10, light * 9 >> 5); }      // the moon on the lamp's edges, wandering
	return 1;
}
#endif
static void moonlight(void) { pal[1][16 * BANK_LOW_night + 8] = pal[3][16 * BANK_UP_night + 8] = mixed(colours[256 + 16 * BANK_LOW_night + 1], 24 | 27 << 5 | 31 << 10, 4 * ++rim); }      // it comes into it, step by step
static void next(void);
void porchGoOn(const Start *s, int at, u16 up, u16 low) {
	int i;
	for (i = 0; i < 28; i++) NEXT.regs[0][i] = NEXT.regs[1][i] = 0;
	S = s; n = at; pull = 1 << 20; moment = 0; ground[0] = low; ground[1] = up; moonWas[2] = -1; fly = 1 << 20; fresh = 1; NEXT.linesDue = 1; tugBegin(&hand); mothBegin(&bug); pen[0] = penOn = penOwn = hurry = waited = alone = rim = 0; knobDrawn = -1; peeks = inHand = 0; cellIs = mothIs[0] = mothIs[1] = 0;
	for (i = 0; i < TUG_BEADS; i++) beadIs[0][i] = beadIs[1][i] = 0;
#ifdef PORCH_GOES_ON
	NEXT.rowsDue = 1;
#endif

#ifndef PORCH_GOES_ON
	W.lit = W.litTo = W.litAt = W.wind = W.windTo = W.breath = W.breathTo = W.ink = W.inkTo = W.inkUntil = W.how = W.howAt = W.page = 0; W.line = W.lineNext = 0; W.first = at;
#endif
	for (i = 0; i < 96; i++) { moonFrom[i] = 0; moonTo[i] = 128; }
	for (i = 0; i < 1024; i++) pal[i >> 8][i & 255] = colours[i];
	// lower: large maps, 256 colours; the nearest layer is number 0
	Q16(Lower + 8) = 0x80 | 20 << 8 | 3 << 14; Q16(Lower + 10) = 1 | 0x80 | 18 << 8 | 1 << 14; Q16(Lower + 12) = 2 | 0x80 | 16 << 8 | 1 << 14; Q16(Lower + 14) = 3 | 0x80 | 14 << 8 | 1 << 14;
	Q16(Lower + 0x50) = 0x2F00; Q16(Lower + 0x52) = 6 | 9 << 8;           // shadows: what lies behind keeps nine parts of sixteen
	Q16(Upper + 8) = 0x80 | 14 << 8; Q16(Upper + 10) = 0x80 | 15 << 8; Q16(Upper + 12) = 2 | 0x80 | 1 << 8; Q16(Upper + 14) = 1 | 7 << 8 | 1 << 14;
	Q16(Upper + 0x20) = Q16(Upper + 0x26) = 0x80; Q16(Upper + 0x30) = Q16(Upper + 0x36) = 0x100;
	Q16(Upper + 0x22) = Q16(Upper + 0x24) = Q16(Upper + 0x32) = Q16(Upper + 0x34) = 0; Q32(Upper + 0x28) = Q32(Upper + 0x2C) = Q32(Upper + 0x38) = 0; Q16(Upper + 0x50) = 0;
	for (i = 0; i < 2; i++) { Q16(Lower + 0x1000 * i + 0x44) = Q16(Lower + 0x1000 * i + 0x46) = 0x00C0; Q16(Lower + 0x1000 * i + 0x4A) = 0x3F3F; }
	Q16(Lower + 0x48) = 0x3737; Q16(Upper + 0x48) = 0x3F3F;                // the white disc: the first colour in place of sky and far hill
	if (came) {
		int k; hand = came->hand; hand.still = 0; bug = came->bug; pull = came->pull; lastX = came->lastX; penOn = came->penOn; penOwn = came->penOwn; waited = came->waited; alone = came->alone; peeks = came->peeks; inHand = came->inHand; pen[0] = came->pen[0]; pen[1] = came->pen[1]; pen[2] = came->pen[2]; held.x[0] = came->knobX; held.y[0] = came->knobY;
		for (k = came->rim; rim < k; ) moonlight();
		came = 0;
	}
	next();
}
#ifndef PORCH_GOES_ON
static inline void lowerGround(void) {
	copy(0x06030000, lowerTiles, sizeof lowerTiles);
	copy(0x06037000, map_sky, 4096); copy(0x06038000, map_near, 4096); copy(0x06039000, map_trees, 4096); copy(0x0603A000, map_leaves, 8192);
}
#ifdef PORCH_UPPER_ONLY
void porchUpperOnly(int on) {
	if (!on && upperOnly) { int i; NEXT.mothDue[0] |= mothIs[0] != 0; NEXT.knobDue |= knobDrawn != -1; for (i = 0; i < TUG_BEADS; i++) if (beadIs[0][i]) NEXT.beadsDue[0] |= 1u << i;      // the figure, the knob and the beads as they were drawn last: the pages lay over them
		W.lit = 0; W.line = 0;       // again, after somebody has stopped it and gone on: the word is laid dark, and the line has to be written once more
		lowerGround(); copy(0x06420000, lowerSprites, sizeof lowerSprites); NEXT.linesDue = NEXT.coloursDue = 1; while (W.lit < W.litTo && (!W.litAt || n > W.litAt)) litColumn(WordX + W.lit++); }      // what was drawn meanwhile is still due
	upperOnly = on;
}
#endif
void porchBeginAt(const Start *s, int at, u16 up, u16 low) {
	if (!upperOnly) lowerGround();
	copy(0x06200000, upperTiles, sizeof upperTiles); copy(0x06203800, map_beam, 2048); zero(0x06204000, 0x3000); copy(0x06207000, map_shade, 2048); copy(0x06207800, map_neck, 2048);
	if (!upperOnly) copy(0x06420000, lowerSprites, sizeof lowerSprites);
	copy(0x06600000, upperSprites, sizeof upperSprites);
	porchGoOn(s, at, up, low);
}
void porchBegin(const Start *s, u16 up, u16 low) { porchBeginAt(s, 0, up, low); }
#endif
int porchAt(void) { return n; }
void porchFly(void) { const int t = n - pull - CLICK_AT; if (fly == 1 << 20) fly = t < FLY ? FLY : t; }
void porchGround(u16 up, u16 low) { ground[0] = low; ground[1] = up; }

// ---- sprites. shape: size code as in the attributes (shape << 2 | size); level: 0 nearest
enum { S8 = 0, S16 = 1, S32 = 2, S64 = 3, W64x32 = 7, W32x16 = 6, H16x32 = 10 };
static void sprite(int e, int x, int y, int shape, int place, int bank, int level, int mix) {
	static const u8 wide[12] = {8, 16, 32, 64, 16, 32, 32, 64, 8, 8, 16, 32}, tall[12] = {8, 16, 32, 64, 8, 8, 16, 32, 16, 32, 32, 64};
	u16 *o;
	if (used[e] >= 128 || x >= 256 || y >= 192 || x + wide[shape] <= 0 || y + tall[shape] <= 0) return;
	o = oam[e] + 4 * used[e]++;
	o[0] = (y & 255) | (mix ? 0x400 : 0) | (shape >> 2) << 14; o[1] = (x & 511) | (shape & 3) << 14; o[2] = (place + (e ? 0 : 512)) | level << 10 | bank << 12;
}
// y as in the drawing; both screens get what is theirs
static void both(int x, int y, int shape, int up, int low, int bankUp, int bankLow, int level) { sprite(1, x, y, shape, up, bankUp, level, 0); sprite(0, x, y - 236, shape, low, bankLow, level, 0); }

// ---- the moth: blocks of z dots, drawn into one sprite of 64 x 64
static int aroundX, aroundY, quarter, moonlit;      // the moth away from the scene: where its drawing begins in the sprite, turned round the middle of 57 x 57, its edge in the moonlight
static void block(int x, int y, int w, int h, int c) {
	int i, j; x += aroundX; y += aroundY;
	if (quarter) { const int a = x, b = y, l = w; if (quarter == 2) { x = 57 - a - w; y = 57 - b - h; } else { w = h; h = l; if (quarter == 1) { x = 57 - b - w; y = a; } else { x = b; y = 57 - a - h; } } }
	for (j = y; j < y + h; j++) if (j >= 0 && j < 64) for (i = x; i < x + w; i++) if (i >= 0 && i < 64) cell[j][i] = c;
}
static int eyeUp, arms;       // it looks up; two small arms, so long
static struct { int p, z, tilt, look, only, up, turn, lit, arms, x, y; } like;      // how it is to look (want); what stands in the cells (cellIs), and in either screen's sprite (mothIs): most refreshes it looks as before
static void pose(int p, int z, int tilt, int look, int only) {      // look: 2 = its own closed or open eyes, else where it looks: -1, 0, 1
	like.p = p; like.z = z; like.tilt = tilt; like.look = look; like.only = only; like.up = eyeUp; like.turn = quarter; like.lit = moonlit; like.arms = arms; like.x = aroundX; like.y = aroundY;
	want = 1u << 31 | (u32)p | (u32)z << 5 | (u32)(tilt + 1) << 7 | (u32)(look + 1) << 9 | (u32)only << 12 | (u32)(eyeUp & 15) << 15 | (u32)quarter << 19 | (u32)moonlit << 21 | (u32)arms << 22 | (u32)!!aroundX << 27;
	eyeUp = quarter = moonlit = arms = aroundX = aroundY = 0;
}
static void posed(void) {
	const int p = like.p, z = like.z, tilt = like.tilt, look = like.look, only = like.only;
	const u8 *c = poseCells + poseAt[3 * p]; const int w = poseAt[3 * p + 1], h = poseAt[3 * p + 2]; int i, j, eyesAt = -1, eyesX = 0;
	if (cellIs == want) return;
	cellIs = want; eyeUp = like.up; quarter = like.turn; moonlit = like.lit; aroundX = like.x; aroundY = like.y;
	for (i = 0; i < 64 * 16; i++) ((u32 *)cell)[i] = 0;
	for (j = 0; j < h; j++) {
		if (look != 2 && p < POSE_FAR) for (i = 0; i + 6 < w && eyesAt != j; i++) if (c[j * w + i] == 1 && c[j * w + i + 1] == 2 && c[j * w + i + 2] == 1 && c[j * w + i + 3] == 2 && c[j * w + i + 4] == 1 && c[j * w + i + 5] == 2 && c[j * w + i + 6] == 1) { eyesAt = j; eyesX = i; break; }
		for (i = 0; i < w; i++) {
			int v = c[j * w + i], d = tilt ? 1 + tilt * (i < 5 ? -1 : i > w - 6 ? 1 : 0) : 0;
			if (!v) continue;
			if (moonlit && v == 1 && (!j || !c[(j - 1) * w + i] || i == w - 1 || !c[j * w + i + 1])) v = 8;      // from above and the right
			if (eyesAt == j && (i == eyesX + 2 || i == eyesX + 4)) v = 2;      // the eyes come after, whole
			block(z * i, z * (j + d), z, z, only ? only : v);
		}
		if (eyesAt == j) for (i = 2; i <= 4; i += 2) block(z * (eyesX + i) + 2 * look, z * (j + (tilt ? 1 : 0)) - eyeUp, 3, 3, 1);
	}
	if (look == 2) {
		static const char arc[3][7] = {"6....6", "66..66", ".6666."};
		const u8 *e = eyes + 6 * p; int k;
		if (p == POSE_look) for (j = 0; j < 2; j++) ;
		for (k = 0; k < 2; k++, e += 3) if (e[2] == 1) { for (j = 0; j < 3; j++) for (i = 0; i < 6; i++) if (arc[j][i] == '6') block(e[0] + i, e[1] + j, 1, 1, 6); } else if (e[2] == 2) block(e[0], e[1], 3, 5, 1);
	}
	aroundX = aroundY = eyeUp = 0;
	if (like.arms) { const int edge = moonlit ? 8 : 1; for (i = -1; i <= 1; i += 2) { block(27 + 12 * i, 3, 3, like.arms + 6, edge); block(27 + 9 * i, 0, 3, 3, edge); block(27 + 9 * i, like.arms + 6, 3, 3, edge); } }      // up to the knob
	quarter = moonlit = 0;
}
static void mothPut(int x, int y, int bankUp, int bankLow, int level) {      // the drawn one, its upper left corner
	int e, r, i, k;
	for (e = 0; e < 2; e++) {
		u32 *const to = NEXT.moth[e]; const int top = e ? y : y - 236;
		if (top >= 192 || top <= -64 || x >= 256 || x <= -64) continue;
		if (mothIs[e] != want) {
			posed(); mothIs[e] = want; NEXT.mothDue[e] = 1;
			for (r = 0; r < 64; r++) for (i = 0; i < 8; i++) { const u8 *c = cell[r] + 8 * i; u32 v = 0; if (((const u32 *)c)[0] | ((const u32 *)c)[1]) for (k = 7; k >= 0; k--) v = v << 4 | c[k]; to[(r >> 3) * 64 + i * 8 + (r & 7)] = v; }
		}
		sprite(e, x, top, S64, e ? UpMoth : LowMoth, e ? bankUp : bankLow, level, 0);
	}
}
#define BANKS(k) BANK_UP_##k, BANK_LOW_##k
static void sitting(int p, int dx, int up, int day) {
	const int w = poseAt[3 * p + 1], h = poseAt[3 * p + 2], x = seats[2 * S->seat] + bug.aside + dx - part(3 * w, 2), y = seats[2 * S->seat + 1] - 3 * h + 1 - up;
	pose(p, 3, 0, p == POSE_duck || p == POSE_look ? sitLook : 2, 0);
	if (day) mothPut(x, y, BANKS(day), 0); else mothPut(x, y, BANKS(night), 0);
}
static void mothDrawn(int day) {      // where it is not the scene's: its.x, its.y are its middle
	const int w = 3 * poseAt[3 * its.pose + 1], h = 3 * poseAt[3 * its.pose + 2], x = near_(its.x, 64) - 28, y = near_(its.y, 64) - 28;
	aroundX = (57 - w) / 2; aroundY = its.arms ? its.arms : (57 - h) / 2; quarter = its.turn; moonlit = !day; eyeUp = its.up; arms = its.arms;
	pose(its.pose, 3, its.tilt, its.look, 0);
	if (day) mothPut(x, y, BANKS(day), 0); else mothPut(x, y, BANKS(night), 0);
}
static void asleep(int m) {      // m: refreshes since the first picture
	int k = m + 24 - S->when, d = S->dream, i, at = -1;
	if (peeks > 14) { sitting(POSE_peek, 0, 0, 0); return; }        // somebody has the string: one eye
	if (k >= 0 && k < dreams[4 * (dreamAt[d + 1] - 1)]) { for (i = dreamAt[d]; i < dreamAt[d + 1]; i++) if (dreams[4 * i] <= k) at = i; sitting(dreams[4 * at + 1], dreams[4 * at + 3], dreams[4 * at + 2], 0); return; }
	sitting(m > 12 && 10 * ((m + S->breathAt) % S->breath) < 4 * S->breath ? POSE_full : POSE_sleep, 0, 0, 0);
}
static void waking(int t, int day) {
	const int a = S->wake[0], b = S->wake[1], c = S->wake[2], off = S->wake[3];
	if (S->temper == 2) sitting(t < a ? POSE_sleep : t < off - 2 ? POSE_look : POSE_duck, 0, t >= a && t < a + 3 ? 3 : 0, day);      // startled
	else sitting(t < a ? POSE_sleep : t < b ? POSE_peek : t < c ? POSE_look : POSE_duck, 0, t >= b && t < b + 2 && t < c ? 3 : 0, day);
}

#ifndef PORCH_GOES_ON
static int windy(void) { return pull - n < 20 ? 0 : W.wind * (13 * sine[(n * 256 / 150) & 255] + 6 * sine[(n * 256 / 97 + 40) & 255]) >> 7; }      // the string and the knob, dots * 4096
#else
#define windy() 0
#endif
static int air(void) {      // how far it has the knob aside, dots * 4096; still when the pull comes
	const int left = pull - n; int idle = (S->draught[0] * sine[(S->draught[2] + (u32)n * 16777216u / S->draught[1]) >> 8 & 255]) >> 8;
	int q = 4096 * 45 / 100, s = sine[(n * 128 / 230) & 255]; q += (4096 * 55 / 100) * ((s * s) >> 12) >> 12; idle = (idle * q) >> 12;
	return left < 20 ? left > 0 ? idle * left / 20 : 0 : idle;
}
// ---- the chain: a bead is a sprite of eight dots, drawn anew when it changes: four lines at a quarter of a dot, two of thread
static int within(int v, int m) { return v > m ? m : v < -m ? -m : v; }
static u32 beadLike(int kind, int f, int dx, int dy, int below) { return 1u << 31 | (u32)kind << 30 | (u32)f | (u32)(within(dx, 255) & 511) << 2 | (u32)(within(dy, 63) & 127) << 11 | (u32)(within(below, 15) & 31) << 18; }
static void beadOut(int e, int i, u32 like_, const u32 *line) { int j; if (beadIs[e][i] == like_) return; beadIs[e][i] = like_; for (j = 0; j < 8; j++) NEXT.bead[e][i][j] = line[j]; NEXT.beadsDue[e] |= 1u << i; }
static int beadSeen(int e, int sy) { sy -= e ? 0 : 236; return sy > -8 && sy < 192; }
static int beadStands(int i, u32 like_, int sy) { int e; for (e = 0; e < 2; e++) if (beadSeen(e, sy) && beadIs[e][i] != like_) return 0; return 1; }
static void beadsDrawn(int count, const s16 *x, const s16 *y, int top, int lx, int ly) {      // from any places: the same bead, and two dots of thread on the way to the next one below
	static const u8 whole[4][4] = {{0, 2, 2, 0}, {5, 5, 2, 9}, {2, 2, 9, 9}, {0, 9, 9, 0}}, mixed_[4][5] = {{0, 1, 2, 3, 0}, {4, 5, 6, 7, 8}, {1, 2, 7, 9, 8}, {0, 10, 9, 8, 0}};
	int i, j, k, e;
	for (i = count - 1; i > 0; i--) {
		const int xa = x[i] - 4, f = xa & 3, dx = x[i - 1] - x[i], dy = y[i - 1] - y[i]; int at = xa >> 2, up = 0; u32 line[8] = {0};
		if (y[i] < top - 3) continue;
		if (dx < -8) at -= dx < -16 ? 3 : 2;                     // the thread goes off to the left
		if (dy < 2) up = 2;                                      // or up
		k = (xa >> 2) - at;
		const u32 is = beadLike(1, f, dx, dy, y[i] - top);
		if (!beadStands(i, is, y[i] - 1 - up + ly)) {
		for (j = 0; j < 4; j++) { int c; if (y[i] - 1 + j < top) continue; for (c = 0; c < (f ? 5 : 4); c++) if (k + c < 8) line[j + up] |= (u32)(f ? mixed_[j][c] : whole[j][c]) << 4 * (k + c); }
		{ const int steep = dy >= (dx < 0 ? -dx : dx) / 4;
		for (j = 3; j < 5; j++) {
			const int xt = steep ? near_(6 * x[i] + dx * j, 6) : 4 * near_(6 * x[i] + dx * j, 24), g = xt & 3, c = (xt >> 2) - at, r = 1 + near_(dy * j, 6) + up;
			if (r < 0 || r > 7 || y[i] + r - 1 - up < top) continue;
			if (c >= 0 && c < 8 && !(line[r] >> 4 * c & 15)) line[r] |= (u32)(g ? 11 + g : 11) << 4 * c;
			if (g && c >= -1 && c < 7 && !(line[r] >> 4 * (c + 1) & 15)) line[r] |= (u32)(15 - g) << 4 * (c + 1);
		} }
		}
		for (e = 0; e < 2; e++) {
			const int sy = y[i] - 1 - up + ly - (e ? 0 : 236);
			if (sy <= -8 || sy >= 192) continue;
			beadOut(e, i, is, line);
			sprite(e, at + lx, sy, S8, (e ? UpBeads : LowBeads) + i, (e ? BANK_UP_chain0 : BANK_LOW_chain0) + f, 0, 0);
		}
	}
}
static void chain(int t, int lx, int ly, int sag) {
	int x[BEADS], y0, i, count, k, idle = 0; const int top = 157 + sag;
	if (inHand) { beadsDrawn(held.count, held.x, held.y, top, lx, ly); return; }
	if (t < 0) {
		const int blown = windy() >> 10; idle = air();
		count = IDLE_BEADS; y0 = IDLE_Y; for (i = 0; i < count; i++) x[i] = 173 * 4 + near_((idle >> 2) * idleX[i], 1024 * 256) + near_(blown * (count - 1 - i), count - 1);
	} else { const int r = t < CHAIN_LEN ? t : CHAIN_LEN - 1; count = BEADS; y0 = chainY[r]; for (i = 0; i < count; i++) x[i] = chainX[r * BEADS + i]; }
	for (i = count - 1; i > 0; i--) {      // from the mouth down; i counts from the knob
		const int y = y0 - 6 * i; const int xa = x[i] - 4, f = xa & 3, left = xa >> 2; u32 line[8] = {0}; int e, j;
		if (y < top - 3) continue;
		const u32 is = beadLike(0, f, x[i - 1] - x[i], 0, y - top);
		if (!beadStands(i, is, y - 1 + ly)) {
		for (j = 0; j < 4; j++) {
			static const u8 whole[4][4] = {{0, 2, 2, 0}, {5, 5, 2, 9}, {2, 2, 9, 9}, {0, 9, 9, 0}}, mixed[4][5] = {{0, 1, 2, 3, 0}, {4, 5, 6, 7, 8}, {1, 2, 7, 9, 8}, {0, 10, 9, 8, 0}};
			if (y - 1 + j < top) continue;
			for (k = 0; k < (f ? 5 : 4); k++) line[j] |= (u32)(f ? mixed[j][k] : whole[j][k]) << 4 * k;
		}
		for (j = 3; j < 5; j++) {
			const int xt = near_(6 * x[i] + (x[i - 1] - x[i]) * j, 6), g = xt & 3, c = (xt >> 2) - left;
			if (y + j < top) continue;
			line[j + 1] |= (u32)(g ? 11 + g : 11) << 4 * c; if (g) line[j + 1] |= (u32)(15 - g) << 4 * (c + 1);
		}
		}
		for (e = 0; e < 2; e++) {
			const int sy = y - 1 + ly - (e ? 0 : 236);
			if (sy <= -8 || sy >= 192) continue;
			beadOut(e, i, is, line);
			sprite(e, left + lx, sy, S8, (e ? UpBeads : LowBeads) + i, (e ? BANK_UP_chain0 : BANK_LOW_chain0) + f, 0, 0);
		}
	}
}
static void knobDraw(int turn) {      // its forty by forty dots, into the sprite kept for it
	const u8 *from = tugKnobs[turn]; int i, j;
	if (turn == knobDrawn) return;
	knobDrawn = turn;
	for (j = 0; j < 5; j++) for (i = 0; i < 40; i++) NEXT.knob[j][i] = 0;
	for (j = 0; j < 36; j++) for (i = 0; i < 36; i++) { const int k = j / 2 * 18 + i / 2; NEXT.knob[j >> 3][(i >> 3) * 8 + (j & 7)] |= (u32)(from[k >> 1] >> 4 * (k & 1) & 15) << 4 * (i & 7); }
	NEXT.knobDue = 1;
}
static void knob(int t, int lx, int ly) {
	int x = 173, y = IDLE_Y;
	if (inHand) { knobDraw(held.turn); x = part(held.x[0] + 2, 4); sprite(0, x - 18 + lx, held.y[0] - 1 + ly - 236, S64, LowKnob, BANK_LOW_knob, 0, 0); return; }
	if (t >= 0) { const int r = t < CHAIN_LEN ? t : CHAIN_LEN - 1; x = part(chainX[r * BEADS] + 2, 4); if ((chainX[r * BEADS] & 3) == 2 && x & 1) x--; y = chainY[r]; }
	else { int s = pull - n; (void)s; x = 173 + near_(windy(), 4096); }
	sprite(0, x - 18 + lx, y - 1 + ly - 236, S64, knobAt[t < 0 ? 2 : turns[t < CHAIN_LEN ? t : CHAIN_LEN - 1]], BANK_LOW_knob, 0, 0);
}

// ---- the moon: the console's dots are the drawing's own blocks of two. x, y, r in 1/64
static void span(int x, int y, int r, int row, int *a, int *b) {
	const int d = (2 * row + 1) * 64 - y; int h;
	*a = 128; *b = 0;
	if (d > r || d < -r) return;
	h = root((u32)(r * r) - (u32)(d * d)); *a = part(x - h - 64 + 127, 128); *b = part(x + h - 64, 128) + 1; if (*a < 0) *a = 0; if (*b > 128) *b = 128; if (*b <= *a) { *a = 128; *b = 0; }
}
static void moon(int x, int y, int r) {
	static const s16 pit[3][3] = {{-320, -192, 205}, {192, 320, 166}, {320, -384, 102}}; int row, i, k; const int f = r * 256 / 960;      // f: how much larger than fifteen, 1/256
	if (moonWas[0] == x && moonWas[1] == y && moonWas[2] == r) return;
	moonWas[0] = x; moonWas[1] = y; moonWas[2] = r;
	for (row = 0; row < 96; row++) {
		u8 l[128] __attribute__((aligned(4))); int a, b, c, d, from, to;
		span(x, y, r, row, &a, &b); from = a < moonFrom[row] ? a : moonFrom[row]; to = b > moonTo[row] ? b : moonTo[row]; moonFrom[row] = a; moonTo[row] = b;
		if (from >= to) continue;
		from &= ~3; to = (to + 3) & ~3; for (i = from; i < to; i++) l[i] = 0;
		if (r >= 120 * 64) for (i = a; i < b; i++) l[i] = 1;
		else {
			span(x + 4 * f / 4, y - 3 * f / 4, r + 38, row, &c, &d); for (i = a; i < b; i++) l[i] = i >= c && i < d ? 1 : 2;
			for (k = 0; k < 3; k++) { span(x + pit[k][0] * f / 256, y + pit[k][1] * f / 256, pit[k][2] * f / 256, row, &c, &d); for (i = c; i < d; i++) l[i] = 3; }
		}
		for (i = from; i < to; i += 4) NEXT.moon[row][i / 4] = *(u32 *)(l + i);
		NEXT.from[row] = from; NEXT.to[row] = to; NEXT.moonDue = 1;
	}
}

static void shift(int k, int cx, int cy, int e, int *x, int *y) {      // cx, cy: how the camera leans, 1/4096
	*x = near_(cx * slide[k] / 10 * 8 + pushTo[2 * k] * e, 32768); *y = near_(cy * slide[k] / 10 * 8 + pushTo[2 * k + 1] * e, 32768);
}
static u16 mixed(u16 c, u16 g, int q) { int k, v = 0; for (k = 0; k < 15; k += 5) { const int a = c >> k & 31, b = g >> k & 31; v |= (a + near_((b - a) * q, 32)) << k; } return v; }

// the camera's own time after the click: it waits on the porch until it may set out
static int camera(int t) { return t < FLY ? t : t < fly ? FLY - 1 : FLY + t - fly; }
static int stands = -1000;             // the picture that is on
int porchOver(void) { return camera(stands - pull - CLICK_AT) >= AFTER - 1; }
#ifdef PORCH_GOES_ON
int porchLit(void) { return stands - pull - CLICK_AT; }
int porchFlown(void) { return fly == 1 << 20 ? -1 : stands - pull - CLICK_AT - fly; }
#endif

static void word(int i, u32 v) { if (NEXT.lines[i] != v) { NEXT.lines[i] = v; NEXT.linesDue = 1; } }      // every line, a word, always to the same place
static void next(void) {
#ifndef PORCH_GOES_ON
	stand();
#endif
	int gx, gy, r1; const int grips = mothGrip(&bug, &gx, &gy);
	if (penOwn != (grips && !penOn)) { penOwn = !penOwn; tugPen(&hand, 0, 0, 0); }      // from one hand to the other: let go between
	else if (penOwn) tugPen(&hand, 1, 173 + gx, 38 + gy);
	else tugPen(&hand, pen[0], pen[1], pen[2]);
	if (n == pull && !hurry && mothComes(&bug) && waited < 64) { pull++; waited++; }      // it is on its way to pull
	if (n == pull) { tugPull(&hand); alone = waited; }
	const int mine = tugStep(&hand, n < pull ? (air() + windy()) >> 4 : 0, &held);
	if (held.click && n < pull + CLICK_AT) pull = n - CLICK_AT;      // the light, in this very picture
	peeks = held.held && mine ? peeks + 1 : 0; inHand = mine;
	int t = n - pull - CLICK_AT, at, cx, cy, e, q, i, x[9], y[9], lx, ly, sg, r, mx, my, split, changed = fresh;
	const int on = t >= 0, warm = t >= 4;
	at = !on ? 0 : camera(t) >= AFTER ? AFTER - 1 : camera(t); e = on ? push[at] : 0; q = on ? flood[at] : 0; used[0] = used[1] = 0;
	i = n < DARK_LEN ? n : DARK_LEN - 1; cx = darkX[i]; cy = darkY[i]; if (on) { cx -= lean[at] * 9 / 10; cy += lean[at] / 4; }
	for (i = 0; i < 9; i++) shift(i, cx, cy, e, x + i, y + i);
	lx = x[L_lamp]; ly = y[L_lamp]; i = n - pull; sg = mine ? held.sag : i >= 0 && i < 24 ? sags[i] : 0;
	// where the moon is
	r = on ? moonR[at] : 960; mx = (226 + x[L_sky]) * 64; my = (54 + y[L_sky]) * 64;
	if (e) { mx = 226 * 64 + (x[L_sky] * 64 * ((32768 - e) >> 3) >> 12) - (98 * 64 * (e >> 3) >> 12); my = 54 * 64 + (y[L_sky] * 64 * ((32768 - e) >> 3) >> 12) + (96 * 64 * (e >> 3) >> 12); }
	moon(mx, my, r);
	// ---- sprites, the nearest first
	{ const MothKnows k = {n, t, pull - n, fly - t, mine ? part(held.x[0] + 2, 4) : 173, mine ? held.y[0] : IDLE_Y, on && (hand.clicks || bug.mode), penOn && held.held && !penOwn, S, seats[2 * S->seat], seats[2 * S->seat + 1]};
	r1 = mothStep(&bug, &k, &its); }
	if (r1 == 1) { if (!warm && rim < 8) { moonlight(); changed = 1; } mothDrawn(warm); }
	if (r1 == 3 || (!r1 && on && t >= S->wake[3])) {
		const int k = t - S->wake[3], j = r1 ? its.arms : k < S->count ? k : S->count - 1; int px = r1 ? its.x : S->x[j], py = r1 ? its.y : S->y[j], b = 128, vx, up, bob, z = r1 ? its.size : S->z[j];      // b: beats, 1/256
		if (!r1) { bug.x = px; bug.y = py; bug.seen = py > 244 * 64; }
		if (j > 30) { const int far = (j - 30) * 4096 / (S->count - 31); px += (mx - 226 * 64) * far >> 12; py += (my - 54 * 64) * far >> 12; }
		vx = S->x[j + 1 < S->count ? j + 1 : j] - S->x[j ? j - 1 : 0]; if (r1) vx = 2 * (px - lastX); lastX = px; { int w100 = 0; for (i = 1; i <= j; i++) w100 += S->z[i] == 0 ? 340 : S->z[i] == 1 ? 300 : 250; w100 += 220 * (k - j); b = 128 + w100 * 256 / 2000; } up = (b & 255) < 128; bob = sine[b & 255];
		{ int m; const int dx = (px - mx) >> 3, dy = (py - my) >> 3, near = (r > 15 * 64 ? r - 192 : 768) >> 3; m = dx * dx + dy * dy < near * near;
		if (z == 0) {
			const int s = vx > 0 ? 1 : vx < 0 ? -1 : 0, a = vx < 0 ? -vx : vx, tilt = a > 9 * 64 ? s : 0, p = up ? POSE_up : POSE_down;
			pose(p, 3, tilt, a > 281 ? s : 0, 0); mothPut(near_(2 * px - 3 * 64 * poseAt[3 * p + 1], 128), near_(2 * (py - (bob * 13 >> 9)) - 3 * 64 * (poseAt[3 * p + 2] + (tilt ? 2 : 0)), 128), BANKS(day), j >= S->behind ? 1 : 0);
		} else {
			const int size = m ? (r < 40 * 64 ? 4 : 3) : z - 1, p = POSE_FAR + 2 * size + !up, d = m && r < 40 * 64 ? 2 : 3;
			if (!m || at < FLY + 26) { pose(p, d, 0, 3, m ? 7 : 0); mothPut(near_(px, 64) - d * poseAt[3 * p + 1] / 2, near_(m ? py : py - (bob >> 6), 64) - d * poseAt[3 * p + 2] / 2, m ? BANK_UP_night : BANK_UP_far0 + z - 1, m ? BANK_LOW_night : BANK_LOW_far0 + z - 1, m ? 2 : (z == 1 ? 1 : 2)); }
		} }
	}
	if (bug.dustAt) for (i = 0; i < 3; i++) {      // what a tap shakes off its wings
		static const s16 dx[3] = {-70, 12, 78}, dy[3] = {-96, -140, -84}; const int a = bug.dustAt - 1, big = a < 8; if (a > 11 && a & 1) continue;
		both(near_(bug.dustX + dx[i] * a, 64) - 4, near_(bug.dustY + dy[i] * a + 9 * a * a, 64) - 4, S8, littleUp[6 + !big], littleLow[6 + !big], BANKS(little), 0);
	}
	if (!on) for (i = 0; i < 3; i++) {      // glints in the glass
		static const u8 place[3][3] = {{1, 118, 156}, {2, 138, 164}, {2, 108, 166}}; const int v = (n + 24 + S->glintAt[i]) % S->glint[i]; int k = v >= 12 && v < 30 ? 0 : v >= 6 && v < 36 ? 1 : v < 90 ? 2 : -1;
		if (k < 0) continue;
		if (i == 2 && k < 2) k++;
		sprite(1, place[i][1] + 2 * k, place[i][2] + 2 * k, S16, littleUp[2 * k + 1], BANK_UP_little, 0, 0);
	}
	if (lx > -150) { knob(n - pull, lx, ly); chain(n - pull, lx, ly, sg); }
	if (on && at < FLY + 11) for (i = S->motes - 1; i >= 0; i--) {
		const Mote *m = S->mote + i; const int a = t - m->at; int f, px, py, big;
		if (a < 0 || a >= m->life || (20 * a > 11 * m->life && (a & 3) < 2)) continue;
		{ int g = 4096, k; for (k = 0; k < a; k++) g = g * 93 / 100; f = (4096 - g) * 100 / 7; }
		px = near_(m->x * 256 + (m->vx * f >> 8), 4096); py = near_(m->y * 256 + (m->vy * f >> 8) + a * a * 49, 4096); big = m->far == 0 && 2 * a < m->life;
		both(px, py, S8, littleUp[(m->far < 2 ? 6 : 8) + !big], littleLow[(m->far < 2 ? 6 : 8) + !big], BANKS(little), 0);
	}
	if (r1 == 2) { sitLook = its.look; sitting(its.pose, its.x, its.up, warm); sitLook = 3; } else if (r1) ; else if (!on) asleep(n < 238 ? n : 238); else if (t < S->wake[3]) waking(t, warm);
	if (y[L_rail] < 110) {
		const int nx = NAME_X + x[L_rail], ny = NAME_Y - 236 + y[L_rail]; static const u8 bank[4] = {BANK_LOW_name0, BANK_LOW_name1, BANK_LOW_name2, BANK_LOW_name1};
		for (i = 0; i < 4; i++) sprite(0, nx + 64 * i, ny, S64, nameAt[i], bank[i], 0, 0);
#ifndef PORCH_GOES_ON
		if (W.ink) for (i = 0; i < 4; i++) sprite(0, 64 * i, TextY, S64, TextAt + 8 * i, BANK_LOW_name1, 0, 0);      // before the word's shadow
		if (W.page) for (i = 0; i < 4; i++) sprite(0, 64 * i, ShadeY, W64x32, ShadeAt, BANK_LOW_name1, 0, 1);
#endif
		for (i = 0; i < 4; i++) { sprite(0, nx + 64 * i + 4 - (on ? near_(sways[at] * 6, 10) : 0), ny + 32, W64x32, castAt[i], BANK_LOW_little, 0, 1); }
		for (i = 0; i < 4; i++) sprite(0, nx + 64 * i + 4, ny + 4, S64, edgeAt[i], BANK_LOW_little, 0, 1);
	}
	for (i = 0; i < 6; i++) sprite(1, x[L_post], 32 * i, H16x32, postUp[i], BANK_UP_post, 2, 0);
	for (i = 0; i < 4; i++) sprite(0, x[L_post], 32 * i, H16x32, postLow[i], BANK_LOW_post, 0, 0);
	if (on && at < FLY + 33) { for (i = 0; i < 3; i++) sprite(1, 32 + 64 * i + lx, 150 + ly, W64x32, glowAt[i], BANK_UP_glow, 2, 0); for (i = 0; i < 6; i++) sprite(1, 32 + 32 * i + lx, 182 + ly, W32x16, glowAt[3 + i], BANK_UP_glow, 2, 0); }
	for (i = 0; i < (int)(sizeof starAt / 6); i++) if ((n + 24 + 53 * i) % (131 + 22 * i) > 7 && !TWINKLE(i) && !(starAt[3 * i + 1] > 230 && my + r > 236 * 64)) both(starAt[3 * i] + x[L_sky], starAt[3 * i + 1] + y[L_sky], S16, littleUp[2 * starAt[3 * i + 2]], littleLow[2 * starAt[3 * i + 2]], BANKS(little), 3);
#ifndef PORCH_GOES_ON
	if (waitColours(on)) changed = 1;
#endif
	for (e = 0; e < 2; e++) { for (i = used[e]; i < 128; i++) oam[e][4 * i] = 0x200; }
	// ---- layers
	Q16(Lower + 0x14) = -x[L_trees] + MAP_X0; Q16(Lower + 0x16) = 236 - y[L_trees] - ROW_trees;
	Q16(Lower + 0x18) = -x[L_near] + MAP_X0; Q16(Lower + 0x1A) = 236 - y[L_near] - ROW_near;
	Q16(Lower + 0x1C) = -x[L_far] + MAP_X0; Q16(Lower + 0x1E) = 236 - y[L_far] - ROW_sky;
	Q16(Upper + 0x10) = -(lx + (mine ? held.side : 0)); Q16(Upper + 0x12) = -(ly + sg); Q16(Upper + 0x14) = -lx; Q16(Upper + 0x16) = -ly; Q32(Upper + 0x3C) = (u32)(-y[L_beam] * 256);
	// what of the lamp would come in again at the other side stays out
	Q16(Upper + 0x40) = lx < 0 && lx > -203 ? 203 + lx : 0; Q16(Upper + 0x4A) = lx < 0 ? 0x3F3C : 0x3F3F; Q16(Upper + 0x48) = 0x3F3F;
	// ---- one word a line: the railing's edge, later the disc's
	split = ROW_rail + y[L_rail] - 236;
	{ const u32 leaf = (u16)((-x[L_leaves] + MAP_X0) & 511) | (u32)((236 - y[L_leaves] - ROW_leaves) & 511) << 16, wood = (u16)((-x[L_rail] + MAP_X0) & 511) | (u32)((236 - y[L_rail] - ROW_rail + 384) & 511) << 16;
	const int disc = my + r > 236 * 64; u32 to = 0x04000010;
	if (disc) {      // two windows, left and right of the middle
		int open = 0;
		Q32(0x04000010) = leaf; to = 0x04000040;
		for (i = 0; i < 192; i++) { const int d = ((236 + i) / 2 * 2 + 1) * 64 - my; int h = d < r ? root((u32)(r * r) - (u32)(d * d)) : -1, a, b; u32 v = 0; if (h >= 0) { a = 2 * part(mx - h - 64 + 127, 128); b = 2 * part(mx + h - 64, 128) + 2; if (a < 0) a = 0; if (b > 256) b = 256; if (a < b) v = (a < 128 ? a << 8 | (b < 128 ? b : 128) : 0) | (u32)(b > 128 ? (a > 128 ? a : 128) << 8 | (b & 255) : 0) << 16; }
			// the right one, open to the screen's edge, is still open when the next line begins, and only an end at 0 shuts it there: that line belongs to the left one alone
			if (open && v >> 16 & 255) v = a << 8 | b;
			open = v >> 16 && !(v >> 16 & 255); word(i ? i - 1 : 191, v); }
	} else {
		Q32(0x04000040) = 0;
		for (i = 0; i < 192; i++) word(i ? i - 1 : 191, i < split ? leaf : wood);
	}
	NEXT.lineTo = to; Q32(to) = NEXT.lines[191]; }
	// ---- colours
	while (moment < MOMENTS - 1 && moment < t + 1) { ++moment; for (i = changeAt[moment - 1]; i < changeAt[moment]; i++) pal[changes[2 * i] >> 8][changes[2 * i] & 255] = changes[2 * i + 1]; changed = 1; }
	if (on && moonWhite[at]) changed = 1;
	if (changed || q) {
		const int w = on ? moonWhite[at] : 0;
		for (i = 0; i < 3; i++) { int k, v = 0; for (k = 0; k < 3; k++) { const int c = moonColours[3 * i + k]; v |= near_((c + ((255 - c) * w >> 8)) * 31, 255) << 5 * k; } pal[2][1 + i] = v; }
		pal[0][0] = 0x7FFF;
		for (e = 0; e < 4; e++) { const u16 g = ground[e >> 1]; for (i = 0; i < 256; i++) NEXT.out[256 * e + i] = q ? mixed(pal[e][i], g, q) : pal[e][i]; }
		NEXT.coloursDue = 1;
	}
	{ static const u8 in[8] = {14, 12, 10, 8, 6, 4, 2, 1}; const int since = n - FIRST; const u16 b = since < 8 ? 0x8000 | in[since] : 0;      /* out of black */ Q16(Lower + 0x6C) = b; Q16(Upper + 0x6C) = b; }
	Q32(Lower) = 0x10 | 0x1F00 | 0x6000 | 0x10000 | 3u << 20 | 3u << 24 | 3u << 27; Q32(Upper) = 5 | 0x10 | 0x1F00 | 0x2000 | 0x10000 | 1u << 20;
	n++; fresh = 0;
}
static void rowsBack(void);
static void words(u32 to, const u32 *from, int count) { volatile u32 *t = AT32(to); while (count--) *t++ = *from++; }
static void registers(const u32 regs[2][28], u32 to, u32 from) {      // and channel 0 for the lines
	int e, i;
	if (!upperOnly) R32(0x040000B8) = 0;
	for (e = upperOnly; e < 2; e++) { const u32 at = 0x1000 * e; for (i = 2; i < 22; i++) R32(Lower + at + 4 * i) = regs[e][i]; R16(Lower + at + 0x6C) = regs[e][27]; R32(Lower + at) = regs[e][0]; }
	if (!from || upperOnly) return;
	R32(0x040000B0) = from; R32(0x040000B4) = to; R32(0x040000B8) = 0x80000000u | 2u << 27 | 1u << 26 | 1u << 25 | 3u << 21 | 1;
}
static void show(void) {
	int e, i;
	if (!upperOnly) R32(0x040000B8) = 0;
	if (NEXT.linesDue && !upperOnly) { for (i = 0; i < LineCopies; i++) words(LineWords + 768 * i, NEXT.lines, 192); NEXT.linesDue = 0; }
	if (NEXT.rowsDue && !upperOnly) { rowsBack(); NEXT.rowsDue = 0; }
	registers(NEXT.regs, NEXT.lineTo, LineWords);
	for (e = 0; e < 2; e++) for (i = 0; i < 28; i++) NEXT.shown[e][i] = NEXT.regs[e][i];
	NEXT.shownTo = NEXT.lineTo;
	if (NEXT.coloursDue) { words(0x05000000 + 0x400 * upperOnly, (u32 *)NEXT.out + 256 * upperOnly, 512 - 256 * upperOnly); NEXT.coloursDue = 0; }
	words(0x07000000 + 0x400 * upperOnly, (u32 *)oam + 256 * upperOnly, 512 - 256 * upperOnly);
	for (e = upperOnly; e < 2; e++) {
		const u32 to = e ? 0x06600000 : 0x06420000; const int unit = e ? 64 : 256;
		if (NEXT.mothDue[e]) { words(to + (e ? UpMoth : LowMoth) * unit, NEXT.moth[e], 512); NEXT.mothDue[e] = 0; }
		for (i = 0; i < TUG_BEADS; i++) if (NEXT.beadsDue[e] >> i & 1) words(to + ((e ? UpBeads : LowBeads) + i) * unit, NEXT.bead[e][i], 8);
		NEXT.beadsDue[e] = 0;
	}
#ifndef PORCH_GOES_ON
	if (!upperOnly) waitShown();
#endif
	if (NEXT.knobDue && !upperOnly) { for (i = 0; i < 5; i++) words(0x06420000 + LowKnob * 256 + 256 * i, NEXT.knob[i], 40); NEXT.knobDue = 0; }
	if (NEXT.moonDue) { for (i = 0; i < 96; i++) if (NEXT.from[i] < NEXT.to[i]) { words(0x06204000 + 128 * i + NEXT.from[i], NEXT.moon[i] + NEXT.from[i] / 4, (NEXT.to[i] - NEXT.from[i]) / 4); NEXT.to[i] = 0; } NEXT.moonDue = 0; }
}
void porchShow(void) { stands = n - 1; show(); }          // in the blank, short
void porchNext(void) { next(); }                           // the picture after it: any time before the next blank
void porchStep(void) { porchShow(); porchNext(); }
// The next program's start-up switches every transfer channel off, and with them the word a line that parts the railing from the
// leaves. While nobody turns the page, one word does for all lines: the leaves' word finds the railing too, in rows of its map
// that are behind the railing otherwise, with tiles that stand as many dots aside as the leaves have drifted. What was in those
// rows waits in Rows, and the next program's first picture brings it back.
enum { Rows = 0x06020000, RowsWord = 0x53574F52, Spare = 0x0603C000 };
static u32 mapAt(int row, int column) { return 0x0603A000 + (row & 63) / 32 * 0x1000 + (column & 63) / 32 * 0x800 + (row & 31) * 64 + (column & 31) * 2; }
static void rowsBack(void) {
	int r, c;
	if (R32(Rows) != RowsWord) return;
	for (r = 0; r < 8; r++) for (c = 0; c < 64; c++) R16(mapAt(R16(Rows + 4) + r, c)) = R16(Rows + 8 + 128 * r + 2 * c);
	R32(Rows) = 0;
}
#ifndef PORCH_GOES_ON
static int dot(u32 tile, int x, int y) {
	if (tile & 0x400) x = 7 - x;
	if (tile & 0x800) y = 7 - y;
	return R16(0x06030000 + 64 * (tile & 1023) + 8 * y + (x & ~1)) >> 8 * (x & 1) & 255;
}
void porchKeep(PorchHand *h) {
	static u16 made[256][2];
	int e, i, r, c, k, x, y, first = 0, count = 0; const u32 leaf = NEXT.lines[191]; u32 wood;
	for (e = 0; e < 2; e++) for (i = 0; i < 28; i++) h->regs[e][i] = NEXT.shown[e][i];
	h->lineTo = NEXT.shownTo; h->linesAt = LineWords; h->at = n - 1;
	if (n > W.litAt) while (W.lit < W.litTo) litColumn(WordX + W.lit++);
	while (first < 190 && NEXT.lines[first] == leaf) first++;
	wood = NEXT.lines[first]; first++;                      // the word at a line's end is the next one's
	if (h->lineTo != 0x04000010 || first != 128 || (wood >> 16 | leaf >> 16) & 7) return;
	const int to = (int)((leaf >> 16) + first) >> 3, from = (int)((wood >> 16) + first) >> 3, aside = (int)(wood & 511) - (int)(leaf & 511), left = (int)(leaf & 511) >> 3;
	R16(Rows + 4) = to;
	for (r = 0; r < 8; r++) for (c = 0; c < 64; c++) R16(Rows + 8 + 128 * r + 2 * c) = R16(mapAt(to + r, c));
	R32(Rows) = RowsWord;
	for (r = 0; r < 8; r++) for (c = left; c < left + 33; c++) {
		const int at = part(8 * c + aside, 8), over = (8 * c + aside) & 7; const u16 a = R16(mapAt(from + r, at)), b = R16(mapAt(from + r, at + 1));
		for (k = 0; k < count && (made[k][0] != a || made[k][1] != b); k++) ;
		if (k == 256) { rowsBack(); return; }
		if (k == count) {
			made[count][0] = a; made[count++][1] = b;
			for (y = 0; y < 8; y++) for (x = 0; x < 8; x += 2) {
				const int p = over + x, q = p + 1;
				R16(Spare + 64 * k + 8 * y + x) = (p < 8 ? dot(a, p, y) : dot(b, p - 8, y)) | (q < 8 ? dot(a, q, y) : dot(b, q - 8, y)) << 8;
			}
		}
		R16(mapAt(to + r, c)) = (Spare - 0x06030000) / 64 + k;
	}
	R32(0x040000B8) = 0; R32(0x04000010) = leaf;            // at any line: with either word the railing is the same
	h->regs[0][4] = leaf; h->linesAt = 0; NEXT.rowsDue = 1;      // a step after this one puts them back
}
#endif
void porchStand(const PorchHand *h) { registers(h->regs, h->lineTo, h->linesAt); }
