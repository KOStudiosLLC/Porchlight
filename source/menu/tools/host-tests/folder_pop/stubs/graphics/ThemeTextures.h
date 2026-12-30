#pragma once
#include <nds.h>
#include "stageCompose.h"
struct ThemeTextures {
    struct CaseStage { u16 *first, *second; const u16 *back0, *back1, *colours; StageCompose::Covered *covered; bool again; u32 serial; };
    static bool _caseStageHeld, _caseStageStraight; static u32 stripSerial;
    bool caseStageOpen(CaseStage &s, bool whole = false, bool mine = false); bool bgSubCommitLate(); void stageClaim(); bool bgSubDeferred(); void deferBgSub(bool); void caseStageClose(int, int, int, int, bool); bool stripOpen(u16 *&a, u16 *&b); bool drawGameCase(const u16 *, const u8 *, int presence = 0);
    const u16 *stageGround(); void stageFolderReady(const s16 *, const s16 *, const s16 *, const s16 *); static void stageMoved() { _caseStageHeld = false; }
};
ThemeTextures &tex();
