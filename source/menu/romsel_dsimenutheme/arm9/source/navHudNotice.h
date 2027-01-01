#pragma once
#include <stdint.h>
#include "common/hudCore.h"
// Nonblocking short messages. Key coalesces repeated results; priority is
// HUD_P1 (physical refusal), P2 (result), P3 (background). False means the
// bounded queue could not retain the item; caller must keep its durable log.
bool hudNotice(uint16_t key,const char *line1,const char *line2=nullptr,int priority=HUD_P2,bool refusal=false);
#ifndef HOME_GUEST
// A notice that asks for something: it carries SELECT's key in front of its last
// line, and SELECT does what it says for as long as it stands. The notice gives
// a little and falls off the top screen; what it told of opens out of it on the
// lower one (graphics/tilePageMenu.cpp, "out of a notice"). Before it has stood
// for a quarter of a second SELECT is the row's own, and it goes. Over a page SELECT
// is the page's: one that comes then waits until the row is back. Who sends it says
// only what is to be done; the browse loop does it (fileBrowse.cpp).
enum class NoticeDoes:uint8_t{Nothing,News,Update};      // Update: the page of the version that waits, or why it did not go in
bool hudNoticeAsks(NoticeDoes does,uint16_t key,const char *line1,const char *line2=nullptr,int priority=HUD_P2);
NoticeDoes hudNoticeTake();      // SELECT: what the notice on the screen asks for, and it falls. Nothing: none stands, or it asks for nothing
extern volatile bool hudNoticeAsking;      // one stands that asks for something: SELECT is for it, and does not send it away as any other key does (navHudTick.itcm.cpp)
bool hudNoticeFell();            // it is off the top screen
struct NoticePill{int w=0,h=0;uint16_t body=0,ink=0;const uint8_t *tiles=nullptr;};      // the one that was taken; tiles: 3 pictures of 64 x 32, 4 bits a dot: 1 its body, 2 its words and its edge
bool hudNoticePill(NoticePill &to);
#endif
void hudNoticePrepare(uint16_t body,uint16_t ink);
void hudNoticeVBlank(const HudLaneFrame &frame);
