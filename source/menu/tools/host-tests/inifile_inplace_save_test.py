#!/usr/bin/env python3
"""CIniFile::SaveIniFile must never reopen an EXISTING file "wb".

Why it matters: the menu links devkitPro's libdvm (FatFs). FatFs's f_open with
truncation frees the file's clusters and rewinds the volume's next-free-cluster
hint to them ("Reuse the cluster hole"). The next file that needs a new cluster
- preview.log takes one every 32 KB - then scans the FAT from that early cluster
across every used one after it. On the test DSi's card that froze the whole menu for up
to 1.9 s right after a history or settings save (v59e26 log).

This builds the REAL universal/source/common/inifile.cpp on the host with its
fopen calls routed through a recorder, then checks:
  1. a new file is created (any mode is fine: creating frees nothing);
  2. every later save of that file opens it without truncation ("r+b");
  3. the bytes on disk are exactly what a fresh "wb" write would have produced,
     whether the new content is shorter, longer or the same length - the stale
     tail of a longer old version must be cut off;
  4. a save whose last write did not get out is reported: fclose() failing (a
     card refusing the final write), or the stream's error flag already set by
     an earlier buffered write. A read-back cannot catch the first: on the
     console it reads what the card's cache holds. And the save stays pending,
     so SaveIniFileModified() tries it again;
  5. a file that could not be read is not "an empty file": nothing is saved over
     it, and one bad answer is asked again;
  6. a longer version that has no room on the card leaves the old one whole.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, subprocess, sys, tempfile

HERE = pathlib.Path(__file__).resolve().parent
UNI = HERE.parent.parent / "universal"

SPY = r"""
#include <cstdio>
FILE *spy_fopen(const char *path, const char *mode);
int spy_fclose(FILE *f);
int spy_fflush(FILE *f);
int spy_ferror(FILE *f);
#define fopen spy_fopen
#define fclose spy_fclose
#define fflush spy_fflush
#define ferror spy_ferror
"""

MAIN = r"""
#include <cstdio>
#include <cerrno>
#include <cstring>
#include <string>
#include <vector>
#include "common/inifile.h"

#include <csignal>
#include <sys/resource.h>
static int failOpens = 0;
static std::vector<std::string> modes;
FILE *spy_fopen(const char *path, const char *mode) { if (failOpens > 0) { --failOpens; errno = EIO; return NULL; } modes.push_back(mode); return std::fopen(path, mode); }
// Card faults beneath the real CIniFile: the next N closes report a refused
// final write (the file really is closed, its bytes really are on disk), the
// next N flushes fail, the next N error-flag checks say an earlier write failed.
static int refuseCloses = 0, refuseFlushes = 0, writeErrors = 0;
int spy_fclose(FILE *f) { const int r = std::fclose(f); if (refuseCloses > 0) { --refuseCloses; return EOF; } return r; }
int spy_fflush(FILE *f) { if (refuseFlushes > 0) { --refuseFlushes; return EOF; } return std::fflush(f); }
int spy_ferror(FILE *f) { if (writeErrors > 0) { --writeErrors; return 1; } return std::ferror(f); }

static std::string slurp(const char *p) {
    std::string s; FILE *f = std::fopen(p, "rb"); if (!f) return s;
    char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n); fclose(f); return s;
}

// What the old code wrote: the reference bytes for a given container.
static std::string expected(CIniFile &ini, const char *scratch) {
    CIniFile copy = ini;
    std::remove(scratch);
    copy.SaveIniFile(scratch);          // scratch does not exist -> created
    return slurp(scratch);
}

int main(int argc, char **argv) {
    const char *path = argv[1], *scratch = argv[2];
    int fails = 0;
    std::remove(path);
    CIniFile ini;
    for (int i = 0; i < 40; ++i) ini.SetString("HISTORY", ("K" + std::to_string(i)).c_str(), std::string(30, 'a' + i % 26));
    ini.SetString("PREFERENCES", "LAST_VIEW", "0");

    modes.clear();
    if (!ini.SaveIniFile(path)) { printf("FAIL: first save\n"); return 1; }
    const std::string first = slurp(path);
    if (first.empty()) { printf("FAIL: nothing written on first save\n"); ++fails; }

    struct Step { const char *name; int keep; } steps[] = {{"shorter", 5}, {"longer", 60}, {"same", 60}, {"empty-ish", 0}};
    for (const Step &s : steps) {
        CIniFile next;
        for (int i = 0; i < s.keep; ++i) next.SetString("HISTORY", ("K" + std::to_string(i)).c_str(), std::string(30, 'z' - i % 26));
        next.SetString("PREFERENCES", "LAST_VIEW", "1");
        const std::string want = expected(next, scratch);
        modes.clear();
        if (!next.SaveIniFile(path)) { printf("FAIL: %s save returned false\n", s.name); ++fails; continue; }
        const std::string got = slurp(path);
        bool truncOpen = false;
        for (const std::string &m : modes) if (m.find('w') != std::string::npos) truncOpen = true;
        if (truncOpen) { printf("FAIL: %s: an existing file was reopened with truncation (modes:", s.name); for (auto &m : modes) printf(" %s", m.c_str()); printf(")\n"); ++fails; }
        if (got != want) { printf("FAIL: %s: %zu bytes on disk, a fresh write gives %zu\n", s.name, got.size(), want.size()); ++fails; }
        else printf("ok   %s: %zu bytes, opened", s.name, got.size()), [&]{ for (auto &m : modes) printf(" %s", m.c_str()); }(), printf("\n");
    }
    // 4. A save whose last write did not get out is reported, and stays pending.
    {
        CIniFile next;
        next.SetString("PREFERENCES", "LAST_VIEW", "2");
        const std::string want = expected(next, scratch);
        refuseCloses = 1;
        const bool saved = next.SaveIniFile(path);
        const bool used = refuseCloses == 0;
        refuseCloses = 0;
        if (!used || saved) { printf("FAIL: existing file, final write refused: SaveIniFile said %s\n", saved ? "saved" : "failed (fault unused)"); ++fails; }
        else printf("ok   existing file, final write refused: reported\n");
        modes.clear();
        const bool retried = next.SaveIniFileModified(path);
        if (!retried || modes.empty() || slurp(path) != want) { printf("FAIL: the refused save was not left pending for SaveIniFileModified()\n"); ++fails; }
        else printf("ok   the refused save stays pending and the retry writes it\n");
    }
    {
        const std::string fresh = std::string(path) + ".new";
        std::remove(fresh.c_str());
        CIniFile next;
        next.SetString("PREFERENCES", "LAST_VIEW", "3");
        refuseCloses = 1;
        const bool saved = next.SaveIniFile(fresh);
        const bool used = refuseCloses == 0;
        refuseCloses = 0;
        if (!used || saved) { printf("FAIL: new file, final write refused: SaveIniFile said %s\n", saved ? "saved" : "failed (fault unused)"); ++fails; }
        else printf("ok   new file, final write refused: reported\n");
        std::remove(fresh.c_str());
    }
    {
        CIniFile next;
        next.SetString("PREFERENCES", "LAST_VIEW", "4");
        writeErrors = 1;
        const bool saved = next.SaveIniFile(path);
        const bool used = writeErrors == 0;
        writeErrors = 0;
        if (!used || saved) { printf("FAIL: an earlier buffered write failed: SaveIniFile said %s\n", saved ? "saved" : "failed (fault unused)"); ++fails; }
        else printf("ok   an earlier buffered write failed: reported\n");
    }
    {
        // The in-place flush fails: the old truncating write takes over, and
        // its outcome is the save's - first a good one, then a refused one.
        CIniFile next;
        next.SetString("PREFERENCES", "LAST_VIEW", "5");
        const std::string want = expected(next, scratch);
        refuseFlushes = 1;
        const bool saved = next.SaveIniFile(path);
        refuseFlushes = 0;
        if (!saved || slurp(path) != want) { printf("FAIL: in-place flush failed: the fallback write did not stand\n"); ++fails; }
        else printf("ok   in-place flush failed: the fallback write stands\n");
        next.SetString("PREFERENCES", "LAST_VIEW", "6");
        refuseFlushes = 1;
        refuseCloses = 2;   // the in-place stream's close and the fallback's
        const bool saved2 = next.SaveIniFile(path);
        const bool used = refuseCloses == 0;
        refuseFlushes = refuseCloses = 0;
        if (!used || saved2) { printf("FAIL: in-place flush failed and the fallback's final write was refused: SaveIniFile said %s\n", saved2 ? "saved" : "failed (fault unused)"); ++fails; }
        else printf("ok   in-place flush failed and the fallback was refused too: reported\n");
    }
    auto history = [&](int n) { CIniFile h; std::remove(path); for (int i = 0; i < n; ++i) h.SetString("sd:/roms", "Game " + std::to_string(i) + ".nds", std::to_string(i)); h.SaveIniFile(path); return slurp(path); };
    for (int bad : {1, 2, 3, 4}) {
        const std::string was = history(200);
        failOpens = bad;
        CIniFile next(path); next.SetInt("sd:/roms", "New.nds", 1);
        const bool saved = next.SaveIniFile(path);
        failOpens = 0;
        const std::string now = slurp(path);
        const bool ok = saved ? now.compare(0, was.size(), was) == 0 && now.size() > was.size() : now == was;
        if (!ok || saved != (bad < 3) || next.Unread() == saved) { printf("FAIL: %d opens failed: %s, %zu bytes were %zu\n", bad, saved ? "saved" : "not saved", now.size(), was.size()); ++fails; }
        else printf("ok   %d failed opens before a save: %s, nothing lost\n", bad, saved ? "read at the next try and saved" : "not saved");
    }
    {
        std::remove(path); CIniFile next(path); next.SetInt("sd:/roms", "New.nds", 1);
        if (next.Unread() || !next.SaveIniFile(path) || slurp(path).empty()) { printf("FAIL: a file that is not there yet is not made\n"); ++fails; }
        else printf("ok   a file that is not there yet: made\n");
        const std::string was = history(200);
        signal(SIGXFSZ, SIG_IGN); rlimit l; getrlimit(RLIMIT_FSIZE, &l); const rlimit all = l; l.rlim_cur = was.size() + 3; setrlimit(RLIMIT_FSIZE, &l);
        CIniFile longer(path); longer.SetString("aaa", "first", "a line that moves all the others"); 
        const bool saved = longer.SaveIniFile(path);
        setrlimit(RLIMIT_FSIZE, &all);
        if (saved || slurp(path) != was) { printf("FAIL: no room for the longer version: %s, %zu bytes were %zu\n", saved ? "saved" : "not saved", slurp(path).size(), was.size()); ++fails; }
        else printf("ok   no room for the longer version: not saved, the old one stands byte for byte\n");
        if (!longer.SaveIniFileModified(path) || slurp(path).size() <= was.size()) { printf("FAIL: with room again it is not saved\n"); ++fails; }
        else printf("ok   with room again: saved\n");
    }
    std::remove(path); std::remove(scratch);
    if (fails) { printf("FAIL: %d problem(s)\n", fails); return 1; }
    printf("PASS: INI saves rewrite existing files in place, leave no stale tail, and report a write that did not get out\n");
    return 0;
}
"""

def main():
    with tempfile.TemporaryDirectory() as td:
        td = pathlib.Path(td)
        (td / "spy.h").write_text(SPY)
        (td / "shim").mkdir()
        (td / "shim" / "malloc.h").write_text("#include <stdlib.h>\n")   # stringtool.cpp's newlib header
        (td / "main.cpp").write_text(MAIN)
        exe = td / "t"
        inc = ["-I", str(UNI / "include"), "-isystem", str(td / "shim")]
        objs = []
        for src in ["source/common/inifile.cpp", "source/common/stringtool.cpp"]:
            o = td / (pathlib.Path(src).stem + ".o")
            # inifile.cpp gets the fopen recorder; stringtool.cpp only needs newlib's
            # integer-only vasiprintf mapped onto the host's vasprintf.
            extra = ["-include", str(td / "spy.h")] if "inifile" in src else ["-Dvasiprintf=vasprintf"]
            subprocess.run(["clang++", "-std=c++17", "-O1", "-w", "-c", *extra, *inc, str(UNI / src), "-o", str(o)], check=True)
            objs.append(str(o))
        subprocess.run(["clang++", "-std=c++17", "-O1", "-w", *inc, str(td / "main.cpp"), *objs, "-o", str(exe)], check=True)
        r = subprocess.run([str(exe), str(td / "a.ini"), str(td / "b.ini")], capture_output=True, text=True)
        sys.stdout.write(r.stdout)
        sys.exit(r.returncode)

if __name__ == "__main__":
    main()
