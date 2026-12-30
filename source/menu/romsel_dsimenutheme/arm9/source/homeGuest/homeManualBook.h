#pragma once
// The manual's own NitroFS, read inside Home's existing mount. Never replace the
// menu's filesystem or run the ARM7 or ARM9 in manual.srldr. The book owns only
// an ordinary read handle. All sizes and offsets below come from that file.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace HomeManual {
inline uint16_t le16(const uint8_t *p) { return p[0] | (uint16_t(p[1]) << 8); }
inline uint32_t le32(const uint8_t *p) { return le16(p) | (uint32_t(le16(p + 2)) << 16); }

struct Entry { uint32_t start, size; };
struct Page {
    char name[48];
    Entry image, info;
};
struct Link { int x, y, w, h, page; };
struct Info {
    char title[256];
    Link links[24];
    unsigned count;
    int target(int x, int y) const {
        for (unsigned i = 0; i < count; ++i) {
            const auto &l = links[i];
            if (x >= l.x && x - l.x <= l.w && y >= l.y && y - l.y <= l.h) return l.page;
        }
        return -1;
    }
};

struct Book {
    FILE *file = nullptr;
    uint32_t length = 0;
    Entry names{}, files{}, bar{};
    Page pages[32]{};
    unsigned count = 0;

    Book() = default;
    Book(const Book &) = delete;
    ~Book() { if (file) fclose(file); }

    bool valid(Entry e) const { return e.size && e.start <= length && e.size <= length - e.start; }
    bool read(uint32_t off, void *buffer, uint32_t size) {
        return valid({off, size}) && !fseek(file, off, SEEK_SET) && fread(buffer, 1, size, file) == size;
    }
    int page(const char *name) const {
        for (unsigned i = 0; i < count; ++i) if (!strcmp(pages[i].name, name)) return int(i);
        return -1;
    }
    // Walk one directory at a time. A NAND path or embedded slash is never
    // followed. We only use numbers in an already open file.
    struct Directory {
        Book &b;
        uint32_t off = 0, id = 0;
        bool open(unsigned n) {
            uint8_t h[8];
            if (n >= b.names.size / 8 || !b.read(b.names.start + n * 8, h, 8)) return false;
            off = le32(h); id = le16(h + 4);
            return off < b.names.size;
        }
        bool bytes(void *p, unsigned size) {
            if (size > b.names.size - off || !b.read(b.names.start + off, p, size)) return false;
            off += size;
            return true;
        }
        // Positive for an item, 0 for the end, -1 for a bad file.
        int next(char (&name)[128], int &child, Entry &file) {
            uint8_t k, buf[8];
            if (!bytes(&k, 1)) return -1;
            if (!k) return 0;
            const unsigned n = k & 127;
            if (!n || !bytes(name, n) || memchr(name, 0, n)) return -1;
            name[n] = 0;
            child = -1;
            if (k & 128) {
                if (!bytes(buf, 2) || le16(buf) < 0xf000) return -1;
                child = le16(buf) & 4095;
            } else {
                if (id >= b.files.size / 8 || !b.read(b.files.start + (id++) * 8, buf, 8)) return -1;
                file = {le32(buf), le32(buf + 4) - le32(buf)};
                if (!b.valid(file)) return -1;
            }
            return 1;
        }
        int find(unsigned folder, const char *wanted, Entry *asset = nullptr) {
            if (!open(folder)) return -1;
            char name[128]; int child; Entry data{};
            for (int i = 0; i < 512 && next(name, child, data) == 1; ++i) if (!strcmp(name, wanted)) {
                if (!asset) return child;
                if (child != -1) return -1;
                *asset = data;
                return 0;
            }
            return -1;
        }
    };
    bool open(const char *path, const char *language) {
        if (file || !(file = fopen(path, "rb")) || fseek(file, 0, SEEK_END)) return false;
        const long end = ftell(file);
        if (end < 512 || end > 128 * 1024 * 1024) return false;
        length = uint32_t(end);
        uint8_t h[16];
        if (!read(0x40, h, sizeof h)) return false;
        names = {le32(h), le32(h + 4)}; files = {le32(h + 8), le32(h + 12)};
        if (!valid(names) || !valid(files) || names.size > 256 * 1024 || files.size % 8) return false;
        Directory dir{*this};
        const int graphics = dir.find(0, "graphics"), library = dir.find(0, "pages");
        if (graphics < 0 || library < 0 || dir.find(graphics, "topbar.gif", &bar) < 0) return false;
        int local = dir.find(library, language);
        if (local < 0) local = dir.find(library, "en");
        if (local < 0 || !dir.open(local)) return false;
        for (int i = 0; ; ++i) {
            char name[128]; int child; Entry data{};
            const int result = dir.next(name, child, data);
            if (!result) break;
            if (i >= 128 || result < 0) return false;
            const size_t len = strlen(name);
            if (child >= 0 || len <= 4 || !strncmp(name, "._", 2)) continue;
            const bool gif = !strcmp(name + len - 4, ".gif");
            if (!gif && strcmp(name + len - 4, ".ini")) continue;
            if (len - 4 >= sizeof pages[0].name) return false;
            name[len - 4] = 0;
            int at = page(name);
            if (at < 0) {
                if (count == sizeof pages / sizeof pages[0]) return false;
                at = int(count++);
                memcpy(pages[at].name, name, len - 3);
            }
            Entry &part = gif ? pages[at].image : pages[at].info;
            if (part.size) return false;
            part = data;
        }
        const int first = page("index");
        if (first < 0) return false;
        // As in manualScreen(), put the index before the other directory entries.
        for (int i = first; i; --i) std::swap(pages[i], pages[i - 1]);
        for (unsigned i = 0; i < count; ++i) {
            if (!pages[i].image.size || !pages[i].info.size || pages[i].info.size >= 4096) return false;
        }
        return true;
    }

    bool info(unsigned at, Info &out) {
        if (at >= count) return false;
        char ini[4096];
        const Entry e = pages[at].info;
        if (!read(e.start, ini, e.size)) return false;
        ini[e.size] = 0;
        out = {};
        Link *link = nullptr;
        for (char *line = ini, *next; line; line = next) {
            next = strchr(line, '\n');
            if (next) *next++ = 0;
            while (*line == ' ' || *line == '\t') ++line;
            char *last = line + strlen(line);
            while (last > line && (last[-1] == ' ' || last[-1] == '\t' || last[-1] == '\r')) *--last = 0;
            if (*line == '[') {
                link = nullptr;
                if (!strncmp(line, "[LINK", 5)) {
                    if (out.count == sizeof out.links / sizeof out.links[0]) return false;
                    link = &out.links[out.count++];
                    link->page = -1;
                }
                continue;
            }
            char *value = strchr(line, '=');
            if (!value) continue;
            char *end = value++;
            while (end > line && (end[-1] == ' ' || end[-1] == '\t')) --end;
            *end = 0;
            while (*value == ' ' || *value == '\t') ++value;
            if (!link) {
                if (!strcmp(line, "TITLE") && strlen(value) < sizeof out.title) strcpy(out.title, value);
                continue;
            }
            if (!strcmp(line, "DEST")) { link->page = page(value); continue; }
            const long n = strtol(value, nullptr, 10);
            if (n < 0 || n > 4096) return false;
            if (!strcmp(line, "X")) link->x = n;
            if (!strcmp(line, "Y")) link->y = n;
            if (!strcmp(line, "W")) link->w = n;
            if (!strcmp(line, "H")) link->h = n;
        }
        // Some translations contain empty [LINK] placeholders. There is no
        // destination for those, and in particular no link at (0,0).
        unsigned valid = 0;
        for (unsigned i = 0; i < out.count; ++i) {
            const Link &l = out.links[i];
            if (l.page >= 0 && l.w && l.h) out.links[valid++] = l;
        }
        out.count = valid;
        return out.title[0] != 0;
    }
};

// Rows do not cross a block. A long page can use holes left by the row's
// previews and covers. The frame itself is never copied at a page turn.
struct Picture {
    static constexpr unsigned Rows = 64, MaxRows = 4096;
    uint8_t *part[MaxRows / Rows]{};
    uint16_t palette[256]{};
    unsigned height = 0, capacity = MaxRows;
    // A power-of-two ring. Scroll forward by decoding only the new rows.
    // Returning past the oldest saved row starts at a GIF clear code.
    bool window(unsigned n) {
        if (n < 366 || n > MaxRows || (n & (n - 1))) return false;
        capacity = n;
        return room(n);
    }

    Picture() = default;
    Picture(const Picture &) = delete;
    ~Picture() { for (auto p : part) free(p); }
    bool room(unsigned n) {
        if (!n || n > MaxRows) return false;
        n = std::min(capacity, n);
        for (unsigned i = 0; i < (n + Rows - 1) / Rows; ++i) {
            if (!part[i] && !(part[i] = static_cast<uint8_t *>(malloc(256 * Rows)))) return false;
        }
        return true;
    }
    uint8_t *row(unsigned y) const { return part[(y & (capacity - 1)) / Rows] + (y % Rows) * 256; }
};

struct Decoder {
    uint16_t prefix[4096];
    uint8_t suffix[4096], reverse[4096];
    uint8_t input[4096];
    unsigned left, pos, have;
    bool failed;
    FILE *file;
    unsigned colours, bits, clear, stop, total, fileEnd;
    unsigned width, next, prev, first, block, packed, available, written, oldest, pending;
    struct Mark {
        unsigned offset, written, block, packed, available;
    } marks[1 + Picture::MaxRows / 64];
    unsigned count;
    void resetDictionary() {
        width = bits + 1; next = stop + 1; prev = stop;
        if (!count || written >= marks[count - 1].written + 64 * 256)
            marks[count++] = {fileEnd - left - (have - pos), written, block, packed, available};
    }
    bool show(Picture &picture, unsigned top, unsigned rows) {
        if (failed || !rows || rows > picture.capacity || top > picture.height || rows > picture.height - top)
            return false;
        if (top * 256 < oldest) {
            // The first code after a clear has no dependency on the old
            // dictionary. Restore its bit and sub-block boundaries exactly.
            const unsigned spare = picture.capacity - rows;
            const unsigned from = (top > spare ? top - spare : 0) * 256;
            unsigned i = count;
            while (i && marks[i - 1].written > from) --i;
            if (!i) return false;
            const auto &at = marks[i - 1];
            if (fseek(file, at.offset, SEEK_SET)) return false;
            left = fileEnd - at.offset; pos = have = pending = 0;
            oldest = written = at.written; packed = at.packed; block = at.block; available = at.available;
            resetDictionary();
        }
        const unsigned goal = (top + rows) * 256;
        return written >= goal || decode(picture, goal);
    }
    int byte() {
        if (failed) return 0;
        if (pos == have) {
            have = std::min(left, unsigned(sizeof input)); pos = 0;
            if (!have || fread(input, 1, have, file) != have) { failed = true; return 0; }
            left -= have;
        }
        return input[pos++];
    }
    unsigned word() { const unsigned a = byte(); return a | (unsigned(byte()) << 8); }
    bool read(Book &book, Entry e, Picture &picture, bool bar = false) {
        if (!book.valid(e) || fseek(book.file, e.start, SEEK_SET)) return false;
        file = book.file; left = e.size; pos = have = 0; failed = false;
        for (char c : "GIF8") if (c && byte() != c) return false;
        const int version = byte();
        if ((version != '7' && version != '9') || byte() != 'a' || word() != 256) return false;
        const unsigned height = word();
        if (bar ? height != 16 : height < 366 || height > Picture::MaxRows) return false;
        const unsigned flags = byte();
        colours = 2u << (flags & 7u);
        if (!(flags & 128)) return false;
        byte(); byte();
        auto palette = [&]() {
          for (unsigned i = 0; i < colours; ++i) {
            const int r = byte(), g = byte(), b = byte();
            picture.palette[i] = 0x8000 | (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10);
          }
        };
        palette();
        int kind = byte();
        while (kind == 0x21 && !failed) {
            byte();
            while (int n = byte()) for (int i = 0; i < n; ++i) byte();
            kind = byte();
        }
        if (failed || kind != 0x2c || word() || word() || word() != 256 || word() != height) return false;
        const unsigned format = byte();
        if (format & 64) return false; // only non-interlaced pages
        if (format & 128) { colours = 2u << (format & 7u); palette(); }
        bits = byte();
        if (failed || bits < 2 || bits > 8 || !picture.room(height)) return false;
        clear = 1u << bits; stop = clear + 1; total = height * 256;
        fileEnd = e.start + e.size;
        count = first = block = packed = available = written = oldest = pending = 0;
        resetDictionary();
        picture.height = height;
        return decode(picture, std::min(height, picture.capacity) * 256);
    }
    bool decode(Picture &picture, unsigned goal) {
        if (goal > picture.capacity * 256) oldest = std::max(oldest, goal - picture.capacity * 256);
        for (;;) {
            while (pending && written < goal) {
                picture.row(written >> 8)[written & 255] = reverse[--pending];
                ++written;
            }
            if (written == goal && goal < total) return true;
            while (available < width) {
                if (!block && !(block = byte())) return false;
                packed |= unsigned(byte()) << available;
                if (failed) return false;
                --block; available += 8;
            }
            const unsigned code = packed & ((1u << width) - 1u);
            packed >>= width; available -= width;
            if (code == clear) { resetDictionary(); continue; }
            if (code == stop) return written == total;
            if (code > next || (code == next && prev == stop)) return false;
            unsigned c = code, n = 0;
            if (code == next) { reverse[n++] = first; c = prev; }
            while (c >= clear) {
                if (c <= stop || c >= next || n >= sizeof reverse - 1) return false;
                reverse[n++] = suffix[c];
                c = prefix[c];
            }
            if (c >= colours || written + n >= total) return false;
            reverse[n++] = first = c;
            pending = n;
            if (prev != stop && next < 4096) {
                prefix[next] = prev; suffix[next++] = first;
                if (next == (1u << width) && width < 12) ++width;
            }
            prev = code;
        }
    }
};
} // namespace HomeManual
