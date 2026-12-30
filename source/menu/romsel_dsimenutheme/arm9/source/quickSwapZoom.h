// THE CAMERA DRIVES INTO THE LARGE CARD, and with it the page below falls: under it lies the other screen of that game (part of quickSwapPage.cpp).
// The picture on the card is only two thirds of the screen wide. Grown to the whole screen it was coarse, and sharp in one jump at the end. So each refresh is made of the
// game's WHOLE picture, less and less shrunk, and of the card and the wallpaper around it, grown by as much: the last step is that picture itself, dot for dot.
#pragma once
int zoomFrom;                                          // where the page below stood as it began

#if !QUICK_SWAP_MENU
void zoomMaps(int f) { cameraMaps(all->zoom, f, LargeX, LargeW, LargeY, LargeH); }
// The upper screen as the camera sees it now, ahead of the beam.
void zoomOut() {
    if (full || topJob || (!zoomT && !zoomWas)) { zoomWas = full ? Zooms : 0; return; }
    zoomWas = zoomT; zoomMaps(zoomWay(zoomT));
    const u16 *const whole = goesBack ? hgKeepRows : all->top.dots;
    race(0, 192, [whole](int y) { const ZoomMap &m = all->zoom; const MemoryFirst first; zoomRow(FolderToss::nearLine(), whole + m.row[y] * 256, all->shown + m.aroundRow[y] * 256, m, y >= m.top && y < m.bottom); put(y, 0, 256, FolderToss::nearLine()); });
}
// The page above as it stands, for the camera to look at: all of it, once.
void zoomPage() { putTo = all->shown; { const Near near; for (int y = 0; y < 192; ++y) { const MemoryFirst first; upRow(y, 0, 256); put(y, 0, 256, FolderToss::nearLine()); } } putTo = nullptr; lastVb = __hg_vblank_count; }
void camera() {
    if (outDue && !topJob) {                            // the way it came
        outDue = false; if (full) { full = false; zoomPage(); zoomT = Zooms; }
    } else if (!full && !topJob) {
        const State &s = all->rules.s; const bool in = !homeward && (goesBack || s.mode == Go); const int k = goesBack ? 0 : s.sel;
        if (!in) zoomT = std::max(0, zoomT - 1);
        else if (zoomT == Zooms) { jobNext = 1; wholeFrom = goesBack ? hgKeepRows : all->top.dots; }
        else if (zoomT) ++zoomT;
        // Back into the held game: at once, the page falls as it stands, its open card and the frame with it. Into another one: first everybody is in place.
        else if (above == k && topInk == 16 && crossT == D2CrossSteps && all->low.id == (goesBack ? New : k) && all->low.ready && (goesBack ? wallLevel == 16 && !flying() && !mouth && pullF < 0 && !pullBusy
                 : !ring.ink && (restT > 1 || s.t > 180) && s.t > Ours && all->top.id == k && all->top.ready)) { zoomFrom = next.dy; zoomPage(); d2LeafBelow(all->low.dots); zoomT = 1; }
    }
    if (zoomT) next.dy = !goesBack && all->low.none ? 0 : zoomFrom + ((192 - zoomFrom) * zoomWay(zoomT) >> 12);      // (its lower screen is not known: the page stays while the game is read, enters)
}
#else
void zoomOut() {}
void camera() {}
#endif
