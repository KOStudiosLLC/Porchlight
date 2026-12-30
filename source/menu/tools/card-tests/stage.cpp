// A launch has two steps: stage the program, then lend the saves. The program
// here is one sector of a repeated marker and is never run. No game data.
#include "card.h"
static bool showProgressIcon, showProgressBar;
static int progressBarLength, loans, copies;
static const char *const target = "/_nds/TWiLightMenu/tempDSiWare.dsi";
struct Settings { std::string dsiWareSrlPath = "fat:/source"; };
static Settings &ms() { static Settings s; return s; }
static int NDSHeader;
#include "fat_cut_on.h"
#include "common/saveFile.h"
#include "copyProgram.inc"
#include "fat_cut_off.h"
static SaveFile::Made lendDSiWareSaves(int) {
    ++loans;
    return SaveFile::Made::Whole;
}
static int outcome;
static int tryCopy(const char *from, const char *to) {
    ++copies;
    // Model a failed open or close separately from a full FAT volume.
    if (outcome == 1) return 1;
    const int result = fcopy(from, to);
    if (outcome == 2) return 1;
    return result;
}
#define fcopy tryCopy
static SaveFile::Made stage() {
#include "stage.inc"
    return lent;
}
#undef fcopy

int main() {
    blankCard();
    require(f_mkdir("/_nds") == FR_OK && f_mkdir("/_nds/TWiLightMenu") == FR_OK, "fixture directories");
    put("/other.sav", "unrelated");
    put("/progress.pub", "new save");
    settle();
    for (auto scenario : {"good", "open failed", "close failed", "full", "folder", "empty", "stale", "missing"}) {
        resetCard();
        std::string test = scenario;
        const std::string bytes(512,'p');
        if (test != "missing") put("/source", test == "empty" ? "" : bytes);
        if (test == "folder") require(f_mkdir(target) == FR_OK, "temporary directory");
        if (test == "stale") put(target, "last program");
        if (test == "full") {
            fill();
            DWORD left; FATFS *fs;
            require(f_getfree("", &left, &fs) == FR_OK && !left, "full card");
        }
        outcome = test == "open failed" || test == "missing" || test == "folder" ? 1 : test == "close failed" ? 2 : 0;
        copies = loans = 0;
        showProgressIcon = false;
        const auto got = stage();
        mount();
        bool ok = test == "good" ? got == SaveFile::Made::Whole && loans == 1 && slurp(target) == bytes :
                                    got != SaveFile::Made::Whole && !loans;
        if (test == "folder") ok &= folder(target) && !copies;
        if (test == "stale") ok &= slurp(target) == "last program" && !copies;
        if (test == "empty" || test == "missing") ok &= !copies;
        check(ok && !showProgressIcon && !showProgressBar, test + " copies=" + std::to_string(copies) +
              " loans=" + std::to_string(loans) + " temporary bytes=" + (slurp(target) == "(none)" ? "absent" : std::to_string(slurp(target).size())));
        require(slurp("/other.sav") == "unrelated" && slurp("/progress.pub") == "new save" && handles.empty(),
                "original saves and closed handles");
    }
    return failures != 0;
}
