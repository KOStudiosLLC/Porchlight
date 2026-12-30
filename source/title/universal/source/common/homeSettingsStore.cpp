#include "common/homeSettingsStore.h"
#include "common/homeSettingsStoreFormat.h"
#include "common/homeSettingsRecord.h"
#include "common/inifile.h"
#include <cstdio>
#include <cerrno>
#include <cstring>
#include <memory>
#include <new>
#include <sys/stat.h>
#include <unistd.h>
#ifdef HOME_GUEST
#include "homeGuestRuntime.h"
#include "homeGuestAbi.h"
#endif

namespace {
const char *const keys[29] = {
    "DIRECT_BOOT", "DSI_MODE", "PHAT_COLORS", "LANGUAGE", "REGION", "SAVE_NUMBER", "RAM_DISK",
    "BOOST_CPU", "BOOST_VRAM", "CARD_READ_DMA", "ASYNC_CARD_READ", "BOOTSTRAP_FILE", "WIDESCREEN",
    "DSIWARE_BOOTER", "USE_BOOTSTRAP", "FC_GAME_LOADER", "SAVE_RELOCATION",
    "REMAPPED_KEY_A", "REMAPPED_KEY_B", "REMAPPED_KEY_SELECT", "REMAPPED_KEY_START",
    "REMAPPED_KEY_RIGHT", "REMAPPED_KEY_LEFT", "REMAPPED_KEY_UP", "REMAPPED_KEY_DOWN",
    "REMAPPED_KEY_R", "REMAPPED_KEY_L", "REMAPPED_KEY_X", "REMAPPED_KEY_Y"
};
const char *error = "";
// The records being looked at: two kilobytes that must not lie on the menu's
// stack. That stack is 13.8 KB in all, the options sheet opens deep inside it,
// and its Back writes a file from there: with these on the stack the write ran
// into the interrupt table below. One lookup at a time uses them.
struct Work { uint8_t pair[2][512], record[512], check[512]; };
alignas(32) Work work;
bool keyFor(const std::string &path, std::string &key) {
    const std::string prefix = "sd:/_nds/TWiLightMenu/gamesettings/";
    if (path.compare(0, prefix.size(), prefix) || path.size() < prefix.size() + 5 ||
        path.compare(path.size() - 4, 4, ".ini")) return false;
    key = path.substr(prefix.size(), path.size() - prefix.size() - 4);
    return true;
}
struct Store {
    bool missing = false;
#ifndef HOME_GUEST
    FILE *file = nullptr;
    uint32_t written = 0;          // the file's own time: what a remembered place holds for
    std::unique_ptr<uint8_t[]> batch;
    ~Store() { if (file) fclose(file); }
#endif
    bool open(bool writing) {
#ifdef HOME_GUEST
        (void)writing;
        const auto *b = hgBoot();
        return b && b->settingsRecords == HGS_STORE_SLOTS;
#else
        struct stat st;
        if (stat(HGS_STORE_FILE, &st)) { missing = errno == ENOENT; return false; }
        if (st.st_size != HGS_STORE_BYTES || !S_ISREG(st.st_mode)) return false;
        written = (uint32_t)st.st_mtime;
        file = fopen(HGS_STORE_FILE, writing ? "r+b" : "rb");
        if (file) setvbuf(file, nullptr, _IONBF, 0);
        return file != nullptr;
#endif
    }
    bool read(unsigned sector, uint8_t *record) {
#ifdef HOME_GUEST
        return hgSettingsRecord(HGS_SD_READ, sector, record) == HGA_SD_OK;
#else
        return sector < HGS_STORE_SECTORS && !fseek(file, sector * 512u, SEEK_SET) && fread(record, 1, 512, file) == 512;
#endif
    }
    // The session a remembered place belongs to; 0 = remember nothing.
    uint32_t session() const {
#ifdef HOME_GUEST
        const HomeGuestBoot *b = hgBoot();
        return b ? b->session : 0;
#else
        return written;
#endif
    }
    // HGS_SD_READ_MAX sectors at once, or null.
    const uint8_t *readBatch(unsigned sector) {
#ifdef HOME_GUEST
        return hgSettingsRead(sector, HGS_SD_READ_MAX);
#else
        if (!batch) batch.reset(new (std::nothrow) uint8_t[HGS_SD_READ_MAX * 512u]);
        const bool ok = batch && !fseek(file, sector * 512u, SEEK_SET) &&
            fread(batch.get(), 512, HGS_SD_READ_MAX, file) == HGS_SD_READ_MAX;
        return ok ? batch.get() : nullptr;
#endif
    }
    int commit(unsigned slot, unsigned bank, uint8_t *record) {
#ifdef HOME_GUEST
        (void)bank;
        return hgSettingsRecord(HGS_SD_COMMIT, slot, record);
#else
        if (fseek(file, (slot * 2u + bank) * 512u, SEEK_SET)) return 3;
        const bool wrote = fwrite(record, 1, 512, file) == 512;
        const bool flushed = fflush(file) == 0 && fsync(fileno(file)) == 0;
        if (!flushed || !read(slot * 2u + bank, work.check)) return HGS_SD_UNCERTAIN;
        return !memcmp(work.check, record, 512) ? 0 : (wrote ? HGS_SD_UNCERTAIN : 3);
#endif
    }
};
// The admitted Home session, or this run of the menu, is the store's sole
// writer. Remember only where the last complete lookup ended, never the record
// bytes. A missing-title result is reusable only in that same session and while
// its free pair is still free. Every hit rereads both banks from the card (Home:
// through ARM7; its commit independently checks key, generation, CRC, protected
// map and exact device readback). The menu's session is the file's own time: a
// file that anybody wrote is searched again. A game's start asks five times.
struct LookupHint {
    uint32_t session, slot, missing;
    char key[HGS_KEY_FIELD_LEN];
    uint32_t crc;
};
static LookupHint lookupHint;
static void forgetLookup() { lookupHint = {}; }
static bool lookupMatches(const Store &store, const std::string &key) {
    return store.session() && lookupHint.session == store.session() &&
        lookupHint.slot < HGS_STORE_SLOTS && lookupHint.missing <= 1 &&
        key.size() < sizeof(lookupHint.key) &&
        lookupHint.crc == hgsCrc32(reinterpret_cast<const uint8_t *>(&lookupHint), offsetof(LookupHint, crc)) &&
        !memcmp(lookupHint.key, key.c_str(), key.size() + 1);
}
static void rememberLookup(const Store &store, const std::string &key, unsigned slot, bool missing) {
    forgetLookup();
    if (!store.session() || slot >= HGS_STORE_SLOTS || key.size() >= sizeof(lookupHint.key)) return;
    lookupHint.session = store.session();
    lookupHint.slot = slot;
    lookupHint.missing = missing;
    memcpy(lookupHint.key, key.c_str(), key.size() + 1);
    lookupHint.crc = hgsCrc32(reinterpret_cast<const uint8_t *>(&lookupHint), offsetof(LookupHint, crc));
}
// Read the actual store, not a stale libfat page following an ARM7 commit.
// A damaged pair is not selected as a previous setting. An ambiguous pair
// fails loudly rather than choosing a value by slot order.
int find(Store &store, const std::string &key, uint8_t (&pair)[2][512], int &bank, int &freeSlot) {
    freeSlot = -1;
    if (lookupMatches(store, key)) {
        const unsigned slot = lookupHint.slot;
        if (!store.read(slot * 2, pair[0]) || !store.read(slot * 2 + 1, pair[1])) {
            forgetLookup();
            error = "Settings could not be read.\nCheck the card and try again."; return -2;
        }
        bank = hgsRecordChoose(pair[0], pair[1]);
        if (bank == -2) {
            forgetLookup();
            error = "Settings copies disagree.\nKeep the card for recovery."; return -2;
        }
        if (bank >= 0 && hgsRecordKeyEq(pair[bank], key.c_str())) {
            rememberLookup(store, key, slot, false);
            return slot;
        }
        if (bank < 0 && lookupHint.missing) {
            freeSlot = slot;
            return -1;
        }
        // The former match/free slot changed: discard the hint and search
        // the actual store, preserving the full lookup's failure behavior.
    }
    forgetLookup();
    const uint8_t *batch = nullptr;
    static_assert(HGS_SD_READ_MAX % 2 == 0 && HGS_STORE_SECTORS % HGS_SD_READ_MAX == 0,
                  "whole record pairs in each bounded batch");
    for (unsigned slot = 0; slot < HGS_STORE_SLOTS; ++slot) {
        const unsigned offset = (slot * 2) % HGS_SD_READ_MAX;
        if (!offset) batch = store.readBatch(slot * 2);
        // Do not consume any part of a failed batch. No IO is performed
        // while borrowed record bytes are examined; the pair is copied out.
        if (batch) memcpy(pair, batch + offset * 512u, sizeof(pair));
        if (!batch) {
            error = "Settings could not be read.\nCheck the card and try again."; return -2;
        }
        bank = hgsRecordChoose(pair[0], pair[1]);
        if (bank == -2) { error = "Settings copies disagree.\nKeep the card for recovery."; return -2; }
        if (bank < 0) { if (freeSlot < 0) freeSlot = slot; continue; }
        if (hgsRecordKeyEq(pair[bank], key.c_str())) {
            rememberLookup(store, key, slot, false);
            return slot;
        }
    }
    bank = -1;
    if (freeSlot >= 0) rememberLookup(store, key, static_cast<unsigned>(freeSlot), true);
    return -1;
}
}

bool homeSettingsOverlay(CIniFile &ini, const std::string &path) {
    std::string key;
    if (!keyFor(path, key)) return false;
    error = "";
    Store store;
    if (!store.open(false)) {
#ifndef HOME_GUEST
        if (!store.missing)
#endif
            error = "Settings storage could not be read.\nCheck the card and try again.";
        return false;
    }
    auto &pair = work.pair; int bank, freeSlot;
    if (find(store, key, pair, bank, freeSlot) < 0) return false;
    const uint32_t mask = hgsRecordMask(pair[bank]);
    for (unsigned i = 0; i < 29; ++i)
        if (mask & (1u << i)) ini.SetInt("GAMESETTINGS", keys[i], hgsRecordValue(pair[bank], i));
    return true;
}

int homeSettingsSave(CIniFile &ini, const std::string &path) {
    std::string key;
    if (!keyFor(path, key)) return -1;
    error = "";
    Store store;
    if (!store.open(true)) {
#ifdef HOME_GUEST
        error = "Settings storage is unavailable.\nReturn to the menu and launch again.";
        return 0;
#else
        if (store.missing) return -1; // ordinary menu on older installations
        error = "Settings storage could not be opened.\nCheck the card and try again.";
        return 0;
#endif
    }
    auto &pair = work.pair; auto &record = work.record; int bank, freeSlot;
    const int found = find(store, key, pair, bank, freeSlot);
    if (found == -2) return 0;
    if (found < 0 && freeSlot < 0) { error = "Settings storage is full.\nNo changes were saved."; return 0; }
    const unsigned slot = found < 0 ? freeSlot : found;
    const uint32_t generation = found < 0 ? 1 : hgsRecordGeneration(pair[bank]) + 1;
    uint32_t mask = 0; int32_t values[29] = {};
    for (unsigned i = 0; i < 29; ++i) if (ini.HasItem("GAMESETTINGS", keys[i])) {
        mask |= 1u << i; values[i] = ini.GetInt("GAMESETTINGS", keys[i], 0);
    }
    #ifndef HOME_GUEST
    if (!mask) return -1; // generic INI containing only unrelated keys
#endif
    if (!hgsRecordBuild(record, key.c_str(), generation, mask, values)) {
        error = "These settings are not valid.\nNo changes were saved."; return 0;
    }
    const int status = store.commit(slot, found < 0 ? 0 : 1 - bank, record);
    if (status) {
        error = status == HGS_SD_UNCERTAIN ? "Save could not be confirmed.\nReopen to check; old copy retained."
                                        : "Save failed; old settings retained.\nCheck the card and retry Back.";
        return 0;
    }
#ifdef HOME_GUEST
    rememberLookup(store, key, slot, false);
#else
    forgetLookup();   // the file has a new time now
#endif
    return 1;
}
const char *homeSettingsError() { return error; }
void homeSettingsAnew() { error = ""; }
void homeSettingsUnread() { error = "Settings could not be read.\nCheck the card and try again."; }
bool homeSettingsCanLeave() {
#ifdef HOME_GUEST
    if (!hgSdBusy()) return true;
    return hgSettingsRecord(HGS_SD_READ, 0, work.check) == HGA_SD_OK;
#else
    return true;
#endif
}
