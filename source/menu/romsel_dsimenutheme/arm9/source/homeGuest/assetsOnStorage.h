#pragma once
// Home guest variant, lever L4: tables read from storage instead of the image.
// See assetsOnStorage.cpp. Only meaningful when HOME_GUEST_ASSETS_ON_STORAGE.
#include <nds/ndstypes.h>
#include <stdint.h>

// Where the guest's storage files live (the menu's own NitroFS).
#define HOME_GUEST_STORAGE "nitro:/guest/"

// The Back arrow's run-length blob, loaded on first use; nullptr if missing.
const uint8_t *navBackArrowBytes();
// Save type for a game code, or 0xFFFFFFFF when the table has no entry.
u32 romListSaveMemType(u32 gameCode);
