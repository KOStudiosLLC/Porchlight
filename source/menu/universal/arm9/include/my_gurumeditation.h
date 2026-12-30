#pragma once
#ifndef __MY_EXCEPTION_HANDLER__
#define __MY_EXCEPTION_HANDLER__
#include <nds.h>
#ifdef __cplusplus
extern "C" {
#endif

void myExceptionHandler();

// Crash records (lane G6): called by the handler after the guru screen is drawn.
// Weak no-op in my_gurumeditation.c; the menu's navCrashRecord.cpp overrides it.
// Returns 1 when a record was kept.
struct ExcptContext;
int crashRecordCapture(const struct ExcptContext *ctx, u32 kind, u32 codeAddress, u32 faultAddress);

#ifdef __cplusplus
}
#endif
#endif