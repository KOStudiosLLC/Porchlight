// No ROM bytes. The menu builds games.bin from real FAT directory entries.
// A second executable, compiled as Home, reads those exact bytes.
#include <fstream>
#include <sanitizer/allocator_interface.h>
#include <sys/resource.h>
#include "library.h"

#ifdef HOME_GUEST
constexpr const char *program = "Home";
#else
constexpr const char *program = "menu";
#endif

using Sizes = std::map<std::string, u32>;
static std::string nameOf(int i) {
    const char *scripts[] = {"東京", "sø", "قمر", "Θάλασσα", "משחק", "산", "Край", "é", "みず", "🌙"};
    const char *suffixes[] = {".nds", ".DSi", ".gba", ".nes", ".sfc", ".GBC", ".nds", ".gba",
                              ".menu.png", ".sav", ".ini", ".txt"};
    // Unique short-name stems keep directory setup independent of alias collisions.
    std::string stem = std::string(1, char('A' + i % 26)) + std::to_string(10000 + i);
    if (i % 31 == 0) stem += std::string(173, 'w');
    return stem + " " + scripts[i % 10] + suffixes[i % 12];
}
static void fixture(int start, int end, Sizes &expected) {
    for (int i = start; i < end; ++i) {
        const auto file = "/roms/nds/" + nameOf(i);
        // Markers, not game data. Check the size follows its own name through sorting.
        const u32 length = i % 7;
        const bool hidden = i % 113 == 0;
#ifndef HOME_GUEST
        put(file, std::string(length, 'x'));
        if (hidden) require(f_chmod(file.c_str(), AM_HID, AM_HID) == FR_OK, "hidden flag");
        if (!(i % 32)) events.clear();
#endif
        if (!hidden && i % 12 < 8) expected[file] = length;
    }
}
static size_t live() { return __sanitizer_get_current_allocated_bytes(); }
struct Memory {
    const size_t before = live();
    size_t peak = before;
    void sample() { peak = std::max(peak, live()); }
    size_t extra() const { return peak - before; }
};

static void fromCache(int count, const Sizes &expected, const std::string &bytes) {
    Sizes seen;
    walkedEntries = 0;
    events.clear();
    Memory memory;
    const auto start = navTicks();
    boot();
    const auto ready = navTicks();
    memory.sample();
    require(NavGames::on() && NavGames::at() == NavGames::At::Row, "kept row available");
    require(NavGames::row().letters.size() > 1, "mixed folder grouped by letter");
    size_t largest = 0;
    u32 firstLetter = 0, readUs = 0;
    for (size_t j = 0; j < NavGames::row().letters.size(); ++j) {
        const auto began = navTicks();
        NavGames::goLetter(j);
        std::vector<NavGames::Loose> files;
        require(NavGames::letterGames(j, files), "read one letter");
        if (j == 0) { firstLetter = navTicks() - began; memory.sample(); }
        readUs += navTicks() - began;
        require(files.size() == size_t(NavGames::under().games), "letter count");
        largest = std::max(largest, files.size());
        for (const auto &e : files) require(seen.emplace(e.path, e.size).second, "no duplicate " + e.path);
    }
    NavGames::goLetter(-1);
    require(seen == expected, "same names and sizes after the menu and Home read the row");
    require(!walkedEntries && events.empty() && handles.empty(), "kept row requires no rescan or write");
    require(slurp(cache) == bytes && slurp("/other.sav") == "unrelated", "file and unrelated save unchanged");
    std::printf("PASS %s warm files=%d visible=%zu letters=%zu largest=%zu row_us=%u first_letter_us=%u "
                "letters_us=%u row_and_first_sampled_B=%zu cache_B=%zu\n",
                program, count, seen.size(), NavGames::row().letters.size(), largest,
                ready - start, firstLetter, readUs, memory.extra(), bytes.size());
}
int main(int argc, char **argv) {
    setvbuf(stdout, nullptr, _IOLBF, 0);
    makeLibrary();
    Sizes expected;
    int previous = 0;
    for (int count : {1000, 3000, 5000}) {
        fixture(previous, count, expected);
        previous = count;
        const std::string key = std::to_string(count) + ".row";
#ifdef HOME_GUEST
        std::ifstream in(key, std::ios::binary);
        require(bool(in), "read menu fixture");
        const std::string bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        require(!in.bad() && !bytes.empty(), "complete menu fixture");
        put(cache, bytes);
#else
        // Exclude fixture construction. Force a fresh start without a previous
        // cache at each size. Only the synthetic cache in this memory card is dropped.
        if (count != 1000) require(f_unlink(cache.c_str()) == FR_OK, "retire previous synthetic cache");
        settle();
        std::vector<Event>().swap(events);
        walkedEntries = 0;
        boot();
        require(!NavGames::on(), "cold start");
        Memory memory;
        const auto started = navTicks();
        size_t steps = 0;
        u32 worst = 0;
        for (;;) {
            const auto start = navTicks();
            if (!NavGames::service(extensions)) break;
            worst = std::max(worst, u32(navTicks() - start));
            memory.sample();
            require(++steps < 10000, "search completes");
        }
        const auto elapsed = navTicks() - started;
        require(NavGames::on() && NavGames::inMemory.empty(), "cold search publishes a cache");
        require(walkedEntries >= count * 2, "walk and sort both visit the full directory");
        const auto bytes = slurp(cache);
        require(bytes != "(none)", "cache on card");
        std::ofstream out(key, std::ios::binary);
        out.write(bytes.data(), bytes.size()); out.close();
        require(bool(out), "save exact menu bytes for guest");
        std::printf("PASS menu cold files=%d visited=%d steps=%zu search_us=%u longest_step_us=%u "
                    "sampled_extra_B=%zu\n", count, walkedEntries, steps, elapsed, worst, memory.extra());
#endif
        fromCache(count, expected, bytes);
    }
    for (int i = 3; i < argc; ++i) {
        // The clean emulator image has no Virtual Console add-on. listedExtensions
        // therefore includes only the DS, DSi and GBA suffixes in this data set.
        Sizes installed;
        for (int n = 0; n < 5000; ++n) {
            if (n % 113 == 0) continue;
            switch (n % 12) {
            case 0: case 1: case 2: case 6: case 7:
                installed["/roms/nds/" + nameOf(n)] = n % 7;
            }
        }
        require(installed.size() == 2067, "installed extension set");
        std::ifstream input(argv[i], std::ios::binary);
        require(bool(input), "open returned emulator row");
        const std::string returned{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
        require(!input.bad() && !returned.empty(), "returned bytes");
        put(cache, returned);
        fromCache(5000, installed, returned);
        std::printf("PASS %s read returned row %d with every expected name and size\n", program, i-2);
    }
}
