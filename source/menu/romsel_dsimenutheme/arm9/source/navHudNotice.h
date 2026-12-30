#pragma once
#include <stdint.h>
#include "common/hudCore.h"
// Nonblocking short messages. Key coalesces repeated results; priority is
// HUD_P1 (physical refusal), P2 (result), P3 (background). False means the
// bounded queue could not retain the item; caller must keep its durable log.
bool hudNotice(uint16_t key,const char *line1,const char *line2=nullptr,int priority=HUD_P2,bool refusal=false);
void hudNoticePrepare(uint16_t body,uint16_t ink);
void hudNoticeVBlank(const HudLaneFrame &frame);
