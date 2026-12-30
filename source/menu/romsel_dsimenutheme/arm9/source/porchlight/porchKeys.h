#pragma once
// porchKeys.h - whose updates are taken. No key has been made yet: a build without PORCH_TEST_KEY takes none at all.
// The test key's other half is known to everybody (tools/make_update.py). tools/no-test-key.py refuses a release that holds it.
#include "porchUpdate.h"
#if PORCH_TEST_KEY
static const PorchUpdate::Key kKeys[] = {{{0xfd, 0xc5, 0xe6, 0x45, 0xfc, 0x59, 0xd5, 0x96, 0xb1, 0xe0, 0xa8, 0xfa, 0xec, 0x53, 0xdc, 0x68, 0x2b, 0xf1, 0x48, 0x27, 0xd9, 0xec, 0x1a, 0x38, 0xf9, 0x95, 0x3a, 0xf7, 0xe3, 0x21, 0x37, 0xb0}, true}};
static constexpr unsigned kKeyCount = 1;
#else
static const PorchUpdate::Key kKeys[1] = {};
static constexpr unsigned kKeyCount = 0;
#endif
