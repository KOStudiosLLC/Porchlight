#pragma once
#include "homePageStore.h"

namespace HomePageStore {
enum Group { Menu, Game, Loader, Gba, Filter, Hiya };
enum File { Settings, Bootstrap, Runner, Lut, Autoboot, HiyaConfig, Files };
struct Field {
    unsigned id;
    Group group;
    const char *key;
    constexpr File file() const {
        return group == Loader ? Bootstrap : group == Gba ? Runner :
               group == Filter ? Lut : group == Hiya ? Autoboot : Settings;
    }
    const char *section() const {
        return group == Menu ? "SRLOADER" : group == Gba ? "emulation" : "NDS-BOOTSTRAP";
    }
};
constexpr Field fields[] = {
#define PAGE_FIELD(id, group, key, expression) {id, group, key},
#include "homePageFields.inc"
#undef PAGE_FIELD
};
constexpr size_t Count = sizeof fields / sizeof fields[0];
constexpr bool ordered() {
    for (size_t i = 0; i < Count; ++i) if (fields[i].id != i) return false;
    return true;
}
static_assert(ordered() && Count < 256, "settings IDs are persistent");
constexpr unsigned LogoChoice = 33, FilterName = 95, HiyaSwitch = 96;
static_assert(fields[LogoChoice].file() == Settings && fields[FilterName].file() == Lut &&
              fields[HiyaSwitch].file() == Autoboot, "side settings use stable IDs");
using Values = std::array<std::string, Count>;
using Origins = std::array<uint32_t, Files>;

// Each file has its own starting contents. A different file left by a
// newer full menu wins, independently of the other files. The snapshot
// contains *only* edits, never a copy of launch paths, save names or defaults.
struct Changes {
    Origins origin{};
    Values chosen{};
    bool has(File file) const {
        for (const auto &f : fields) if (f.file() == file && !chosen[f.id].empty()) return true;
        return false;
    }
    bool accepts(File file, uint32_t base) const { return origin[file] == base && has(file); }
    void against(File file, uint32_t base) {
        if (origin[file] != base) {
            for (const auto &f : fields) if (f.file() == file) chosen[f.id].clear();
            origin[file] = base;
        }
    }
    bool update(const Values &before, const Values &after) {
        bool changed = false;
        for (size_t i = 0; i < Count; ++i) if (before[i] != after[i]) {
            changed = true;
            chosen[i] = after[i];
        }
        return changed;
    }
    static bool valid(const Field &f, const std::string &value) {
        if (value.empty() || value.size() > 255 || value == "." || value == "..") return false;
        for (unsigned char c : value)
            if (c < 32 || c == 127 || c == '/' || c == ':' || c == '\\') return false;
        if (f.group == Hiya) return value == "0" || value == "1";
        if (f.group == Gba) return value == "true" || value == "false";
        return true;
    }
    Bytes encode() const {
        Bytes b{2};
        for (uint32_t n : origin) word(b, n);
        for (const auto &f : fields) {
            const std::string &value = chosen[f.id];
            if (value.empty()) continue;
            if (!valid(f, value)) return {};
            b.push_back(f.id); b.push_back(uint8_t(value.size()));
            b.insert(b.end(), value.begin(), value.end());
        }
        return b.size() > 1 + Files * 4 ? b : Bytes{};
    }
    bool decode(const Bytes &b) {
        if (b.empty()) return true;
        if (b.size() <= 1 + 4 * Files || b[0] != 2) return false;
        size_t pos = 1;
        for (auto &n : origin) { n = hgsGetU32(b.data() + pos); pos += 4; }
        for (unsigned next = 0; pos < b.size();) {
            if (b.size() - pos < 2) return false;
            const unsigned id = b[pos++], len = b[pos++];
            if (id < next || id >= Count || len > b.size() - pos) return false;
            chosen[id].assign(reinterpret_cast<const char *>(b.data() + pos), len);
            if (!valid(fields[id], chosen[id])) return false;
            next = id + 1;
            pos += len;
        }
        return true;
    }
};
}
