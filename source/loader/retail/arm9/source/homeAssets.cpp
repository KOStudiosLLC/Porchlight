#include "homeAssets.h"

#ifdef SUSPEND_HOME_EXPERIMENT

#include <array>
#include <cstddef>
#include <cerrno>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>

#ifdef ARM9
#include <nds/memory.h>
static_assert(offsetof(tNDSHeader, bannerOffset) == 0x68, "NDS banner offset moved");
static_assert(offsetof(tNDSBanner, icon) == 0x20, "NDS banner icon moved");
static_assert(offsetof(tNDSBanner, palette) == 0x220, "NDS banner palette moved");
#endif

namespace {

constexpr unsigned kRecentLimit = 20;  // NavRecent::Limit in TWiLight Menu.
constexpr unsigned kPathBytes = sizeof(((HomeData *)0)->paths[0]);
constexpr unsigned kTitleBytes = sizeof(((HomeCarouselGame *)0)->title);
constexpr unsigned kNdsHeaderBytes = 0x6C;
constexpr unsigned kBannerOffsetField = 0x68;
constexpr unsigned kBannerIconOffset = 0x20;
constexpr unsigned kBannerPaletteOffset = 0x220;
constexpr unsigned kBannerRequiredBytes = kBannerPaletteOffset + 32;

struct Roots {
    const char *sd;
    const char *fat;
};

uint16_t read16(const unsigned char *p) {
    return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8));
}

uint32_t read32(const unsigned char *p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

bool asciiEqual(char a, char b) {
    const unsigned char ua = static_cast<unsigned char>(a);
    const unsigned char ub = static_cast<unsigned char>(b);
    return std::tolower(ua) == std::tolower(ub);
}

bool equalFatPath(const std::string &a, const std::string &b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (!asciiEqual(a[i], b[i])) return false;
    return true;
}

bool endsWithNds(const std::string &path) {
    if (path.size() < 4) return false;
    const std::size_t at = path.size() - 4;
    return path[at] == '.' && asciiEqual(path[at + 1], 'n') &&
           asciiEqual(path[at + 2], 'd') && asciiEqual(path[at + 3], 's');
}

bool validPath(const std::string &path) {
    if (path.empty() || path.size() >= kPathBytes || !endsWithNds(path)) return false;
    if (!(path.size() > 4 &&
          ((asciiEqual(path[0], 's') && asciiEqual(path[1], 'd') &&
            path[2] == ':' && path[3] == '/') ||
           (asciiEqual(path[0], 'f') && asciiEqual(path[1], 'a') &&
            asciiEqual(path[2], 't') && path[3] == ':' && path[4] == '/'))))
        return false;
    std::size_t start = path.find('/') + 1;
    while (start < path.size()) {
        const std::size_t end = path.find('/', start);
        const std::size_t length = (end == std::string::npos ? path.size() : end) - start;
        if (length == 0 || (length == 1 && path[start] == '.') ||
            (length == 2 && path[start] == '.' && path[start + 1] == '.')) return false;
        for (std::size_t i = start; i < start + length; ++i) {
            const unsigned char c = static_cast<unsigned char>(path[i]);
            if (c < 0x20 || c == 0x7F || path[i] == '\\' || path[i] == ':') return false;
        }
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return true;
}

std::string mappedPath(const std::string &path, const Roots &roots) {
    if (roots.sd && path.size() >= 4 && asciiEqual(path[0], 's') &&
        asciiEqual(path[1], 'd') && path[2] == ':') return std::string(roots.sd) + path.substr(3);
    if (roots.fat && path.size() >= 5 && asciiEqual(path[0], 'f') &&
        asciiEqual(path[1], 'a') && asciiEqual(path[2], 't') && path[3] == ':')
        return std::string(roots.fat) + path.substr(4);
    return path;
}

void setPixel(HomeCarouselGame *game, unsigned x, unsigned y, unsigned color) {
    const unsigned tile = (y / 8) * 4 + x / 8;
    const unsigned pixel = (y % 8) * 8 + x % 8;
    unsigned char *bytes = reinterpret_cast<unsigned char *>(game->icon);
    unsigned char &packed = bytes[tile * 32 + pixel / 2];
    const unsigned shift = (pixel & 1) * 4;
    packed = static_cast<unsigned char>((packed & ~(0xFu << shift)) | (color << shift));
}

void cartridgeFallback(HomeCarouselGame *game) {
    std::memset(game->icon, 0, sizeof(game->icon));
    std::memset(game->palette, 0, sizeof(game->palette));
    game->palette[1] = 0x0842;  // outline
    game->palette[2] = 0x294A;  // shell
    game->palette[3] = 0x56B5;  // label
    game->palette[4] = 0x02BF;  // contacts
    for (unsigned y = 4; y <= 28; ++y) {
        for (unsigned x = 5; x <= 26; ++x) {
            if ((y == 4 && (x < 8 || x > 23)) ||
                (y == 28 && (x < 7 || x > 24))) continue;
            unsigned color = (x == 5 || x == 26 || y == 4 || y == 28) ? 1 : 2;
            if (x >= 8 && x <= 23 && y >= 9 && y <= 20) color = 3;
            if (x >= 9 && x <= 22 && y >= 24 && y <= 27 && ((x - 9) % 2 == 0)) color = 4;
            setPixel(game, x, y, color);
        }
    }
}

void trimSpaces(std::string &text) {
    std::size_t begin = 0;
    while (begin < text.size() && std::isspace(static_cast<unsigned char>(text[begin]))) ++begin;
    std::size_t end = text.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) --end;
    text = text.substr(begin, end - begin);
}

std::string lowerAscii(std::string text) {
    for (char &c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

bool knownTrailingMarker(const std::string &raw) {
    std::string marker = lowerAscii(raw);
    trimSpaces(marker);
    static const char *const exact[] = {
        "u", "us", "usa", "e", "eur", "europe", "j", "jpn", "japan",
        "k", "kor", "korea", "w", "world", "aus", "australia", "chn",
        "china", "twn", "taiwan", "english", "ndsi enhanced"
    };
    for (const char *value : exact) if (marker == value) return true;
    if (marker.compare(0, 3, "rev") == 0 || marker.compare(0, 8, "revision") == 0)
        return true;
    bool languageList = !marker.empty();
    std::size_t start = 0;
    while (languageList && start < marker.size()) {
        const std::size_t end = marker.find(',', start);
        std::string token = marker.substr(start, end == std::string::npos ? end : end - start);
        trimSpaces(token);
        static const char *const languages[] = {
            "en", "fr", "de", "es", "it", "nl", "pt", "sv", "no", "da",
            "fi", "pl", "ru", "ja", "jp", "ko", "zh"
        };
        bool found = false;
        for (const char *value : languages) if (token == value) { found = true; break; }
        if (!found) languageList = false;
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return languageList;
}

std::string cleanTitle(const std::string &path) {
    const std::size_t slash = path.find_last_of("/\\");
    std::string title = path.substr(slash == std::string::npos ? 0 : slash + 1);
    if (endsWithNds(title)) title.resize(title.size() - 4);
    trimSpaces(title);
    if (title.size() > 7 && std::isdigit(static_cast<unsigned char>(title[0])) &&
        std::isdigit(static_cast<unsigned char>(title[1])) &&
        std::isdigit(static_cast<unsigned char>(title[2])) &&
        std::isdigit(static_cast<unsigned char>(title[3]))) {
        std::size_t at = 4;
        while (at < title.size() && title[at] == ' ') ++at;
        if (at < title.size() && title[at] == '-') {
            ++at;
            while (at < title.size() && title[at] == ' ') ++at;
            title.erase(0, at);
        }
    }

    struct Group { std::size_t begin, end; std::string content; };
    std::array<Group, 8> groups{};
    unsigned count = 0;
    std::size_t end = title.size();
    while (count < groups.size()) {
        while (end && title[end - 1] == ' ') --end;
        if (!end || (title[end - 1] != ')' && title[end - 1] != ']')) break;
        const char close = title[end - 1];
        const char open = close == ')' ? '(' : '[';
        const std::size_t begin = title.rfind(open, end - 1);
        if (begin == std::string::npos) break;
        groups[count++] = {begin, end, title.substr(begin + 1, end - begin - 2)};
        end = begin;
    }
    std::size_t removeFrom = title.size();
    for (unsigned i = 0; i < count; ++i)
        if (knownTrailingMarker(groups[i].content)) removeFrom = groups[i].begin;
    if (removeFrom != title.size()) title.resize(removeFrom);
    trimSpaces(title);
    if (title.empty()) title = "Nintendo DS Game";

    for (char &c : title) {
        const unsigned char byte = static_cast<unsigned char>(c);
        if (byte < 0x20 || byte == 0x7F) c = ' ';
    }
    std::size_t bytes = title.size() < kTitleBytes - 1 ? title.size() : kTitleBytes - 1;
    while (bytes && bytes < title.size() &&
           (static_cast<unsigned char>(title[bytes]) & 0xC0u) == 0x80u) --bytes;
    title.resize(bytes);
    trimSpaces(title);
    return title.empty() ? std::string("Nintendo DS Game") : title;
}

void setTitle(HomeCarouselGame *game, const std::string &path) {
    const std::string title = cleanTitle(path);
    std::memset(game->title, 0, sizeof(game->title));
    std::memcpy(game->title, title.data(), title.size());
}

bool validBannerVersion(uint16_t version) {
    return version == 1 || version == 2 || version == 3 || version == 0x0103;
}

bool loadBanner(const std::string &logicalPath, const Roots &roots,
                HomeCarouselGame *game) {
    const std::string path = mappedPath(logicalPath, roots);
    FILE *file = std::fopen(path.c_str(), "rb");
    if (!file) return false;
    bool valid = false;
    unsigned char header[kNdsHeaderBytes];
    HomeCarouselGame loaded{};
    if (std::fseek(file, 0, SEEK_END) == 0) {
        const long extent = std::ftell(file);
        if (extent >= static_cast<long>(kNdsHeaderBytes) && std::fseek(file, 0, SEEK_SET) == 0 &&
            std::fread(header, 1, sizeof(header), file) == sizeof(header)) {
            const uint32_t bannerOffset = read32(header + kBannerOffsetField);
            const uint64_t bannerEnd = static_cast<uint64_t>(bannerOffset) + kBannerRequiredBytes;
            unsigned char versionBytes[2];
            if (bannerOffset && bannerEnd <= static_cast<uint64_t>(extent) &&
                std::fseek(file, static_cast<long>(bannerOffset), SEEK_SET) == 0 &&
                std::fread(versionBytes, 1, sizeof(versionBytes), file) == sizeof(versionBytes) &&
                validBannerVersion(read16(versionBytes)) &&
                std::fseek(file, static_cast<long>(bannerOffset + kBannerIconOffset), SEEK_SET) == 0 &&
                std::fread(loaded.icon, 1, sizeof(loaded.icon), file) == sizeof(loaded.icon) &&
                std::fseek(file, static_cast<long>(bannerOffset + kBannerPaletteOffset), SEEK_SET) == 0 &&
                std::fread(loaded.palette, 1, sizeof(loaded.palette), file) == sizeof(loaded.palette)) {
                std::memcpy(game->icon, loaded.icon, sizeof(game->icon));
                std::memcpy(game->palette, loaded.palette, sizeof(game->palette));
                valid = true;
            }
        }
    }
    std::fclose(file);
    return valid;
}

bool parseKey(const char *text, unsigned *key) {
    if (!text || !*text) return false;
    unsigned value = 0;
    for (const unsigned char *p = reinterpret_cast<const unsigned char *>(text); *p; ++p) {
        if (!std::isdigit(*p) || value > 999) return false;
        value = value * 10 + (*p - '0');
    }
    *key = value;
    return true;
}

void loadRecentValues(const Roots &roots, std::array<std::string, kRecentLimit> *values) {
    const std::string primary = mappedPath("sd:/_nds/TWiLightMenu/nav-library.ini", roots);
    FILE *file = std::fopen(primary.c_str(), "rb");
    if (!file && errno == ENOENT) {
        const std::string backup = mappedPath("sd:/_nds/TWiLightMenu/nav-library.ini.bak", roots);
        file = std::fopen(backup.c_str(), "rb");
    }
    if (!file) return;
    bool recent = false, firstLine = true;
    char line[512];
    while (std::fgets(line, sizeof(line), file)) {
        const std::size_t got = std::strlen(line);
        const bool complete = got && (line[got - 1] == '\n' || std::feof(file));
        if (!complete) {
            int c;
            while ((c = std::fgetc(file)) != '\n' && c != EOF) {}
            firstLine = false;
            continue;
        }
        char *begin = line;
        if (firstLine && static_cast<unsigned char>(begin[0]) == 0xEF &&
            static_cast<unsigned char>(begin[1]) == 0xBB &&
            static_cast<unsigned char>(begin[2]) == 0xBF) begin += 3;
        firstLine = false;
        while (*begin && std::isspace(static_cast<unsigned char>(*begin))) ++begin;
        char *finish = begin + std::strlen(begin);
        while (finish > begin && std::isspace(static_cast<unsigned char>(finish[-1]))) --finish;
        *finish = 0;
        if (!*begin || *begin == ';' || *begin == '#') continue;
        if (*begin == '[' && finish > begin + 2 && finish[-1] == ']') {
            finish[-1] = 0;
            recent = lowerAscii(begin + 1) == "recent";
            continue;
        }
        if (!recent) continue;
        char *equals = std::strchr(begin, '=');
        if (!equals) continue;
        *equals = 0;
        char *keyEnd = equals;
        while (keyEnd > begin && std::isspace(static_cast<unsigned char>(keyEnd[-1]))) --keyEnd;
        *keyEnd = 0;
        char *value = equals + 1;
        while (*value && std::isspace(static_cast<unsigned char>(*value))) ++value;
        char *valueEnd = value + std::strlen(value);
        while (valueEnd > value && std::isspace(static_cast<unsigned char>(valueEnd[-1]))) --valueEnd;
        *valueEnd = 0;
        unsigned key;
        if (parseKey(begin, &key) && key < values->size() && std::strlen(value) < kPathBytes)
            (*values)[key] = value;
    }
    std::fclose(file);
}

void copyPath(char destination[kPathBytes], const std::string &path) {
    std::memset(destination, 0, kPathBytes);
    if (path.size() < kPathBytes) std::memcpy(destination, path.data(), path.size());
}

void load(HomeCarouselAssets *assets, HomeData *data, const char *currentPath,
          const Roots &roots) {
    if (!assets || !data) return;
    std::memset(assets, 0, sizeof(*assets));
    std::memset(data->paths, 0, sizeof(data->paths));
    assets->magic = HOME_CAROUSEL_MAGIC;
    assets->version = HOME_CAROUSEL_VERSION;
    assets->count = 1;

    const std::string current = currentPath ? currentPath : "";
    HomeCarouselGame &paused = assets->games[0];
    setTitle(&paused, current);
    cartridgeFallback(&paused);
    if (validPath(current)) {
        copyPath(data->paths[0], current);
        loadBanner(current, roots, &paused);  // Fallback remains on any failure.
    }

    std::array<std::string, kRecentLimit> recentValues;
    loadRecentValues(roots, &recentValues);
    for (unsigned i = 0; i < recentValues.size() && assets->count < HOME_CAROUSEL_GAMES; ++i) {
        const std::string &path = recentValues[i];
        if (!validPath(path) || equalFatPath(path, current)) continue;
        bool duplicate = false;
        for (unsigned slot = 1; slot < assets->count; ++slot)
            if (equalFatPath(path, data->paths[slot])) { duplicate = true; break; }
        if (duplicate) continue;
        HomeCarouselGame candidate{};
        if (!loadBanner(path, roots, &candidate)) continue;
        setTitle(&candidate, path);
        const unsigned slot = assets->count++;
        assets->games[slot] = candidate;
        copyPath(data->paths[slot], path);
    }
}

}  // namespace

void loadHomeAssets(HomeCarouselAssets *assets, HomeData *data,
                    const char *currentPath) {
    load(assets, data, currentPath, {nullptr, nullptr});
}

#ifdef HOME_ASSETS_HOST_TEST
void loadHomeAssetsFromRoots(HomeCarouselAssets *assets, HomeData *data,
                             const char *currentPath, const char *sdRoot,
                             const char *fatRoot) {
    load(assets, data, currentPath, {sdRoot, fatRoot});
}
#endif

#endif
