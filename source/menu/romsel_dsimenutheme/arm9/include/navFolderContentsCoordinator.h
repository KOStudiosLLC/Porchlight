#pragma once
#include "navFolderContents.h"
#include <cstdint>
#include <string_view>
#include <vector>

// The small piece of glue between a selection announcement and this menu's
// own once-per-main-loop background-service arbitration (navLogService,
// navRingService, and the ring's own reads all follow the same shape: cheap
// bookkeeping on every announcement, real card access only from a single,
// budget-gated point in the main loop). This is that shape, factored out on
// its own so it is host-testable without any DS/libnds dependency - unlike
// fileBrowse.cpp/navObjectScene.cpp, which cannot be compiled on the host at
// all, this coordinator holds every actual decision the earlier direct
// wiring got wrong: never touching the card from announce(), converging a
// still-selected folder's scan to completion given enough idle service
// calls, and publishing each finished (device, id, generation) exactly once.
namespace NavFolderContentsCoordinator {

// Called on every selection announcement, folder or not - cheap, no file
// I/O whatsoever (forwards to NavFolderContents::begin(), which makes the
// same promise). A non-folder selection (`isFolder` false) cancels any
// in-flight scan. Calling this repeatedly for the SAME identity (as a
// polling caller like fileBrowse.cpp's idle loop does every iteration) is a
// no-op past the first call, exactly mirroring NavFolderContents::begin().
void announce(bool isFolder, int device, uint32_t id, uint32_t generation, const char *path, const char *catDir,
              bool showHidden, bool showDirectories, const std::vector<std::string_view> &extensionList);

// A finished sample, handed to the caller-supplied publisher exactly once
// per (device, id, generation) that ever reaches ready - never on a later,
// redundant poll of the same already-published result.
using Publisher = void (*)(int device, uint32_t id, uint32_t generation, const NavFolderContents::Sample &sample);

// Called once per main-loop iteration. `budgetAvailable` is the caller's OWN
// verdict (card/audio/preview/input arbitration - this coordinator holds no
// opinion on what that means, matching how navLogService takes its `idle`
// argument) about whether bounded background card access is safe RIGHT NOW.
// When true, advances the currently-announced identity's scan by exactly
// one bounded NavFolderContents::tick() step. When that step is the one
// that finishes the scan, and only the first time it does so for this exact
// identity, calls `publish`. A false `budgetAvailable` does no work at all,
// not even a tick() call - the announced identity simply waits for a later,
// safe service() call, however many that takes; nothing here ever forces
// its own way past the caller's arbitration.
void service(bool budgetAvailable, Publisher publish);

// The folder announced last is still being read: nothing that only makes a key quicker goes before it.
bool reads();

// Test/diagnostic use: true while an identity is being tracked (regardless
// of whether it has reached ready yet).
bool active();

} // namespace NavFolderContentsCoordinator
