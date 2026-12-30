#include "common/homePageSettings.h"
#include "common/homePageChanges.h"
#include "common/inifile.h"
#include "common/bootstrappaths.h"
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <sys/stat.h>
#ifdef HOME_GUEST
#include "homeGuestRuntime.h"
#else
#include "common/firmFile.h"
#include "common/updatesAsked.h"
#include <fcntl.h>
#include <unistd.h>
#endif

namespace HomePageSettings {
using namespace HomePageStore;
namespace {
constexpr const char *paths[] = { DSIMENUPP_INI, BOOTSTRAP_INI, "sd:" GBARUNNER2_INI,
    "sd:/_nds/colorLut/currentSetting.txt", "sd:/hiya/autoboot.bin", "sd:/hiya/settings.ini" };
std::unique_ptr<Changes> active;
bool raw;
#ifdef HOME_GUEST
// Versions as the page saw them. A failed first read, a replaced card file
// or a different journal is grounds to keep the draft on screen.
struct Attempt {
    uint32_t serial;
    Bytes bytes;
    // The values the user had actually selected. If an uncertain write
    // made it to the card and B changes the draft, include those reversals.
    Values selected;
};
struct ReadSet {
    std::unique_ptr<Attempt> retry, observed;
    bool ready = false;
    uint32_t serial = 0, check = 0, seen = 0;
    Origins at{};
    void witness(File file, uint32_t crc) {
        seen |= 1u << file;
        at[file] = crc;
    }
    bool agrees(File file, uint32_t crc) const {
        return (seen & (1u << file)) && at[file] == crc;
    }
    void note(const Journal &j) {
        ready = true;
        serial = j.committed;
        check = sum(j.current);
    }
} readSet;
#endif
struct WithoutOverlay {
    bool before;
    WithoutOverlay(): before(raw) { raw = true; }
    ~WithoutOverlay() { raw = before; }
};

bool scan(Journal &j) {
#ifndef HOME_GUEST
    std::unique_ptr<FILE,decltype(&fclose)> file(fopen(HGS_STORE_FILE,"rb"), fclose);
    if (!file || fseek(file.get(), 0, SEEK_END) || ftell(file.get()) != long(HGS_STORE_BYTES) ||
        fseek(file.get(), First * 1024u, SEEK_SET)) return false;
    std::unique_ptr<uint8_t[]> buf(new (std::nothrow) uint8_t[HGS_SD_READ_MAX*512u]);
    if (!buf) return false;
#endif
    static_assert(Slots % (HGS_SD_READ_MAX / 2) == 0, "read whole pairs");
    for (unsigned first = First; first < End; first += HGS_SD_READ_MAX/2) {
#ifdef HOME_GUEST
        const auto *pair = hgSettingsRead(first * 2, HGS_SD_READ_MAX);
        if (!pair) return false;
#else
        if (fread(buf.get(), 512, HGS_SD_READ_MAX, file.get()) != HGS_SD_READ_MAX) return false;
        const auto *pair = buf.get();
#endif
        // The guest borrows the SD service buffer. No other IO before the
        // end of this batch, including from a callback or a progress display.
        for (unsigned i = 0; i < HGS_SD_READ_MAX/2; ++i, pair += 1024)
            if (!j.see(first+i, pair)) return false;
    }
    return j.finish();
}

uint32_t base(CIniFile &ini) {
    const bool saved = gbar2Fix;
    gbar2Fix = false;
    const auto result = sum(ini.Text());
    gbar2Fix = saved;
    return result;
}

bool smallFile(const char *path, std::string &out, bool &exists) {
    out.clear();
    FILE *f = fopen(path, "rb");
    exists = f;
    if (!f) {
        struct stat st;
        return errno == ENOENT && stat(path, &st) != 0 && errno == ENOENT;
    }
    char bytes[256];
    const size_t n = fread(bytes, 1, sizeof bytes, f);
    const bool ok = n < sizeof bytes && feof(f) && !ferror(f);
    if (fclose(f) || !ok) return false;
    out.assign(bytes, n);
    return true;
}
bool sidecar(File file, std::string &out) {
    bool exists;
    return smallFile(paths[file], out, exists);
}

bool apply(const Changes &edit, CIniFile &ini, File file) {
    if (ini.Unread() || !edit.has(file) || !edit.accepts(file, base(ini))) return false;
    for (const auto &f : fields) if (f.file() == file && !edit.chosen[f.id].empty())
        ini.SetString(f.section(), f.key, edit.chosen[f.id]);
    return true;
}

#ifndef HOME_GUEST
// Full menu only. A new file or the card's newer choice always wins. If a
// program was interrupted after saving one destination, the others are still
// based on their own unchanged files and are tried again at the next start.
bool writeIni(const Changes &edit, File file) {
    CIniFile ini(paths[file]);
    if (ini.Unread()) return false;
    if (!apply(edit, ini, file)) return true;
    const bool saved = gbar2Fix;
    gbar2Fix = file == Runner;
    const bool ok = ini.SaveIniFile(paths[file]);
    gbar2Fix = saved;
    if (!ok) return false;
    CIniFile check(paths[file]);
    if (check.Unread()) return false;
    for (const auto &f : fields) if (f.file() == file && !edit.chosen[f.id].empty() &&
        check.GetString(f.section(), f.key, "") != edit.chosen[f.id]) return false;
    return true;
}

// Only the ordinary menu can create, rename or remove a file. Leave an
// existing file where it is until the replacement has been read back. The
// two checksums in the private names identify a cut between the renames,
// even if the first destination was already folded in a previous program.
bool stageSmall(const char *path, const std::string &want) {
    const int fd = open(path, O_CREAT | O_WRONLY | O_EXCL, 0666);
    if (fd < 0) return false;
    FILE *f = fdopen(fd, "wb");
    if (!f) { close(fd); remove(path); return false; }
    bool ok = fwrite(want.data(), 1, want.size(), f) == want.size() && !ferror(f) && !fflush(f);
    if (ok) { firmFile(f, path); ok = !fsync(fd); }
    if (fclose(f)) ok = false;
    bool exists;
    std::string actual;
    if (ok && smallFile(path, actual, exists) && exists && actual == want) return true;
    remove(path);  // created exclusively by this call
    return false;
}

bool sideWrite(File file, uint32_t original, const std::string &want) {
    const char *path = paths[file];
    char prev[100], next[100];
    snprintf(prev, sizeof prev, "%s.page-%08lx-%08lx.old", path,
             (unsigned long)original, (unsigned long)sum(want));
    std::string current, saved, staged;
    bool exists, backup, ready;
    if (!smallFile(path, current, exists) || !smallFile(prev, saved, backup)) return false;
    if (backup && sum(saved) != original) return false;  // not our previous contents
    if (exists && current == want && !want.empty()) return !backup || !remove(prev);
    if ((!backup || exists) && sum(current) != original) return true;  // newer menu
    if (want.empty()) {
        if (exists && remove(path)) return false;
        return smallFile(path, current, exists) && !exists;
    }
    // Do not overwrite a partial staging file or an unrelated file at this
    // name. A cut during staging is harmless. No original was moved yet.
    for (unsigned i = 0; ; ++i) {
        if (i == 8) return false;
        snprintf(next, sizeof next, "%s.page-%08lx-%08lx.%u", path,
                 (unsigned long)original, (unsigned long)sum(want), i);
        if (!smallFile(next, staged, ready)) return false;
        if (!ready || staged == want) break;
    }
    if (!ready && !stageSmall(next, want)) return false;
    if (exists) {
        if (backup || rename(path, prev)) return false;
        backup = true;
    }
    if (rename(next, path)) {
        if (backup && smallFile(path, current, exists) && !exists) rename(prev, path);
        return false;
    }
    if (!smallFile(path, current, exists) || !exists || current != want) return false;
    return !backup || !remove(prev);
}

bool writeOther(const Changes &edit, File file) {
    const uint32_t original = edit.origin[file];
    if (file == Lut) {
        const auto &name = edit.chosen[FilterName];
        if (name != "Default") {
            struct stat st;
            if (stat(("sd:/_nds/colorLut/" + name + ".lut").c_str(), &st) || st.st_size != 65536) {
                std::string value;
                return sidecar(file, value) && sum(value) != original;
            }
        }
        return sideWrite(file, original, name == "Default" ? "" : name);
    }
    if (edit.chosen[HiyaSwitch] == "0") return sideWrite(file, original, "");
    // The switch controls two files. Recheck the INI independently before
    // turning it on. If interrupted after its save, 1 is already in place.
    #include "settings/autoboot.h"
    const std::string want(reinterpret_cast<const char *>(autoboot_bin), autoboot_bin_len);
    std::string value;
    if (!sidecar(file, value)) return false;
    if (!value.empty() && sum(value) != original && value != want) return true;
    const char *path = paths[HiyaConfig];
    CIniFile hiya(path);
    if (hiya.Unread()) return false;
    const bool matches = base(hiya) == edit.origin[HiyaConfig];
    if (hiya.GetInt("HIYA-CFW", "TITLE_AUTOBOOT", 0) != 1) {
        if (!matches) return true;
        hiya.SetInt("HIYA-CFW", "TITLE_AUTOBOOT", 1);
        if (!hiya.SaveIniFile(path)) return false;
        CIniFile check(path);
        if (check.Unread() || check.GetInt("HIYA-CFW","TITLE_AUTOBOOT",0) != 1) return false;
    }
    return sideWrite(file, original, want);
}

bool retire(const Journal &log) {
    if (log.pieces.empty()) return true;
    std::unique_ptr<FILE,decltype(&fclose)> file(fopen(HGS_STORE_FILE, "r+b"), fclose);
    if (!file) return false;
    setvbuf(file.get(), nullptr, _IONBF, 0);
    // Oldest commit first, each head before its tail. A loss of power during
    // cleanup must never expose an older choice as the newest committed one.
    for (auto &p : log.pieces) {
        uint8_t pair[1024];
        const long offset = p.slot * 1024;
        if (fseek(file.get(),offset,SEEK_SET) || fread(pair,1,sizeof pair,file.get()) != sizeof pair) return false;
        Journal now;
        if (!now.see(p.slot, pair) || now.pieces.size() != 1) return false;
        const auto &actual = now.pieces[0];
        if (actual.serial != p.serial || actual.check != p.check || actual.part != p.part ||
            actual.count != p.count || actual.bytes != p.bytes) return false;
        // Only the first sector is ours. Leave the partner untouched even
        // after checking it was empty and verify the retirement on the card.
        memset(pair, 0, HGS_RECORD_SIZE);
        if (fseek(file.get(),offset,SEEK_SET) || fwrite(pair,1,HGS_RECORD_SIZE,file.get()) != HGS_RECORD_SIZE ||
            fflush(file.get()) || fsync(fileno(file.get())) || fseek(file.get(),offset,SEEK_SET) ||
            fread(pair,1,HGS_RECORD_SIZE,file.get()) != HGS_RECORD_SIZE ||
            pair[0] || memcmp(pair,pair + 1,HGS_RECORD_SIZE-1)) return false;
    }
    return true;
}
#endif
}

bool overlay(CIniFile &ini, const std::string &path) {
    if (raw) return false;
    for (auto file : {Settings, Bootstrap, Runner}) {
        if (path != paths[file] && !(file == Runner && path == GBARUNNER2_INI)) continue;
#ifdef HOME_GUEST
        if (!ini.Unread()) readSet.witness(file, base(ini));
#endif
        return active && apply(*active, ini, file);
    }
    return false;
}

bool begin() {
    reader() = overlay;
    WithoutOverlay off;
    active.reset();
#ifdef HOME_GUEST
    readSet = {};
#endif
    Journal j;
    if (!scan(j)) return false;
    if (j.current.empty()) {
#ifndef HOME_GUEST
        return retire(j);
#else
        readSet.note(j);
        return true;
#endif
    }
    active.reset(new (std::nothrow) Changes);
    if (!active || !active->decode(j.current)) { active.reset(); return false; }
#ifdef HOME_GUEST
    for (auto file : {Lut, Autoboot}) if (active->has(file)) {
        std::string value;
        if (!sidecar(file, value)) { active.reset(); return false; }
        active->against(file, sum(value));
    }
    readSet.note(j);
#else
    for (auto file : {Settings, Bootstrap, Runner, Lut, Autoboot}) if (active->has(file)) {
        if (!(file <= Runner ? writeIni(*active, file) : writeOther(*active, file))) return false;
        for (const auto &f : fields) if (f.file() == file && !strcmp(f.key, "UPDATES") && !active->chosen[f.id].empty()) updatesAsked();
    }
    active.reset();
    return retire(j);
#endif
    return true;
}

#ifdef HOME_GUEST
const char *filter() {
    if (!active || !active->has(Lut)) return nullptr;
    return active->chosen[FilterName] == "Default" ? "" : active->chosen[FilterName].c_str();
}
bool autoboot(bool onCard) {
    return active && active->has(Autoboot) ? active->chosen[HiyaSwitch] == "1" : onCard;
}

void extras(std::string &filterName, bool &hiya) {
    filterName = "Default";
    hiya = false;
    readSet.seen &= ~(1u << HiyaConfig);
    CIniFile config(paths[HiyaConfig]);
    if (!config.Unread()) readSet.witness(HiyaConfig, base(config));
    for (auto file : {Lut, Autoboot}) {
        readSet.seen &= ~(1u << file);
        std::string value;
        if (!sidecar(file, value)) continue;
        const auto crc = sum(value);
        readSet.witness(file, crc);
        if (active) active->against(file, crc);
        if (file == Lut) {
            const char *name = filter();
            if (name) { if (*name) filterName = name; }
            else if (!value.empty()) filterName = value;
        } else hiya = autoboot(!value.empty());
    }
}

bool unconfirmed() { return readSet.retry || readSet.observed; }

bool save(const std::string *before, const std::string *after, unsigned unread) {
    if (!unconfirmed() && std::equal(before, before + Count, after)) return true;
    WithoutOverlay off;
    Journal j;
    if (!readSet.ready || !scan(j)) return false;
    // Retry after a lost acknowledgement and a failed first verification.
    // An unrelated commit must never be accepted as our own, even when its
    // sequence number is exactly the one we expected.
    const bool found = readSet.retry && readSet.retry->serial == j.committed &&
                       readSet.retry->bytes == j.current;
    if (!found && (readSet.serial != j.committed || readSet.check != sum(j.current))) return false;
    if (found) {
        readSet.observed = std::move(readSet.retry);
        readSet.note(j);
    } else readSet.retry.reset();
    if (readSet.observed) before = readSet.observed->selected.data();
    std::unique_ptr<Changes> edit(new (std::nothrow) Changes);
    if (!edit || !edit->decode(j.current)) return false;
    for (auto file : {Settings, Bootstrap, Runner, Lut, Autoboot}) {
        bool changed = readSet.observed && edit->has(file);
        for (const auto &f : fields) if (f.file() == file && before[f.id] != after[f.id]) changed = true;
        if (!changed) continue;
        if (unread & (1u << file)) return false;
        uint32_t original;
        if (file <= Runner) {
            CIniFile ini(paths[file]);
            if (ini.Unread()) return false;
            original = base(ini);
        } else {
            std::string value;
            if (!sidecar(file, value)) return false;
            original = sum(value);
        }
        if (!readSet.agrees(file, original)) return false;
        edit->against(file, original);
        if (file == Autoboot && after[HiyaSwitch] == "1") {
            CIniFile config(paths[HiyaConfig]);
            if (config.Unread() || !readSet.agrees(HiyaConfig, base(config))) return false;
            edit->origin[HiyaConfig] = readSet.at[HiyaConfig];
        }
    }
    for (const auto &f : fields) if (before[f.id] != after[f.id]) {
        if (!Changes::valid(f, after[f.id])) return false;
        edit->chosen[f.id] = after[f.id];
    }
    if (std::equal(before, before + Count, after)) {
        readSet.note(j);
        readSet.observed.reset();
        active = std::move(edit);
        return true;
    }
    std::unique_ptr<Attempt> attempt(new (std::nothrow) Attempt);
    if (!attempt) return false;
    attempt->bytes = edit->encode();
    attempt->serial = j.last + 1;
    std::copy_n(after, Count, attempt->selected.begin());
    const bool written = j.append(attempt->bytes, [](unsigned slot, uint8_t *record) {
        // The ARM7 validates the pair, mapping and generation, waits until
        // ready and reads the entire sector back before returning OK.
#if defined(NAV_TEST_FAULT) && NAV_TEST_FAULT == 10
        return false;       // test images only (navTestFault.h): the card refuses it
#endif
        return hgSettingsRecord(HGS_SD_COMMIT, slot, record) == HGA_SD_OK;
    });
    // An uncertain reply may have followed a successful write. Accept it
    // only if the card now returns this complete, newly committed snapshot.
    Journal check;
    if (!written && !hgSdBusy()) return false;
    if (!scan(check)) {
        readSet.retry = std::move(attempt);
        return false;
    }
    if (check.committed != attempt->serial || check.current != attempt->bytes) return false;
    readSet.note(check);
    readSet.retry.reset();
    readSet.observed.reset();
    active = std::move(edit);
    return true;
}
#endif
}
