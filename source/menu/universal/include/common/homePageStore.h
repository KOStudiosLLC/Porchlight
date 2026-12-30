#pragma once
// A Settings edit during a pause may write a *record*, never a file or a
// sector number. Use the same checked, mapped pairs as per-game options.
// A name beginning with '?' cannot be a FAT name or a HomeNotes key. The
// name is immutable in this service, so append an entire new edit. The
// full menu can reclaim its pairs once every destination is on the card.
#include "homeSettingsRecord.h"
#include "homeSettingsStoreFormat.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace HomePageStore {
constexpr unsigned End = HGS_STORE_SLOTS - 16; // HomeNotes owns the last 16
constexpr unsigned Slots = 32, First = End - Slots;
constexpr unsigned Part = 174, Header = 10;
constexpr unsigned Limit = Slots * Part;
constexpr char Prefix[] = "?page1.";
static_assert(sizeof Prefix + ((Part + Header) * 8 + 5) / 6 <= HGS_KEY_FIELD_LEN, "settings part fits its key");
using Bytes = std::vector<uint8_t>;
inline void word(Bytes &b, uint32_t n) {
    b.resize(b.size() + 4);
    hgsPutU32(b.data() + b.size() - 4, n);
}
inline uint32_t sum(const Bytes &b) { return hgsCrc32(b.data(), b.size()); }
inline uint32_t sum(const std::string &s) {
    return hgsCrc32(reinterpret_cast<const uint8_t *>(s.data()), s.size());
}

constexpr char Letters[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz-_";
inline std::string keyOf(const Bytes &bytes) {
    unsigned word = 0, bits = 0;
    std::string key(Prefix);
    key.reserve(HGS_KEY_FIELD_LEN);
    for (uint8_t byte : bytes) {
        word |= unsigned(byte) << bits;
        bits += 8;
        while (bits >= 6) { key += Letters[word & 63]; word >>= 6; bits -= 6; }
    }
    if (bits) key += Letters[word];
    return key;
}

struct Fragment {
    unsigned slot;
    uint32_t serial, check;
    unsigned part, count;
    Bytes bytes;
    bool decode(const char *key) {
        unsigned word = 0, bits = 0;
        for (const char *p = key + sizeof Prefix - 1; *p; ++p) {
            const char *letter = std::strchr(Letters, *p);
            if (!letter) return false;
            word |= unsigned(letter - Letters) << bits;
            bits += 6;
            if (bits >= 8) { bytes.push_back(uint8_t(word)); word >>= 8; bits -= 8; }
        }
        if (word || bits >= 6 || bytes.size() <= Header || bytes.size() > Header + Part) return false;
        serial = hgsGetU32(bytes.data());
        check = hgsGetU32(bytes.data() + 4);
        part = bytes[8]; count = bytes[9];
        bytes.erase(bytes.begin(), bytes.begin() + Header);
        return serial && count <= Slots && part < count && (part + 1 == count || bytes.size() == Part);
    }
};

struct Journal {
    uint32_t last = 0, committed = 0;
    Bytes current;
    std::vector<unsigned> free;
    std::vector<Fragment> pieces;

    // Scan only this bounded part of the store. All pairs including the
    // unused ones are examined before writing. A damaged pair is never free.
    bool see(unsigned slot, const uint8_t *pair) {
        if (!pair || slot < First || slot >= End) return false;
        int bank = hgsRecordChoose(pair, pair + HGS_RECORD_SIZE);
        if (bank < 0) {
            if (pair[0] == 0 && !memcmp(pair, pair + 1, HGS_RECORD_SIZE * 2 - 1)) free.push_back(slot);
            // A torn write can leave an unrecognisable part. Its preceding
            // committed edit remains in other slots until the full menu acts.
            return bank != -2;
        }
        const auto *record = pair + bank * HGS_RECORD_SIZE;
        const char *key = reinterpret_cast<const char *>(record + HGS_OFF_KEY);
        if (strncmp(key, Prefix, sizeof Prefix - 1)) return true;
        // We only ever append generation one, into an empty pair.
        const auto *other = pair + HGS_RECORD_SIZE;
        if (bank || *other || memcmp(other, other + 1, HGS_RECORD_SIZE - 1) ||
            hgsRecordGeneration(record) != 1 || hgsRecordMask(record) != 1 ||
            hgsRecordValue(record, 0) || !hgsRecordValid(record)) return false;
        Fragment f{};
        f.slot = slot;
        if (!f.decode(key)) return false;
        last = std::max(last, f.serial);
        pieces.push_back(std::move(f));
        return true;
    }

    bool finish() {
        std::sort(pieces.begin(), pieces.end(), [](const Fragment &a, const Fragment &b) {
            return a.serial < b.serial || (a.serial == b.serial && a.part < b.part);
        });
        for (size_t i = 0, next; i < pieces.size(); i = next) {
            const auto &head = pieces[i];
            next = i + 1;
            while (next < pieces.size() && pieces[next].serial == head.serial) ++next;
            if (head.part) continue;            // interrupted before the commit
            if (next - i != head.count) return false;
            Bytes b;
            b.reserve(head.count * Part);
            for (size_t j = i; j < next; ++j) {
                const auto &p = pieces[j];
                if (p.part != j - i || p.count != head.count || p.check != head.check) return false;
                b.insert(b.end(), p.bytes.begin(), p.bytes.end());
            }
            if (sum(b) != head.check) return false;
            current.swap(b);
            committed = head.serial;
        }
        return true;
    }

    // Call again only after a new scan, even if the write was refused.
    // Commit the head last. Any interruption exposes the last whole snapshot.
    template<class Commit>
    bool append(const Bytes &data, Commit commit) const {
        if (data.empty() || data.size() > Limit || last == UINT32_MAX) return false;
        const unsigned count = (data.size() + Part - 1) / Part;
        if (count > free.size()) return false;
        const uint32_t check = sum(data);
        for (unsigned p = count; p--;) {
            Bytes chunk;
            word(chunk, last + 1); word(chunk, check);
            chunk.push_back(p); chunk.push_back(count);
            const auto begin = data.begin() + Part * p;
            chunk.insert(chunk.end(), begin, begin + std::min<size_t>(Part, data.end() - begin));
            alignas(32) uint8_t record[HGS_RECORD_SIZE];
            int32_t values[HGS_NUM_VALUES] = {};
            if (!hgsRecordBuild(record, keyOf(chunk).c_str(), 1, 1, values) ||
                !commit(free[count - 1 - p], record)) return false;
        }
        return true;
    }
};
}
