#pragma once
#include <string>

// Use the same case-folded bytes for lookups and journal replay. Hex keeps
// punctuation in file names out of INI keys.
inline std::string navGenreKey(const std::string &path) {
    static const char digits[] = "0123456789abcdef";
    std::string key;
    key.reserve(path.size() * 2);
    for (unsigned char c : path) {
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        key += digits[c >> 4]; key += digits[c & 15];
    }
    return key;
}
