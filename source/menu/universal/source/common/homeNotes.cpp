#include "common/homeNotes.h"
#include "common/homeSettingsStoreFormat.h"
#include "common/homeSettingsRecord.h"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <unistd.h>
#ifdef HOME_GUEST
#include "homeGuestRuntime.h"
#include "homeGuestAbi.h"
#endif

namespace {
// The games' settings fill the store from its first place on, notes from its last one down: four places are read, and the
// next four only when none of those is free.
constexpr unsigned Group = 4, Groups = 4;
constexpr unsigned First = HGS_STORE_SLOTS - Group * Groups;

// The loader lets a value pass only within its field's range (hgsValueInRange): the number is spelt in twelves, in the
// fields of the twelve keys, and the values lie where they fit.
constexpr unsigned Digits = 17, DigitCount = 8, TurnDigits = 25, TurnCount = 4;
constexpr unsigned FieldGone = 0, FieldCase = 0, FieldBrowse = 2, FieldStart = 5, FieldSfx = 6, FieldPreview = 7;
constexpr uint32_t NumberEnd = 429981696;            // 12 to the 8th
constexpr uint32_t TurnEnd = 20736;                  // 12 to the 4th: a count is kept without what lies above it

struct Note { unsigned slot; int bank; uint32_t generation, number; std::string key; int32_t value[8]; uint32_t turn; };
std::vector<Note> notes;
int freeSlot = -1;
bool known = false;
uint32_t highest = 0;                                // of the notes and of what the files have seen

alignas(32) uint8_t record[HGS_RECORD_SIZE];

// No name on the card has a stroke or a question mark, no game's record a key that begins with a stroke.
const char PreferencesKey[] = "|preferences";
bool pathOf(const std::string &key, const char *kind, std::string &path) {
    const size_t n = strlen(kind);
    if (key.compare(0, n, kind)) return false;
    path = key.substr(n);
    std::replace(path.begin(), path.end(), '|', '/');
    std::replace(path.begin(), path.end(), '?', ':');
    return true;
}
const char *const FolderKind[2] = {"|folder0|", "|folder1|"};
const char GoneKind[] = "|gone|", ClosedKind[] = "|closed|";

std::string shutKey(unsigned place, uint32_t turn, uint32_t left) {
    char key[40]; snprintf(key, sizeof key, "|shut|%u|%lx|%lx", place, (unsigned long)turn, (unsigned long)left);
    return key;
}

void take(unsigned slot, const uint8_t *pair) {
    const int bank = hgsRecordChoose(pair, pair + HGS_RECORD_SIZE);
    if (bank == -1) { freeSlot = std::max(freeSlot, int(slot)); return; }
    if (bank < 0) return;                            // two copies that disagree: nobody's place
    const uint8_t *const r = pair + bank * HGS_RECORD_SIZE;
    const char *const key = reinterpret_cast<const char *>(r + HGS_OFF_KEY);
    if (*key != '|') return;                         // a game's own settings
    Note note = {slot, bank, hgsRecordGeneration(r), 0, key, {}, 0};
    for (unsigned i = DigitCount; i--;) note.number = note.number * 12 + hgsRecordValue(r, Digits + i);
    for (unsigned i = TurnCount; i--;) note.turn = note.turn * 12 + hgsRecordValue(r, TurnDigits + i);
    for (unsigned i = 0; i < 8; ++i) note.value[i] = hgsRecordValue(r, i);
    highest = std::max(highest, note.number);
    notes.push_back(std::move(note));
}

bool read() {
    if (known) return true;
    notes.clear(); freeSlot = -1;
#ifndef HOME_GUEST
    FILE *const file = fopen(HGS_STORE_FILE, "rb");
    if (!file) return known = errno == ENOENT;       // an older installation: no store, no notes
    setvbuf(file, nullptr, _IONBF, 0);
    std::unique_ptr<uint8_t[]> room(new (std::nothrow) uint8_t[Group * 2 * HGS_RECORD_SIZE]);
#endif
    bool ok = true;
    for (unsigned g = Groups; ok && g-- && freeSlot < 0;) {
        const unsigned slot = First + g * Group;
#ifdef HOME_GUEST
        const uint8_t *const batch = hgSettingsRead(slot * 2, Group * 2);
#else
        const bool got = room && !fseek(file, slot * 2 * HGS_RECORD_SIZE, SEEK_SET) &&
            fread(room.get(), HGS_RECORD_SIZE, Group * 2, file) == Group * 2;
        const uint8_t *const batch = got ? room.get() : nullptr;
#endif
        if (!batch) { ok = false; break; }
        for (unsigned i = Group; i--;) take(slot + i, batch + i * 2 * HGS_RECORD_SIZE);
    }
#ifndef HOME_GUEST
    fclose(file);
#endif
    if (!ok) notes.clear();
    std::sort(notes.begin(), notes.end(), [](const Note &a, const Note &b) { return a.number < b.number; });
    return known = ok;
}

#ifdef HOME_GUEST
std::string keyOf(const char *kind, std::string path) {
    std::replace(path.begin(), path.end(), '/', '|');
    std::replace(path.begin(), path.end(), ':', '?');
    return kind + path;
}

bool write(const std::string &key, const int32_t (&value)[8], uint32_t mask, uint32_t turn = 0) {
    if (!HomeNotes::can() || key.size() >= HGS_KEY_FIELD_LEN || highest + 1 >= NumberEnd) return false;
    auto note = std::find_if(notes.begin(), notes.end(), [&](const Note &n) { return n.key == key; });
    const bool there = note != notes.end();
    if (!there && freeSlot < 0) return false;
    const unsigned slot = there ? note->slot : freeSlot;
    const uint32_t generation = there ? note->generation + 1 : 1, number = highest + 1;
    int32_t values[HGS_NUM_VALUES] = {};
    for (unsigned i = 0; i < 8; ++i) if (mask & (1u << i)) values[i] = value[i];
    uint32_t rest = number;
    for (unsigned i = 0; i < DigitCount; ++i, rest /= 12) { values[Digits + i] = rest % 12; mask |= 1u << (Digits + i); }
    for (unsigned i = 0; turn && i < TurnCount; ++i, turn /= 12) { values[TurnDigits + i] = turn % 12; mask |= 1u << (TurnDigits + i); }
    const bool ok = hgsRecordBuild(record, key.c_str(), generation, mask, values) &&
        hgSettingsRecord(HGS_SD_COMMIT, slot, record) == HGA_SD_OK;
    known = false;                                   // what lies there now is read again before the next one
    return ok;
}
#endif
}

uint32_t HomeNotes::overSettings(uint32_t seen, std::string (&folder)[2], int &preview, int &sfx) {
    read();
    uint32_t now = seen;
    for (const Note &n : notes) {
        if (n.number <= seen) continue;
        now = n.number;
        for (int d = 0; d < 2; ++d) pathOf(n.key, FolderKind[d], folder[d]);
        if (n.key == PreferencesKey) { preview = n.value[FieldPreview]; sfx = n.value[FieldSfx]; }
    }
    highest = std::max(highest, now);
    return now;
}

uint32_t HomeNotes::overLibrary(uint32_t seen, int &start, int &caseArt, int &browseAll, std::vector<std::string> &gone) {
    read();
    uint32_t now = seen;
    std::string path;
    for (const Note &n : notes) {
        if (n.number <= seen) continue;
        now = n.number;
        if (n.key == PreferencesKey) { start = n.value[FieldStart]; caseArt = n.value[FieldCase]; browseAll = n.value[FieldBrowse]; }
        else if (n.value[FieldGone] && pathOf(n.key, GoneKind, path)) gone.push_back(path);
    }
    highest = std::max(highest, now);
    return now;
}

void HomeNotes::closedOnes(uint32_t seen, uint32_t before, std::vector<HomeStarted::Visit> &played) {
    read();
    std::string path;
    for (const Note &n : notes) if (n.number > seen && pathOf(n.key, ClosedKind, path)) played.push_back({before + (n.turn + TurnEnd - before % TurnEnd) % TurnEnd, path});
}

bool HomeNotes::shutPlace(unsigned place, uint32_t turn, uint32_t left) {
    if (!read() || notes.empty()) return false;
    const std::string key = shutKey(place, turn, left);
    return std::any_of(notes.begin(), notes.end(), [&](const Note &n) { return n.key == key; });
}

#ifdef HOME_GUEST
// Only the order in a row: it leaves six places of the sixteen to what somebody chose.
bool HomeNotes::keepPlayed(const std::string &path, uint32_t turn) {
    if (!can()) return false;
    const std::string key = keyOf(ClosedKind, path);
    if (std::count_if(notes.begin(), notes.end(), [&](const Note &n) { return !n.key.compare(0, strlen(ClosedKind), ClosedKind) && n.key != key; }) >= 10) return false;
    return write(key, {}, 1, turn % TurnEnd);
}
bool HomeNotes::keepShut(unsigned place, uint32_t turn, uint32_t left) { return write(shutKey(place, turn, left), {}, 1); }
bool HomeNotes::can() { return read(); }

bool HomeNotes::keep(const Preferences &p) {
    int32_t v[8] = {};
    v[FieldCase] = p.caseArt; v[FieldBrowse] = p.browseAll; v[FieldStart] = p.start; v[FieldSfx] = p.sfx; v[FieldPreview] = p.preview;
    return write(PreferencesKey, v, 1u << FieldCase | 1u << FieldBrowse | 1u << FieldStart | 1u << FieldSfx | 1u << FieldPreview);
}
bool HomeNotes::keepFolder(int device, const std::string &path) {
    return write(keyOf(FolderKind[device != 0], path), {}, 1);
}
bool HomeNotes::keepGone(const std::string &path) { return write(keyOf(GoneKind, path), {1}, 1u << FieldGone); }
void HomeNotes::playedAgain(const std::string &path) {
    if (!can()) return;
    const std::string key = keyOf(GoneKind, path);
    for (const Note &n : notes) if (n.key == key && n.value[FieldGone]) { write(key, {}, 1u << FieldGone); return; }
}
#else
bool HomeNotes::waiting() { return read() && !notes.empty(); }

void HomeNotes::empty(uint32_t settingsSeen, uint32_t librarySeen) {
    if (!waiting()) return;
    const uint32_t seen = std::min(settingsSeen, librarySeen);
    if (notes.back().number > seen) return;
    FILE *const file = fopen(HGS_STORE_FILE, "r+b");
    if (!file) return;
    setvbuf(file, nullptr, _IONBF, 0);
    std::unique_ptr<uint8_t[]> none(new (std::nothrow) uint8_t[2 * HGS_RECORD_SIZE]());
    // The lowest place first: what is left when the power goes is found again from the top.
    std::sort(notes.begin(), notes.end(), [](const Note &a, const Note &b) { return a.slot < b.slot; });
    bool ok = none != nullptr;
    for (const Note &n : notes)
        ok = ok && !fseek(file, n.slot * 2 * HGS_RECORD_SIZE, SEEK_SET) && fwrite(none.get(), HGS_RECORD_SIZE, 2, file) == 2;
    if (ok) { fflush(file); fsync(fileno(file)); }
    fclose(file);
    notes.clear();                                   // one that is left is found at the next start, and counts no more
}
#endif
