// A card can refuse the change of length after taking the contents. A second
// open must not throw away the file before the first byte of the retry.
#include "card.h"
#include "common/inifile.h"

static const char *const path = "sd:/prefs.ini";
static FILE *target;
static int refused, attempts, truncations;
static bool pull;

static FILE *recordOpen(const char *name, const char *mode) {
    FILE *f = ff_fopen(name, mode);
    if (f && !strcmp(name, path) && (strchr(mode, '+') || mode[0] == 'w')) {
        target = f;
        ++attempts;
        if (mode[0] == 'w') ++truncations;
        if (pull && attempts == 2) {
            // A directory write can reach the card ahead of any data write.
            const int attrs = ff_getAttr(name);
            require(attrs >= 0 && !ff_setAttr(name, attrs), "directory flush");
            refuse = true;
        }
    }
    return f;
}
static int resizeFile(FILE *f, long size) {
    if (target && f == target && refused > 0) {
        target = nullptr;
        --refused;
        errno = EIO;
        return -1;
    }
    return ff_truncate(f, size);
}
#include "fat_cut_on.h"
#undef fopen
#undef ftruncate
#define fopen recordOpen
#define ftruncate resizeFile
#include "common/inifile.cpp"
#include "fat_cut_off.h"

int main() {
    blankCard();
    require(f_mkdir("/_nds") == FR_OK && f_mkdir("/_nds/TWiLightMenu") == FR_OK, "settings folder");
    put("/other.sav", "untouched");
    settle();
    for (int mode = 0; mode != 3; ++mode) {
        resetCard();
        target = nullptr;
        attempts = truncations = 0;
        pull = mode == 1;
        refused = mode == 2 ? 2 : 1;
        iniCopySeen[0] = iniCopySeen[1] = false;
        const std::string old = pull ? "[a]\r\nb = 1\r\n" : "[a]\r\nb = 12345\r\n";
        const std::string want = "[a]\r\nb = 2\r\n";
        put(local(path), old);
        CIniFile ini(path);
        ini.SetInt("a", "b", 2);
        const bool saved = ini.SaveIniFile(path);
        refuse = false;
        require(handles.empty(), "all streams closed before remount");
        mount();
        const auto got = slurp(local(path));
        std::printf("resize refusal %d, removed %d, saved %d, opens %d, wb %d, original %zu, left %zu\n",
                    mode == 2 ? 2 : 1, pull, saved, attempts, truncations, old.size(), got.size());
        check(attempts == 2 && !truncations, "retry without clearing the existing file");
        check((pull ? got == old || got == want : !got.empty() && got != "(none)") &&
              slurp("/other.sav") == "untouched",
              "settings still present for older menus and neighbour intact");
        if (!mode) check(saved && got == want, "retry shortens the file after a single refusal");
        else check(!saved, "second refusal reported");
        pull = false;
        refused = 0;
        iniCopySeen[0] = false;
        CIniFile again(path);
        check(again.GetInt("a", "b", 0) == 2 && slurp(local(path)) == want,
              "a fresh program finishes a pending change");
    }
    return failures ? 1 : 0;
}
