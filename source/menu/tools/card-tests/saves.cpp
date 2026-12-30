#include <algorithm>
// An occupied name may be a folder, even when it ends in .sav, .new or .before.
#include "card.h"
#include "fat_cut_on.h"
#include "common/saveFile.h"
#include "fat_cut_off.h"

// Is there a file with just these bytes, under whatever name?
static bool onCard(const std::string &bytes) {
    FF_DIR d; FF_FILINFO i; bool found = false;
    require(f_opendir(&d, "/") == FR_OK, "read the folder");
    while (f_readdir(&d, &i) == FR_OK && *i.fname) if (!(i.fattrib & AM_DIR)) found |= slurp(std::string("/") + i.fname) == bytes;
    f_closedir(&d);
    return found;
}

int main(int argc, char **argv) {
    using namespace SaveFile;
    blankCard();
    for (const auto *suffix : {".new", ".before", ".bak", ""}) {
        for (bool empty : {true, false}) {
            resetCard();
            const bool loan = !strcmp(suffix, ".bak");
            const std::string name = std::string(loan ? "/from" : "/to") + suffix;
            require(f_mkdir(name.c_str()) == FR_OK, "create save-like folder");
            if (!empty) put(name + "/note", "keep");
            put("/from", "new progress");
            if (*suffix) put("/to", "older");
            if (!*suffix) {
                check(!away("/to"), "do not remove a directory in cleanup");
            } else if (loan) {
                bringHome("/from", "/to");
                check(slurp("/to") == "new progress" || slurp("/from") == "new progress",
                      "the loan remains available");
            } else {
                const auto r = copy("/from", "/to");
                check(r != Made::Whole && slurp("/to") == "older", "decline occupied " + name);
            }
            check(folder(name) && (empty || slurp(name + "/note") == "keep"),
                  "unchanged " + name + (empty ? " empty" : " with contents"));
            check(slurp("/from") == "new progress", "source kept");
        }
    }
    for (const auto *path : {"/to", "/to.new", "/to.before", "/from", "/from.bak"}) {
        resetCard();
        put("/from", "source");
        put("/to", "target");
        put(path, "locked");                  // a read-only file may step aside, whole; what it holds stays on the card
        require(f_chmod(path, AM_RDO, AM_RDO) == FR_OK, "set read-only");
        if (!strcmp(path, "/from") || !strcmp(path, "/from.bak")) bringHome("/from", "/to");
        else copy("/from", "/to");
        mount();
        check(onCard("locked"), std::string("what is in it is still there: read-only ") + path);
        check(!folder("/to") && onCard("source") == (strcmp(path, "/from") != 0), "and so is the progress");
    }
    resetCard();
    put("/odd.pub", "locked");
    require(f_chmod("/odd.pub", AM_RDO, AM_RDO) == FR_OK, "lock held save");
    {
        const std::string aside = putAside("/odd.pub");
        check(!aside.empty() && slurp(aside) == "locked" && look("/odd.pub").is == Look::Missing, "a read-only save steps aside whole");
    }
    // A game played from a flashcard, its save on the SD card or the one put aside read-only: every day goes on from the day before.
    for (const char *locked : {"", "/sd.sav", "/sd.sav.before"}) {
        resetCard();
        put("/sd.sav", "OLD.");
        if (!strcmp(locked, "/sd.sav.before")) put(locked, "ro..");
        if (*locked) require(f_chmod(locked, AM_RDO, AM_RDO) == FR_OK, "set read-only");
        std::string last = "OLD.";
        for (int day = 1; day <= 4; ++day) {
            check(copy("/sd.sav", "/fc.sav") == Made::Whole && slurp("/fc.sav") == last, std::string("lent the newest progress, read-only: ") + locked);
            last = "DAY" + std::to_string(day);
            put("/fc.sav", last);
            check(copy("/fc.sav", "/sd.sav") == Made::Whole && slurp("/sd.sav") == last && away("/fc.sav"), "and home again");
        }
    }
    resetCard();
    put("/home.pub", "OLD.");
    require(f_chmod("/home.pub", AM_RDO, AM_RDO) == FR_OK, "set read-only");
    check(copy("/home.pub", "/temp.pub") == Made::Whole, "a read-only DSiWare save is lent");
    put("/temp.pub", "NEW.");
    check(bringHome("/temp.pub", "/home.pub") == Made::Whole && slurp("/home.pub") == "NEW." && onCard("OLD.") && noLoan("/temp.pub"), "and its progress comes home");
    // Starting another title tries to retire any earlier temporary save.
    // A locked one is put aside once, not at every try.
    for (const char *name : {"/temp.pub", "/temp.prv", "/temp.bnr"}) {
        resetCard();
        put(name, "held");
        const std::string first = std::string(name) + ".old", next = first + "2";
        put(first, "earlier");
        require(f_chmod(name, AM_RDO, AM_RDO) == FR_OK, "protect temporary save");
        events.clear();
        for (int i = 0; i < 3; ++i) require(noLoan(name), "retire a locked temporary save");
        mount();
        check(look(name).is == Look::Missing &&
              slurp(first) == "earlier" && slurp(next) == "held" &&
              look((first + "3").c_str()).is == Look::Missing,
              "a locked save is put aside once, under the first free name");
    }
    if (failures) return 1;
    return samples(argc, argv, "save transfer", [](auto &rng, unsigned i) {
        resetCard();
        const std::string old(1 + rng() % 512, 'a'), progress(1 + rng() % 20480, 'z');
        const std::string name = "/" + std::string(2 + rng() % 180, 'x') + ".pub";
        put("/loan", progress);
        put(name, old);
        put("/unrelated", "keep");
        const bool readOnly = i % 4 == 1;
        if (readOnly) require(f_chmod(name.c_str(), AM_RDO, AM_RDO) == FR_OK, "mark read-only");
        refuse = i % 4 == 2;
        const auto r = copy("/loan", name.c_str());
        refuse = false;
        mount();
        require(slurp("/loan") == progress && slurp("/unrelated") == "keep", "unchanged loan and neighbour");
        if (r == Made::Whole) {
            require(slurp(name) == progress && slurp(name + ".before") == old, "new and old saves present");
        } else {
            require(i % 4 == 2, "normal copy succeeded");
            require(slurp(name) == old || slurp(name + ".before") == old, "old save kept on failure");
        }
    });
}
