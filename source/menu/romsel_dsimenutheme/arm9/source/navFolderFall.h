#pragma once
// The folder's games on the lower screen: the last part of their way out, down onto their own tiles, and the first part of their
// way back, up from them. Part of navFolderPop.cpp, which has the Folder that moves; how a game flies is folderPopMotion.h's.
//
// The main loop lays down where every game is in the coming refreshes (`plan`), the refresh interrupt places the sprites from it:
// they move every refresh, however long a picture of the upper screen takes. A tile stands blank until its game has landed
// (graphics/navRowTile.h). Any new press ends it: every tile has its picture at once and the sprites' place is free, which SELECT's
// menu and a start's card use too (navSpriteBudget.h, MAIN_SELECT).
namespace Fall {
constexpr int Games = 3, Steps = 16, Ahead = 7, Late = 2;          // Late: refreshes until the upper screen shows what is worked out now
constexpr int At = NAV_SPRITE_MAIN_SELECT_BYTE, Oam = NAV_SPRITE_MAIN_SELECT_OAM, Colours = NAV_SPRITE_MAIN_SELECT_PALETTE, Turn = NAV_SPRITE_MAIN_SELECT_OAM / 4;
constexpr int BodyBytes = 1024, IconBytes = 512, IconsAt = At + 2 * BodyBytes, High = 43, KeyX = 128, KeyY = 112;
static_assert(IconsAt + Games * IconBytes <= At + NAV_SPRITE_MAIN_SELECT_BYTES && Oam % 4 == 0 && 2 * Games * 4 <= NAV_SPRITE_MAIN_SELECT_OAMS);
struct Pose { u32 vb; s16 x, y, body[4], icon[4]; s8 dx, dy; u8 rides; bool seen, there; };   // body, icon: from the screen's dots to the picture's, Q8; dx, dy: from the middle of the card to its label's; rides: 256ths of its row's slide that it goes with, all of it on its tile; there: its tile has it, or it has none yet and lies on the key
enum Way : u8 { None, Out, Back };
volatile Way way = None; bool live = false;                        // live: the folder that moves is the one that is laid down
Pose plan[Games][Steps], now[Games]; u32 last = 0, since = 0, held = ~0u;   // last: the refresh up to which there is a plan; since: they go back up
int games = 0; u8 body[Games], tone[Games], down[Games]; bool flipX[Games], flipY[Games], lies[Games], lifted[Games], bare = false;   // body: 1: a folder's; tone: its colours; down: refreshes since it landed; lies: on the key; lifted: its picture is off the row that goes; bare: the key's is

// Where the tiles are. The row with the games' own tiles comes while they fly; until then there is the key in the middle.
struct Row final : Tiles {
    int first = -1; bool here = false, goes = false, known = false; s16 x[Games], y[Games]; float at[Games], low[Games];   // first: the first game's slot; goes: the row leaves; x, y: the tiles as they stand
    void begin(bool stands) { here = goes = stands; known = true; for (int i = 0; i < Games; ++i) { x[i] = KeyX; y[i] = KeyY; } if (stands) read(); follow(1); }
    void read() { const int cur = ms().cursorPosition[ms().secondaryDevice], high = NavRowTiles::on(cur) ? navRowTiles.midY[cur] : 0; for (int i = 0; i < Games; ++i) { const int k = first < 0 ? -9 : first + i - cur; x[i] = s16(std::clamp(KeyX + k * titleboxXspacing + (k > 0 ? 7 : k < 0 ? -7 : 0), -100, 356)); if (high) y[i] = s16(high); } }
    void follow(float share) { if (here && !goes) read(); const int slid = here ? 0 : navTransitionRowAt(true); for (int i = 0; i < Games; ++i) { at[i] += (float(x[i] + slid) - .5f - at[i]) * share; low[i] = y[i]; } }
    bool sight(int i) const { return first >= 0 && x[i] > -24 && x[i] < 280; }
    bool where(int n, float &X, float &Y) override { if (!known || n >= Games) return false; X = at[n]; Y = low[n]; return true; }
};
Row row;

void lay(int i, const Pose &p) { const int irq = enterCriticalSection(); plan[i][p.vb % Steps] = p; last = p.vb; leaveCriticalSection(irq); }
s16 q8(float v) { return s16(clampf(v * 256, -32000, 32000)); }
u8 rides(const Card &k) { return u8(clampf(255 - 70 * (k.f.T - k.f.s), 0, 255)); }
// One game as it stands: its middle, and how its flat picture lies there. Only from the front: its back is long past down here.
void pose(const Folder &f, const Card &k, int i, Pose &p) {
    if (k.at == At::Tile && p.there) return;                        // down: as it landed (p comes as it was the refresh before)
    p.seen = false; p.rides = rides(k); if (k.at != At::Tile && !f.flying(k)) return;
    { const float s = std::min(k.f.s, k.f.T), y = k.f.p0.y + k.f.v0.y * s + .5f * k.f.g * s * s; if (y < (192 + Between - 100 - 34) / Dots) return; }   // still up there: no need to know more
    const M m = f.air(k); const V c = m.at({0, -CardHigh / 2, -CardThick / 2}); const float near = Far / (Far + c.z), x = 128 + Dots * c.x * near + (float(row.x[i]) - .5f - row.at[i]) * p.rides * (row.here / 256.f), y = 100 + Dots * c.y * near - 192 - Between;
    const float a = m.x.x * near, b = m.y.x * near, e = m.x.y * near, d = m.y.y * near, det = a * d - b * e; if (y < -28 || y > 200 || x < -28 || x > 284 || det < .12f) return;
    const float one = 1 / det, wide = 32 / (2 * CardHalf * Dots), part = body[i] ? 32 / 26.25f : 1, label = body[i] ? 3.75f : -2.4f, fx = flipX[i] ? -part : part, fy = flipY[i] ? -part : part;
    p.x = s16(std::floor(x + .5f)); p.y = s16(std::floor(y + .5f)); p.dx = s8(std::floor(b * label + .5f)); p.dy = s8(std::floor(d * label + .5f));
    p.body[0] = q8(d * one * wide); p.body[1] = q8(-b * one * wide); p.body[2] = q8(-e * one); p.body[3] = q8(a * one);
    p.icon[0] = q8(d * one * fx); p.icon[1] = q8(-b * one * fx); p.icon[2] = q8(-e * one * fy); p.icon[3] = q8(a * one * fy); p.seen = true;
}
// One game's way through the next refreshes. Every second one is worked out, the one between lies in the middle of its neighbours.
// k: one of f's own (its place among them says which tile is its). old: the one before, chain: really the refresh before.
template <class Go> void path(const Folder &f, Card &k, int i, Pose old, bool chain, u32 from, int count, Go go) {
    Card gap{}; bool open = false;
    for (int j = 0; j < count; ++j) { const bool there = live && (k.at == At::Tile || (k.at == At::Air && k.there));
        if ((count - 1 - j) & 1 && (j || chain) && !there) { gap = k; open = true; go(k); continue; }
        Pose p = old; pose(f, k, i, p); p.there = there;
        if (open) { Pose m = p; m.there = false; if (there || !p.seen || !old.seen) { std::swap(k, gap); pose(f, k, i, m); std::swap(k, gap); } else { auto mid = [](auto &to, int x) { to = std::remove_reference_t<decltype(to)>((to + x) >> 1); }; mid(m.x, old.x); mid(m.y, old.y); mid(m.dx, old.dx); mid(m.dy, old.dy); mid(m.rides, old.rides); for (int n = 0; n < 4; ++n) { mid(m.body[n], old.body[n]); mid(m.icon[n], old.icon[n]); } }
            m.vb = from + u32(j) - 1; lay(i, m); open = false; }
        p.vb = from + u32(j); lay(i, p); old = p; go(k); }
}
// The coming refreshes, from what the folder is doing right now. What is laid down already stays, as long as nothing about it has changed.
struct Laid { FolderPop::At at; float T, rate, x; u32 vb; } laid[Games];
void look(Folder &f) {
    if (way == None || !live || (f.gone() && way != Out)) return;  // (gone, and they are out: the menu made up for several refreshes at once, and their landing is not laid down yet)
    if (way == Out && row.here) { bool all = true; for (int i = 0; i < games; ++i) all &= now[i].there && !lies[i] && down[i] > 6; if (all) return; }   // the folder stays, they have all landed: nothing more to plan
    row.follow(row.here ? .7f : 1);
    for (int i = 0; i < games; ++i) { Card &k = f.card[i]; const Card as = k; Laid &l = laid[i]; const u32 from = vblankCount + Late; int have = 0; auto go = [&](Card &c) { f.glide(c); };
        if (l.at == k.at && l.T == k.f.T && l.rate == k.f.rate && std::fabs(l.x - row.at[i]) < .3f) have = std::clamp(int(l.vb + 1 - from), 0, Ahead); else l = {k.at, k.f.T, k.f.rate, row.at[i], 0};
        for (int j = 0; j < have; ++j) go(k);
        path(f, k, i, have ? plan[i][l.vb % Steps] : now[i], have > 0, from + u32(have), Ahead - have, go); l.vb = from + Ahead - 1; k = as; }
}

void send(int at, const void *from, int bytes) { tonccpy(reinterpret_cast<u8 *>(SPRITE_GFX) + at, from, unsigned(bytes)); }
// A folder among the games: its boards in this folder's colour, as folderPopPaint.h's makeSmall() has them, and its own inside.
void smallTones(const Look &m, Rgb in, int palette) {
    u16 tone[16] = {}; const Rgb white{31, 31, 31}; auto low = [](Rgb c) { return u16(pack(c.r, c.g, c.b) & 0x7FFF); };
    for (int i = 0; i < 8; ++i) tone[1 + i] = low(m.face * (1.05f - .024f * i)); for (int i = 0; i < 5; ++i) tone[9 + i] = low(in * (1.02f - .11f * i)); tone[14] = low(mix(m.face, white, .6f)); tone[15] = low(m.face * .8f);
    tonccpy(SPRITE_PALETTE + palette * 16, tone, 32);
}
void smallBody() {
    u32 to[BodyBytes / 4] = {};
    for (int y = 0; y < High; ++y) { const int Y = y + (64 - High) / 2; for (int x = 0; x < 32; ++x) { const bool edge = x == 0 || x == 31; if ((y == 0 || y == High - 1) && edge) continue; if (y < 5 && x > 14) continue;
        const int p = y < 7 ? 9 + y * 5 / 7 : y == 7 ? 14 : y == High - 1 ? 15 : 1 + std::min(7, (y - 8) * 8 / (High - 9)); to[((Y >> 3) * 4 + (x >> 3)) * 8 + (Y & 7)] |= u32(p) << (x & 7) * 4; } }
    send(At + BodyBytes, to, BodyBytes);
}
void pictures(const Raw &raw, const Look &m, const Deck *deck) {
    static constexpr u8 Free[Games] = {Colours + 1, Colours + 5, Colours}; int small = 0; bool plain = false; for (int i = 0; i < games; ++i) { body[i] = raw.game[i].folder; flipX[i] = raw.game[i].flipX; flipY[i] = raw.game[i].flipY; if (body[i]) { tone[i] = Free[small++]; smallTones(m, deck && deck->cards.folder[i] ? rgbOf(deck->cards.rim[i][2]) : m.in, tone[i]); } else { plain = true; tone[i] = Colours; } }
    if (plain) { u32 to[BodyBytes / 4] = {}; for (int y = 0; y < High; ++y) { const int Y = y + (64 - High) / 2; for (int x = 0; x < 4; ++x) to[((Y >> 3) * 4 + x) * 8 + (Y & 7)] = FolderPopArt::Body[FolderPopArt::BodyRow[y]][x]; } send(At, to, BodyBytes); tonccpy(SPRITE_PALETTE + Colours * 16, FolderPopArt::BodyTone, 32); }
    if (small) smallBody();
    for (int i = 0; i < games; ++i) { static const u8 none[64] = {}; const Art &a = raw.game[i]; if (a.there) { send(IconsAt + i * IconBytes, a.tiles, IconBytes); tonccpy(SPRITE_PALETTE + (Colours + 2 + i) * 16, a.colours, 32); } else for (int k = 0; k < IconBytes; k += 64) send(IconsAt + i * IconBytes + k, none, 64); }
}

bool taken() { return navSelectViewActive() || launchCardOn()
#ifdef HOME_GUEST_HW
        || d2PhotoStands()                                          // a visit's photo stands in these places
#endif
        ; }
void hide() { if (!taken()) for (int i = 0; i < 2 * Games; ++i) OAM[(Oam + i) * 4] = ATTR0_DISABLED; }
// Has any of them been down here yet, or will be in a moment? And if not: they are later than was laid down.
bool below() { for (int i = 0; i < games; ++i) { if (now[i].seen || now[i].there) return true; for (u32 v = vblankCount; v != vblankCount + Late + 1; ++v) if (const Pose &p = plan[i][v % Steps]; p.vb == v && p.seen) return true; } return false; }
void later() { for (Laid &l : laid) { l.vb = 0; l.T = -1; } }

void stop() { const int irq = enterCriticalSection(); if (way != None) { way = None; navRowTiles.fill(); hide(); } leaveCriticalSection(irq); }   // the row is whole, the place is free
// These games set off. False: not to be seen down here.
bool start(const Raw &raw, const Look &m, const Deck *deck, int count, Way to) {
    stop(); row.known = false; games = std::min(Games, count); if (games <= 0 || taken() || ms().theme != TWLSettings::EThemeDSi || ms().macroMode) return false;
    pictures(raw, m, deck); for (int i = 0; i < Games; ++i) { down[i] = 0; lies[i] = lifted[i] = false; laid[i].vb = 0; laid[i].T = -1; now[i] = Pose{}; now[i].there = to == Back; for (Pose &p : plan[i]) p = Pose{}; }
    bare = false; row.begin(to == Back); held = navInputNow(); last = since = vblankCount; live = to == Out; way = to; return true;
}
// The way up without the folder, which is not on the stage (any more): they leave their tiles now, with the row, and it rises to meet
// them. was: those that are still in the air turn round where they are.
void up(int count, const Folder *was) {
    Folder to; to.tiles = &row; to.takeBack(count); to.outY = 0; to.open.x = 1;
    for (int i = 0; i < games; ++i) { Card &k = to.card[i]; const bool air = was && was->card[i].at == At::Air; const float share = air ? was->card[i].f.s / was->card[i].f.T : 1; float rate = air ? .5f : -1;
        to.aim(k, {0, -5.6f, 0}, Folder::GBack); k.f.s = k.f.T * share; int n = air ? 0 : i;
        for (int j = 0; j < n; ++j) { Pose p = now[i]; p.vb = vblankCount + 1 + u32(j); lay(i, p); }
        if (!row.sight(i)) { Pose p{}; for (; n < 11; ++n) { p.vb = vblankCount + 1 + u32(n); lay(i, p); } }
        path(to, k, i, now[i], false, vblankCount + 1 + u32(n), 11 - n, [&](Card &c) { c.f.s = std::min(c.f.T, c.f.s + rate); rate = std::max(-1.f, rate - .5f); }); }
}
// B while they are in the air, or just down.
void turn(const Folder &f) {
    if (way == None) return;
    const int irq = enterCriticalSection(); way = Back; since = vblankCount; row.goes = true; for (bool &l : lies) l = false; leaveCriticalSection(irq);
    if (f.outY >= Folder::Below) { live = false; up(f.count, &f); }
}
// B, and the folder has been standing there open: they leave their tiles, and it goes on with them.
void lift(const Raw &raw, const Look &m, const Deck *deck, int count) { if (row.first >= 0 && start(raw, m, deck, count, Back)) live = true; }
// B, long after.
void rise(const Raw &raw, const Look &m, const Deck *deck) { if (row.first >= 0 && start(raw, m, deck, raw.games, Back)) up(raw.games, nullptr); }
// The row of the folder's own games is here. slot: the first one's; -1: none of them is on it.
void rowComes(int slot) {
    const int irq = enterCriticalSection(); row.first = slot;
    if (way == Out && !row.here) { row.here = true; if (slot >= 0) for (int i = 0; i < games; ++i) if (!now[i].there) navRowTileBlank(slot + i); }
    leaveCriticalSection(irq);
}

// ---- the refresh interrupt
void put(int entry, int group, int x, int y, int h, const s16 *m, u16 shape, u16 size, int at, int colours) {   // 32 dots wide, 2 h high, about its middle
    vu16 *const t = OAM + group * 16; for (int i = 0; i < 4; ++i) t[3 + 4 * i] = u16(m[i]);
    vu16 *const o = OAM + entry * 4; y -= 2 * h; if (y >= 192 || y + 4 * h <= 0) { o[0] = ATTR0_DISABLED; return; }
    o[1] = u16(((x - 32) & 0x1FF) | group << 9 | size); o[2] = u16(at / NAV_SPRITE_UNIT | ATTR2_PRIORITY(0) | ATTR2_PALETTE(colours)); o[0] = u16((y & 0xFF) | ATTR0_ROTSCALE_DOUBLE | ATTR0_COLOR_16 | shape);
}
void vblank(bool gone) {
    const u32 keys = navInputNow(), fresh = keys & ~held; held = keys; if (way == None) return;
    navRowTiles.keys |= KEY_B;                                      // B sends them back up: no tile gets its picture for that (any other key puts them all there at once)
    const int past = int(vblankCount - last);
    if ((fresh & ~u32(KEY_B)) || taken() || past > (gone || !live ? 2 : NavRowTiles::Longest)) { stop(); return; }   // (B: they turn round, the browse loop says so in a moment)
    const int slid = navTransitionRowAt(true), by = row.goes ? slid : row.here ? navTransitionRowAt(false) : 0; int top = -1; bool left = false;
    for (int i = 0; i < games; ++i) { Pose &q = now[i]; const Pose &p = plan[i][vblankCount % Steps], &soon = plan[i][(vblankCount + 1) % Steps]; const bool was = q.there; if (p.vb == vblankCount) q = p;
        if (q.there && down[i] < 255) ++down[i];
        if (way == Out && q.there && !was) { down[i] = 0; Heard::landed(i); if (!row.here) lies[i] = true; else if (row.first >= 0) navRowTileLanded(row.first + i); }
        if (row.goes && !lifted[i] && (!q.there || (soon.vb == vblankCount + 1 && !soon.there))) lifted[i] = !row.sight(i) || navTransitionLifts(row.x[i], row.y[i]);   // off the tile that slides away: what the row draws is seen a refresh later
        if (lies[i] && top < 0) top = i; }                          // the last one lies on top
    if (top >= 0 && !bare) bare = navTransitionLifts(KeyX, KeyY);  // the key has a game on it, not the folder any more
    if (top >= 0 && row.here && !slid) { for (bool &l : lies) l = false; top = -1; }   // the old row is gone, and they are on their own tiles
    for (int i = 0; i < games; ++i) { const Pose &q = now[i]; const bool rests = i == top && down[i] > 0, on = rests || (q.seen && (!q.there || (way == Out && down[i] < 2 && !lies[i]) || (lies[i] && !down[i])));
        const int x = rests ? KeyX + slid : q.x + q.dx + (by * q.rides >> 8), y = rests ? KeyY + (down[i] < 3 ? 2 : down[i] < 4) : q.y + q.dy, e = Oam + 2 * i;
        if (on) put(e, Turn + 2 * i, x, y, 16, q.icon, ATTR0_SQUARE, ATTR1_SIZE_32, IconsAt + i * IconBytes, Colours + 2 + i); else OAM[e * 4] = ATTR0_DISABLED;
        if (on && (!rests || down[i] < 3)) put(e + 1, Turn + 2 * i + 1, x - q.dx, y - q.dy, 32, q.body, ATTR0_TALL, ATTR1_SIZE_64, At + body[i] * BodyBytes, tone[i]); else OAM[(e + 1) * 4] = ATTR0_DISABLED;
        left |= on || (way == Out ? !q.there || i == top : q.there || (!lifted[i] && vblankCount - since < 12)); }
    if (!left && (way == Back || past > 0)) stop();
}
}
