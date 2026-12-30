#pragma once
// Host stub (tools/host-tests/case_power_tap).
bool gamePreviewCaseFallback();
bool gamePreviewSuppressCover();
bool gamePreviewOwnsTopScreen(void);
bool gamePreviewBusy(void);
bool gamePreviewLeaving();
inline bool gamePreviewWaits() { return false; }      // no clip is on its way
inline bool gamePreviewGiveRoom() { return true; }   // Home: no clip has the room it shares with the case
inline bool navPreviewKnownAbsent(int) { return true; }
inline bool gamePreviewNoneFor(int) { return true; }
