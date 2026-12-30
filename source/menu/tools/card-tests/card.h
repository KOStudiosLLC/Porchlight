#pragma once
#include "sample.h"
#include <memory>
#include "fat_cut.h"

// The repository's in-memory FatFs adapter. No mount, image or host-volume access.
inline void blankCard() {
    static BYTE work[FF_MAX_SS * 64];
    const FF_MKFS_PARM opt = {FM_FAT32, 2, 0, 0, 4096};
    require(f_mkfs("", &opt, work, sizeof work) == FR_OK, "format memory card");
    mount();
    settle();
}

inline void resetCard() {
    require(handles.empty(), "no open files at card swap");
    noOpen = refuse = false;
    card.clear();
    events.clear();
    mount();
}

inline bool folder(const std::string &path) {
    FF_FILINFO info;
    return f_stat(path.c_str(), &info) == FR_OK && (info.fattrib & AM_DIR);
}
