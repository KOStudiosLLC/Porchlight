#pragma once
// The emulator frame-time probe's one hook into the menu (renderProbe.cpp).
// A loop that waits for the next frame without swiWaitForVBlank() - the carry
// polls vblankCount - says here that its frame's work is done. Nothing at all
// unless the build is `make RENDER_PROBE=1`.
#if RENDER_PROBE
extern "C" void renderProbeFrameDone(void);
#define RENDER_PROBE_FRAME_DONE() renderProbeFrameDone()
#else
#define RENDER_PROBE_FRAME_DONE() ((void)0)
#endif
