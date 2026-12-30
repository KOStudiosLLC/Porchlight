// (A part of navFolderPop.cpp.) The folder lets its games out: from the press to the last of them on its tile it goes on by itself, in every refresh, in the thread above the menu's that also carries the flight
// from folder to folder (navFolderToss.h, Alone). The menu reads the other list and puts its page together in the time between, however long that takes, and no picture of it waits for that. Its back stands there
// as a finished picture and keeps its turn (folderPopDraw.h, StandingBack): only the games and its front are drawn anew.
// It takes them in the same way: from B until it stands still again.
bool letting = false; uint32_t letVb = 0;                      // letVb: the refresh of its last step
// The row has changed: it goes as soon as its games are out.
void listComes() {
    if (f.doing != Folder::Doing::Lets) return; const bool long_ = f.since > 90;
    if (!f.rowIn && (long_ || stays() || (f.since > 0 && !navTransitionRowComing()))) f.rowIn = true;
    if (!f.listReady && !stays() && (long_ || (f.since > 0 && f.rowIn && !navTransitionHolding()))) f.ready();
}
// Out of sight, and so are its games up here: the stage is free for what the first of them shows. It goes on without it until they lie on their tiles.
bool out = false;
bool aloft() { return out && f.doing == Folder::Doing::Lets; }
bool leftStage() {
    if (f.doing != Folder::Doing::Lets || f.shutting < 0 || f.outY <= Folder::Below || want || flying) return false;
    for (int i = 0; i < f.count; ++i) { const Card &k = f.card[i]; const float s = k.f.s; if (k.at != At::Tile && (k.at != At::Air || k.f.p0.y + k.f.v0.y * s + .5f * k.f.g * s * s < (192 - 100 + 34) / Dots)) return false; }
    return true;
}
void lets() {
    letting = out = false; if (!fast || f.gone() || !shown || lost || !painted || painting) return;
    ThemeTextures::CaseStage s; tex().stageClaim(); if (!tex().caseStageOpen(s, false, true) || s.second || s.serial != stageSerial) return;   // two pictures in turn are too much for it: the menu draws as it always did
    if (boardIs(s) && boardNear(1)) onBoard(); else makeBoard(s);
    f.yaw.v = f.tilt.v = f.roll.v = 0; f.size = {}; f.size.x = 1;
    letting = true; Alone::wake(); Alone::flownVb = vblankCount;
}
// Coming back it turns a little and knocks as it shuts, its games and its front with it. Its back is made once, as it will stand then: until it does nobody sees the half dot that is missing.
constexpr float ThenYaw = -19.4f, ThenTilt = -6.9f;           // (its sway begins anew each time)
bool backFits() { const StandingBack &k = *board(); return boardAhead() && !k.open && std::fabs(k.yaw - f.yaw.x - f.aside) < 3 && std::fabs(k.tilt - f.tilt.x) < 5 && std::fabs(k.roll - f.roll.x) < .8f; }
// As long as something of it is seen to move: it comes up, its games do, or one of them jumps while it stands there. Its slow sway alone is the menu's, in the time it has left: drawn in every refresh that took
// two thirds of all there is, and what the folder waited for (its picture, its games', the next key) came a second late.
bool comesHome() { return want && !next && !toWay && !f.carried && looks.idle() && !flight.on() && (f.doing == Folder::Doing::Takes || (f.doing == Folder::Doing::Rests && f.calm < 6)); }
// It has landed where its back stands ready: from this very refresh on its games come up. By the thread, which does not wait for the menu.
bool goesUp() {
    if (!fast || !want || next || toWay || f.carried || f.doing != Folder::Doing::Rests || !looks.idle() || !shown || !shown->stands() || !boardAhead() || !boardNear(1) || !lands()) return false;
    onBoard(); out = false; letting = true; letVb = vblankCount; return true;
}
bool letsOn();
// It is on its way up, still under the stage's edge; or it turned round, and is seen; or its games come up while it stands there.
void takes() {
    if (!fast || letting || !comesHome() || lost || !painted || painting || stripBusy) return;
    ThemeTextures::CaseStage s; tex().stageClaim(); if (!tex().caseStageOpen(s, false, true) || s.second || s.serial != stageSerial) return;
    const bool rests = f.doing == Folder::Doing::Rests, there = rests && std::fabs(f.outY) < .3f;
    if (there ? !boardIs(s) || !boardNear(1) : f.since < 2 || !backFits()) { const float yaw = f.yaw.x, tilt = f.tilt.x; if (!there) { f.yaw.x = rests ? -21 : ThenYaw; f.tilt.x = rests ? -7 : ThenTilt; } makeBoard(s, true); f.yaw.x = yaw; f.tilt.x = tilt; }
    onBoard(); out = false; letting = true; Alone::wake(); Alone::flownVb = letVb = vblankCount;
}
// It goes, shut: the menu reads the other row then, and it does not wait for that either.
void falls() {
    if (!fast || f.doing != Folder::Doing::Leaves || lost || !painted || painting || stripBusy || flying || letsOn()) return;
    ThemeTextures::CaseStage s; tex().stageClaim(); if (!tex().caseStageOpen(s, false, true) || s.second || s.serial != stageSerial) return;
    if (boardIs(s) && boardNear(1)) onBoard(); else makeBoard(s, true);
    out = false; letting = true; Alone::wake(); Alone::flownVb = letVb = vblankCount;
}
// Has it still got it? Not when it is to go elsewhere, when it stays open or stands still, or when somebody else has laid the stage.
bool letsOn() {
    if (letting && (f.gone() || !Alone::runs || Alone::barred || (!aloft() && (lost || !painted || !ThemeTextures::_caseStageHeld))
        || (f.doing == Folder::Doing::Lets ? f.since > 60 && stays() && !f.anyInAir() : (f.doing != Folder::Doing::Leaves && !comesHome()) || !backFits()))) letting = false;
    return letting;
}
// One refresh of it.
void letsGo() {
    if ((painting && !stripBusy) || !room || !letsOn()) return;        // (the line under the stage may be in the menu's hands: that alone does not hold it up)
    const u32 now = vblankCount; const int gone = std::min<int>(now - Alone::flownVb, 3); if (gone <= 0) return;
    if (aloft()) { for (int i = 0; i < gone && !f.gone(); ++i) { Heard::behind = gone - 1 - i; f.tick(); } Fall::look(f); Alone::flownVb = now; return; }
    ThemeTextures::CaseStage s; tex().stageClaim(); if (!tex().caseStageOpen(s, false, false)) return;        // the last one is still on its way to the screen
    if (s.second || s.serial != stageSerial) { letting = false; return; }
    for (int i = 0; i < gone && !f.gone(); ++i) { f.behind = false; Heard::behind = gone - 1 - i; listComes();
        if (flight.on()) { flyOn(true); if (!flying) { flight.clear(); f.fly = {}; laid = false; } }   // it was opened in the air: it comes down first
        if (!flying) f.tick(); }
    if (!stripBusy) stripAnew(s);
    Fall::look(f); if (!stripBusy && leftStage()) { out = true; drawOn(s); } else if (!flying) drawOn(s); else if (stripBusy) return; else paintFlight(s);
    // Finished only after the interrupt had been there? It still goes out now, and nothing is repeated: a refresh that was too full borrows from the next one, up to half of it.
    Alone::flownVb = letVb = now; if (vblankCount != now) Alone::onward = tex().bgSubCommitLate();
}
// By the menu, before it waits or reads: the refresh of the press has room for the first picture.
void atOnce() { if (!letting || f.since >= 0 || Alone::settles) return; Alone::settles = true; if (f.since < 0) Alone::flownVb = vblankCount - 1; int n = 0; do { Alone::onward = false; Alone::fly(true); } while (Alone::onward && ++n < 3); Alone::onward = false; Alone::settles = false; }   // (late for its refresh: the thread has slept through the interrupt, so the next one is made here as well)
