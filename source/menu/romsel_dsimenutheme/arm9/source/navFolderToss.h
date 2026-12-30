// (A part of navFolderPop.cpp.) From one folder to the next: in the refresh of the press the next one's picture is tossed onto the one that stands there (folderToss.h), whose games sink away under it.
// f and `shown` are the next one's from then on, so that A, a lift or the end of the row find it at once; while anything flies the finished pictures are laid on the stage, and when nothing else can be seen
// and no further step came it is the real folder, which goes on along the same way to its place. From a folder to a game it flies out as the row goes, and nothing is ever laid on a game's picture.
Toss flight; bool flying = false;                              // flying: finished pictures are laid; else the one that has landed only gets the end of its way from it
int toWay = 0, rowWas = Nowhere, tossIn = 0; uint32_t tossVb = 0, upVb = 0;      // toWay: the row has gone on that way, and the next one is not on its way yet; tossIn: it comes from a game, so it is tossed onto the empty stage; upVb: until then no games come up: in a run they would only be in the way
bool setsOff = false;                                                       // it is to fly out and has not been seen to yet: the menu is busy with the game for some refreshes, and it begins where it stood
uint32_t peepOf = 0; bool peepNow = false; int peepX = 0, peepY = 0; uint32_t peepSeen = 0;             // whose games room->peep are; peepNow: they are read off the stage before anything is laid on it; peepSeen: they were read when it had come to rest, and it has not moved since
int lastWay = 1; uint32_t besideOf = 0;                       // the way the row went last; besideOf: the folders beside this one have their pictures
// The flight goes on by itself, in every refresh (Alone, at the end of this file). What it shares with the menu is the menu's while `mine` is up.
namespace Alone { extern volatile bool owed; void settle(); }   // owed: a refresh came while it was the menu's: the picture is laid as soon as it no longer is
int mine = 0; struct Mine { Mine() { ++mine; } ~Mine() { if (!--mine && Alone::owed) Alone::settle(); } };
#ifndef FOLDER_YIELD
#define FOLDER_YIELD() ((void)0)
#endif
struct Free { const int was = mine; Free(bool yes = true) { if (!yes) return; mine = 0; if (Alone::owed) Alone::settle(); FOLDER_YIELD(); } ~Free() { mine = was; } };   // a folder is made or printed: nothing that flies is touched
namespace Alone { extern volatile uint32_t flownVb; extern volatile bool first, barred; bool goesOn(); void wake(); }
int rowAt() { const int d = ms().secondaryDevice; return ms().cursorPosition[d] + ms().pagenum[d] * 40; }

bool stampIs(const Stamp &t, const Set &s) { return t.id == s.raw.id && t.look == s.made; }
// Its finished picture, printed now if there is none. -> where it is.
int stampFor(Set &s) {
    int at = flight.slotOf(s.raw.id);
    for (int i = 0; i < Toss::Most && at < 0; ++i) if (!flight.uses(i) && stampIs(room->stamp[i], s)) at = i;
    if (at < 0 && flight.full()) at = flight.gives(room->stamp);
    if (at < 0) for (int i = 0; i < Toss::Most; ++i) if (!flight.uses(i) && (at < 0 || room->stamp[i].used < room->stamp[at].used)) at = i;
    Stamp &t = room->stamp[at]; if (!stampIs(t, s)) { const Stamp *like = t.id ? &t : nullptr; for (int i = 0; i < Toss::Most && !like; ++i) if (room->stamp[i].id) like = &room->stamp[i]; printStamp(t, like, s.front, s.face, s.in, inks); t.id = s.raw.id; t.look = s.made; }
    t.used = ++clock; return at;
}
bool stamped(const Set &s) { for (int i = 0; i < Toss::Most; ++i) if (stampIs(room->stamp[i], s)) return true; return false; }

// It stands there, or is on its way up: from here on its picture does. Its games go with it.
void lifts() {
    peepNow = false; const float x = f.x.x * Dots, y = (f.y.x + f.outY) * Dots; flight.begin(shown->raw.id, stampFor(*shown), x, y); if (peepOf == shown->raw.id && peepSeen && peepSeen == seen) return; peepOf = peepSeen = 0;
    if (f.count && std::fabs(x) < 8 && std::fabs(y) < 8) { peepOf = shown->raw.id; peepNow = true; peepX = int(std::lround(CentreX + x)); peepY = int(std::lround(CentreY + y)); }
}
void gapped() { const uint32_t gap = vblankCount - tossVb; tossVb = vblankCount; upVb = vblankCount + (gap < 40 ? gap * 13 / 10 + 3 : 0); flying = true; laid = false; Alone::wake(); }
void launch() {
    Heard::stepped(); const bool on = Alone::goesOn(); gapped(); if (!flight.on()) lifts(); if (!on) Alone::first = true;
    flight.turn(next->raw.id, stampFor(*next), toWay); if (!on) flight.step(); toWay = tossIn = 0;   // (it moves in this very picture)
    shown->used = ++clock;                                      // the one that has just left is the first to be asked for again: it keeps its pictures, those of its games too, while the folders beside this one get theirs
    shown = next; next = nullptr; some = false; looks = NavObject::Look{}; f.tiles = nullptr; f.lies(shown->begun() ? shown->raw.games : 0); f.carried = false; returns = false; cameFrom = 0; ahead = nullptr;
}
// The row has gone on to a game. -> false: not by a toss.
bool goes() {
    const int at = rowAt(), was = rowWas; rowWas = at; tossIn = 0; if (!Tosses || !room || f.gone() || !shown) return false;
    if (flying && flight.left()) return true;                  // it is on its way
    if (was == Nowhere || at == was || inside || entered || f.doing != Folder::Doing::Rests || f.carried || !shown->stands()) return false;
    const bool on = Alone::goesOn(); gapped(); if (!flight.on()) lifts(); setsOff = true; flight.leave(at < was ? -1 : 1); if (!on) flight.step(); toWay = 0; f.lies(f.count); return true;
}
// The row has come back to it while it was going.
void turnsBack(int way) { gapped(); flight.turn(shown->raw.id, stampFor(*shown), way); }
// One refresh of it.
void flies() { flight.step(); if (flying && f.doing == Folder::Doing::Lets) flight.step(); }   // it was opened in the air: it hurries
// It has landed. With its back ready as a picture the real folder takes over where it lies; without one it goes the last dots of the way itself.
bool lands() {
    const bool opened = f.doing == Folder::Doing::Lets, whole = fast && !opened, up = peepOf == shown->raw.id && flight.peeps(peepOf) > 0 && f.doing == Folder::Doing::Rests, late = up && !(f.count && shown->full()) && int32_t(vblankCount - tossVb) < 120;   // its games are to be seen, but their pictures are not there yet: they stay as they are
    if (!flying || !(whole ? flight.settled() : flight.alone()) || flight.left() || late || !(int32_t(vblankCount - upVb) >= 0 || opened)) return false;
    flying = false; if (up && f.count) f.stand(f.count); else f.pops = whole ? 1 : -1; peepOf = peepSeen = 0; if (whole) { flight.clear(); f.fly = {}; laid = false; } return true;
}
void flyOn(bool moves) {
    if (moves) flies();
    lands(); if (flying || !flight.on()) return;
    if (flight.quiet()) { flight.clear(); f.fly = {}; return; }
    const Toss::Pose o = flight.pose(flight.rec[flight.count - 1]); f.fly.size = o.size; f.fly.roll = o.roll; f.fly.x = o.x / (Dots * o.size); f.fly.y = o.y / (Dots * o.size);
}
bool peeps(const ThemeTextures::CaseStage &s, const Stamp &t) { constexpr int Left = StageCompose::StageColumn; return room->peep->read(GameCaseInteriorRaster::drawingRoom(), s.first - Left, {s.back0 - Left, room->strip[0], Mid}, t, Left, peepX, peepY) > 0; }
// The folder stands still: its games are read off for the way out, once.
void peepsAhead(const ThemeTextures::CaseStage &s) {
    if (!Tosses || peepSeen == seen || flight.on() || inside || !f.count || f.doing != Folder::Doing::Rests || f.carried || std::fabs(f.outY) > .3f || f.pops != Folder::Up) return;
    for (int i = 0; i < Toss::Most; ++i) if (const Stamp &t = room->stamp[i]; stampIs(t, *shown)) { peepX = int(std::lround(CentreX + f.x.x * Dots)); peepY = int(std::lround(CentreY + (f.y.x + f.outY) * Dots)); peepOf = peeps(s, t) ? shown->raw.id : 0; peepSeen = seen; return; }
}
void drawOn(const ThemeTextures::CaseStage &s);
bool straightOn() {
#if FOLDER_STRAIGHT
    return FolderToss::straight();
#else
    return false;
#endif
}
int topOf = 0;                                                 // the first row of the last picture
void paintFlight(const ThemeTextures::CaseStage &s) {
    constexpr int Left = StageCompose::StageColumn; if (laid && !peepNow) return;
    static_assert(sizeof room->covered.x[0] == sizeof(FolderToss::Row)); FolderToss::Row *const rows = room->covered.x; const FolderToss::Ground bare{s.back0 - Left, room->strip[0], Mid};
    setsOff = false; if (peepNow) { peepNow = false; int k = 0; while (k < flight.count && flight.rec[k].id != peepOf) ++k; if (k == flight.count || !peeps(s, room->stamp[flight.rec[k].slot])) peepOf = 0; }
    const Peep *const peep = peepOf ? room->peep : nullptr; topBoxUnready(); painting = true; FolderToss::Row was[Tall]; const bool two = s.second && Strips > 1; if (two) memcpy(was, rows, sizeof was); Alone::barred = two;
    if (two) FolderToss::gaps() = false; const FolderToss::Dirty sent = flight.draw(s.first - Left, bare, room->stamp, f.outY * Dots, rows, Left, peep, peepOf); if (two) FolderToss::gaps() = false; topOf = sent.top < sent.end ? sent.top : 0;
    if (two) FolderToss::gaps() = false; if (two) flight.draw(s.second - Left, {s.back1 - Left, room->strip[Strips - 1], Mid}, room->stamp, f.outY * Dots, was, Left, peep, peepOf);
    for (int y = 0; y < Tall - Mid; ++y) { body[y][0] = rows[Mid + y][0]; body[y][1] = rows[Mid + y][1]; }   // (what flies is laid anew in the next refresh: until then all of it stays as it is)
    painting = false; if (sent.top < sent.end && !straightOn()) tex().caseStageClose(sent.top, sent.end - 1, sent.a - Left, sent.e - Left, false); ThemeTextures::_caseStageStraight = false;
    seen = 0; painted = true; paintedVb = vblankCount; laid = flight.quiet() && f.outY == 0;
    if (flight.left()) { bool any = false; for (int y = 0; y < Tall && !any; ++y) any = rows[y][0] < rows[y][1]; if (!any && (!flight.on() || std::fabs(flight.rec[flight.count - 1].u) > .5f)) { flight.clear(); flying = painted = false; peepOf = 0; f.vanish(); } }   // out of sight: the stage is the game's
}
// The real folder keeps to the arena: what the flight has left beside it is put right first.
struct Sides { int top = Tall, end = 0, a = Wide, e = 0; };
Sides sides(const ThemeTextures::CaseStage &s) {
    Sides w; if (Tosses) for (int y = 0; y < (stripBusy ? Mid : Tall); ++y) { int16_t *const c = room->covered.x[y]; if (c[0] >= c[1] || (c[0] >= 0 && c[1] <= Wide)) continue;
        for (int k = 0; k < (s.second && Strips > 1 ? 2 : 1); ++k) { const uint16_t *const from = y < Mid ? (k ? s.back1 : s.back0) + y * 256 : room->strip[k ? Strips - 1 : 0] + (y - Mid) * LineWide + LineLeft; uint16_t *const to = (k ? s.second : s.first) + y * 256;
            if (c[0] < 0) memcpy(to + c[0], from + c[0], size_t(-c[0]) * 2); if (c[1] > Wide) memcpy(to + Wide, from + Wide, size_t(c[1] - Wide) * 2); }
        w.top = std::min(w.top, y); w.end = y + 1; w.a = std::min<int>(w.a, c[0]); w.e = std::max<int>(w.e, c[1]); c[0] = std::max<int16_t>(c[0], 0); c[1] = std::min<int16_t>(c[1], Wide); }
    return w;
}
// What is left of the refresh, after its picture: the folder that the next step would bring is made and printed, then this one's own games, then the folder on the other side.
// Every piece only where it still fits: so many lines of the screen it takes (tools/pieces.py; 263 are one refresh). One that ran past the last line would cost the next picture its place.
enum : int { OfBoards = 56, OfPicture = 74, OfPrint = 30, OfCard = 50, OfBacks = 20, OfBoard = 190 };
int pieces = 0;                                                // by itself the flight loses nothing by it: one piece in every pass at least
bool fits(int lines) { return ((Alone::goesOn() || letting) && !pieces++) || REG_VCOUNT + lines < 186; }
bool boardAhead() { const StandingBack *const k = board(); return k && k->of == shown->raw.id && k->look == shown->made && k->theme == themeKey && k->serial == stageSerial; }
enum class Beside : uint8_t { Ready, Made, Waits };
Beside besideOne(int way) {
    uint32_t id = 0; NavObject::Source src{}; int sheets = 0, system = 0; if (!navObjectBeside(way, id, src, sheets, system) || id == shown->raw.id) return Beside::Ready;
    worn(src, sheets, system); Set &s = setFor(id); takeOwn(s, src.icon, src.iconPalette, src.iconFlipX, src.iconFlipY, sheets);
    if (!s.stands()) return groundKnown && fits(s.todo & Set::Boards ? OfBoards : OfPicture) && makeOne(s) ? Beside::Made : Beside::Waits;
    if (stamped(s)) { stampFor(s); return Beside::Ready; }     // (so that it is not the one to go)
    for (int i = 0; i < Toss::Most; ++i) if (!flight.uses(i)) { if (!fits(OfPrint)) return Beside::Waits; stampFor(s); return Beside::Made; }
    return Beside::Ready;                                      // all places fly: it is printed when it is tossed
}
void inTheRest() {
    if (f.gone() || !shown || !want || next || toWay || inside || f.doing != Folder::Doing::Rests || f.carried || !shown->stands() || navTransitionHolding() || (REG_VCOUNT > 186 && !Alone::goesOn())) return;
    if (!flying && (f.since < 12 || besideOf == wantedId)) return;
    const Free free; pieces = 0;
    for (int turn = 0; turn < 4; ++turn) {
        if (stamped(*shown)) stampFor(*shown); const Beside on = besideOf == wantedId ? Beside::Ready : besideOne(lastWay); if (on == Beside::Made) continue; if (on == Beside::Waits) return;
        if (flying && !shown->full()) { if (!fits(shown->deck && shown->deck->backs ? OfCard : OfBacks)) return; if (makeOne(*shown)) continue; }
        if (fast && flying && !boardAhead()) { if (!fits(OfBoard)) return; ThemeTextures::CaseStage s; if (tex().caseStageOpen(s, false, true) && !s.second && s.serial == stageSerial) { makeBoard(s); f.kept.on = false; continue; } }   // its games come up in every refresh then
        if (Sets < 3 && !more && on == Beside::Ready) { besideOf = wantedId; return; }      // (Home without More: two folders have their pictures, this one and the next one that way)
        if (besideOf == wantedId) return; const Beside other = besideOne(-lastWay); if (other == Beside::Made) continue; if (other == Beside::Ready) besideOf = wantedId; return; }
}
// A thread above the menu's wakes with every refresh, as long as something flies: it moves the finished pictures and lays them on the stage. Whatever the menu does then (the words of a step, the next
// folder, a game's picture off the card) it does in the time between, and no picture waits for it. Only the first one of a flight is the menu's, and every one that needs more than what lies there ready.
void letsGo(); bool goesUp();                                  // navFolderLets.h
namespace Alone {
volatile uint32_t flownVb = 0;                                 // the refresh of the last step
volatile bool owed = false, first = false, barred = false;                   // first: the first picture is still to be laid, by the menu; barred: the stage has two pictures, that is too much for it
#if NAV_FOLDER_TOSS
Thread flier; alignas(8) u8 flierStack[7680]; volatile bool runs = false; volatile uint32_t until = 0;   // (4,700 bytes of it were used in the first flight, seen in the emulator: 3,072 were too few and the menu stopped there)
// It has the stage, or had it a moment ago.
bool goesOn() { return runs && !barred && !first && !peepNow && flying && painted && !lost && ThemeTextures::_caseStageHeld && vblankCount - flownVb < 3; }
volatile bool settles = false, onward = false;                 // onward: its picture went out late, the next one is begun at once
#if FOLDER_STRAIGHT
// Its rows go straight onto the screen, behind the beam and seen from the next blank on: each row only where something stands or stood, and never read back out of the slow memory
// (by way of the stage a held key's next folder came every twelve refreshes, in the menu every seven). One that runs over into the next refresh has until the beam comes round again,
// and the one after it is begun at once. The menu has the lines before that, for the steps of the row are its. Where that is not enough
// (a key is held, the last step is a while ago and the menu has not come round for three refreshes: while two of them fly it has some thirty lines of each, and is still making the next folder), it gets a refresh whole: once for every step, and again only for one that is late.
constexpr int Above = 95; constexpr u32 Step = 5, Late = 8; volatile u32 came = 0; u32 gave = 0;       // Above: the first line in which the beam has left the stage's first rows; Step: a held key's next one comes after seven in the menu, and the folder has to be there before; came: the refresh in which the menu came round last (tick); gave: the refresh that it got last
__attribute__((noinline)) u32 lineNow() { u32 v; int l; do { v = vblankCount; l = beamNow(); } while (v != vblankCount); return v * 263 + l; }
__attribute__((noinline)) void sleepsTo(int line) { const u32 v = vblankCount; if (beamNow() >= line - 1) return; lcdSetVCountCompare(true, line - 71); irqEnable(IRQ_VCOUNT); while (vblankCount == v && beamNow() < line) threadIrqWait(true, IRQ_VCOUNT | IRQ_VBLANK); irqDisable(IRQ_VCOUNT); }
// Until the beam has left the first rows of the picture, less what the first of them take to plan: begun earlier it would only stand and wait for it. -> the menu gets this refresh
bool waits() { const u32 v = vblankCount; const int from = Above + std::min(std::max(0, topOf - 8), 60); int l = from; do { sleepsTo(l); l += 8; } while (mine && vblankCount == v && l < 230);
    if (vblankCount - came < 3 || !(navInputNow() & (KEY_LEFT | KEY_RIGHT)) || vblankCount - tossVb < Step || (int32_t(gave - tossVb) >= 0 && (vblankCount - tossVb < Late || vblankCount - gave < 3))) return false; gave = vblankCount; return true; }
// A folder is opened: with its games on their way out in every refresh the menu had a dozen lines of each for the list inside, which came up to a second late. Until it is read, every third refresh is the menu's.
// And every second one while a key waits: pressed as the games came up it was answered half a second late.
bool reads() { const bool key = navInputPending() || navKeyCatcherBanked(); if ((!key && (f.doing != Folder::Doing::Lets || !navTransitionHolding())) || vblankCount - gave < (key ? 2 : 3) || vblankCount - flownVb > 3) return false; gave = vblankCount; return true; }
#endif
void fly(bool menus = false) {
    if (mine) { owed = true; return; }
    if (letting) { if (!settles || menus) letsGo(); return; }
    if ((settles && !menus) || painting || stripBusy || !room || !goesOn() || !flight.on() || navTransitionHolding()) return;
    const uint32_t now = vblankCount; const int gone = std::min<int>(now - flownVb, setsOff ? 1 : 2); if (gone <= 0) return;
    ThemeTextures::CaseStage s; tex().stageClaim(); if (!tex().caseStageOpen(s, false, false)) return;        // the last one is still on its way to the screen
    if (s.second) barred = true;
    if (s.second || s.serial != stageSerial) return;
    stripAnew(s); for (int i = 0; i < gone; ++i) flies();
#if FOLDER_STRAIGHT
    if (!goesUp()) {
        const u32 from = lineNow(); const bool straight = !menus && vblankCount == now && beamNow() >= Above - 2 && tex().bgSubStraight(); straightVb = now; FolderToss::straight() = straight; paintFlight(s); FolderToss::straight() = false;
        if (straight) { const int took = int(lineNow() - from); flownVb = now; if (vblankCount != now && beamNow() + took <= 480) onward = true; return; }
    } else { f.tick(); drawOn(s); }
#else
    if (!goesUp()) paintFlight(s); else { f.tick(); drawOn(s); }
#endif
    // Finished only after the interrupt had been there: it still goes out now, where the screen has not come to it yet, and the next one is begun at once (as letsGo() does it).
    flownVb = now; if (vblankCount != now) { const bool sent = tex().bgSubCommitLate(); if (sent && !settles) onward = true; else flownVb = vblankCount; }
}
// By the menu, when it has let go: only where the picture is still ready for the next refresh.
void settle() { owed = false; if (settles || (REG_VCOUNT > 60 && REG_VCOUNT < 192)) return; settles = true; fly(true); settles = false; }
bool turn() { owed = false; fly(); return flying || letting || int32_t(until - vblankCount) > 0; }
#if FOLDER_STRAIGHT
int run(void *) { for (;;) { if (!onward) threadWaitForVBlank(); onward = false; if (letting ? reads() : flying && tex().bgSubStraight() && waits()) continue; if (!turn()) break; } runs = false; return 0; }
#else
int run(void *) { do { if (!onward) threadWaitForVBlank(); onward = false; } while (turn()); runs = false; return 0; }
#endif
void wake() {
    until = vblankCount + 30; if (!goesOn()) flownVb = vblankCount; if (runs) return;
    runs = true; threadPrepare(&flier, run, nullptr, flierStack + sizeof(flierStack), MAIN_THREAD_PRIO - 2); threadAttachLocalStorage(&flier, nullptr); threadStart(&flier);
}
#else
bool goesOn() { return false; }
void wake() {}
void settle() { owed = false; }
#endif
}
