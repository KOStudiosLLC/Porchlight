// Use the start program's own three restore calls. A previous backup may still
// be here after a locked file, a failed removal, or an older menu version.
#include "card.h"
using u32 = uint32_t;
static int existsOnCard(const char *name, int) { return ff_getAttr(name) < 0 ? -1 : 0; }
static bool refused;
static struct { uint32_t pubSavSize, prvSavSize, dsi_flags; } NDSHeader;
#define BIT(n) (1u << (n))
#include "fat_cut_on.h"
#include "common/saveFile.h"
static void saveRefused(SaveFile::Made) { refused = true; }
#define access existsOnCard
static void relaunch() {
#include "relaunch.inc"
}
#undef access
#include "fat_cut_off.h"

int main() {
    blankCard();
    for (const auto dir : {"/_nds", "/_nds/TWiLightMenu"})
        require(f_mkdir(dir) == FR_OK, "settings directory");
    put("/other.sav", "unrelated");
    settle();
    for (auto suffix : {"pub", "prv", "bnr"}) {
        const std::string key = suffix;
        const std::string current = "/_nds/TWiLightMenu/tempDSiWare." + key, backup = current + ".bak";
        NDSHeader = {key == "pub" ? 8u : 0u, key == "prv" ? 8u : 0u, key == "bnr" ? BIT(2) : 0u};
        const size_t size = key == "bnr" ? 0x4000 : 8;
        const std::string played(size,'n'), earlier(size,'o');
        for (auto name : {"current", "both", "stale locked", "current locked", "current directory",
                          "backup directory", "backup alone", "only locked", "short backup", "missing", "unused"}) {
            resetCard();
            refused = false;
            const std::string mode = name;
            const bool active = mode == "current" || mode == "both" || mode == "stale locked" ||
                                mode == "current locked" || mode == "backup directory";
            if (active) put(current, played);
            if (mode == "current directory") require(f_mkdir(current.c_str()) == FR_OK, "save directory");
            if (mode == "backup directory") require(f_mkdir(backup.c_str()) == FR_OK, "backup directory");
            else if (mode != "current" && mode != "missing") put(backup, mode == "short backup" ? "x" : earlier);
            if (mode == "current locked") require(f_chmod(current.c_str(), AM_RDO, AM_RDO) == FR_OK, "lock active");
            if (mode == "stale locked" || mode == "only locked")
                require(f_chmod(backup.c_str(), AM_RDO, AM_RDO) == FR_OK, "lock backup");
            auto saved = NDSHeader;
            if (mode == "unused") NDSHeader = {};
            events.clear();
            relaunch();
            NDSHeader = saved;
            mount();
            bool wantRefused = mode == "current directory" || mode == "missing" || mode == "short backup";   // read-only is a mark, no obstacle
            bool ok = refused == wantRefused;
            if (mode == "backup alone" || mode == "only locked") {
                ok &= slurp(current) == earlier && SaveFile::look(backup.c_str()).is == SaveFile::Look::Missing;
            } else {
                ok &= events.empty();
                if (active) ok &= slurp(current) == played;
                else if (mode == "current directory") ok &= folder(current);
                else ok &= SaveFile::look(current.c_str()).is == SaveFile::Look::Missing;
                if (mode == "backup directory") ok &= folder(backup);
                else if (mode != "current" && mode != "missing") ok &= slurp(backup) == (mode == "short backup" ? "x" : earlier);
            }
            check(ok, key + " relaunch " + mode + ", refused=" + std::to_string(refused));
            require(slurp("/other.sav") == "unrelated", "other save");
        }
    }
    return failures != 0;
}
