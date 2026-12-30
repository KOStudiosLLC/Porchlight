#pragma once
#include "manualPack.h"
#include <algorithm>
#include <cstdio>
// Where a page lies: a file of its own, or a part of a larger one (a booklet a program brings along, ownBox.h). bytes: the room it has there, never less
// than the page itself; what is left over behind it does not matter. 0: up to the file's end.
struct ManualPlace { uint32_t from = 0, bytes = 0; };
// The packed sizes of the page that is read (manualPack.h, version 3): its tables, where its tiles lie, and the bytes that were read last. 10 KB, one for all
// pages of a booklet: asked for a tile of another page it reads that page's tables first. No hardware (tools/host-tests/manual_packed_test.cpp).
struct ManualPacked {
    ManualPack::Tables tables; uint32_t place[ManualPack::MostTiles + 1]; uint8_t bytes[ManualPack::Most];
    int page = -1, width = 0, height = 0, first = 0, end = 0; ManualPlace in;     // whose tables these are; the bytes of tiles first .. end - 1 are here
    int tile = -1; ManualPack::Unpack at{nullptr, 0};              // the tile that is being unpacked
    // Which tile it is: number `n` of size `size` (0 or 1), counted row by row.
    static int number(int width, int height, int size, int n) { return ManualPack::at(width, height, size, 0, 0) + n; }
    // The bytes of a tile, and in the same read those of the tiles after it, `last` at most, as far as there is room.
    // 1: they were here; 0: something was read; -1: the file cannot be read. After 0 it may have to be asked again: the tables come in a read of their own.
    int fetch(FILE *file, int p, int w, int h, int n, int last, ManualPlace i = {}) {
        if (page != p || width != w || height != h || in.from != i.from) return turn(file, p, w, h, i) ? 0 : -1;
        if (n >= first && n < end) return 1;
        const int all = ManualPack::tiles(w, h); if (n < 0 || n >= all) return -1; last = std::min(last, all - 1);      // a number the page does not have would be read past the end of `bytes`
        int e = n + 1; while (e <= last && place[e + 1] - place[n] <= sizeof bytes) ++e;
        first = end = 0; tile = -1; const uint32_t many = place[e] - place[n];
        if (fseek(file, long(in.from + place[n]), SEEK_SET) || fread(bytes, 1, many, file) != many) return -1;
        first = n; end = e; return 0;
    }
    bool turn(FILE *file, int p, int w, int h, ManualPlace i = {}) {
        page = tile = -1; in = i; first = end = 0; const uint32_t part = ManualPack::part(w, h), tiles = uint32_t(ManualPack::tiles(w, h)), head = ManualPack::Places + (tiles + 1) * 4;
        static_assert(ManualPack::MostPart <= sizeof bytes);
        if (tiles > uint32_t(ManualPack::MostTiles) || fseek(file, long(in.from + part), SEEK_SET) || fread(bytes, 1, head, file) != head || !ManualPack::tables(tables, bytes)) return false;
        for (uint32_t i = 0; i <= tiles; ++i) {
            place[i] = ManualPack::u32(bytes + ManualPack::Places + i * 4);
            if (i ? place[i] < place[i - 1] || place[i] - place[i - 1] > sizeof bytes : place[0] != part + head) return false;
        }
        if (in.bytes && place[tiles] > in.bytes) return false;       // the places count from the page's own beginning; past its end lies another page
        page = p; width = w; height = h; return true;
    }
    void begin(int n) { tile = n; at = ManualPack::Unpack(bytes + (place[n] - place[first]), int(place[n + 1] - place[n])); }
    // So many rows of blocks more of the tile, each 8 rows of dots, to their place in the whole tile at `to`. False: these bytes are not a tile.
    bool rows(int size, uint16_t *to, int blocks) { return at.go(tables, size, to, blocks); }
    // A whole tile at once.
    bool whole(FILE *file, int p, int w, int h, int size, int n, int last, uint16_t *to, ManualPlace i = {}) {
        int got; do got = fetch(file, p, w, h, n, last, i); while (!got); if (got < 0) return false;
        begin(n); return rows(size, to, 8);
    }
};
