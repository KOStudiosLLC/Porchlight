// Launch cleanup runs before every selection, including titles that never use
// temporary DSiWare files. Exercise that precise block on a memory-only FAT card.
#include <algorithm>
#include "card.h"
static int existsOnCard(const char *name, int) { return ff_getAttr(name) < 0 ? -1 : 0; }
#include "fat_cut_on.h"
#include "common/saveFile.h"
#define access existsOnCard
static void clean() {
#include "launchCleanup.inc"
}
#undef access
#include "fat_cut_off.h"

static const char *const names[] = {
    "/_nds/TWiLightMenu/tempDSiWare.dsi",
    "/_nds/TWiLightMenu/tempDSiWare.pub.bak",
    "/_nds/TWiLightMenu/tempDSiWare.prv.bak",
    "/_nds/TWiLightMenu/tempDSiWare.bnr.bak",
    "/_nds/nds-bootstrap/patchOffsetCache/tempDSiWare.bin"
};
int main() {
    blankCard();
    for (auto dir : {"/_nds", "/_nds/TWiLightMenu", "/_nds/nds-bootstrap", "/_nds/nds-bootstrap/patchOffsetCache"})
        require(f_mkdir(dir) == FR_OK, "fixture directory");
    put("/_nds/TWiLightMenu/tempDSiWare.pub", "current progress");
    put("/other.sav", "other");
    settle();
    for (auto mode : {"absent", "empty folder", "with contents", "locked", "stale"}) {
        resetCard();
        const std::string what = mode;
        for (auto name : names) {
            if (what == "empty folder" || what == "with contents") {
                require(f_mkdir(name) == FR_OK, "folder with a temporary file name");
                if (what == "with contents") put(std::string(name) + "/note", "stay");
            } else if (what != "absent") {
                put(name, "earlier");
                if (what == "locked") require(f_chmod(name, AM_RDO, AM_RDO) == FR_OK, "protect file");
            }
        }
        events.clear();
        clean();
        mount();
        for (auto name : names) {
            bool ok;
            if (what == "empty folder" || what == "with contents")
                ok = folder(name) && (what != "with contents" || slurp(std::string(name) + "/note") == "stay");
            else if (what == "locked")
                ok = SaveFile::look(name).is == SaveFile::Look::Missing || slurp(name) == "earlier";   // it goes, or stays whole
            else ok = SaveFile::look(name).is == SaveFile::Look::Missing;
            check(ok, "launch cleanup " + what + " " + name);
        }
        if (what != "stale" && what != "locked") check(events.empty(), "no writes for " + what);
        require(slurp("/other.sav") == "other" && slurp("/_nds/TWiLightMenu/tempDSiWare.pub") == "current progress",
                "leave other saves and the active temporary save alone");
    }
    return failures != 0;
}
