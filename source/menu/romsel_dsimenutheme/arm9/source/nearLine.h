#pragma once
// One row of a screen in the memory next to the processor, where a row is put together dot by dot: 512 bytes, all there is to spare. The flying folder has it (folderTossCopy.h), and the page
// of the paused games (quickSwapScene.h), which puts back what it finds.
#include <cstdint>
#ifndef STAMP_NEAR
#ifdef ARM9
#define STAMP_NEAR __attribute__((section(".sbss.navFolderLine")))
#else
#define STAMP_NEAR
#endif
#endif
namespace FolderToss { inline __attribute__((always_inline)) uint16_t *nearLine() { alignas(32) static STAMP_NEAR uint16_t line[256]; return line; } }
