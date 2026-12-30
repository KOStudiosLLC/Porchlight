// Inject one failed update-mode open. A pulled card then refuses the next write.
// FatFs still has the old file. Opening in truncate mode would lose it first.
#include "card.h"
#include "common/inifile.h"
static const char *const settings = "sd:/_nds/TWiLightMenu/settings.ini";
static const char *const journal = "sd:/_nds/TWiLightMenu/ini-save.jnl";
static const char *stopAt;
static int cause;
static unsigned truncated;
static int missedReads;
static FILE *updateOpen(const char *path, const char *mode) {
    if (missedReads && !strcmp(path, journal) && !strcmp(mode, "rb")) {
        --missedReads;
        errno = EIO;
        return nullptr;
    }
    if (stopAt && !strcmp(path, stopAt)) {
        if (!strcmp(mode, "r+b") && cause) {
            errno = std::abs(cause);
            if (cause > 0) cause = 0;
            return nullptr;
        }
        if (mode[0] == 'w') {
            ++truncated;
            FILE *f = ff_fopen(path, mode);
            if (f) {
                // The directory entry can reach the card before the first data.
                const int a = ff_getAttr(path);
                require(a >= 0 && ff_setAttr(path, a) == 0, "flush directory change");
                refuse = true;
            }
            return f;
        }
    }
    return ff_fopen(path, mode);
}

#include "fat_cut_on.h"
#undef fopen
#define fopen updateOpen
#include "common/inifile.cpp"
#include "fat_cut_off.h"

static void startCard() {
    resetCard();
    stopAt = nullptr;
    cause = truncated = 0;
    missedReads = 0;
    iniCopySeen[0] = iniCopySeen[1] = false;
}
int main(int argc, char **argv) {
    blankCard();
    require(f_mkdir("/_nds") == FR_OK && f_mkdir("/_nds/TWiLightMenu") == FR_OK, "create settings folder");
    const std::string old = "[SRLOADER]\r\nTHEME = 3\r\nROM_FOLDER = sd:/roms/\r\n";
    put(local(settings), old);
    put("/other.sav", "progress");
    settle();
    for (int error : {EIO, EROFS, EACCES, ENOENT}) {
        startCard();
        CIniFile ini(settings);
        ini.SetInt("SRLOADER", "THEME", 4);
        stopAt = settings;
        cause = error;
        const bool saved = ini.SaveIniFile(settings);
        refuse = false;
        mount();
        std::printf("errno %d, truncate opens %u, bytes before %zu after %zu\n",
                    error, truncated, old.size(), slurp(local(settings)).size());
        check(!cause && !saved && !truncated && slurp(local(settings)) == old,
              "failed update open leaves settings intact, errno " + std::to_string(error));
        stopAt = nullptr;
        check(ini.SaveIniFileModified(settings) && CIniFile(settings).GetInt("SRLOADER", "THEME", -1) == 4,
              "a retry saves the change");
    }
    startCard();
    const std::string spare(512, 0);
    put(local(journal), spare);
    CIniFile withSpare(settings);
    withSpare.SetInt("SRLOADER", "THEME", 4);
    stopAt = journal;
    cause = EIO;
    const bool copied = withSpare.SaveIniFile(settings);
    refuse = false;
    mount();
    check(!copied && !truncated && slurp(local(journal)) == spare && slurp(local(settings)) == old,
          "a failed open of the recovery copy is not a new copy");
    startCard();
    require(f_chmod(local(settings), AM_RDO, AM_RDO) == FR_OK, "make settings read-only");
    CIniFile locked(settings);
    locked.SetInt("SRLOADER", "THEME", 1);
    check(!locked.SaveIniFile(settings) && slurp(local(settings)) == old, "read-only settings stay intact");
    startCard();
    require(f_mkdir("/dir.ini") == FR_OK, "create directory fixture");
    CIniFile dir("sd:/dir.ini");
    dir.SetInt("A", "B", 1);
    check(dir.Unread() && !dir.SaveIniFile("sd:/dir.ini") && folder("/dir.ini"), "a directory is never a new INI");
    startCard();
    CIniFile fresh("sd:/fresh.ini");
    fresh.SetInt("A", "B", 1);
    check(fresh.SaveIniFile("sd:/fresh.ini") && slurp("/fresh.ini") == "[A]\r\nB = 1\r\n", "genuinely absent file created");
    // The earlier save is interrupted *after* its complete recovery copy was closed.
    // A second program can read the card but cannot yet repair that one file.
    for (int error : {EIO, ENOENT, EACCES}) {
        startCard();
        std::vector<std::string> recovered = {"[SRLOADER]", "THEME = 11", "ROM_FOLDER = sd:/games/"};
        require(keepIniCopy(0, settings, recovered), "prepare genuine recovery record");
        const std::string record = slurp(local(journal));
        put(local(settings), "[SRLOADER]\r\nTHEME = 1");
        put("/times.ini", "[stats]\r\nstarts = 6\r\n");
        stopAt = settings;
        cause = -error;
        CIniFile other("sd:/times.ini");
        check(other.GetInt("stats", "starts", -1) == 6, "other preferences still readable");
        CIniFile partial(settings);
        check(partial.Unread(), "no editing the interrupted file before repair");
        other.SetInt("stats", "starts", 7);
        const bool saved = other.SaveIniFile("sd:/times.ini");
        check(!saved && slurp(local(journal)) == record && slurp("/times.ini") == "[stats]\r\nstarts = 6\r\n",
              "a different save cannot replace pending recovery, errno " + std::to_string(error));
        stopAt = nullptr;
        check(other.SaveIniFileModified("sd:/times.ini"), "retry after card access returns");
        CIniFile repaired(settings);
        check(!repaired.Unread() && repaired.GetInt("SRLOADER", "THEME", 0) == 11 &&
              repaired.GetString("SRLOADER", "ROM_FOLDER", "") == "sd:/games/" &&
              slurp("/times.ini") == "[stats]\r\nstarts = 7\r\n", "both changes recovered");
    }
    for (int blocked : {1, 2, 10}) {
        startCard();
        std::vector<std::string> newer = {"[SRLOADER]", "THEME = 11", "ROM_FOLDER = sd:/games/"};
        require(keepIniCopy(0, settings, newer), "a full recovery copy before a read failure");
        put(local(settings), "[SRLOADER]\r\nTHEME = 1");
        missedReads = blocked;
        CIniFile view(settings);
        missedReads = 0; // card back before a different setting is changed
        const bool complete = !view.Unread() && view.GetInt("SRLOADER", "THEME", -1) == 11;
        view.SetInt("SRLOADER", "VOLUME", 4);
        const bool updated = view.SaveIniFileModified(settings);
        mount();
        iniCopySeen[0] = false;
        CIniFile again(settings);
        check((blocked < 3 ? complete && updated : !updated) &&
              again.GetInt("SRLOADER", "THEME", -1) == 11 &&
              again.GetString("SRLOADER", "ROM_FOLDER", "") == "sd:/games/" &&
              again.GetInt("SRLOADER", "VOLUME", -1) == (updated ? 4 : -1) &&
              slurp("/other.sav") == "progress",
              "failed recovery reads cannot let a stale view undo repair " + std::to_string(blocked));
    }
    if (failures) return 1;
    return samples(argc, argv, "settings", [](auto &rng, unsigned i) {
        startCard();
        const std::string eol = i % 3 == 0 ? "\n" : i % 3 == 1 ? "\r\n" : "\r";
        const std::string label = std::string(i % 2 ? "ゲーム" : "معرّف") + std::to_string(rng());
        const std::string bom = i % 2 ? "\xEF\xBB\xBF" : "";
        const int value = rng() % 12;
        const std::string source = bom + "; before" + eol + "[app]" + eol +
            "theme=" + std::to_string(value) + eol + "title = " + label + (i % 4 ? eol : "");
        put("/prefs.ini", source);
        CIniFile ini("sd:/prefs.ini");
        require(!ini.Unread() && ini.GetInt("app", "theme", -1) == value &&
                ini.GetString("app", "title", "") == label, "legacy input");
        ini.SetInt("app", "theme", 19);
        require(ini.SaveIniFile("sd:/prefs.ini"), "write change");
        mount();
        CIniFile back("sd:/prefs.ini");
        require(back.GetInt("app", "theme", -1) == 19 && back.GetString("app", "title", "") == label &&
                slurp("/other.sav") == "progress", "round trip and other save");
    });
}
