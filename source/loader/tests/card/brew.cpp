#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <nds.h>

static const char *const game = "sd:/games/Fable.gen";
static const char *const save = "sd:/games/saves/Fable.gen.srm";
static int replies[2], calls;
static const char *guarded = save;
static int cardStat(const char *path, struct stat *st) {
    if (!strcmp(path, guarded) && calls < 2 && replies[calls]) {
        errno = replies[calls++];
        return -1;
    }
    return stat(path, st);
}
#define stat(path, info) cardStat(path, info)
#include "../../retail/arm9/source/brewSave.cpp"
#undef stat
extern "C" FirmPart *_FAT_partition_getPartitionFromPath(const char *) { return nullptr; }
extern "C" void _FAT_cache_invalidate(FirmCache *) { std::abort(); }

static void require(bool ok, const std::string &what) {
    if (!ok) { std::fprintf(stderr, "FAIL %s\n", what.c_str()); std::exit(1); }
}
static void put(const char *name, const std::string &bytes) {
    std::ofstream file(name, std::ios::binary);
    file.write(bytes.data(), bytes.size());
    file.close();
    require(bool(file), std::string("write ") + name);
}
static std::string readFile(const char *name) {
    std::ifstream file(name, std::ios::binary);
    require(bool(file), std::string("read ") + name);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}
int main() {
    for (const char *dir : {"sd:", "sd:/_nds", "sd:/_nds/nds-bootstrap", "sd:/games", "sd:/games/saves"})
        require(mkdir(dir, 0700) == 0, std::string("create ") + dir);
    const std::string original("progress");
    put(save, original);
    put("sd:/games/neighbour.srm", "not ours");
    u32 file[4] = {};
    require(ready(game, save, original.size(), file) && file[1] == original.size(), "load existing save");
    for (int error : {EIO, EACCES, ENODEV}) {
        for (int order : {0, 1}) {
            replies[order] = error;
            replies[1 - order] = ENOENT;
            calls = 0;
            const bool result = ready(game, save, original.size(), file);
            std::printf("stat replies %d and %d, ready %d, old save intact %d\n",
                        replies[0], replies[1], result, readFile(save) == original);
            require(calls == 2 && !result && readFile(save) == original,
                    "mixed I/O error and missing-file reply never permit replacement");
            require(readFile("sd:/games/neighbour.srm") == "not ours", "neighbour save");
            require(ready(game, save, original.size(), file) && readFile(save) == original, "retry after card returns");
        }
    }
    const std::string backup = std::string(save) + ".old";
    guarded = backup.c_str();
    put(guarded, "previous progress");
    for (int error : {EIO, EACCES, ENODEV}) {
        for (int order : {0, 1}) {
            replies[order] = error;
            replies[1 - order] = ENOENT;
            calls = 0;
            const bool result = keepOld(save, original.size());
            std::printf("backup replies %d and %d, copied %d, old backup intact %d\n",
                        replies[0], replies[1], result, readFile(guarded) == "previous progress");
            require(calls == 2 && !result && readFile(guarded) == "previous progress" &&
                    readFile(save) == original, "unknown backup must stay");
        }
    }
    require(keepOld(save, original.size()) && readFile(guarded) == "previous progress" &&
            readFile((backup + "2").c_str()) == original, "first truly free backup name");
    std::puts("PASS loader save lookup");
    // Synthetic metadata only. Reuse one loader process to make sure the
    // second disk does not borrow the first disk's save requirement.
    const char *first = "sd:/games/First.gen";
    std::string header(512, 0);
    header.replace(0x100, 4, "SEGA");
    header.replace(0x1B0, 2, "RA");
    header[0x1B5] = header[0x1B9] = 0x20;
    header[0x1B7] = header[0x1BB] = 1;
    put(first, header);
    require(saveBytes(first, true) == 128, "recognize a battery header");
    std::string interleaved(0x4200, 0);
    for (size_t i = 0; i < header.size(); ++i)
        interleaved[0x200 + (i % 2 ? 0 : 0x2000) + i / 2] = header[i];
    put("sd:/games/Pack.md", interleaved);
    require(saveBytes("sd:/games/Pack.md", true) == 128, "interleaved metadata");
    for (int offset : {0, 512}) {
        std::string sfc(0x8000 + offset, 0);
        sfc[offset + 0x7fc0 + 0x18] = 2;
        sfc[offset + 0x7fc0 + 0x1c] = sfc[offset + 0x7fc0 + 0x1d] = char(255);
        put("sd:/games/Pack.sfc", sfc);
        require(saveBytes("sd:/games/Pack.sfc", false) == 4096, "SNES metadata with or without a copier preamble");
        sfc.pop_back();
        put("sd:/games/Part.sfc", sfc);
        require(saveBytes("sd:/games/Part.sfc", false) == 0, "a partial SNES header has no save size");
    }
    char incomplete[] = "sd:/games/Next.md";
    char other[] = "sd:/games/saves/Next.md.srm";
    put(incomplete, "");
    u32 missing[4] = {};
    configuration conf{};
    conf.homebrewDisk = incomplete;
    conf.homebrewSave = other;
    brewSaveReady(&conf, missing);
    std::printf("empty disk after a complete one: save size %u, new file %d\n",
                missing[1], access(other, F_OK) == 0);
    require(!missing[1] && access(other, F_OK) != 0 && errno == ENOENT,
            "no new save for a disk without its own header");
    for (int length : {0, 1, 511}) {
        require(saveBytes(first, true) == 128, "load the known disk again");
        put(incomplete, header.substr(0, length));
        require(saveBytes(incomplete, true) == 0, "a short read never reuses an earlier battery header");
    }
    require(saveBytes(first, true) == 128 && saveBytes("sd:/games/saves", true) == 0, "directory in place of a disk");
    require(readFile(save) == original && readFile("sd:/games/neighbour.srm") == "not ours",
            "no change to another program's saves");
    std::puts("PASS separate save sizes for Mega Drive and SNES disks");
}
