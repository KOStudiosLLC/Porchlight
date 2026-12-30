#pragma once
// THE 3D FOLDER'S FACE FOLLOWS ITS BOTTOM TILE.
//
// A folder with its own animated art (an animated icons/<name>.bin) animates on
// the bottom screen: graphics.cpp's VBlank pass steps the slot's banner
// sequence (playBannerSequence) and drawIcon() draws the frame it lands on. The
// top screen's folder used to copy the art once, at selection, and stay on that
// first frame (owner, 2026-09-19: the tile animates, the 3D face does not;
// 2026-09-22: the tile's art on the 3D folder, "ideally animated").
//
// Nothing here keeps time. Each main-loop tick the scene samples what the tile
// is showing (pick(), with the VBlank IRQ masked, from the same slot fields the
// tile is drawn from) and, when that picture has changed, hands it to
// NavObject::State::updateIcon(), which re-lights the face onto the same seated
// quad the still art uses. So the face is always on the tile's frame or, for
// at most one object paint, the one before it; it cannot drift, and a frame
// never restarts the folder's own motion.
//
// A slot is reused by the next listing, so a binding also remembers the slot's
// epoch (bannerSlotEpoch, bumped whenever the slot's content or sequence is
// replaced) and lets go the moment it moves: another entry's art can never be
// copied onto this folder. Platform-free, so the host proof runs it as it is;
// navObjectScene.cpp owns the sampling and the four calls below.
//
// Cost: see tools/host-tests/nav_folder_face_test.py, which measures it.
#include <cstdint>
#include "navObjectMotion.h"

namespace NavFolderFace {

// What the tile shows at one instant, and the slot fields it was chosen by.
struct Frame {
    const uint8_t *bytes = nullptr; const uint16_t *palette = nullptr;
    uint32_t epoch = 0;              // bannerSlotEpoch[slot] when sampled
    int8_t bitmap = -1;              // -1: the still icon (no sequence playing)
    int8_t paletteLine = 0;
    bool flipX = false, flipY = false;
};

// The tile's own rule: a slot playing a sequence (bnriconisDSi) draws
// dsi_icon[bnriconframenumY] in dsi_palette[bnriconPalLine], flipped by
// bannerFlip (iconUpdate() loads the eight bitmaps, drawIcon() picks one); any
// other slot draws its still icon and palette, unflipped. A flip-only sidecar
// never plays a sequence (bannerAnimationPolicy.h), so its face is still too.
inline Frame pick(bool playing, int bitmap, int paletteLine, bool flipX, bool flipY, uint32_t epoch,
                  const uint8_t *still, const uint16_t *stillPalette,
                  const uint8_t (*dsiIcon)[512], const uint16_t (*dsiPalette)[16]) {
    Frame f; f.bytes = still; f.palette = stillPalette; f.epoch = epoch;
    if (playing && dsiIcon && dsiPalette && unsigned(bitmap) < 8 && unsigned(paletteLine) < 8) {
        f.bytes = dsiIcon[bitmap]; f.palette = dsiPalette[paletteLine];
        f.bitmap = int8_t(bitmap); f.paletteLine = int8_t(paletteLine); f.flipX = flipX; f.flipY = flipY;
    }
    return f;
}

struct Binding {
    uint32_t id = 0, epoch = 0; int slot = -1;
    // What the face was last given; bitmap -2 means "not yet", which makes the
    // next refresh offer the tile's frame whatever it is.
    int8_t bitmap = -2, paletteLine = -2; bool flipX = false, flipY = false;
    bool bound() const { return slot >= 0; }
    void clear() { *this = Binding{}; }
    // A folder with its own art was announced at `slot`. The same folder, slot
    // and epoch again (the idle loop re-announces) keeps the binding; anything
    // else binds afresh and the next refresh brings the face to the tile.
    void bind(uint32_t id_, int slot_, uint32_t epoch_) {
        if (bound() && id == id_ && slot == slot_ && epoch == epoch_) return;
        clear(); id = id_; slot = slot_; epoch = epoch_;
    }
    // One tick. True when the face was given a different picture.
    template <class Object> bool refresh(Object &st, const Frame &f) {   // Object: NavObject::State, or the new folder (navFolderPop.h)
        if (!bound()) return false;
        if (f.epoch != epoch) { clear(); return false; }   // the slot holds other content now
        if (f.bitmap == bitmap && f.paletteLine == paletteLine && f.flipX == flipX && f.flipY == flipY) return false;
        // Held (Back is taking the folder away) or no longer wanted: offered again next tick.
        if (!st.updateIcon(id, f.bytes, f.palette, f.flipX, f.flipY)) return false;
        bitmap = f.bitmap; paletteLine = f.paletteLine; flipX = f.flipX; flipY = f.flipY;
        return true;
    }
};

}
