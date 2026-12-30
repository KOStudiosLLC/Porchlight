// Check actual character coverage for filenames used in the synthetic library.
// This reads the release's two installed fonts and its two small internal ones.
#include "sample.h"
#include "graphics/fontMapRead.h"
#include <algorithm>
#include <vector>

static void inspect(const std::string &path, bool installed) {
    FILE *f = std::fopen(path.c_str(), "rb");
    require(f && !std::fseek(f, 0, SEEK_END), "open " + path);
    const long bytes = std::ftell(f);
    require(bytes > 44 && bytes < 4 * 1024 * 1024 && !std::fseek(f, 0x14, SEEK_SET), "font size");
    const int offset = std::fgetc(f);
    uint32_t chunk = 0;
    uint16_t stride = 0;
    require(offset > 0 && !std::fseek(f, offset-1, SEEK_CUR) && std::fread(&chunk,4,1,f)==1 &&
            !std::fseek(f,2,SEEK_CUR) && std::fread(&stride,2,1,f)==1 &&
            chunk > 16 && chunk < bytes && stride, "installed glyph count");
    const size_t count = (chunk - 16) / stride;
    std::vector<uint16_t> chars(count, 0xffff);
    require(nftrReadMaps(f, bytes, chars.data(), count, false) && !std::ferror(f) && !std::fclose(f),
            "read character map");
    auto has = [&](const std::u16string &word) {
        for (auto c : word)
            if (std::find(chars.begin(), chars.end(), c) == chars.end()) return false;
        return true;
    };
    std::printf("font %s %s tiles=%zu Latin=%d Cyrillic=%d Kana=%d Kanji=%d Korean=%d Greek=%d "
                "Hebrew=%d Arabic=%d\n", installed ? "installed" : "internal",
                path.substr(path.rfind('/') + 1).c_str(), count,
                has(u"A10026 78"),has(u"Край"),has(u"みず"),has(u"東京"),has(u"산"),has(u"Θάλασσα"),
                has(u"משחק"),has(u"قمر"));
    require(has(u"A10026 78"), "file number present in both fonts");
    if (installed) require(has(u"Край") && has(u"みず"), "installed font has both names in the replay");
}
int main(int argc, char **argv) {
    require(argc == 5, "font dirs from check.py");
    for (auto leaf : {"/small.nftr","/large.nftr"}) {
        inspect(std::string(argv[3]) + leaf, false);
        inspect(std::string(argv[4]) + leaf, true);
    }
    std::puts("PASS real font maps for the mixed folder");
}
