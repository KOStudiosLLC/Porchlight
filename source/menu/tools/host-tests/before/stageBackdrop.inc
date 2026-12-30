// The case stage of ThemeTextures.cpp before Home kept one field of its backdrop (commit dc27d8aec):
// the pieces home_backdrop_memory_test.py compares today's pixels with, copied whole.
namespace {
std::unique_ptr<u16[]> caseBackdrop;
int caseBackdropRows = 0;
bool caseBackdropUnavailable = false;
int caseStageOffset = 0;
u32 caseComposeCount = 0, caseComposeUs[3] = {};
u32 caseRecomposeCount = 0, caseRecomposeRows = 0;   // navTrace: composites that only rewrote what changed, and the rows they sent
}

void ThemeTextures::resetGameCaseBackdrop() { caseBackdropRows = 0; stageChanged(); }
bool ThemeTextures::gameCaseBackdropReady() const { return caseBackdropRows == GameCaseRaster::Height || caseBackdropUnavailable; }
static void fadeStageItcm(u16 *first, u16 *second, const u16 *back0, const u16 *back1,
                                                                            const u16 *theme, int amount, int count) {
    StageCompose::fadeStage(first, second, back0, back1, theme, amount, count);
}
bool ThemeTextures::drawGameCase(const u16 *pixels, const u8 *alpha, int presence, int stageOffset, const StageCompose::Damage *changed) {
    if (ms().macroMode || _bgSubLocked) return false;
    using namespace GameCaseRaster;
    const bool traceCompose = navTrace();
    const u32 composeStart = traceCompose ? navTicks() : 0;
    const bool hidePhoto = !objectPhotoHidden && ms().showPhoto && tc().renderPhoto();
    stageOffset=std::clamp(stageOffset,0,20);
    // The stage still holds the last composite over the backdrop (nothing else
    // has drawn on it since: stageChanged()), and this one is the same kind -
    // the case wholly present, on its own rows, the backdrop down: rewrite only
    // what the last one covered or this one covers, and send only those rows
    // (stageCompose.h). The pixels are the full composite's below, byte for byte.
    if (_caseStageHeld && presence == 4096 && !stageOffset && !caseStageOffset && !hidePhoto
        && caseBackdrop && gameCaseBackdropReady() && boxArtWidth == 256 && boxArtHeight == (uint)Height) {
        constexpr int size = 256 * Height;
        const u32 saved = beginCompose();
        const u32 backdropEnd = traceCompose ? navTicks() : 0;
        int first, last, colFirst, colEnd;
        u16 *const stage0 = _bgSubBuffer + 20 * 256, *const stage1 = boxArtColorDeband ? _bgSubBuffer2 + 20 * 256 : nullptr;
        if (changed && !changed->all)   // only these parts of the arena changed (the open tray's halo, the piece in hand...)
            StageCompose::recomposeDamage(stage0, stage1, caseBackdrop.get(), caseBackdrop.get() + size, pixels, alpha, colorTable, caseCovered, *changed, first, last, colFirst, colEnd);
        else StageCompose::recompose(stage0, stage1, caseBackdrop.get(), caseBackdrop.get() + size, pixels, alpha, colorTable, caseCovered, first, last, colFirst, colEnd);
        const u32 overlayEnd = traceCompose ? navTicks() : 0;
        // Only the rows and the columns this composite rewrote go out (the
        // stage's columns start at 32).
        endComposeRect(saved, 20 + first, last - first + 1, StageCompose::StageColumn + colFirst, StageCompose::StageColumn + colEnd, boxArtColorDeband);
        _caseStageHeld = true;   // the band just queued is this composite's own
        if (traceCompose) {
            caseComposeUs[0] += navTicksToUs(backdropEnd - composeStart);
            caseComposeUs[1] += navTicksToUs(overlayEnd - backdropEnd);
            caseComposeUs[2] += navTicksToUs(navTicks() - overlayEnd);
            ++caseRecomposeCount; caseRecomposeRows += u32(std::max(0, last - first + 1));
            caseComposeNote();
        }
        return true;
    }
    _caseStageHeld = false;
    const u32 saved = beginCompose();
    extern uint photoWidth, photoHeight;
    int y0 = 20, y1 = 172;
    const u16 *background = objectTopBorder();
    if(stageOffset || caseStageOffset || hidePhoto) {
        // During launch the vacated control strip becomes the slot area.
        // Restore it each frame so cancelling cannot leave a lip/trail behind.
        tonccpy(_bgSubBuffer+172*256,background+172*256,20*256*sizeof(u16));
        if(boxArtColorDeband) tonccpy(_bgSubBuffer2+172*256,background+172*256,20*256*sizeof(u16));
        y1=192;
    }
    caseStageOffset=stageOffset;
    objectPhotoHidden=true;
    if (boxArtWidth && boxArtHeight && (boxArtWidth != 256 || boxArtHeight != Height)) {
        y0 = std::min(y0, (192 - (int)boxArtHeight) / 2);
        y1 = std::max(y1, (192 + (int)boxArtHeight) / 2);
        restoreBoxArtRectPixels(photoWidth, photoHeight, false);
    }
    boxArtWidth = 256; boxArtHeight = Height;
    // Fading (the case arriving or leaving, its backdrop ready already): the
    // fade below writes every stage pixel from the theme's picture itself
    // (StageCompose::fadeStage), so the picture is not put down first. A
    // backdrop still being built reads the picture from the stage: put down.
    const bool fading = presence > 0 && presence < 4096 && caseBackdrop && gameCaseBackdropReady();
    if (fading) stageChanged();   // what restoreBoxArtRectPixels() would have said
    else if (presence < 4096 || !caseBackdrop || !gameCaseBackdropReady())
        restoreBoxArtRectPixels(photoWidth, photoHeight, false);
    {
        constexpr int size = 256 * Height;
        if (!caseBackdrop && !caseBackdropUnavailable) {
            caseBackdrop.reset(new (std::nothrow) u16[size * 2]);
            if (!caseBackdrop) { caseBackdropUnavailable = true; navLogNote("case: insufficient backdrop memory; using original theme"); }
        }
        if (caseBackdrop && !gameCaseBackdropReady()) {
            const int endRow = std::min(Height, caseBackdropRows + 8);
            for (int field = 0; field < (boxArtColorDeband ? 2 : 1); ++field) {
                const u16 *src = (field ? _bgSubBuffer2 : _bgSubBuffer) + 20 * 256;
                u16 *dst = caseBackdrop.get() + field * size;
                // One source pixel in, one out: the backdrop no longer reads a
                // neighbourhood or a corner average, so the theme's artwork
                // arrives here exactly as it was drawn.
                for (int y = caseBackdropRows; y < endRow; ++y) for (int x = 0; x < 256; ++x) {
                    const int i = y * 256 + x;
                    dst[i] = GameCaseBackdrop::pixel(x,y,src[i],field);
                }
            }
            caseBackdropRows = endRow;
        }
        if (presence > 0 && caseBackdrop && gameCaseBackdropReady()) {
            if (presence < 4096) {
                // Each field's backdrop presence/4096 of the way over the
                // theme's picture (the one restoreBoxArtRectPixels puts down),
                // read from the picture itself. A backdrop that became ready
                // on this very call had the picture put down above anyway:
                // the same pixels.
                const int amount = std::clamp(presence * 32 / 4096, 0, 32);
                fadeStageItcm(_bgSubBuffer + 20 * 256, boxArtColorDeband ? _bgSubBuffer2 + 20 * 256 : nullptr,
                              caseBackdrop.get(), caseBackdrop.get() + size, objectTopBorder() + 20 * 256, amount, size);
            } else for (int field = 0; field < (boxArtColorDeband ? 2 : 1); ++field) {
                u16 *dst = (field ? _bgSubBuffer2 : _bgSubBuffer) + 20 * 256;
                const u16 *src = caseBackdrop.get() + field * size;
                tonccpy(dst, src, size * sizeof(u16));   // presence 4096: the backdrop itself
            }
        }
    }
    const u32 backdropEnd = traceCompose ? navTicks() : 0;
    // Every covered arena pixel over the stage, each row's coverage remembered
    // for the composite that follows (stageCompose.h).
    StageCompose::overlay(_bgSubBuffer + (20 + stageOffset) * 256, boxArtColorDeband ? _bgSubBuffer2 + (20 + stageOffset) * 256 : nullptr,
                          pixels, alpha, colorTable, caseCovered);
    const u32 overlayEnd = traceCompose ? navTicks() : 0;
    endCompose(saved, y0, y1 - y0, boxArtColorDeband);
    if (hidePhoto) {
        extern bool showLshoulder, showRshoulder;
        drawShoulders(showLshoulder, showRshoulder);   // the strip below the stage only
    }
    // The stage now holds exactly this composite over the backdrop: the next,
    // if it is of the same kind, need only rewrite what changes.
    _caseStageHeld = presence == 4096 && !stageOffset && caseBackdrop && gameCaseBackdropReady();
    if (traceCompose) {
        const u32 publishEnd = navTicks();
        // Wall-clock segments include IRQ time. Backdrop includes initial
        // restoration/generation; publish flushes/queues, not the later DMA.
        caseComposeUs[0] += navTicksToUs(backdropEnd - composeStart);
        caseComposeUs[1] += navTicksToUs(overlayEnd - backdropEnd);
        caseComposeUs[2] += navTicksToUs(publishEnd - overlayEnd);
        caseComposeNote();
    }
    return true;
}
bool ThemeTextures::drawObjectRect(const u16 *pixels, const u8 *alpha, int x0, int y0, int x1, int y1) {
    if (ms().macroMode || _bgSubLocked) return false;
    using namespace GameCaseRaster;
    if (!caseBackdrop || !gameCaseBackdropReady() || caseStageOffset) return false;
    if (boxArtWidth != 256 || boxArtHeight != (uint)Height) return false; // stage not established by drawGameCase
    x0 = std::clamp(x0, 0, Width); x1 = std::clamp(x1, 0, Width); y0 = std::clamp(y0, 0, Height); y1 = std::clamp(y1, 0, Height);
    if (x0 >= x1 || y0 >= y1) return true;
    stageChanged();   // the objects' own composite: the case's next one is a full one
    const u32 saved = beginCompose();
    constexpr int size = 256 * Height;
    const bool dual = boxArtColorDeband;
    // One pass per row: each pixel is either the cached backdrop (alpha 0), the
    // object pixel stored to both fields at once (alpha 31, most pixels), or a
    // blend against each field's own backdrop (soft shadow, entrance fade);
    // four pixels of all-backdrop or all-object a word pair at a time
    // (StageCompose::composeRow, the case composite's own row).
    for (int y = y0; y < y1; ++y) {
        u16 *row0 = _bgSubBuffer + (20 + y) * 256 + 32, *row1 = dual ? _bgSubBuffer2 + (20 + y) * 256 + 32 : nullptr;
        const u16 *back0 = caseBackdrop.get() + y * 256 + 32, *back1 = dual ? caseBackdrop.get() + size + y * 256 + 32 : nullptr;
        StageCompose::composeRow(row0, row1, back0, back1, pixels + y * Width, alpha + y * Width, x0, x1, colorTable);
    }
    endCompose(saved, 20 + y0, y1 - y0, boxArtColorDeband);
    return true;
}
bool ThemeTextures::drawObjectRectFrom(const u16 *pixels, const u8 *alpha, int stride, int ox, int oy, int bw, int bh,
                                                                      int x0, int y0, int x1, int y1, int dx, int dy) {
    if (ms().macroMode || _bgSubLocked) return false;
    using namespace GameCaseRaster;
    if (!caseBackdrop || !gameCaseBackdropReady() || caseStageOffset) return false;
    if (boxArtWidth != 256 || boxArtHeight != (uint)Height) return false; // stage not established by drawGameCase
    x0 = std::clamp(x0, 0, Width); x1 = std::clamp(x1, 0, Width); y0 = std::clamp(y0, 0, Height); y1 = std::clamp(y1, 0, Height);
    if (x0 >= x1 || y0 >= y1) return true;
    stageChanged();
    const u32 saved = beginCompose();
    constexpr int size = 256 * Height;
    const bool dual = boxArtColorDeband;
    // drawObjectRect's own per-pixel rule. The source is a (bw x bh) window of
    // the arena whose top-left is arena (ox, oy), `stride` pixels a row, and it
    // is placed (dx, dy) over: stage pixel (x, y) shows arena (x-dx, y-dy).
    // Outside the window counts as alpha 0, so the backdrop shows there.
    for (int y = y0; y < y1; ++y) {
        u16 *row0 = _bgSubBuffer + (20 + y) * 256 + 32, *row1 = dual ? _bgSubBuffer2 + (20 + y) * 256 + 32 : nullptr;
        const u16 *back0 = caseBackdrop.get() + y * 256 + 32, *back1 = dual ? caseBackdrop.get() + size + y * 256 + 32 : nullptr;
        const int sy = y - dy - oy;
        const bool rowIn = sy >= 0 && sy < bh;
        const u16 *srcRow = pixels + (rowIn ? sy : 0) * stride; const u8 *alphaRow = alpha + (rowIn ? sy : 0) * stride;
        for (int x = x0; x < x1; ++x) {
            const int sx = x - dx - ox;
            const int a = (rowIn && sx >= 0 && sx < bw) ? alphaRow[sx] : 0;
            if (!a) { row0[x] = back0[x]; if (dual) row1[x] = back1[x]; continue; }
            u16 c = srcRow[sx]; if (colorTable) c = colorTable[c & 0x7FFF] | 0x8000;
            if (a == 31) { row0[x] = c; if (dual) row1[x] = c; continue; }
            constexpr u32 mask = 0x03E07C1F;
            const u32 fg = (c | (u32(c) << 16)) & mask;
            const u32 b0 = (back0[x] | (u32(back0[x]) << 16)) & mask, m0 = ((fg * a + b0 * (32 - a)) >> 5) & mask;
            row0[x] = u16(0x8000 | m0 | (m0 >> 16));
            if (dual) { const u32 b1 = (back1[x] | (u32(back1[x]) << 16)) & mask, m1 = ((fg * a + b1 * (32 - a)) >> 5) & mask; row1[x] = u16(0x8000 | m1 | (m1 >> 16)); }
        }
    }
    endCompose(saved, 20 + y0, y1 - y0, boxArtColorDeband);
    return true;
}
