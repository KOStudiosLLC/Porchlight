#pragma once
#include <algorithm>
#include <cstdint>
#include <limits.h>
#include <string>
#include <vector>

// This is a bounded launch list, not an ever-growing activity log. The UI,
// persistence and resident catalogue must agree on the same maximum.
namespace NavRecent {
constexpr int Limit = 20;
struct Entry { std::string path; uint32_t size; };
inline bool validPath(const std::string &p) {
    if ((p.compare(0, 4, "sd:/") != 0 && p.compare(0, 5, "fat:/") != 0)
        || p.size() >= PATH_MAX || p.find_first_of("\r\n") != std::string::npos
        || p.find('\0') != std::string::npos || p.back() == '/') return false;
    for (size_t begin = p.find('/') + 1; begin < p.size();) {
        const auto end = p.find('/', begin);
        const auto part = p.substr(begin, end - begin);
        if (part.empty() || part == "." || part == "..") return false;
        if (end == std::string::npos) break;
        begin = end + 1;
    }
    return true;
}

// One file, however its path is spelled: a FAT card makes no difference between capitals and small letters, and a program
// of the console's own is named by the card in one way and by the loader that started it in the other.
inline bool same(const std::string &a, const std::string &b) {
    const auto low = [](char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; };
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [&](char x, char y) { return low(x) == low(y); });
}
inline bool has(const std::vector<std::string> &list, const std::string &p) {
    return std::any_of(list.begin(), list.end(), [&](const std::string &q) { return same(p, q); });
}

inline std::vector<std::string> launched(const std::vector<std::string> &stored, const std::string &path) {
    std::vector<std::string> next;
    if (validPath(path)) next.push_back(path);
    for (size_t i = 0; i < stored.size() && i < Limit && next.size() < Limit; ++i) {
        const auto &p = stored[i];
        if (validPath(p) && !has(next, p)) next.push_back(p);
    }
    return next;
}

// The default hidden predicate: nothing is hidden. `visible()` and
// Snapshot::get() take it so callers that have no hidden state (the host test,
// a menu that does not hide) compile unchanged; the DSi menu passes the card's
// own predicate so a hidden game does not show (row 104).
struct NeverHidden { bool operator()(const std::string &) const { return false; } };

// A hidden game does not show in Recent (owner decision row 104). `isHidden`
// is pure (one FAT_getAttr per stored entry) and is checked before `exists`,
// so a hidden entry is dropped before any side effect the `exists` predicate
// performs (the snapshot's size read) and, on the device, without a second
// card read for a hidden file. It is called once per stored entry, and only
// when the list is (re)built - never per frame - and for at most Limit entries,
// so the cost is bounded by the list's own size (see the cost note in
// Snapshot). A lookup that fails (the attribute cannot be read) is treated as
// hidden - FAT_getAttr returns -1, whose low bits carry the hidden flag, the
// same rule the Browse listing applies (NavListing::hiddenFromRow).
template <typename Exists, typename IsHidden = NeverHidden>
std::vector<std::string> visible(const std::vector<std::string> &stored, Exists regularFileExists, IsHidden isHidden = NeverHidden{}) {
    std::vector<std::string> paths;
    for (size_t i = 0; i < stored.size() && i < Limit; ++i) {
        const auto &p = stored[i];
        if (validPath(p) && !has(paths, p)
            && !isHidden(p) && regularFileExists(p)) paths.push_back(p);
    }
    return paths;
}

// Like the Browse listing, keep one validated snapshot for this menu session.
// Row switches must not rescan FAT directories. A launch changes history and
// invalidates it; hiding (or unhiding) an entry, and reopening the menu, do the
// same, so the row reflects the card.
//
// Cost (the DSi card is slow; reading one file's FAT attribute is about 7.6 ms):
// a (re)build asks the card for the hidden attribute and size of at most the
// stored entries - at most Limit = 20 - and only then, never per frame and
// never for more than the 20. The answers are cached until the next
// invalidate(), so a steady Recent view reads the card once, not per row.
class Snapshot {
    bool ready = false;
    std::vector<Entry> entries;
public:
    void invalidate() { ready = false; }
    template <typename ReadFile, typename IsHidden = NeverHidden>
    const std::vector<Entry> &get(const std::vector<std::string> &stored, ReadFile readFile, IsHidden isHidden = NeverHidden{}) {
        if (ready) return entries;
        entries.clear();
        visible(stored, [&](const std::string &path) {
            uint32_t size = 0;
            if (!readFile(path, size)) return false;
            entries.push_back({path, size});
            return true;
        }, isHidden);
        ready = true;
        return entries;
    }
};
}
