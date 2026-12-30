#pragma once
// Host stub (tools/host-tests/case_power_tap): the top screen, as gameCase.cpp sees it.
#include "nds.h"
namespace StageCompose { struct Damage; struct Covered; }
struct Texture { const u16 *palette() const { return nullptr; } unsigned paletteLength() const { return 0; } unsigned texWidth() const { return 0; } unsigned texHeight() const { return 0; } const u8 *bytes() const { return nullptr; } };
struct ThemeTextures {
    bool backdropReady = true;
    static bool locked;
    unsigned draws = 0;
    bool drawGameCase(const u16 *, const u8 *, int = 0, int = 0, const StageCompose::Damage * = nullptr) { ++draws; return true; }
    bool gameCaseBackdropReady() const { return backdropReady; }
    void gameCaseBackdropAhead() {}
    static bool photoWindowShowsPhoto() { return false; }
    bool drawGameCaseControls(bool = true) { return true; }
    static bool bgSubLocked() { return locked; }
    static const unsigned short *bgSubStands() { return nullptr; }
    static u32 bgSubCommitSeqPending() { return 0; }
    static void stageMoved() {} static void stageUnseen() {}
    static constexpr bool stageShut() { return false; }   // nothing bursts here
    // The stage is never ready for the straight way here: every tick goes through the arena, as it did before it.
    struct CaseStage { u16 *first, *second; const u16 *back0, *back1, *colours; StageCompose::Covered *covered; bool again; u32 serial; };
    bool caseStageOpen(CaseStage &, bool = false, bool = false) { return false; }
    bool caseStageBusy(bool = false) const { return false; }
    static inline void (*behindArena)(u16 *rows, u16 *second) = nullptr;
    const Texture *selectPaperTexture() const { return nullptr; }
    const Texture *selectBorderTexture() const { return nullptr; }
    void caseStageClose(int, int, int, int, bool) {}
    static inline bool areaTaken = true; void stageClaim() { areaTaken = true; }
    bool bodyStageOpen(CaseStage &, bool, bool = false) { return false; }
    bool bodyStageTinted() const { return false; }
    bool stripOpen(u16 *&, u16 *&) { return false; }
    void bodyStageShow(int, int, int, int, const s16 *, const s16 *) {}
    static bool bgSubDeferred() { return false; }
    static void deferBgSub(bool) {}
    void stageBoxReady(const u8 *, int, const s16 * = nullptr, const s16 * = nullptr) {}
    // The still case (gameCase.cpp) skips the composite only while the real
    // ThemeTextures holds its last one on the stage; this stub never does, so
    // every tick composes, as it did before that cache.
    static inline bool _caseStageHeld = false; static inline unsigned char _caseTaken[2] = {0, 152}; static inline bool _caseStageStraight = true;
};
ThemeTextures &tex();
