#include "navThings.h"
#include <nds.h>
#include "common/systemdetails.h"
#include "gameCase.h"
#include "myDSiMode.h"
#include "sound.h"

extern volatile u32 vblankCount;
extern bool applaunch, fadeSleep, dboxInFrame, dboxStopped;
extern float dbox_Ypos;

namespace {
using namespace NavThings;
VolumeWatch volumeWatch; HoldWatch holdWatch; CaseWatch caseWatch; LidWatch lidWatch; SheetWatch sheetWatch;
mm_sfxhand volumeVoice = 0;
constexpr int NoticeLands = 6;                                        // a line slides in over six frames
volatile bool noticePosted = false; volatile u32 noticeFrame = 0;     // written at VBlank, taken here
volatile bool brightness = false;
volatile bool volumeStands = false;                                   // the next level is where it stands, not a step
volatile int volumeEnds = 0;                                          // volume presses at an end: the menu's count has brightness in it too
u32 last = 0; bool served = false;
int cardLeaves = 0;                                                   // frames until the launched card leaves its case
int slot = 0;
bool folderShuts = false;
}

void navThingsNotice(uint32_t frame) { noticeFrame = frame; noticePosted = true; }
void navThingsBrightness() { brightness = true; }
void navThingsVolumeEnd() { volumeEnds = volumeEnds + 1; }
void navThingsVolumeStands() { volumeStands = true; }
void navThingsHold(int held, int whole) { if (const int rate = holdWatch.step(held, whole)) snd().playThing(NoteHold, rate); }
void navThingsLaunch(bool fromCase) {
    snd().playSelect();
    if (fromCase) { snd().playThing(CaseOpen); lidWatch.starts(CaseOpen); cardLeaves = 5; }      // GameCaseQuickLaunch: hinge from 0, card from 5
}

void navThingsFolderShuts() { folderShuts = true; }
void navThingsRowChanges() { if (folderShuts) { folderShuts = false; snd().playThing(FolderClose); } }

void navThingsService() {
    const u32 now = vblankCount;
    const int frames = served ? int(now - last) : AwayFrames + 1;
    if (served && !frames) return;
    last = now; served = true;

    const bool stands = volumeStands; volumeStands = false;
    const int position = volumeWatch.step(dsiFeatures() && !sys().i2cBricked() ? sys().volumeStatus() : -1, volumeEnds, stands ? AwayFrames + 1 : frames);
    if (position && !fadeSleep) {
        if (volumeVoice) snd().stopFx(volumeVoice);                   // a held button never piles notes up
        const Note note = volumeNote(position);
        volumeVoice = snd().playThing(note.thing, note.rate);
    }
    if (brightness) { brightness = false; if (!fadeSleep) snd().playSelect(); }

    const Thing sheet = sheetWatch.step(dboxInFrame, dboxStopped, int(dbox_Ypos));
    const Thing thing = caseWatch.step(gameCaseInDetails() && !gameCaseLaunchActive(), gameCaseInteriorView(), gameCaseSelectedItem(), gameCaseEntered(), frames);
    const Thing lid = lidWatch.step(gameCaseLidTaps(), frames);       // before a new start: that one's end is not yet
    lidWatch.starts(thing);
    if (fadeSleep || frames > AwayFrames) return;
    if (sheet != None && !applaunch) snd().playThing(sheet);
    if (thing != None) snd().playThing(thing);
    if (lid != None) snd().playThing(lid);

    if (cardLeaves > 0 && (cardLeaves -= frames) <= 0) { cardLeaves = 0; snd().playThing(CardOut); }
    const int nowSlot = gameCaseLaunchSlot();                         // the card is on its way into the console: 1, twice as fast: 2
    if (nowSlot && !slot) snd().playThing(SlotIn, nowSlot == 2 ? 1625 : Same);
    slot = nowSlot;

    if (noticePosted && int32_t(now - noticeFrame) >= NoticeLands) {
        noticePosted = false;
        if (!applaunch && int32_t(now - noticeFrame) <= NoticeLands + 10) snd().playThing(NoteHigh);
    }
}
