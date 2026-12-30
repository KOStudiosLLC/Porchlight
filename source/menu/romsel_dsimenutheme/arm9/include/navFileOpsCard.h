#pragma once
#include "navFileOpsIo.h"

namespace NavFileOps {
// The same checked adapter is exercised on a host scratch directory. FAT
// attributes and the FAT cluster identity are supplied by libfat on ARM9.
class CardIo final : public Io {
public:
 bool info(const std::string &, Info &) override;
 bool list(const std::string &, std::vector<DirEntry> &) override;
 bool read(const std::string &, std::string &) override;
 bool freeBytes(uint64_t &) override;
 Err makeDir(const std::string &) override;
 Err removeDir(const std::string &) override;
 Err rename(const std::string &, const std::string &) override;
 Err remove(const std::string &) override;
 Err setHidden(const std::string &, bool) override;
 Err create(const std::string &, const std::string &) override;
 Err overwrite(const std::string &, uint32_t, const std::string &) override;
};
}
