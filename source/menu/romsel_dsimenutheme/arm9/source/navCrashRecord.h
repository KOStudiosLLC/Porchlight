#pragma once
// Crash records, the menu's side (lane G6). The format and every rule are in
// universal/include/common/crashRecord.h; this is only the hardware glue.
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Once, at boot, right after the exception handler is installed. Decides
// whether this console keeps crash records at all: DSi mode with its 16 MB
// (the reserved block is outside every image and heap there), never the Home
// guest. A debug build (make CRASH_TEST_KEYS=1) crashes on purpose here when
// L+R+SELECT+DOWN are held, to prove the whole path on a console.
void crashRecordArm(void);

// Once, at boot, after the card and the file-operation recovery are up and
// before navHookStart(): writes a record the last crash left in RAM to
// crash/crash-<n>.txt and learns the newest record's number.
void crashRecordBootCollect(int runFromSD);

// The newest record on the card (0: none), and whether
// this boot wrote it (a record waiting that nobody has seen).
uint32_t crashRecordNewestSeq(void);
int crashRecordFresh(void);

#ifdef __cplusplus
}
#endif
