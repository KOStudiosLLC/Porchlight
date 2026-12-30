#include "gameLaunch.h"
#include "navFx.h"
#include "navThings.h"
#include "gameCase.h"
#include "gamePreview.h"
#include "gameWait.h"
#include "gameSfx.h"
#include "graphics/fontHandler.h"
#include "graphics/ThemeTextures.h"
#include "common/tonccpy.h"
#include <memory>
#include <cstring>
#include "navInput.h"
#include "navTrace.h"
#include "navCatalogue.h"
#include "fileBrowse.h"
#include "common/twlmenusettings.h"
#include "sound.h"
#include <algorithm>
#include <cstdio>
#include <nds.h>

#include "graphics/navFooter.h"
#include "graphics/launchCard.h"
#include "graphics/launchStill.h"
#include "common/homePlaces.h"
#include <cstdlib>
extern bool showdialogbox, dbox_showIcon;
extern volatile u32 vblankCount;
extern void bgOperations(bool waitFrame);

#ifndef LAUNCH_CARD
bool gameLaunchRun(const GameLaunchCheck &checks, const GameLaunchPresentation &view) {
    navFxLaunchBegin();
    navCancelInputBegin();
    const u32 started=vblankCount;
    u32 checkpoint=started;
    unsigned longestGap=0;
    bool waiting=false, aligned=false, returning=false, preparing=true;
    auto paint = [&](bool force=false) {
        const unsigned age=vblankCount-started;
        const bool reveal=preparing && !returning && age>=18 && !waiting;
        waiting|=reveal;
        if(view.paint) view.paint(age,waiting,gameCaseLaunchCommitted(),force||reveal);
    };
    auto advance = [&] {
        if(view.advance) view.advance();
        gameCasePausePaint(false);
        bgOperations(true);
    };
    auto service = [&]() -> bool {
        longestGap=std::max(longestGap,unsigned(vblankCount-checkpoint));
        if(navCancelInputRequested()) return false;
        if(!aligned && (!view.settled || view.settled())) {
            gameCasePrepareLaunch(); aligned=true;
        }
        paint(); advance(); checkpoint=vblankCount;
        return !navCancelInputRequested();
    };
    paint(true);
    // Lead-in and preparation share this pump. A ready result cannot seat an
    // object that is still leaving its case or waiting for the preview handoff.
    bool ready=service() && checks(service);
    preparing=false;
    while(ready && !aligned) ready=service();
    if(navTrace()) {
        char note[128];snprintf(note,sizeof(note),"cartridge: preflight ready=%d elapsed=%luVB maxGap=%uVB",ready,(unsigned long)(vblankCount-started),longestGap);navLogNote(note);
    }
    preparing=false;
    paint(true); // Reclaim the source view after a compatibility dialog.
    if(ready) gameCaseLaunchReady();
    else { returning=true;gameCaseLaunchCancel();if(view.cancelLead)view.cancelLead(); }
    bool play=false;
    for(;;) {
        if(navCancelInputRequested()&&!gameCaseLaunchCommitted()&&!returning) {
            returning=true;gameCaseLaunchCancel();if(view.cancelLead)view.cancelLead();
        }
        if(gameCaseLaunchClick()) {gameWaitChosen(CURPOS);snd().playThing(NavThings::SlotLatch);snd().playLaunch();paint(true);}   // from here on there is no way back
        if(gameCaseLaunchFinished()) {play=true;break;}
        if(!gameCaseLaunchActive()&&(!view.returning||!view.returning())) break;
        paint(); gameWaitAhead(); advance();
    }
    navCancelInputEnd();
    navLogNote(play?"cartridge: seated; ordinary ROM handoff":"cartridge: returned to source view");
    navFxLaunchEnd(!play);
    return play;
}
#endif

// From the press of A on POWER is the game's that is being started, not only once the start is final: pressed right behind it, it opens
// that game's Home and restarts nothing. Called off with B it is the menu's again; so it is while a question waits (navDialogInput.h).
static void powerFromHere(const GameLaunchColours &colours) { if(colours && colours(nullptr)) gameWaitPower(true); }

// Memory pressure cannot strand a launch with suspended media: no picture of it, the menu goes as it does for a program.
static bool launchPlain(const GameLaunchCheck &checks, const GameLaunchColours &colours) {
    powerFromHere(colours);
    gamePreviewRelease();gameSfxRelease();
    const bool ready=checks({});
    if(ready) snd().playLaunch();
    return ready;
}
#ifdef LAUNCH_CARD
static void launchWords(const u8 *sourceText, const char *words) {
    navFooterService();
    showdialogbox=false;dbox_showIcon=false;
    updateText(false,false);
    memcpy(FontGraphic::textBuf[false],sourceText,256*192);
    memset(FontGraphic::textBuf[false]+172*256,0,20*256);
    fontTextTouched(false);
    printSmall(false,0,174,words,Alignment::center,FontPalette::navFooter);
    updateText(false);
}
// The start as graphics/launchCard.h has it: the interrupt moves everything, here is only what has to be found out before it
// may dive. 1: it dives, 0: called back or not possible, all is as it was, -1: no card (no memory for it), nothing has begun.
static int launchByCard(const GameLaunchCheck &checks, const std::function<bool(uint16_t *)> &colours, const u8 *sourceText) {
    if(!launchCardCan() || !gameCaseLaunchStands()) return -1;
    const bool up=gamePreviewClipUp(),coming=!up && gamePreviewClipComes();     // half-way in: it is let in, and is the card's
    launchCardPress(!up && !coming);
    powerFromHere(colours);
    if(!up && !coming) {
        // Straight from Details the box has not been drawn on the row yet, or its drawing rests: it could not go, and stood behind the card that went into the slot.
        gameCasePausePaint(false);
        for(int i=0;i<8 && !gameCaseMayGo();++i) { gameCaseTick();swiWaitForVBlank(); }
        gameCaseLeave(false); if(!gameCaseGoes()) gameCaseLeaveSoon();
    }
    u16 *const store=gameCaseLaunchStore();
    navThingsLaunch(false);
    navFxLaunchBegin();navCancelInputBegin();
    gameCasePausePaint(true);
    const u32 started=vblankCount;
    u32 at[5]={}; auto stamp=[&](int i){at[i]=(vblankCount-started)*263+REG_VCOUNT;};   // for the log: lines of the screen
    stamp(0);
    if(!gameCaseLaunchLabel()) for(int i=0;i<128*128;++i) store[2*128*128+i]=RGB15(8,8,8);
    const u32 labelled=vblankCount;
    stamp(1);
    bool clip=gamePreviewLaunchCard();
    while(!clip && coming && vblankCount-labelled<24) { gamePreviewTick();swiWaitForVBlank();clip=gamePreviewLaunchCard(); }
    if(!clip) {                                               // the tile itself, once the upper screen is free
        gamePreviewBeginLaunch();
        if(coming) gameCaseLeave(false);
        while(!gamePreviewLaunchHidden()) { gamePreviewAdvanceLaunch();swiWaitForVBlank(); }
        launchCardFlight();
    }
    stamp(2);
    launchCardGo(store,store+2*128*128);
    stamp(3);
    if(clip) gamePreviewLaunchStage();
    launchWords(sourceText,"\uE001 Cancel");
    stamp(4);
    u32 seen=vblankCount;
    auto pump=[&] {
        if(vblankCount==seen) return;
        seen=vblankCount;
        gamePreviewAdvanceLaunch();
        bgOperations(false);
    };
    const bool ready=checks([&]{pump();return !navCancelInputRequested();}) && !navCancelInputRequested();
    const u32 checked=vblankCount;
    if(ready) { u16 two[2];launchCardReady(colours && colours(two)?two:nullptr); }
    if(showdialogbox) launchWords(sourceText,"\uE001 Cancel");   // a question was asked
    bool returning=false;
    while(!launchCardCommitted()) {
        if(!returning && (!ready || navCancelInputRequested()) && launchCardBack()) {
            returning=true;if(clip) gamePreviewCancelLaunch();
            launchWords(sourceText,"");      // the card shows it; the row's own words come back with it
        }
        if(returning && !clip && launchCardHome()) gamePreviewCancelLaunch();
        if(returning && gamePreviewLaunchRestored()) break;
        swiWaitForVBlank();pump();
    }
    if(navTrace()) {
        char note[128];
        snprintf(note,sizeof(note),"start: in lines: begun %lu label %lu clip %lu card %lu words %lu",(unsigned long)at[0],(unsigned long)at[1],(unsigned long)at[2],(unsigned long)at[3],(unsigned long)at[4]);if(!returning) gamePreviewLogNote(note);
        snprintf(note,sizeof(note),"start: %s label=%luVB checks=%luVB ready=%d waited=%dVB %s",clip?"clip":"tile",(unsigned long)(labelled-started),
            (unsigned long)(checked-labelled),ready,launchCardWaited(),returning?"back":"dives");if(!returning) gamePreviewLogNote(note); else navLogNote(note);
    }
    navCancelInputEnd();
    navFxLaunchEnd(returning);
    if(returning) {
        gameCasePausePaint(false);
        memcpy(FontGraphic::textBuf[false],sourceText,256*192);fontTextTouched(false);navPresentText();
        return 0;
    }
    launchWords(sourceText,"Starting game");
    gamePreviewCommitLaunch();
    snd().launchStays(true);                                  // before the click, while the card dives
    return 1;
}
#endif

#ifndef HOME_GUEST
// At the press the game's own colour opens over the upper screen; the menu's page stays below. While it does, what every start asks is asked. Then the picture comes up out of it.
// 1: that is final. 0: called back, or not possible, and all is as it was. -1: no such game.
static int launchWaiting(const GameLaunchCheck &checks, const GameLaunchColours &colours, const GameLaunchStays &stays, const std::function<void(GameLaunchWords)> &words) {
    homeWaitsPaintEnd();
    if(!stays.waits || !stays.waits()) return -1;
    navFxLaunchBegin();navCancelInputBegin();
    u16 two[2];
    const bool known=colours && colours(two);
    void *const room=malloc(launchColourRoom());
    if(known && room) launchColourOpen(LaunchUpper,two,room);
    words(GameLaunchWords::Cancel);
    u32 seen=vblankCount;
    auto pump=[&]{ if(vblankCount!=seen) { seen=vblankCount;bgOperations(false); } };
    const bool passed=checks([&]{pump();return !navCancelInputRequested();});
    navCancelInputEnd();                                       // from here on B turns the colour back no more (launchCard.cpp coverLast); one before it counts
    const bool ready=passed && !navCancelInputRequested();
    const unsigned of=ready?stays.picture():0;
    if(of) {
        words(GameLaunchWords::Goes);
        snd().playLaunch();
        if(stays.sure) stays.sure();
        launchStillGo(of,known?two:nullptr,room);          // or its colour stands on both screens, as after any start
        navFxLaunchEnd(false);
        free(room);
        return 1;
    }
    if(!ready) words(GameLaunchWords::Returning);
    launchColourClose();
    while(launchColourOn()) { swiWaitForVBlank();pump(); }
    navFxLaunchEnd(true);
    free(room);
    if(ready) stays.checked();
    return ready?-1:0;
}
#endif

bool gameLaunchFromHand(const GameLaunchCheck &checks, const std::function<bool(uint16_t *)> &colours, const std::function<void(GameLaunchWords)> &words, bool &play, const GameLaunchStays &stays) {
#ifndef HOME_GUEST
    if(const int is=launchWaiting(checks,colours,stays,words);is>=0) { play=is;return true; }
#endif
#ifdef LAUNCH_CARD
    navThingsLaunch(false);
    navFxLaunchBegin();navCancelInputBegin();powerFromHere(colours);
    // Pressed while the card is on its way into the hand, or its label still being read: that comes to its end first.
    for(const u32 from=vblankCount;gameCaseLaunchHandComes() && vblankCount-from<240 && !navCancelInputRequested();) bgOperations(true);
    if(navCancelInputRequested()) { navCancelInputEnd();navFxLaunchEnd(true);gameWaitPower(false);play=false;return true; }
    if(gameCaseLaunchHand()) {
        words(GameLaunchWords::Cancel);
        u32 seen=vblankCount;
        auto pump=[&]{ if(vblankCount!=seen) { seen=vblankCount;bgOperations(false); } };
        const bool ready=checks([&]{pump();return !navCancelInputRequested();}) && !navCancelInputRequested();
        if(ready) { u16 two[2];launchCardReady(colours && colours(two)?two:nullptr); }
        if(!showdialogbox) words(GameLaunchWords::Again);          // a question was asked in its place
        bool returning=false,home=false;
        while(!launchCardCommitted()) {
            if(!returning && (!ready || navCancelInputRequested()) && launchCardBack()) { returning=true;words(GameLaunchWords::Returning); }
            if(returning && !home && launchCardHoming()) { gameCaseLaunchHandHome();words(GameLaunchWords::Home);launchCardStageMade();home=true; }
            if(returning && home && launchCardHome()) break;
            swiWaitForVBlank();pump();
        }
        navCancelInputEnd();navFxLaunchEnd(returning);
        play=!returning;
        if(returning) { gameWaitPower(false);gameCaseLaunchHandOver(); } else { words(GameLaunchWords::Starting);snd().launchStays(true); }
        return true;
    }
    navCancelInputEnd();navFxLaunchEnd(true);
    play=launchPlain(checks,colours);
    if(!play) gameWaitPower(false);
    return true;
#else
    (void)checks;(void)colours;(void)words;(void)play;
    return false;
#endif
}

bool gameLaunchFromHandOverRow(const GameLaunchCheck &checks, const GameLaunchColours &colours) {
    bool play=false;
#ifdef LAUNCH_CARD
    std::unique_ptr<u8[]> row(new(std::nothrow) u8[256*192]);
    if(!row) return false;
    memcpy(row.get(),FontGraphic::textBuf[false],256*192);
    gameLaunchFromHand(checks,colours,[&](GameLaunchWords what) {
        if(what!=GameLaunchWords::Home) launchWords(row.get(),what==GameLaunchWords::Starting?"Starting game":what==GameLaunchWords::Returning?"":"\uE001 Cancel");
    },play);
#endif
    return play;
}

static bool fromCarousel(const GameLaunchCheck &checks, const GameLaunchColours &colours, const GameLaunchStays &stays) {
    std::unique_ptr<u8[]> sourceText(new(std::nothrow) u8[256*192]);
    if(!sourceText) return launchPlain(checks,colours);
    memcpy(sourceText.get(),FontGraphic::textBuf[false],256*192);
#if defined(LAUNCH_CARD) && !defined(HOME_GUEST)
    if(const int is=launchWaiting(checks,colours,stays,[&](GameLaunchWords what) {
        if(what==GameLaunchWords::Cancel) launchCardPress(false);         // the tile gives, before anything is read
        launchWords(sourceText.get(),what==GameLaunchWords::Cancel?"\uE001 Cancel":what==GameLaunchWords::Starting?"Starting game":what==GameLaunchWords::Goes?"":"Going back");
    });is>=0) {
        if(!is) { memcpy(FontGraphic::textBuf[false],sourceText.get(),256*192);fontTextTouched(false);navPresentText(); }
        return is;
    }
#else
    (void)stays;
#endif
#ifdef LAUNCH_CARD
    const int how=launchByCard(checks,colours,sourceText.get());
    return how<0?launchPlain(checks,colours):how;
#else
    (void)colours;
    gamePreviewBeginLaunch();
    bool caseStarted=gameCaseBeginQuickLaunch(),caseEnded=false,returning=false;
    if(!caseStarted) {
        gamePreviewCancelLaunch();
        while(!gamePreviewLaunchRestored()){gamePreviewAdvanceLaunch();bgOperations(true);}
        return false;
    }
    navThingsLaunch(gameCaseLaunchFromCase());
    int lastCaption=-1;
    GameLaunchPresentation view;
    view.settled=[&]{return gamePreviewLaunchHidden()&&gameCaseQuickLaunchSettled();};
    view.advance=[&] {
        if(!returning) gamePreviewAdvanceLaunch();
        if(returning && (!caseStarted || !gameCaseQuickLaunchReturning())) {
            if(caseStarted&&!caseEnded){gameCaseEndQuickLaunch(false);caseEnded=true;}
            gamePreviewCancelLaunch();gamePreviewAdvanceLaunch();
        }
    };
    view.cancelLead=[&]{
        returning=true;gameCaseCancelQuickLaunch();
        if(!gamePreviewLaunchHidden()) {
            gameCaseEndQuickLaunch(false);caseEnded=true;caseStarted=false;
        }
    };
    view.returning=[&]{return !gamePreviewLaunchRestored();};
    view.paint=[&](unsigned age,bool waiting,bool committed,bool repaint) {
        const int caption=committed?5:returning?4:waiting?int(age/8%3)+1:0;
        if(!repaint&&caption==lastCaption)return;
        lastCaption=caption;
        navFooterService();   // its hints go in the refresh this strip comes: a pass later the two stood in one place
        // Keep the library and title visible. Only its existing action strip
        // changes, so preparation does not create a second modal hierarchy.
        showdialogbox=false;dbox_showIcon=false;
        updateText(false,false);
        memcpy(FontGraphic::textBuf[false],sourceText.get(),256*192);
        memset(FontGraphic::textBuf[false]+172*256,0,20*256);
        fontTextTouched(false);
        if(committed) printSmall(false,0,174,"Starting game",Alignment::center,FontPalette::navFooter);
        else if(returning) printSmall(false,0,174,"Going back",Alignment::center,FontPalette::navFooter);
        else if(waiting) {
            const char *labels[]={"Getting ready.","Getting ready..","Getting ready..."};
            printSmall(false,28,174,labels[age/8%3],Alignment::left,FontPalette::navFooter);
            printSmall(false,228,174,"\uE001 Cancel",Alignment::right,FontPalette::navFooter);
        } else printSmall(false,0,174,"\uE001 Cancel",Alignment::center,FontPalette::navFooter);
        updateText(false);
    };
    const bool play=gameLaunchRun(checks,view);
    if(play){gamePreviewCommitLaunch();gameCaseEndQuickLaunch(true);}
    else {
        if(caseStarted&&!caseEnded)gameCaseEndQuickLaunch(false);
        memcpy(FontGraphic::textBuf[false],sourceText.get(),256*192);
        fontTextTouched(false);
        navPresentText();
    }
    return play;
#endif
}

bool gameLaunchFromCarousel(const GameLaunchCheck &checks, const GameLaunchColours &colours, const GameLaunchStays &stays) {
    const bool play=fromCarousel(checks,colours,stays);
    if(!play) gameWaitPower(false);
    return play;
}
