#ifdef HOME_THEMED
#include "homeLaunch.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <nds.h>

#include "home_close.h"
#include "home_pack.h"
#include "home_title.h"
#include "locations.h"
#ifdef HOME_HOP
#include "slot1_file.h"
#endif
#include "waitScene.h"
#include <easysave/ini.hpp>

extern u32 startedTitle[2];       /* (conf_sd.cpp) */
extern std::string ownPath;       /* "sd:/..." */

namespace {

uint32_t rd32(const unsigned char *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
uint16_t rd16(const unsigned char *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

bool asciiEqual(char a, char b) {
    return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
}
bool pathEquals(const char *a, size_t alen, const char *b, size_t blen) {
    if (alen != blen) return false;
    for (size_t i = 0; i < alen; ++i) if (!asciiEqual(a[i], b[i])) return false;
    return true;
}

/* "sd:/roms/nds/x.nds" -> "roms/nds/x.nds" (catalogue paths are rooted below roms/). */
std::string relativePath(const char *path) {
    if (!path) return "";
    std::string s(path);
    if (s.size() > 4 && asciiEqual(s[0], 's') && asciiEqual(s[1], 'd') && s[2] == ':' && s[3] == '/') return s.substr(4);
    if (s.size() > 5 && asciiEqual(s[0], 'f') && asciiEqual(s[1], 'a') && asciiEqual(s[2], 't') && s[3] == ':' && s[4] == '/') return s.substr(5);
    return s;
}

std::string themeSlug(const std::string &name) {
    std::string out;
    for (char c : name) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (std::isalnum(u)) out.push_back(static_cast<char>(std::tolower(u)));
        else if (!out.empty() && out.back() != '-') out.push_back('-');
    }
    while (!out.empty() && out.back() == '-') out.pop_back();
    return out.empty() ? std::string("default") : out;
}

/* Find the launched title in the SHC1 catalogue section: index and identity. */
bool lookupCatalogue(const unsigned char *shc, uint32_t bytes, const std::string &relative, HomeLaunchRecord *rec) {
    if (bytes < 64 || std::memcmp(shc, "SHC1", 4) != 0) return false;
    const uint32_t count = rd32(shc + 12), indexOff = rd32(shc + 16), stringOff = rd32(shc + 24), stringBytes = rd32(shc + 28);
    if (indexOff > bytes || (uint64_t)count * 24 > bytes - indexOff || stringOff > bytes || stringBytes > bytes - stringOff) return false;
    for (uint32_t i = 0; i < count; ++i) {
        const unsigned char *e = shc + indexOff + i * 24;
        const uint32_t po = rd32(e), pl = rd16(e + 8);
        if (po > stringBytes || pl > stringBytes - po) continue;
        if (pathEquals(reinterpret_cast<const char *>(shc + stringOff + po), pl, relative.data(), relative.size())) {
            rec->catalogueIndex = i;
            rec->identityLo = rd32(e + 16); rec->identityHi = rd32(e + 20);
            std::memcpy(rec->gameId, e + 12, 4); rec->gameId[4] = 0;
            return true;
        }
    }
    return false;
}

uint32_t catalogueIndexOf(const unsigned char *shc, uint32_t bytes, const std::string &relative) {
    HomeLaunchRecord tmp; tmp.catalogueIndex = HOME_LAUNCH_NO_INDEX;
    return lookupCatalogue(shc, bytes, relative, &tmp) ? tmp.catalogueIndex : HOME_LAUNCH_NO_INDEX;
}

/* UTF-16LE banner title, first two lines joined by a space, into UTF-8. */
void bannerTitle(const unsigned char *utf16, size_t units, char *out, size_t outBytes) {
    size_t o = 0; bool lineBreak = false;
    for (size_t i = 0; i < units; ++i) {
        uint32_t cp = rd16(utf16 + i * 2);
        if (!cp) break;
        if (cp == '\n') { if (lineBreak) break; lineBreak = true; cp = ' '; }
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < units) {
            const uint32_t lo = rd16(utf16 + (i + 1) * 2);
            if (lo >= 0xDC00 && lo <= 0xDFFF) { cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00); ++i; }
        }
        if (cp < 0x20) cp = ' ';
        char buf[4]; size_t n;
        if (cp < 0x80) { buf[0] = (char)cp; n = 1; }
        else if (cp < 0x800) { buf[0] = (char)(0xC0 | (cp >> 6)); buf[1] = (char)(0x80 | (cp & 63)); n = 2; }
        else if (cp < 0x10000) { buf[0] = (char)(0xE0 | (cp >> 12)); buf[1] = (char)(0x80 | ((cp >> 6) & 63)); buf[2] = (char)(0x80 | (cp & 63)); n = 3; }
        else { buf[0] = (char)(0xF0 | (cp >> 18)); buf[1] = (char)(0x80 | ((cp >> 12) & 63)); buf[2] = (char)(0x80 | ((cp >> 6) & 63)); buf[3] = (char)(0x80 | (cp & 63)); n = 4; }
        if (o + n >= outBytes) break;
        std::memcpy(out + o, buf, n); o += n;
    }
    while (o && out[o - 1] == ' ') --o;
    out[o] = 0;
}

bool readBanner(const char *path, HomeLaunchRecord *rec) {
    FILE *f = std::fopen(path, "rb");
    if (!f) return false;
    bool ok = false;
    unsigned char head[0x6C];
    if (std::fread(head, 1, sizeof head, f) == sizeof head) {
        const uint32_t off = rd32(head + 0x68);
        unsigned char banner[0x440];
        if (off && std::fseek(f, (long)off, SEEK_SET) == 0 && std::fread(banner, 1, sizeof banner, f) == sizeof banner) {
            const uint16_t version = rd16(banner);
            if (version == 1 || version == 2 || version == 3 || version == 0x103) {
                std::memcpy(rec->icon, banner + 0x20, sizeof rec->icon);
                std::memcpy(rec->palette, banner + 0x220, sizeof rec->palette);
                bannerTitle(banner + 0x340, 128, rec->title, sizeof rec->title); /* English title */
                if (!rec->title[0]) bannerTitle(banner + 0x240, 128, rec->title, sizeof rec->title);
                ok = true;
            }
        }
    }
    std::fclose(f);
    return ok;
}

void fallbackTitle(const char *path, HomeLaunchRecord *rec) {
    const char *slash = std::strrchr(path, '/');
    const char *name = slash ? slash + 1 : path;
    size_t n = std::strlen(name);
    if (n >= 4 && asciiEqual(name[n - 4], '.') && asciiEqual(name[n - 3], 'n') && asciiEqual(name[n - 2], 'd') && asciiEqual(name[n - 1], 's')) n -= 4;
    if (n >= sizeof rec->title) for (n = sizeof rec->title - 1; n && (name[n] & 0xC0) == 0x80;) --n;   /* (not in the middle of a letter) */
    std::memcpy(rec->title, name, n); rec->title[n] = 0;
}

/* nav-library.ini [RECENT] numeric keys -> catalogue indices. */
void readRecent(const unsigned char *shc, uint32_t shcBytes, HomeLaunchRecord *rec) {
    FILE *f = std::fopen("sd:/_nds/TWiLightMenu/nav-library.ini", "rb");
    if (!f) return;
    rec->flags |= HOME_LAUNCH_FLAG_RECENT;
    char line[600]; bool recent = false, cut = false;
    std::string values[HOME_LAUNCH_RECENT];
    size_t whole = 0;
    while (whole < 0x100000 && std::fgets(line, sizeof line, f)) {   /* (something large with this name is not read to its end) */
        size_t n = std::strlen(line);
        whole += n ? n : sizeof line;
        const bool rest = cut;
        cut = !(n && line[n - 1] == '\n') && !std::feof(f);
        if (rest || cut) continue;
        char *b = line; while (*b && std::isspace((unsigned char)*b)) ++b;
        char *e = b + std::strlen(b); while (e > b && std::isspace((unsigned char)e[-1])) --e; *e = 0;
        if (!*b || *b == ';' || *b == '#') continue;
        if (*b == '[') { recent = std::strcmp(b, "[RECENT]") == 0; continue; }
        if (!recent) continue;
        char *eq = std::strchr(b, '=');
        if (!eq) continue;
        *eq = 0; char *v = eq + 1; while (*v && std::isspace((unsigned char)*v)) ++v;
        char *ke = eq; while (ke > b && std::isspace((unsigned char)ke[-1])) --ke; *ke = 0;
        unsigned key = 0; bool digits = *b != 0;
        for (const char *k = b; *k; ++k) { if (!std::isdigit((unsigned char)*k) || key > 99) { digits = false; break; } key = key * 10 + (*k - '0'); }
        if (digits && key < HOME_LAUNCH_RECENT) values[key] = v;
    }
    std::fclose(f);
    for (unsigned i = 0; i < HOME_LAUNCH_RECENT; ++i) {
        if (values[i].empty()) continue;
        const uint32_t index = catalogueIndexOf(shc, shcBytes, relativePath(values[i].c_str()));
        if (index == HOME_LAUNCH_NO_INDEX) continue;
        bool dup = false;
        for (unsigned j = 0; j < rec->recentCount; ++j) if (rec->recent[j] == index) dup = true;
        if (!dup && rec->recentCount < HOME_LAUNCH_RECENT) rec->recent[rec->recentCount++] = (uint16_t)index;
    }
}

int number(easysave::ini &settings, const char *key) {
    return (int)std::strtol(settings.fetch("SRLOADER", key, "").c_str(), nullptr, 0);
}

bool wayToMenu;   // homePagesOpen()

/* The menu's own path behind the ordinary return path, and what stands there with it. For the console's own menu and what is started there the
 * ordinary one is free then, and it is this loader's (home_title.h). */
void menuWay(char *path, const uint16_t *scene, long ground) {
    uint32_t *const words = reinterpret_cast<uint32_t *>(path + HOME_RESTART_OFFSET);
    std::memcpy(path + HOME_CLOSE_MENU_OFFSET, "sdmc:" HOME_CLOSE_MENU_FILE, sizeof "sdmc:" HOME_CLOSE_MENU_FILE);
    homeWayWords(words, scene, ground);
    wayToMenu = true;
    if (!startedTitle[1] || ownPath.size() + 3 > HOME_CLOSE_MENU_OFFSET) return;
    std::strcpy(path + 4, ownPath.c_str() + 2);
    if (startedTitle[1] == HOME_TITLE_MENU) return;
    words[0] = HOME_TITLE_MAGIC;
    words[3] = 0;                 /* that way is white */
}

/* Home's Close and Switch and L+R+DOWN+B may start the menu itself (home_close.h): leave its path beside the ordinary
 * return path, and the colours of its ground. A restart of this game may too, if the menu knows how and the game has a
 * scene: the colours of that. */
uint32_t menuEntry(easysave::ini &settings, const char *path) {   /* the second word of a menu that may be started so; 0: none may */
    const HomeCloseSettings set = {
        settings.fetch("SRLOADER", "THEME", "").empty() ? -1 : number(settings, "THEME"),
        number(settings, "SHOW_MAIN_MENU"), number(settings, "AUTORUNSLOT1"), number(settings, "LIMITED_MODE"),
        number(settings, "LANGUAGE_SET"), number(settings, "REGION_SET") };
    /* The path is there only on a console whose return opens it, and is main.srldr's only in the standard layout. */
    if (std::memcmp(path, HOME_CLOSE_RETURN_PATH, sizeof HOME_CLOSE_RETURN_PATH) != 0 ||
        !homeCloseSettingsAllow(&set) || access("fat:/", F_OK) == 0) return 0;
    struct stat info;
    unsigned char header[HOME_CLOSE_HEADER_BYTES];
    FILE *menu = std::fopen("sd:" HOME_CLOSE_MENU_FILE, "rb");
    if (!menu) return 0;
    const bool ok = fstat(fileno(menu), &info) == 0 && std::fread(header, 1, sizeof header, menu) == sizeof header &&
        homeCloseMenuAllows(header, (uint32_t)info.st_size);
    uint32_t entry[2] = {0, 0};
    if (ok && std::fseek(menu, (long)(homeCloseWord(header + 0x20) + homeCloseWord(header + 0x24) - homeCloseWord(header + 0x28)), SEEK_SET) == 0)
        std::fread(entry, sizeof(uint32_t), 2, menu);
    std::fclose(menu);
    return ok ? entry[1] | 1u << 31 : 0;
}
void closeStartsMenu(easysave::ini &settings, char *path, const char *game, long ground) {
    const uint32_t entry = menuEntry(settings, path);
    if (!entry) return;
    uint16_t two[2];
    const bool again = entry == (HOME_RESTART_KNOWN | 1u << 31) && game && !number(settings, "ESRB_RATING_SCREEN") &&
        !number(settings, "MACRO_MODE") && waitScenePaper(game, two);   // with those two the menu would only pass it on to main.srldr
    menuWay(path, again ? two : nullptr, ground);
}

}  // namespace

extern "C" bool homePagesOpen(void) { return wayToMenu; }
#ifdef HOME_HOP
/* The menu opens instead of the game (homePlace.c homePlaceAsks), as after a Close: in its own ground's colours, if they are known. Comes back if it may not. */
void homeMenuInstead(const char *quit, long ground, bool (*asked)(void)) {
    easysave::ini settings("sd:/_nds/TWiLightMenu/settings.ini");
    if (std::strncmp(quit, "sd:/", 4) != 0) return;
    const std::string path = std::string("sdmc") + (quit + 2);
    char whole[sizeof HOME_CLOSE_RETURN_PATH] = {0};
    std::strncpy(whole, path.c_str(), sizeof whole - 1);
    if (path.size() >= sizeof whole || menuEntry(settings, whole) != (HOME_RESTART_KNOWN | 1u << 31) || !asked()) return;
    slot1OtherWay("sdmc:" HOME_CLOSE_MENU_FILE);
    volatile uint32_t *const word = (volatile uint32_t *)0x02000000;
    volatile uint16_t *const record = (volatile uint16_t *)0x02000800;
    word[0] = 7;                  /* as returnToLoader() leaves it: no logo, no last game */
    word[1] = 0x54455352;         /* 'RSET' */
    if (ground >= 0) {
        homeWayWords((uint32_t *)(0x02000000 + HOME_CLOSE_OFFSET), nullptr, ground);
        word[HOME_CLOSE_OFFSET / 4 + 2] = word[HOME_CLOSE_OFFSET / 4 + 3];
        record[0x14 / 2] = ground & 0x7FFF; record[0x16 / 2] = ground >> 16 & 0x7FFF;
        record[0x0E / 2] = swiCRC16(0xFFFF, (void *)(record + 0x10 / 2), 0x3F0);
    }
    DC_FlushRange((void *)0x02000000, 0xC00);
    fifoSendValue32(FIFO_USER_07, 1);   /* the ARM7 restarts the console (arm7/source/main.c) */
    while (1) swiWaitForVBlank();
}
#endif

void homeRestartPrepare(char *returnPath, const char *game, long ground) {
    easysave::ini settings("sd:/_nds/TWiLightMenu/settings.ini");
    closeStartsMenu(settings, returnPath, game, ground);
}

void homeBackPrepare(char *path, long ground) {
    if (std::memcmp(path, HOME_CLOSE_RETURN_PATH, sizeof HOME_CLOSE_RETURN_PATH) != 0 || ground < 0 || access("fat:/", F_OK) == 0) return;
    menuWay(path, nullptr, ground);
}

std::string homePackPath;   // homeNote.cpp
void homeLaunchPrepare(configuration* conf, u8* igmImage, bool eligible) {
    HomeLaunchRecord *rec = reinterpret_cast<HomeLaunchRecord *>(igmImage + HOME_LAUNCH_OFFSET);
    std::memset(rec, 0, sizeof *rec);
    conf->homePackCluster = 0; conf->homePackBytes = 0;
    rec->version = HOME_LAUNCH_VERSION; rec->bytes = sizeof *rec;
    rec->catalogueIndex = HOME_LAUNCH_NO_INDEX;
    if (!eligible) return;

    std::string theme;
    {
        easysave::ini settings("sd:/_nds/TWiLightMenu/settings.ini");
        theme = settings.fetch("SRLOADER", "DSI_THEME", "");
        closeStartsMenu(settings, reinterpret_cast<char *>(LOADER_RETURN_LOCATION), conf->ndsPath, conf->menuGround);
    }
    const std::string packPath = "sd:/_nds/nds-bootstrap/home/" + themeSlug(theme) + ".hpk";
    homePackPath = packPath;
    struct stat info;
    unsigned char header[HOME_PACK_HEADER_BYTES];
    unsigned char *shc = nullptr; uint32_t shcBytes = 0;
    FILE *pack = std::fopen(packPath.c_str(), "rb");
    if (pack && stat(packPath.c_str(), &info) == 0 && S_ISREG(info.st_mode) && info.st_ino >= 2 &&
        std::fread(header, 1, sizeof header, pack) == sizeof header &&
        rd32(header) == HOME_PACK_MAGIC && rd16(header + 4) == HOME_PACK_VERSION && rd16(header + 6) == HOME_PACK_HEADER_BYTES &&
        rd32(header + 8) == (uint32_t)info.st_size && info.st_size >= (long)(HOME_PACK_PAYLOAD_OFFSET + 64) &&
        info.st_size <= (long)HOME_PACK_MAX_BYTES && (info.st_size % HOME_PACK_SECTOR_BYTES) == 0) {
        conf->homePackCluster = info.st_ino;
        conf->homePackBytes = (uint32_t)info.st_size;
        rec->flags |= HOME_LAUNCH_FLAG_PACK;
        rec->packBytes = conf->homePackBytes;
        std::memcpy(rec->packTheme, header + 24, 31);
        /* Read the catalogue section to resolve the launched title and Recent. */
        const unsigned count = rd16(header + 12);
        for (unsigned i = 0; i < count && i < HOME_PACK_MAX_SECTIONS; ++i) {
            unsigned char entry[HOME_PACK_ENTRY_BYTES];
            if (std::fseek(pack, (long)(HOME_PACK_HEADER_BYTES + i * HOME_PACK_ENTRY_BYTES), SEEK_SET) != 0 ||
                std::fread(entry, 1, sizeof entry, pack) != sizeof entry) break;
            if (rd32(entry) != HOME_PACK_SECTION_SHC1) continue;
            const uint32_t off = rd32(entry + 4), n = rd32(entry + 8);
            if (n < 64 || n > 0x40000 || off > (uint32_t)info.st_size || n > (uint32_t)info.st_size - off) break;
            shc = new (std::nothrow) unsigned char[n];
            if (shc && std::fseek(pack, (long)off, SEEK_SET) == 0 && std::fread(shc, 1, n, pack) == n) shcBytes = n;
            else { delete[] shc; shc = nullptr; }
            break;
        }
    }
    if (pack) std::fclose(pack);

    const std::string relative = relativePath(conf->ndsPath);
    if (shc && lookupCatalogue(shc, shcBytes, relative, rec)) {}
    if (conf->ndsPath && readBanner(conf->ndsPath, rec)) rec->flags |= HOME_LAUNCH_FLAG_ICON;
    if (!rec->title[0] && conf->ndsPath) fallbackTitle(conf->ndsPath, rec);
    if (shc) readRecent(shc, shcBytes, rec);
    delete[] shc;
    rec->magic = HOME_LAUNCH_MAGIC; /* publish only a complete record */
}
#endif
