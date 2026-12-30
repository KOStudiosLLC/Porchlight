#include "navFolderContents.h"
#include "navCatalogue.h"
#include "navListing.h"
#include "ndsheaderbanner.h"
#include <cctype>
#include <cerrno>
#include <string_view>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>

// Standalone and host-testable: real opendir/readdir/fopen/fread/stat, no DS
// headers beyond the catalogue's own on-card structures (already compiled
// for the host oracle) and the ROM header/banner layout every other reader
// in this codebase uses. Nothing here reads ms(), cwd, idxBuf, cat or
// catEntries - the active catalogue and the active folder are never touched.
namespace NavFolderContents {
namespace {

// Same algorithm as navCatalogue.cpp's buildFolderKey(), taking an explicit
// path instead of getcwd() - the active folder's own key would be wrong for
// a child. Both sides (this reader and the offline generator) compute the
// same string from the same bytes; see ds/tools/build_catalogue.py.
void keyFor(const char *path, char *out, uint32_t outLen) {
    out[0] = 0;
    if (!path || std::strlen(path) >= 512) return; // a path this module cannot hold in full gets no key at all, never a key computed from a silently truncated copy
    char buf[512];
    std::strncpy(buf, path, sizeof(buf) - 1); buf[sizeof(buf) - 1] = 0;
    char *slash = std::strchr(buf, '/');
    if (!slash) return;
    uint32_t n = (uint32_t)std::strlen(slash);
    while (n > 1 && slash[n - 1] == '/') slash[--n] = 0;
    for (uint32_t i = 0; i < n; i++) if (slash[i] >= 'A' && slash[i] <= 'Z') slash[i] = char(slash[i] + 32);
    uint32_t h = 2166136261u; for (uint32_t i = 0; i < n; i++) { h ^= (uint8_t)slash[i]; h *= 16777619u; }
    const char *last = std::strrchr(slash, '/'); last = last ? last + 1 : slash;
    uint32_t w = 0;
    for (uint32_t i = 0; last[i] && w < 40 && w + 10 < outLen; i++) {
        const char c = last[i];
        out[w++] = ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) ? c : '_';
    }
    std::snprintf(out + w, outLen - w, "_%08lx", (unsigned long)h);
}

// The narrow, separate question of whether a name is a real DS/DSi ROM -
// the exact extension set fileBrowse.cpp's own classifier uses for
// bnrRomType 0 (romsel_dsimenutheme/arm9/source/fileBrowse.cpp, the
// bnrRomType switch). A file can be a perfectly real, visible child (an .md
// Mega Drive ROM, a .gba, a folder of screenshots) without being a DS ROM;
// only a bnrRomType-0 name's bytes are ever attempted as an NDS/DSi banner,
// so a Mega Drive ROM's own random bytes at whatever a naive reader might
// call "bannerOffset" can never become this module's icon.
bool isDSRomExtension(const char *name) {
    static const char *const ext[] = {".nds", ".dsi", ".ids", ".srl", ".app", ".argv"};
    const size_t n = std::strlen(name);
    for (auto e : ext) {
        const size_t el = std::strlen(e);
        if (n > el) { bool eq = true; for (size_t i = 0; i < el; ++i) if (std::tolower((unsigned char)name[n-el+i]) != e[i]) { eq = false; break; } if (eq) return true; }
    }
    return false;
}

// A path join that FAILS rather than silently truncating into whatever
// shorter, unrelated path the cut-off bytes happen to spell - a truncated
// path is not "close enough", it can name a different file or directory
// entirely, or none.
bool joinPath(char *out, size_t outLen, const char *dir, const char *name) {
    const bool anywhere = !std::strncmp(dir, "games:/", 7);          // a genre or a letter is no folder of the card: its games come with their whole paths
    const int n = anywhere ? std::snprintf(out, outLen, "%s", name) : std::snprintf(out, outLen, "%s/%s", dir, name);
    return n > 0 && (size_t)n < outLen;
}

// ---- shared per-child fill from a bounded raw prefix read at a banner
// offset: version, crc, reserved, icon, palette - the fixed prefix every
// banner version shares. Returns false (and leaves `c` untouched) on any
// short read or an implausible version, rather than trusting partial or
// non-banner bytes as icon pixels.
bool readBannerInto(FILE *f, uint32_t bannerOffset, Child &c) {
    if (!f || !bannerOffset) return false;
    if (std::fseek(f, (long)bannerOffset, SEEK_SET) != 0) return false;
    uint8_t head[2 + 8 + 22 + 512 + 32];
    if (std::fread(head, 1, sizeof(head), f) != sizeof(head)) return false; // any short read: do not trust partial bytes as pixels
    const uint16_t version = uint16_t(head[0] | head[1] << 8);
    // Known sNDSBanner versions (gbatek): 1 original, 2 with Chinese title,
    // 3 with Chinese+Korean, 0x103 DSi animated. Anything else is not a
    // banner this menu recognizes, so its bytes are not trusted as pixels -
    // this is what stops an arbitrary non-ROM payload at this offset from
    // becoming an icon.
    if (version != 1 && version != 2 && version != 3 && version != 0x103) return false;
    c.kind = Kind::File;
    std::memcpy(c.icon, head + 32, sizeof(c.icon));
    std::memcpy(c.palette, head + 32 + 512, sizeof(c.palette));
    c.hasIcon = true;
    return true;
}

// A selected catalogue entry is only as good as its last verification
// against the live filesystem - the file's own CRC proves the .idx was not
// corrupted, not that it still matches what is on disk. Existence,
// directory-ness, size and mtime must all still agree.
bool stillMatches(const char *dirPath, const char *name, bool isDir, uint32_t wantSize, uint32_t wantMtime) {
    char full[600];
    if (!joinPath(full, sizeof(full), dirPath, name)) return false; // would-be-truncated path: treat as not verifiable, never as a match
    struct stat st{};
    if (::stat(full, &st) != 0) return false;
    if (bool(S_ISDIR(st.st_mode)) != isDir) return false;
    if (isDir) return true; // directories do not carry a meaningful size/mtime in the catalogue's own record
    return uint32_t(st.st_size) == wantSize && uint32_t(st.st_mtime) == wantMtime;
}

enum class Step { Idle, Pending, CatOpen, CatRead, CatValidate, CatScan, DirScan, ReadHeader, ReadBanner, Done };

DIR *dir = nullptr;
FILE *catFile = nullptr, *bannerFile = nullptr;
bool active = false;
int wantDevice = -1;
uint32_t wantFolderId = 0, wantGeneration = 0;
bool wantShowHidden = false, wantShowDirectories = true;
char ownPath[512] = {}, ownCatDir[256] = {};
std::vector<std::string_view> ownExtensions;   // the caller's live list, as views (see begin())
AttributeReader attributeReader = nullptr;
int examined = 0;
Step step = Step::Idle;

// Catalogue staging.
uint8_t catBuf[CatalogueBudgetBytes];
uint32_t catFileBytes = 0, catRead = 0;
int catEntryIndex = 0;
const NavCatalogueFormat::Header *catHeader = nullptr;

// Fallback staging.
using Candidate = Named;
Candidate candidates[MaxChildren];
int candidateCount = 0;
OrderReader orderReader = nullptr;
FolderReader folderReader = nullptr;
int folderAt = -1;             // the child folder whose picture is asked for next; -1: none has been
int asked = 0;
bool ordered = false;          // `candidates` came from the row's own list: the catalogue is only asked for their pictures
bool dirScanExhausted = false; // readdir() genuinely reached the end, not just hit the budget
bool dirScanError = false;     // readdir() returned NULL with errno set: a real read error, not end-of-directory
int bannerIndex = 0;
sNDSHeaderExt bannerHeader;

Sample current;

void closeAll() {
    if (dir) { closedir(dir); dir = nullptr; }
    if (catFile) { std::fclose(catFile); catFile = nullptr; }
    if (bannerFile) { std::fclose(bannerFile); bannerFile = nullptr; }
}
void resetLocal() {
    closeAll();
    active = false; examined = 0; step = Step::Idle;
    catFileBytes = catRead = 0; catEntryIndex = 0; catHeader = nullptr;
    candidateCount = 0; folderAt = -1; asked = 0; ordered = false; dirScanExhausted = false; dirScanError = false; bannerIndex = 0;
    current = Sample{};
}

// The row's own visibility rule (navListing.h - the one getDirectoryContents()
// and the folder tile use): dot-files and the FAT hidden bit unless hidden
// files are shown, the folder rules, the extension list and, for a live
// directory entry, the .md check. A game hidden with the menu's Hide is never
// a paper, exactly as it is never a row entry or a tile's picture. Cheapest
// gates first; the answer is the same in any order. "." and ".." are never
// children.
bool listedLikeRow(const char *name, bool isDir, bool checkMegaDrive) {
    if (!std::strcmp(name, ".") || !std::strcmp(name, "..")) return false;
    if (NavListing::hiddenFromRow(name, 0, wantShowHidden)) return false;                        // dot-files
    if (!NavListing::listedInRow(name, isDir, wantShowDirectories, ownExtensions)) return false;
    char full[600];
    const bool joined = joinPath(full, sizeof(full), ownPath, name);
    if (!wantShowHidden) {
        // An entry whose attributes cannot be read is hidden, as on the row
        // (FAT_getAttr() returns -1 and -1 has the hidden bit set).
        const int attrs = !joined ? -1 : (attributeReader ? attributeReader(full) : 0);
        if (NavListing::hiddenFromRow(name, attrs, wantShowHidden)) return false;                // the FAT hidden bit
    }
    if (checkMegaDrive && !isDir && NavListing::isMegaDriveName(name)
        && (!joined || !NavListing::megaDriveHeaderAccepted(full))) return false;
    return true;
}

void startFallback() { if (ordered) { bannerIndex = 0; step = Step::ReadHeader; return; } step = Step::DirScan; dir = ownPath[0] ? opendir(ownPath) : nullptr; }

} // namespace

bool gamePicture(const char *path, Child &to) {
    if (!path || !*path || !isDSRomExtension(path)) return false;
    FILE *f = std::fopen(path, "rb");
    if (!f) return false;
    uint32_t offset = 0;
    const bool good = !std::fseek(f, 0x68, SEEK_SET) && std::fread(&offset, 1, sizeof offset, f) == sizeof offset
        && offset >= 0x200 && offset <= 0x7fffffff && readBannerInto(f, offset, to);
    std::fclose(f);
    return good;
}

void cancel() { resetLocal(); }

void setAttributeReader(AttributeReader reader) { attributeReader = reader; }
void setOrderReader(OrderReader reader) { orderReader = reader; }
void setFolderReader(FolderReader reader) { folderReader = reader; }

void begin(int device, uint32_t folderId, uint32_t generation, const char *path, const char *catDir,
           bool showHidden, bool showDirectories, const std::vector<std::string_view> &extensionList) {
    if (active && device == wantDevice && folderId == wantFolderId && generation == wantGeneration) return;
    resetLocal();
    active = true;
    wantDevice = device; wantFolderId = folderId; wantGeneration = generation;
    wantShowHidden = showHidden; wantShowDirectories = showDirectories;
    ownExtensions.assign(extensionList.begin(), extensionList.end());   // views, not copies: see the header
    ownPath[0] = 0; if (path && std::strlen(path) < sizeof(ownPath)) std::strncpy(ownPath, path, sizeof(ownPath) - 1);
    ownCatDir[0] = 0; if (catDir && std::strlen(catDir) < sizeof(ownCatDir)) std::strncpy(ownCatDir, catDir, sizeof(ownCatDir) - 1);
    if (!ownPath[0]) { current.ready = true; current.unknown = true; step = Step::Done; return; } // a path too long to hold in full is never silently truncated into scanning the wrong directory
    // Deliberately no card access here: begin() only records identity/policy
    // and is meant to be called from a plain selection announcement (cheap,
    // every cursor move). The first real file operation - opendir() for the
    // fallback, or fopen() for the catalogue - happens on the FIRST tick(),
    // which the caller is expected to invoke only from its own arbitrated,
    // once-per-main-loop background-service point (see
    // NavFolderContentsCoordinator), the same discipline navLogService and
    // the ring's own reads already use. Calling tick() from inside a
    // selection announcement itself (moveCursor's own call chain) would put
    // an unarbitrated card access there - exactly the stall class this menu
    // has already had to fix once.
    step = Step::Pending;
}

namespace {
const Sample &work();
int folderPicture(int i, bool read) {
    Child &c = current.children[i];
    if (c.kind != Kind::Folder || c.hasIcon || !candidates[i].isDir) return 0;
    const int got = folderReader(ownPath, candidates[i], c, read);
    if (got > 0) { c.hasIcon = true; ++current.pictures; }
    return got;
}
// The folders among them: at once what is known, the others one after the other as they are read.
void folderPictures() {
    if (!folderReader) return;
    if (folderAt < 0) { for (int i = 0; i < current.count; ++i) folderPicture(i, false); folderAt = 0; return; }
    while (folderAt < current.count) { if (folderPicture(folderAt, true) < 0) return; ++folderAt; }
}
} // namespace

const Sample &tick(int device, uint32_t folderId, uint32_t generation) {
    static const Sample none{};
    if (!active || device != wantDevice || folderId != wantFolderId || generation != wantGeneration) return none;
    if (step != Step::Done) work();
    if (step == Step::Done && current.ready) folderPictures();
    return current;
}

namespace {
// Which of them, from the first one on, nothing more has to be read for: whoever shows them need not wait for the last one.
bool readFrom(int i) { return !candidates[i].isDir && !current.children[i].hasIcon && isDSRomExtension(candidates[i].name); }
void give() {
    if (!ordered && step != Step::ReadHeader && step != Step::ReadBanner) return;          // it is not known yet how many there are
    while (current.given < current.count && (current.given < bannerIndex || !readFrom(current.given))) { if (folderReader) folderPicture(current.given, false); ++current.given; }
}
// All of them are known.
bool complete() { if (current.given < current.count) return false; closeAll(); step = Step::Done; current.ready = true; return true; }
const Sample &work() {

    if (step == Step::Pending) {
        if (orderReader && !ordered) {
            const int n = orderReader(ownPath, candidates, MaxChildren, &current.onlyFolders);
            if (n == -1 && ++asked < OrderTicks) return current;
            if (n == 0) { current.ready = current.empty = true; step = Step::Done; return current; }
            if (n > 0) { ordered = true; current.count = candidateCount = n; for (int i = 0; i < n; ++i) { current.children[i].kind = candidates[i].isDir ? Kind::Folder : Kind::File; current.children[i].system = candidates[i].isDir ? 0 : NavListing::rowIconType(candidates[i].name); } }
        }
        if (ordered) { give(); if (complete()) return current; }
        step = ownCatDir[0] ? Step::CatOpen : Step::DirScan;
        if (step == Step::DirScan) startFallback(); // opendir() - the first real card access, now on the caller's arbitrated tick, never on begin()
        return current;
    }

    if (step == Step::CatOpen) {
        char key[64]; keyFor(ownPath, key, sizeof(key));
        char idxPath[320]; std::snprintf(idxPath, sizeof(idxPath), "%s/%s.idx", ownCatDir, key);
        catFile = key[0] ? std::fopen(idxPath, "rb") : nullptr;
        if (!catFile) { startFallback(); return current; }
        std::fseek(catFile, 0, SEEK_END); const long n = std::ftell(catFile); std::fseek(catFile, 0, SEEK_SET);
        if (n <= NAVCAT_HDR_BYTES || (uint32_t)n > sizeof(catBuf)) { std::fclose(catFile); catFile = nullptr; startFallback(); return current; }
        catFileBytes = (uint32_t)n; catRead = 0;
        step = Step::CatRead;
        return current;
    }
    if (step == Step::CatRead) {
        const uint32_t want = std::min(CatReadChunkBytes, catFileBytes - catRead);
        const size_t got = std::fread(catBuf + catRead, 1, want, catFile);
        catRead += (uint32_t)got;
        if (got != want || catRead >= catFileBytes) {
            std::fclose(catFile); catFile = nullptr;
            step = (catRead >= catFileBytes) ? Step::CatValidate : Step::DirScan; // short physical read: distrust the catalogue, fall back
            if (step == Step::DirScan) startFallback();
        }
        return current;
    }
    if (step == Step::CatValidate) {
        const auto *h = reinterpret_cast<const NavCatalogueFormat::Header *>(catBuf);
        const bool ok = NavCatalogueFormat::headerSane(h, catFileBytes)
            && NavCatalogueFormat::crc32(catBuf + 48, catFileBytes - 48) == h->crc32;
        if (!ok) { startFallback(); return current; }
        catHeader = h; catEntryIndex = 0; step = Step::CatScan;
        return current;
    }
    if (step == Step::CatScan) {
        const auto *table = reinterpret_cast<const NavCatalogueFormat::Entry *>(catBuf + catHeader->tableOffset);
        if (ordered) {                                         // one of them a tick; what the catalogue cannot vouch for is read from the game itself
            const Candidate &cand = candidates[catEntryIndex]; Child &c = current.children[catEntryIndex];
            for (unsigned i = 0; !cand.isDir && i < catHeader->entryCount; ++i) {
                const auto &e = table[i];
                if (!NavCatalogueFormat::entrySane(catBuf, &e, catHeader) || (e.flags & NAVCAT_E_ISDIR) || std::strcmp(reinterpret_cast<const char *>(catBuf + e.nameOffset), cand.name)) continue;
                if (e.bnrRomType == 0 && isDSRomExtension(cand.name) && e.iconKind != NAVCAT_ICON_NONE && e.iconOffset != NAVCAT_NO_OFFSET
                    && e.iconOffset + NAVCAT_ICON_STATIC_BYTES <= catFileBytes && stillMatches(ownPath, cand.name, false, e.sizeLo, e.mtime)) {
                    std::memcpy(c.icon, catBuf + e.iconOffset, sizeof(c.icon));
                    std::memcpy(c.palette, catBuf + e.iconOffset + sizeof(c.icon), sizeof(c.palette));
                    c.hasIcon = true;
                }
                break;
            }
            while (++catEntryIndex < candidateCount && !readFrom(catEntryIndex)) {}
            give(); if (complete()) return current;
            if (catEntryIndex >= candidateCount) startFallback();
            return current;
        }
        int steps = 0;
        while (steps < EntriesPerTick && catEntryIndex < catHeader->entryCount && current.count < MaxChildren) {
            const auto &e = table[catEntryIndex++]; ++steps;
            if (!NavCatalogueFormat::entrySane(catBuf, &e, catHeader)) continue;
            const bool isDir = (e.flags & NAVCAT_E_ISDIR) != 0;
            const char *name = reinterpret_cast<const char *>(catBuf + e.nameOffset);
            // The row's rule, including the FAT hidden bit, which the .idx
            // cannot know about: a game hidden since generation is still in
            // the table. No .md read here - the generator applied that check,
            // and stillMatches() below proves the file has not changed since.
            if (!listedLikeRow(name, isDir, false)) continue;
            // The CRC only proves the .idx file itself is intact; the entry
            // must still describe what is actually on disk right now.
            if (!stillMatches(ownPath, name, isDir, e.sizeLo, e.mtime)) continue;
            Child &c = current.children[current.count];
            Candidate &named = candidates[current.count];
            named = Candidate{}; std::snprintf(named.name, sizeof(named.name), "%s", name); named.isDir = isDir;
            c.kind = isDir ? Kind::Folder : Kind::File;
            c.system = isDir ? 0 : NavListing::rowIconType(name);
            c.hasIcon = false;
            // bnrRomType 0 is the generator's own "this is a real DS/DSi ROM"
            // classification (the same one fileBrowse.cpp computes); a
            // non-DS entry's iconKind/iconOffset are never trusted as an
            // NDS/DSi banner, whatever the generator happened to store.
            if (!isDir && e.bnrRomType == 0 && isDSRomExtension(name) && e.iconKind != NAVCAT_ICON_NONE && e.iconOffset != NAVCAT_NO_OFFSET
                && e.iconOffset + NAVCAT_ICON_STATIC_BYTES <= catFileBytes) {
                // The static 544 bytes (icon + palette) are what iconUpdate()
                // draws whenever DSi icon animation is off, for BOTH static
                // and DSi entries (a DSi record's static block is the
                // animation's own frame 0) - bounded, always a valid icon.
                std::memcpy(c.icon, catBuf + e.iconOffset, sizeof(c.icon));
                std::memcpy(c.palette, catBuf + e.iconOffset + sizeof(c.icon), sizeof(c.palette));
                c.hasIcon = true;
            }
            ++current.count;
        }
        if (catEntryIndex >= catHeader->entryCount || current.count == MaxChildren) {
            if (current.count == 0) {
                // The catalogue's table is COMPLETE - it says this folder has
                // no visible children, whether because it never had any
                // or because every candidate it once had is now stale (none
                // matched stillMatches above). Either way, completeness of
                // the catalogue's own table is not freshness of the directory: a
                // file can have been ADDED since the catalogue was
                // generated, and nothing in the .idx - its CRC included -
                // says anything about names it never recorded. "Empty" is
                // only provable by a bounded LIVE enumeration, never by
                // trusting a snapshot's silence.
                current = Sample{}; startFallback();
                return current;
            }
            // Three real, live-verified children were found (the cap was
            // reached) - a complete, proven answer regardless of whatever
            // else the table might still contain.
            step = Step::Done; current.ready = true; current.empty = false; current.unknown = false;
        }
        return current;
    }

    if (step == Step::DirScan) {
        if (!dir) { current.ready = true; current.empty = false; current.unknown = true; step = Step::Done; return current; } // opendir failed: genuinely unknown, not proven empty
        int steps = 0;
        while (steps < EntriesPerTick && examined < EntryBudget && candidateCount < MaxChildren) {
            errno = 0;
            dirent *e = readdir(dir);
            if (!e) {
                // A NULL return means either "no more entries" (errno left
                // untouched) or a real read error (errno set) - conflating
                // them would let an interrupted, unfinished scan report
                // "empty" for a directory it never actually finished
                // reading. Only true end-of-directory counts as proof.
                if (errno != 0) dirScanError = true; else dirScanExhausted = true;
                break;
            }
            ++examined; ++steps;
            if (!listedLikeRow(e->d_name, e->d_type == DT_DIR, true)) continue;
            Candidate &c = candidates[candidateCount++];
            std::snprintf(c.name, sizeof(c.name), "%s", e->d_name); // always null-terminated; a name longer than this (past most filesystems' own component limit) is truncated here and its later open()/stat() simply misses - never a wrong file, since a truncated name is not expected to collide with a real one
            c.isDir = e->d_type == DT_DIR; c.size = c.time = 0;
        }
        const bool stoppedAtCap = candidateCount == MaxChildren; // a complete, proven answer: three real children exist
        if (dirScanExhausted || dirScanError || stoppedAtCap || examined >= EntryBudget) {
            closeAll();
            for (int i = 0; i < candidateCount; ++i) { current.children[i].kind = candidates[i].isDir ? Kind::Folder : Kind::File; current.children[i].system = candidates[i].isDir ? 0 : NavListing::rowIconType(candidates[i].name); }
            current.count = candidateCount;
            const bool proven = (dirScanExhausted && !dirScanError) || stoppedAtCap; // a read error, or budget exhaustion with fewer than 3 found and more entries left, is NOT proven
            bannerIndex = 0;
            step = (candidateCount > 0) ? Step::ReadHeader : Step::Done;
            if (step == Step::Done) { current.ready = true; current.empty = proven; current.unknown = !proven; }
            else if (!proven) current.unknown = true; // will still attempt the banners it did find; the "more may exist" caveat stands regardless
        }
        return current;
    }

    if (step == Step::ReadHeader || step == Step::ReadBanner) {
        while (bannerIndex < candidateCount) {
            Candidate &cand = candidates[bannerIndex];
            if (cand.isDir || current.children[bannerIndex].hasIcon) { ++bannerIndex; continue; } // folders, and what the catalogue has given: no read needed, skip straight past
            if (!isDSRomExtension(cand.name)) {
                // A real, visible file that is not a DS/DSi ROM (a Mega
                // Drive .md, a GBA .gba, an unrecognized type - the row
                // browser would still list every one of these) is never
                // opened here: it gets the generic file glyph, exactly as a
                // ROM this menu cannot identify does today, not a banner
                // read attempted on bytes that were never meant to be one.
                current.children[bannerIndex].kind = Kind::File; current.children[bannerIndex].hasIcon = false;
                ++bannerIndex; continue;
            }
            break;
        }
        if (bannerIndex >= candidateCount) { step = Step::Done; current.ready = true; if (current.count == 0) { current.empty = true; current.unknown = false; } return current; }
        if (step == Step::ReadHeader) {
            char full[600];
            if (!joinPath(full, sizeof(full), ownPath, candidates[bannerIndex].name)) { ++bannerIndex; step = Step::ReadHeader; return current; } // would-be-truncated path: skip this one candidate, never guess
            bannerFile = std::fopen(full, "rb");
            std::memset(&bannerHeader, 0, sizeof(bannerHeader));
            if (bannerFile && std::fread(&bannerHeader, sizeof(bannerHeader), 1, bannerFile) != 1) {
                // A short/partial read may have left real bytes in part of
                // the struct even though the element count says "0 read" -
                // never trust a field out of a header that did not fully
                // land, so force it back to the unread state.
                std::memset(&bannerHeader, 0, sizeof(bannerHeader));
            }
            step = Step::ReadBanner;
            return current;
        }
        readBannerInto(bannerFile, bannerHeader.bannerOffset, current.children[bannerIndex]);
        if (bannerFile) { std::fclose(bannerFile); bannerFile = nullptr; }
        ++bannerIndex;
        step = Step::ReadHeader; give(); complete();
        return current;
    }

    return current;
}
} // namespace

} // namespace NavFolderContents
