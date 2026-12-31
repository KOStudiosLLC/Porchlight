#pragma once
// navShortcutTable.h - every shortcut in the menu, Home and games, as Rows.
//
// Every row cites where its behaviour lives (paths under romsel_dsimenutheme/arm9/
// without that prefix; H = the Home repository, home-suspend astra/transition-a).
// Cites were re-pinned to integration/v59e30 at ccca4317b when this was wired in;
// line numbers drift with every edit, so treat them as the place to look, not a
// contract. The design and the collisions it answers are in
// ds/agent-coordination-20260916/input-arbitration.
//
// Owner decisions carried here (2026-09-22): SELECT's only combo is SELECT+X
// (D-IA2: SELECT+LEFT/RIGHT paging and SELECT+UP/DOWN device switching are gone;
// L/R page and the SELECT menu switches device); L+R locks a linked computer out
// only after a 0.5 s hold with a ring (D-IA3); X lifts in a carry, never a held A.
//
// P/R retain legacy delivery for unconverted screens. D/DR give migrated
// dialogs exclusive intent delivery through the registry.
//
// Adding a shortcut: add ONE row here, then run input_arbitration_test.py. The
// lint and the timing enumeration take it from there (DESIGN.md "Adding a
// shortcut").
#include "navInputArbiter.h"

namespace NavArb {

enum Action : uint16_t {
    ActNone = 0,
    // Browse and Recent
    ActActivate, ActBack, ActDetails, ActPerGame, ActLift, ActHidePrompt, ActToRecent, ActToBrowse,
    ActRemoveRecent, ActMoveLeft, ActMoveRight, ActPagePrev, ActPageNext, ActHookHold,
    ActSelectMenu, ActDefaultFolder, ActTouch,
    // the console and the system
    ActVolumePill, ActBrightnessPill, ActPowerReply, ActSystemExit,
    // carry (reorder)
    ActCarryLeft, ActCarryRight, ActCarryTurnPrev, ActCarryTurnNext, ActCarryDrop, ActCarryCancel,
    ActCarryHidePrompt, ActCarryDropDown, ActCarryTouch,
    // Details, the case, the reader
    ActCaseBack, ActCasePlay, ActCaseAuto, ActCoverInspect, ActCaseSettings, ActCaseTurn, ActCaseZoom,
    ActCaseScroll, ActChooseLeft, ActChooseRight, ActChooseTouch,
    ActReaderBack, ActReaderNext, ActReaderPrev, ActReaderFit, ActReaderPan, ActReaderZoom,
    // the SELECT menu, preferences, dialogs, the hide/delete prompt, the launch
    ActMenuUp, ActMenuDown, ActMenuChoose, ActMenuClose, ActPreferences,
    ActPrefUp, ActPrefDown, ActPrefChange, ActPrefClose,
    ActDialogOk, ActDialogCancel, ActDialogDontShow, ActDialogAlt, ActDialogPagePrev, ActDialogPageNext,
    ActDeleteGame, ActHideToggle, ActPromptCancel, ActLaunchCancel,
    // per-game settings, cheats
    ActSetUp, ActSetDown, ActSetLeft, ActSetRight, ActSetBack, ActSetCheats,
    ActCheatUp, ActCheatDown, ActCheatLeft, ActCheatRight, ActCheatToggle, ActCheatBack,
    ActCheatSave, ActCheatInfo, ActCheatClear,
    // Home
    ActHomeResume, ActHomeSwitch, ActHomeLegacy, ActHomeClose, ActHomeView, ActHomeUp, ActHomeDown,
    ActHomeLeft, ActHomeRight, ActHomeHotkey, ActHomeTouch, ActHomePower,
    ActConfirmCancel, ActConfirmAccept, ActChoiceCancel, ActChoiceAccept,
    ActLegacyUp, ActLegacyDown, ActLegacyChoose, ActLegacyBack,
    // games (declared, run by nds-bootstrap or the console)
    ActGameHome, ActGameScreenSwap, ActGameReturnToMenu, ActGameReset, ActGamePreciseUp,
    ActGamePreciseDown, ActGameVolume, ActGameBrightness, ActGamePowerHome,
    // our other programs
    ActAppBack, ActAppChoose, ActAppUp, ActAppDown, ActAppLeft, ActAppRight, ActAppPagePrev,
    ActAppPageNext, ActAppScreenSwap, ActAppScroll, ActAppTouch, ActAppStart,
    ActNewFolder, ActCarryParent, ActDialogUp, ActDialogDown,
    ActPrefPrevious, ActPrefNext, ActSetAccept, ActDialogStart,
#if NAV_RENAME_PROTOTYPE
    ActDialogTouch,
#endif
    ActUndo, ActRestore, ActRemoveDeleted,
    ActCount
};

namespace T {
constexpr uint8_t PH = SrcPhysical, PR = SrcPhysical | SrcRemote, TO = SrcTouch, HW = SrcHardware;
constexpr uint32_t Br = ctxBit(CtxBrowse), Rc = ctxBit(CtxRecent), Tr = ctxBit(CtxTransition),
    Ca = ctxBit(CtxCarry), De = ctxBit(CtxDetails), In = ctxBit(CtxInterior), Rd = ctxBit(CtxReader),
    Sm = ctxBit(CtxSelectMenu), Pf = ctxBit(CtxPrefs), Dg = ctxBit(CtxDialog), Pr = ctxBit(CtxPrompt),
    Li = ctxBit(CtxLeadIn), Pg = ctxBit(CtxPerGame), Ch = ctxBit(CtxCheats), Ho = ctxBit(CtxHome),
    Hc = ctxBit(CtxHomeConfirm), Hl = ctxBit(CtxHomeLegacy), Gm = ctxBit(CtxGame),
    Sa = ctxBit(CtxSettingsApp), Ma = ctxBit(CtxManualApp);
// Where the console's own volume and brightness are answered with a pill: not with
// the lid shut (HUD spec 4.6). A committed launch still does, for as long as the
// top screen is the menu's (ThemeTextures::drawVolumeHudLate).
constexpr uint32_t Pills = AllMenu | ctxBit(CtxHome) | ctxBit(CtxHomeConfirm) | OurApps;
// Where a POWER tap gets the menu's reply ("No game paused", or home when
// deeper in): everywhere in the menu until a launch is committed (HUD 4.8).
constexpr uint32_t PowerMenu = AllMenu & ~ctxBit(CtxCommitted);

constexpr Row P(uint16_t a, uint32_t key, uint32_t ctx, uint8_t prio, uint8_t src, const char *cite,
                uint32_t needs = 0, uint32_t unless = 0, uint8_t flags = 0, uint8_t weight = Normal) {
    return Row{a, Press, prio, key, 0, ctx, needs, unless, 0, 0, src, weight, (uint8_t)(flags | Legacy), cite};
}
constexpr Row RP(uint16_t a, uint32_t key, uint32_t ctx, uint16_t delay, uint8_t rate, uint8_t src,
                 const char *cite, uint32_t needs = 0, uint32_t unless = 0, uint8_t flags = 0) {
    return Row{a, Repeat, PrioNav, key, 0, ctx, needs, unless, delay, rate, src, Normal, (uint8_t)(flags | Legacy), cite};
}
// Step 7: these contexts now receive the arbiter's decisions directly.
constexpr Row D(uint16_t a, uint32_t key, uint32_t ctx, uint8_t prio, uint8_t src, const char *cite,
                uint32_t needs = 0, uint32_t unless = 0, uint8_t flags = 0, uint8_t weight = Normal) {
    return Row{a, Press, prio, key, 0, ctx, needs, unless, 0, 0, src, weight, flags, cite};
}
constexpr Row DR(uint16_t a, uint32_t key, uint32_t ctx, uint16_t delay, uint8_t rate, uint8_t src,
                 const char *cite, uint32_t needs = FPromptShown, uint32_t unless = 0, uint8_t flags = 0) {
    return Row{a, Repeat, PrioNav, key, 0, ctx, needs, unless, delay, rate, src, Normal, flags, cite};
}
constexpr Row Tp(uint16_t a, uint32_t key, uint32_t ctx, const char *cite, uint32_t needs = 0,
                 uint32_t unless = 0) {
    return Row{a, Tap, PrioAction, key, 0, ctx, needs, unless, 0, 0, PH, Normal, 0, cite};
}
constexpr Row Co(uint16_t a, uint32_t mod, uint32_t key, uint32_t ctx, const char *cite,
                 uint32_t needs = 0, uint32_t unless = 0) {
    return Row{a, Combo, PrioAction, key, mod, ctx, needs, unless, 0, 0, PH, Normal, 0, cite};
}
constexpr Row CH(uint16_t a, uint32_t keys, uint32_t ctx, uint16_t frames, uint8_t weight,
                 const char *cite, uint32_t needs = 0, uint32_t unless = 0) {
    return Row{a, ChordHold, PrioAction, keys, 0, ctx, needs, unless, frames, 0, PH, weight, 0, cite};
}
constexpr Row AH(uint16_t a, uint32_t keys, uint32_t ctx, const char *cite, uint32_t needs = 0) {
    return Row{a, AllHeld, PrioCancel, keys, 0, ctx, needs, 0, 0, 0, PH, Normal, 0, cite};
}
constexpr Row Ev(uint16_t a, uint32_t events, uint32_t mod, uint32_t ctx, const char *cite,
                 uint32_t needs = 0, uint32_t unless = 0, uint8_t flags = 0) {
    return Row{a, Event, PrioAction, events, mod, ctx, needs, unless, 0, 0, HW, Normal, flags, cite};
}
constexpr Row Ct(uint16_t a, uint32_t keys, uint32_t ctx, const char *cite, uint32_t needs = 0) {
    return Row{a, Continuous, PrioNav, keys, 0, ctx, needs, 0, 0, 0, PH, Normal, 0, cite};
}
constexpr Row Ex(uint16_t a, uint32_t keys, uint32_t ctx, uint16_t frames, uint8_t flags,
                 uint8_t weight, const char *cite, uint32_t needs = 0) {
    return Row{a, External, PrioAction, keys, 0, ctx, needs, 0, frames, 0, PH, weight, flags, cite};
}
} // namespace T

// The rows. Order does not matter to the arbiter; it is grouped for people.
constexpr Row kShortcuts[] = {
    // ---- Browse and Recent (the library, DSi theme) ----------------------------------
    T::P(ActActivate, KA, T::Br | T::Rc, PrioConfirm, T::PR,
         NAVARB_CITE("fileBrowse.cpp:5871 A/START open or play; A is view-bound: navInput.h:126-132"), 0, FDeleted),
    T::P(ActActivate, KStart, T::Br | T::Rc, PrioConfirm, T::PH, NAVARB_CITE("fileBrowse.cpp:5871"), 0, FDeleted),
    T::P(ActRestore, KA, T::Br, PrioConfirm, T::PR, NAVARB_CITE("navUndo.cpp restore: a game in Deleted goes back to its place"), FDeleted),
    T::P(ActRestore, KStart, T::Br, PrioConfirm, T::PH, NAVARB_CITE("navUndo.cpp restore"), FDeleted),
    T::P(ActRemoveDeleted, KX, T::Br, PrioAction, T::PH, NAVARB_CITE("navUndo.cpp removes: Delete forever?"), FLibrary | FDeleted | FCanDelete, FKiosk | FReadOnly),
    T::P(ActUndo, KB, T::Br, PrioCancel, T::PR, NAVARB_CITE("navUndo.cpp pressed: B takes the last change back until another key"), FUndo),
    T::P(ActBack, KB, T::Br | T::Tr, PrioCancel, T::PR,
         NAVARB_CITE("fileBrowse.cpp:6186; B crosses a view change: navInput.h:129-132, navInput.cpp:149-150"),
         0, FUndo, CrossesView),
    T::P(ActToBrowse, KB, T::Rc, PrioCancel, T::PR, NAVARB_CITE("fileBrowse.cpp:4965-4966")),
    T::P(ActToBrowse, KDown, T::Rc, PrioNav, T::PR, NAVARB_CITE("fileBrowse.cpp:4965-4966")),
    T::P(ActToRecent, KUp, T::Br, PrioNav, T::PR, NAVARB_CITE("fileBrowse.cpp:4965-4966"), FLibrary),
    T::P(ActLift, KUp, T::Br, PrioAction, T::PH,
         NAVARB_CITE("R fileBrowse.cpp:5517 stock Up lifts (custom sort, no library); owner only since ccca4317b :5787"), 0, FLibrary | FReadOnly),
    T::P(ActDetails, KY, T::Br | T::Rc, PrioAction, T::PR, NAVARB_CITE("fileBrowse.cpp:5294"), FLibrary, FDeleted),
    T::P(ActPerGame, KY, T::Br | T::Rc, PrioAction, T::PR, NAVARB_CITE("fileBrowse.cpp:6427"), 0, FLibrary | FKiosk),
    T::P(ActLift, KX, T::Br, PrioAction, T::PH,
         NAVARB_CITE("R fileBrowse.cpp:5517 X lifts; a computer's X cannot since ccca4317b :5787"), FLibrary, FKiosk | FReadOnly | FDeleted),
    T::P(ActHidePrompt, KX, T::Br, PrioAction, T::PH,
         NAVARB_CITE("fileBrowse.cpp:6257 hide/delete prompt (outside the library)"), FCanDelete, FLibrary | FKiosk | FReadOnly),
#ifdef HOME_GUEST
    T::P(ActHomeClose, KX, T::Br | T::Rc, PrioAction, T::PH, NAVARB_CITE("fileBrowse.cpp: homeEndDialog"), FReadOnly),
#endif
    T::P(ActRemoveRecent, KX, T::Rc, PrioAction, T::PR, NAVARB_CITE("fileBrowse.cpp:6241; navLibrary.cpp:132-178"), 0, FKiosk | FReadOnly),
    T::RP(ActMoveLeft, KLeft, T::Br | T::Rc | T::Tr, 18, 6, T::PR,
          NAVARB_CITE("fileBrowse.cpp:5319; NavDpad 18/6 repeat navInput.h:12-45"), 0, 0, CrossesView),
    T::RP(ActMoveRight, KRight, T::Br | T::Rc | T::Tr, 18, 6, T::PR,
          NAVARB_CITE("fileBrowse.cpp:5327; navInput.h:12-45"), 0, 0, CrossesView),
    T::P(ActPagePrev, KL, T::Br | T::Rc | T::Tr, PrioNav, T::PR,
         NAVARB_CITE("fileBrowse.cpp:6446; queued by NavDpad (Prev = L) navInput.h:9-11"), 0, 0, CrossesView | ToNav),
    T::P(ActPageNext, KR, T::Br | T::Rc | T::Tr, PrioNav, T::PR,
         NAVARB_CITE("fileBrowse.cpp:6451; NavDpad Next = R"), 0, 0, CrossesView | ToNav),
    T::CH(ActHookHold, KL | KR, T::Br | T::Rc, Arbiter::ConsequentialHold, Consequential,
          NAVARB_CITE("a part of one's own (common/navHooks.h); never live without one"), FHookHold),
    T::Tp(ActSelectMenu, KSelect, T::Br | T::Rc, NAVARB_CITE("fileBrowse.cpp (the SELECT menu on release)")),
    T::Co(ActDefaultFolder, KSelect, KX, T::Br | T::Rc, NAVARB_CITE("fileBrowse.cpp setDefaultDirectory() dialog"), 0, FReadOnly),
    T::P(ActTouch, KTouch, T::Br | T::Rc, PrioAction, T::TO,
         NAVARB_CITE("footer navLibrary.cpp:346-353 + fileBrowse.cpp:4955; row tap/drag/hold R fileBrowse.cpp:5605-5650; "
                     "arrows navLibrary.cpp:339-344")),

    // ---- The console (volume, brightness, POWER) and the menu's system chord ---------
    T::Ev(ActVolumePill, EVolUp | EVolDown, 0, T::Pills,
          NAVARB_CITE("ThemeTextures.cpp:2554 (8-frame poll, arm7 main.c:572-588)")),
    T::Ev(ActBrightnessPill, EVolUp | EVolDown, KSelect, T::Pills,
          NAVARB_CITE("today no pill: fileBrowse.cpp:6436-6481 + arm7 main.c:604-614 only stop the SELECT menu"),
          FDsiBrightness),
    T::Ev(ActBrightnessPill, EBrightness, 0, T::Pills, NAVARB_CITE("MCU 0x41 changed: arm7 main.c:607-613")),
    T::Ev(ActPowerReply, EPowerTap, 0, T::PowerMenu,
          NAVARB_CITE("today a tap leaves the menu: calico pm.c:377, arm7 main.c:540; D1 'No game paused'")),
    T::Ex(ActSystemExit, KL | KR | KStart | KSelect, AllMenu, 0, Exception, Consequential,
          NAVARB_CITE("arm7 main.c:545 and calico pm.c:351 (keypad IRQ): instant exit to the system menu")),

    // ---- Carry (reorder, R) -----------------------------------------------------------
    T::RP(ActCarryLeft, KLeft, T::Ca, 18, 6, T::PR, NAVARB_CITE("R navFolderOrder.h:212-222, fileBrowse.cpp:5343-5371")),
    T::RP(ActCarryRight, KRight, T::Ca, 18, 6, T::PR, NAVARB_CITE("R navFolderOrder.h:212-222")),
    T::P(ActCarryTurnPrev, KL, T::Ca, PrioNav, T::PR,
         NAVARB_CITE("navFolderOrder.h:223-225; the lock is not live in a carry"), 0, 0, ToNav),
    T::P(ActCarryTurnNext, KR, T::Ca, PrioNav, T::PR, NAVARB_CITE("navFolderOrder.h:223-225"), 0, 0, ToNav),
    T::P(ActCarryDrop, KA, T::Ca, PrioConfirm, T::PR, NAVARB_CITE("R fileBrowse.cpp:5361"), 0, FReadOnly),
    T::P(ActCarryDrop, KX, T::Ca, PrioConfirm, T::PR, NAVARB_CITE("R fileBrowse.cpp:5361"), 0, FReadOnly),
    T::P(ActCarryCancel, KB, T::Ca, PrioCancel, T::PR, NAVARB_CITE("R fileBrowse.cpp:5360")),
    T::P(ActCarryHidePrompt, KY, T::Ca, PrioAction, T::PR, NAVARB_CITE("R fileBrowse.cpp:5362-5365"), FCanDelete, FKiosk | FReadOnly),
    T::P(ActCarryDropDown, KDown, T::Ca, PrioConfirm, T::PR, NAVARB_CITE("navFolderOrder.h CarryKeys::move: it was lifted, so Down puts it down"), 0, FReadOnly),
    T::P(ActCarryTouch, KTouch, T::Ca, PrioAction, T::TO, NAVARB_CITE("R fileBrowse.cpp:5366, 5372-5379"), 0, FReadOnly),
    T::P(ActCarryParent, KUp, T::Ca, PrioNav, T::PR, NAVARB_CITE("fileBrowse.cpp fileOpsLiftParent: browse parent without writing"), FLibrary),

    // ---- Details (the case), its interior, the cover and manual reader ---------------
    T::P(ActCaseBack, KB, T::De | T::In, PrioCancel, T::PH, NAVARB_CITE("gameOverview.cpp:378")),
    T::P(ActCasePlay, KA, T::De | T::In, PrioConfirm, T::PH, NAVARB_CITE("gameOverview.cpp:379-398")),
    T::P(ActCaseAuto, KX, T::De | T::In, PrioAction, T::PH, NAVARB_CITE("gameOverview.cpp:400")),
    T::Tp(ActCoverInspect, KSelect, T::De, NAVARB_CITE("today on PRESS: gameOverview.cpp:401-404")),
    T::P(ActCaseSettings, KY, T::De, PrioAction, T::PH, NAVARB_CITE("gameOverview.cpp:405-416")),
    T::Ct(ActCaseTurn, KLeft | KRight, T::De, NAVARB_CITE("gameOverview.cpp:362, 374")),
    T::Ct(ActCaseZoom, KL | KR, T::De, NAVARB_CITE("gameOverview.cpp:375")),
    T::Ct(ActCaseScroll, KUp | KDown, T::De, NAVARB_CITE("gameOverview.cpp:417-421")),
    T::P(ActChooseLeft, KLeft, T::In, PrioNav, T::PH, NAVARB_CITE("gameOverview.cpp:364")),
    T::P(ActChooseRight, KRight, T::In, PrioNav, T::PH, NAVARB_CITE("gameOverview.cpp:365")),
    T::P(ActChooseTouch, KTouch, T::In, PrioAction, T::TO, NAVARB_CITE("gameOverview.cpp:366-372")),
    T::P(ActReaderBack, KB, T::Rd, PrioCancel, T::PH, NAVARB_CITE("gameCover.cpp:273")),
    T::P(ActReaderNext, KA, T::Rd, PrioNav, T::PH, NAVARB_CITE("navInput.h:433-447 via gameCover.cpp:272")),
    T::P(ActReaderPrev, KY, T::Rd, PrioNav, T::PH, NAVARB_CITE("navInput.h:444-445 (flips front/back with no pages)")),
    T::P(ActReaderFit, KX, T::Rd, PrioAction, T::PH, NAVARB_CITE("gameCover.cpp:335")),
    T::Ct(ActReaderPan, Dpad, T::Rd, NAVARB_CITE("gameCover.cpp:327-333")),
    T::Ct(ActReaderZoom, KL | KR, T::Rd, NAVARB_CITE("gameCover.cpp:329, 334")),

    // ---- The SELECT menu and Preferences ---------------------------------------------
    T::D(ActMenuUp, KUp, T::Sm, PrioNav, T::PH, NAVARB_CITE("fileBrowse.cpp:3306"), FPromptShown),
    T::D(ActMenuDown, KDown, T::Sm, PrioNav, T::PH, NAVARB_CITE("fileBrowse.cpp:3312"), FPromptShown),
    T::D(ActMenuChoose, KA, T::Sm, PrioConfirm, T::PH, NAVARB_CITE("fileBrowse.cpp:3318-3343"), FPromptShown),
    T::D(ActMenuClose, KB, T::Sm, PrioCancel, T::PH, NAVARB_CITE("fileBrowse.cpp:3344")),
    T::Tp(ActMenuClose, KSelect, T::Sm, NAVARB_CITE("today on PRESS: fileBrowse.cpp:3344")),
    T::D(ActPreferences, KY, T::Sm, PrioAction, T::PH, NAVARB_CITE("fileBrowse.cpp:3302"), FLibrary | FPromptShown, FKiosk),
    T::D(ActNewFolder, KX, T::Sm, PrioAction, T::PH, NAVARB_CITE("fileBrowse.cpp selectMenu: New folder"), FLibrary | FPromptShown, FKiosk | FReadOnly),
    T::D(ActPrefUp, KUp, T::Pf, PrioNav, T::PH, NAVARB_CITE("navLibrary.cpp:408"), FPromptShown),
    T::D(ActPrefDown, KDown, T::Pf, PrioNav, T::PH, NAVARB_CITE("navLibrary.cpp:409"), FPromptShown),
    T::D(ActPrefChange, KA, T::Pf, PrioConfirm, T::PH, NAVARB_CITE("navLibrary.cpp:410-419"), FPromptShown),
    T::D(ActPrefPrevious, KLeft, T::Pf | T::Sm, PrioNav, T::PH, NAVARB_CITE("navLibrary.cpp:410-413"), FPromptShown),
    T::D(ActPrefNext, KRight, T::Pf | T::Sm, PrioNav, T::PH, NAVARB_CITE("navLibrary.cpp:410-413"), FPromptShown),
    T::D(ActPrefClose, KB, T::Pf, PrioCancel, T::PH, NAVARB_CITE("navLibrary.cpp:406")),

    // ---- Dialogs (one context: A/B/X/Y message boxes) ------------------------------
#if NAV_RENAME_PROTOTYPE
    T::D(ActDialogTouch, KTouch, T::Dg, PrioAction, T::TO,
         NAVARB_CITE("navRenamePrototype.cpp: tap a name or keyboard key"), FPromptShown),
#endif
    T::D(ActDialogUp, KUp, T::Dg, PrioNav, T::PH, NAVARB_CITE("fileBrowse.cpp navFileOpsQuestion"), FPromptShown),
    T::D(ActDialogDown, KDown, T::Dg, PrioNav, T::PH, NAVARB_CITE("fileBrowse.cpp navFileOpsQuestion"), FPromptShown),
    T::D(ActDialogOk, KA, T::Dg, PrioConfirm, T::PH,
         NAVARB_CITE("fileBrowse.cpp:1304, 2595, 3013, 3136, 5175, 5251; navLibrary.cpp:150. today: live "
                     "before the box is shown"), FPromptShown),
    T::D(ActDialogCancel, KB, T::Dg, PrioCancel, T::PH,
         NAVARB_CITE("fileBrowse.cpp:1360, 2347, 2598, 3016, 5178, 5255, 5021; main.cpp:697. today some read "
                     "keysDownRepeat (a held B's repeat closes them)")),
    T::D(ActDialogDontShow, KX, T::Dg, PrioAction, T::PH, NAVARB_CITE("fileBrowse.cpp:3020, 5183, 5261, 4163"), FPromptShown),
    T::D(ActDialogAlt, KY, T::Dg, PrioAction, T::PH, NAVARB_CITE("fileBrowse.cpp:2343, 2489, 3139, 4155"), FPromptShown),
    T::D(ActDialogPagePrev, KLeft, T::Dg, PrioNav, T::PH, NAVARB_CITE("fileBrowse.cpp:2480, 2733"), FPromptShown),
    T::D(ActDialogPageNext, KRight, T::Dg, PrioNav, T::PH, NAVARB_CITE("fileBrowse.cpp:2484, 2737"), FPromptShown),

    // ---- The hide/delete prompt, the launch lead-in ---------------------------------
    T::D(ActDeleteGame, KA, T::Pr, PrioConfirm, T::PH,
         NAVARB_CITE("fileBrowse.cpp:6334; today an A held through the 90-frame intro (:6318-6320) deletes"),
         FPromptShown | FCanDelete, FReadOnly, 0, Destructive),
    T::D(ActHideToggle, KY, T::Pr, PrioAction, T::PH, NAVARB_CITE("fileBrowse.cpp:6369"), FPromptShown, FReadOnly),
    T::D(ActPromptCancel, KB, T::Pr, PrioCancel, T::PH, NAVARB_CITE("fileBrowse.cpp:6364")),
    T::P(ActLaunchCancel, KB, T::Li, PrioCancel, T::PH, NAVARB_CITE("gameLaunch.cpp:41-46, 63-65; latch navInput.cpp:106-122")),

    // ---- Per-game settings and cheats (key repeat 25/5: perGameSettings.cpp:545) -----
    T::DR(ActSetUp, KUp, T::Pg, 25, 5, T::PH, NAVARB_CITE("perGameSettings.cpp:1210")),
    T::DR(ActSetDown, KDown, T::Pg, 25, 5, T::PH, NAVARB_CITE("perGameSettings.cpp:1222")),
    T::DR(ActSetLeft, KLeft, T::Pg, 25, 5, T::PH, NAVARB_CITE("perGameSettings.cpp:1235")),
    T::DR(ActSetRight, KRight, T::Pg, 25, 5, T::PH, NAVARB_CITE("perGameSettings.cpp:1328")),
    T::D(ActSetAccept, KA, T::Pg, PrioConfirm, T::PH, NAVARB_CITE("perGameSettings.cpp:1328"), FPromptShown),
    T::D(ActSetBack, KB, T::Pg, PrioCancel, T::PH, NAVARB_CITE("perGameSettings.cpp:1472")),
    T::D(ActSetCheats, KX, T::Pg, PrioAction, T::PH, NAVARB_CITE("perGameSettings.cpp:1481"), FPromptShown),
    T::DR(ActCheatUp, KUp, T::Ch, 25, 5, T::PH, NAVARB_CITE("cheat.cpp:411")),
    T::DR(ActCheatDown, KDown, T::Ch, 25, 5, T::PH, NAVARB_CITE("cheat.cpp:418")),
    T::DR(ActCheatLeft, KLeft, T::Ch, 25, 5, T::PH, NAVARB_CITE("cheat.cpp:425")),
    T::DR(ActCheatRight, KRight, T::Ch, 25, 5, T::PH, NAVARB_CITE("cheat.cpp:432")),
    T::D(ActCheatToggle, KA, T::Ch, PrioConfirm, T::PH, NAVARB_CITE("cheat.cpp:439"), FPromptShown),
    T::D(ActCheatBack, KB, T::Ch, PrioCancel, T::PH, NAVARB_CITE("cheat.cpp:462")),
    T::D(ActCheatSave, KX, T::Ch, PrioAction, T::PH, NAVARB_CITE("cheat.cpp:518"), FPromptShown),
    T::D(ActCheatInfo, KY, T::Ch, PrioAction, T::PH, NAVARB_CITE("cheat.cpp:527"), FPromptShown),
    T::D(ActCheatClear, KL, T::Ch, PrioAction, T::PH, NAVARB_CITE("cheat.cpp:601"), FPromptShown),

    T::D(ActDialogStart, KStart, T::Dg, PrioConfirm, T::PH, NAVARB_CITE("main.cpp doPause"), FPromptShown),

    // ---- Home (H) ---------------------------------------------------------------------
    T::P(ActHomeResume, KB, T::Ho, PrioCancel, T::PH, NAVARB_CITE("H home_themed.c:952, home_flow.c:383-387")),
    T::P(ActHomeSwitch, KA, T::Ho, PrioConfirm, T::PH, NAVARB_CITE("H home_themed.c:953, home_flow.c:448")),
    T::P(ActHomeLegacy, KX, T::Ho, PrioAction, T::PH, NAVARB_CITE("H home_themed.c:954")),
    T::P(ActHomeClose, KStart, T::Ho, PrioAction, T::PH, NAVARB_CITE("H home_themed.c:955")),
    T::Tp(ActHomeView, KSelect, T::Ho, NAVARB_CITE("today on PRESS: H home_themed.c:956-958")),
    T::RP(ActHomeUp, KUp, T::Ho, 10, 2, T::PH, NAVARB_CITE("H home_themed.c:942-950 (10/2)")),
    T::RP(ActHomeDown, KDown, T::Ho, 10, 2, T::PH, NAVARB_CITE("H home_themed.c:942-950")),
    T::RP(ActHomeLeft, KLeft, T::Ho, 10, 2, T::PH, NAVARB_CITE("H home_themed.c:942-950")),
    T::RP(ActHomeRight, KRight, T::Ho, 10, 2, T::PH, NAVARB_CITE("H home_themed.c:942-950")),
    T::AH(ActHomeHotkey, KL | KDown | KSelect, T::Ho,
          NAVARB_CITE("H home_themed.c:894-897 (hard-coded 644, not the user's hotkey)"), FHomeCard),
    T::P(ActHomeTouch, KTouch, T::Ho, PrioAction, T::TO, NAVARB_CITE("H home_flow.c:405-446")),
    T::Ev(ActHomePower, EPowerTap, 0, T::Ho, NAVARB_CITE("planned: HUD spec 4.8 (Home: POWER tap resumes)")),
    T::P(ActConfirmCancel, KB, T::Hc, PrioCancel, T::PH, NAVARB_CITE("H home_flow.c:383-385")),
    T::P(ActConfirmAccept, KA, T::Hc, PrioConfirm, T::PH, NAVARB_CITE("H home_flow.c:398-401")),
    T::P(ActChoiceCancel, KLeft, T::Hc, PrioNav, T::PH, NAVARB_CITE("H home_flow.c:390-397")),
    T::P(ActChoiceCancel, KUp, T::Hc, PrioNav, T::PH, NAVARB_CITE("H home_flow.c:390-397")),
    T::P(ActChoiceAccept, KRight, T::Hc, PrioNav, T::PH, NAVARB_CITE("H home_flow.c:390-397")),
    T::P(ActChoiceAccept, KDown, T::Hc, PrioNav, T::PH, NAVARB_CITE("H home_flow.c:390-397")),
    T::P(ActLegacyUp, KUp, T::Hl, PrioNav, T::PH, NAVARB_CITE("H inGameMenu.c:1132-1136 (arm9_igm)")),
    T::P(ActLegacyDown, KDown, T::Hl, PrioNav, T::PH, NAVARB_CITE("H inGameMenu.c:1137-1141")),
    T::P(ActLegacyChoose, KA, T::Hl, PrioConfirm, T::PH, NAVARB_CITE("H inGameMenu.c:1142-1200")),
    T::P(ActLegacyBack, KB, T::Hl, PrioCancel, T::PH, NAVARB_CITE("H inGameMenu.c:1201-1204")),

    // ---- Inside a game: nothing of ours but the POWER tap (L9) -----------------------
    // Named exceptions, run by nds-bootstrap's ARM7 (H cardenginei/arm7/source/cardengine.c).
    T::Ex(ActGameHome, KL | KDown | KSelect, T::Gm, 0, Exception, Normal,
          NAVARB_CITE("H cardengine.c:1966 (instant); default bootstrapsettings.cpp:26, 49 (0x284)")),
    T::Ex(ActGameScreenSwap, KL | KR | KUp | KX, T::Gm, 60, Exception, Normal,
          NAVARB_CITE("H cardengine.c:1996-2009; default bootstrapsettings.cpp:50 (0x740)")),
    T::Ex(ActGameReturnToMenu, KL | KR | KDown | KB, T::Gm, 120, Exception, Consequential,
          NAVARB_CITE("H cardengine.c:2017-2028")),
    T::Ex(ActGameReset, KL | KR | KStart | KSelect, T::Gm, 120, Exception, Consequential,
          NAVARB_CITE("H cardengine.c:2050-2066")),
    T::Ex(ActGamePreciseUp, KSelect | KUp, T::Gm, 0, Exception, Normal,
          NAVARB_CITE("H cardengine.c:2074-2110 (opt-in, default off: bootstrapsettings.cpp:22)"), FPreciseVolume),
    T::Ex(ActGamePreciseDown, KSelect | KDown, T::Gm, 0, Exception, Normal,
          NAVARB_CITE("H cardengine.c:2074-2110"), FPreciseVolume),
    T::Ex(ActGameVolume, EVolUp | EVolDown, T::Gm, 0, Console, Normal,
          NAVARB_CITE("the MCU sets register 0x40 itself; nothing of ours runs")),
    T::Ex(ActGameBrightness, EBrightness, T::Gm, 0, Console, Normal,
          NAVARB_CITE("the MCU's SELECT+volume sets 0x41 itself (Nintendo support: 'during game play')")),
    T::Ev(ActGamePowerHome, EPowerTap, 0, T::Gm, NAVARB_CITE("planned: HUD spec step 10 (dead code today)"), FPowerHome),

    // ---- Our other programs (upstream Settings and Manual) ---------------------------
    T::P(ActAppBack, KB, T::Sa | T::Ma, PrioCancel, T::PH, NAVARB_CITE("settingsgui.cpp:42-46; manual main.cpp:286")),
    T::P(ActAppChoose, KA, T::Sa, PrioConfirm, T::PH, NAVARB_CITE("settingsgui.cpp:42, 88")),
    T::P(ActAppUp, KUp, T::Sa, PrioNav, T::PH, NAVARB_CITE("settingsgui.cpp:65")),
    T::P(ActAppDown, KDown, T::Sa, PrioNav, T::PH, NAVARB_CITE("settingsgui.cpp:60")),
    T::P(ActAppLeft, KLeft, T::Sa, PrioNav, T::PH, NAVARB_CITE("settingsgui.cpp:55")),
    T::P(ActAppRight, KRight, T::Sa, PrioNav, T::PH, NAVARB_CITE("settingsgui.cpp:50")),
    T::P(ActAppPageNext, KX, T::Sa, PrioNav, T::PH, NAVARB_CITE("settingsgui.cpp:70")),
    T::P(ActAppPageNext, KR, T::Sa, PrioNav, T::PH, NAVARB_CITE("settingsgui.cpp:70")),
    T::P(ActAppPagePrev, KY, T::Sa, PrioNav, T::PH, NAVARB_CITE("settingsgui.cpp:79")),
    T::P(ActAppPagePrev, KL, T::Sa, PrioNav, T::PH, NAVARB_CITE("settingsgui.cpp:79")),
    T::Tp(ActAppScreenSwap, KSelect, T::Sa, NAVARB_CITE("today on PRESS, macro mode: settingsgui.cpp:29")),
    T::P(ActAppTouch, KTouch, T::Sa | T::Ma, PrioAction, T::TO, NAVARB_CITE("settingsgui.cpp:46; manual main.cpp:355-382")),
    T::Ct(ActAppScroll, KUp | KDown, T::Ma, NAVARB_CITE("manual main.cpp:303-316")),
    T::RP(ActAppLeft, KLeft, T::Ma, 10, 2, T::PH, NAVARB_CITE("manual main.cpp:323")),
    T::RP(ActAppRight, KRight, T::Ma, 10, 2, T::PH, NAVARB_CITE("manual main.cpp:339")),
    T::P(ActAppStart, KStart, T::Ma, PrioAction, T::PH, NAVARB_CITE("manual main.cpp:434")),
};
constexpr unsigned kShortcutCount = sizeof(kShortcuts) / sizeof(kShortcuts[0]);

// Named exceptions: collisions the lint finds that the design keeps on purpose.
// Each needs a reason people can read; the test fails if one stops matching (a
// stale exception) or a new collision appears that is not here.
struct NamedException { uint8_t rule; uint16_t actionA, actionB; const char *reason; };
constexpr NamedException kExceptions[] = {
    {RuleChordSubset, ActGamePreciseDown, ActGameHome,
     "E-G1 nds-bootstrap: SELECT+DOWN (precise volume, opt-in) sits inside the Home hotkey "
     "L+DOWN+SELECT, so pressing SELECT and DOWN before L steps the volume on the way into Home. "
     "Kept until the POWER tap opens Home in games (D-IA1)."},
};
constexpr unsigned kExceptionCount = sizeof(kExceptions) / sizeof(kExceptions[0]);

} // namespace NavArb
