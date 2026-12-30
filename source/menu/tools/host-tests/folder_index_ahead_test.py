#!/usr/bin/env python3
"""folder_index_ahead_test.py: the catalogue of the folder the row rests on, read ahead of A (navCatalogue.cpp, IndexAhead), the real text of it over real files.
  key      a path gives the key that the working directory gives inside that folder
  whole    read in pieces, one use of the card a call, it is the file byte for byte, and then no call uses the card; the pools' sizes are known
  other    another folder in the middle of it: nothing of the first is given for the second, nor the other way round
  first    the game on which the row will rest is judged ahead, once, by its own code and sum: the one the list names, wherever it stands in here; not known, the first
           game (a folder, or another console's game, in front of it is not taken for it); a folder, or a name that is not in here: nobody
  half     A before it is whole: nothing is given (the press reads as ever)
  written  something under cat/ is written: nothing is given, and it is read anew
  rests    the row on a game: the memory is given back, and the next folder is read as ever; it is asked for once for the largest file, and again only when that limit has grown
  absent, large, broken: nothing is given, no call goes round for ever; absent is remembered as the press remembers it
Controls: a copy that gives what it has before it is whole, and one that always judges the first game, must be caught. Host only."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os, subprocess, sys, tempfile
from pathlib import Path
M = Path(__file__).resolve().parents[2]; S = M / "romsel_dsimenutheme/arm9/source"
t = (S / "navCatalogue.cpp").read_text()
def cut(a, b): i = t.index(a); return t[i:t.index(b, i)]
memo = cut("enum { OpenMemoNone", "u32 flagMismatches"); keys = cut("void folderKeyOf(", "// --- v1.hdr"); use = cut("bool navIndexAhead(const char *folder, ", "bool navOpenFolder(const DirEntryView")
MAIN = r'''
#include <algorithm>
#include <cassert>
#include <cerrno>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <memory>
#include <new>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
typedef uint8_t u8; typedef uint32_t u32;
#define NAVCAT_HDR_BYTES 64
struct NavCatHeader { u32 magic, artBytes, f0Bytes, primeBytes, tableOffset, entryCount, crc32; };
struct NavCatEntry { char gameTid[4]; uint16_t headerCRC; u8 bnrRomType, sane; u32 flags, nameOffset, nameHash = 0, sizeLo = 0; };
#define NAVCAT_E_ISDIR 1u
static std::vector<std::string> judged; bool navGameAhead(const char *id, uint16_t sum) { judged.push_back(std::string(id, 4) + std::to_string(sum)); return true; }
namespace NavCatalogueFormat { u32 crc32(const u8 *p, u32 n) { u32 h = 5381; while (n--) h = h * 33 + *p++; return h; } bool headerSane(const NavCatHeader *h, u32) { return h->magic == 0x31544143; } bool entrySane(const u8 *, const NavCatEntry *e, const NavCatHeader *) { return e->sane == 1; } }
u32 navFnv1a(const char *p, u32 n) { u32 h = 2166136261u; while (n--) { h ^= (u8)*p++; h *= 16777619u; } return h; }
u32 navFnv1aStr(const char *s) { return navFnv1a(s, strlen(s)); }
bool enabled = true; u32 idxBufBytes = 200000; std::string cat; const char *catDir() { return cat.c_str(); }
@MEMO@
@KEYS@
@USE@
static std::string onRow, askedFor; static std::string rests(const char *folder) { askedFor = folder; return onRow; }
static std::string keyOf(std::string p) { char out[64]; p += '\0'; folderKeyOf(p.data(), out, sizeof out); return out; }
static std::vector<u8> make(const std::string &key, u32 bytes, u32 magic = 0x31544143, u32 spoilt = 0) {
    std::vector<u8> b(bytes); for (u32 i = 0; i < bytes; ++i) b[i] = u8(i * 31 + key[0]); NavCatHeader h{magic, 300, 0, 70, 64, 4, 0};
    NavCatEntry e[4] = {{{'D','I','R','X'}, 1, 0, 1, NAVCAT_E_ISDIR, 300}, {{'B','A','D','X'}, 2, 0, 0, 0, 0xFFFFFFF0u}, {{key[0], key[1], 'G', 'E'}, 7, u8(key[0] == 'r'), 1, 0, 320}, {{'S','E','C','O'}, 9, 0, 1, 0, 340}}; { int i = 0; for (const char *name : {"Dir", "Bad.nds", "One.nds", "Two.nds"}) { e[i].nameHash = navFnv1aStr(name); e[i].sizeLo = 100 * i; ++i; } } memcpy(b.data() + 64, e, sizeof e); strcpy((char *)b.data() + 300, "Dir"); strcpy((char *)b.data() + 320, "One.nds"); strcpy((char *)b.data() + 340, "Two.nds"); h.crc32 = NavCatalogueFormat::crc32(b.data() + 48, bytes - 48) + spoilt; memcpy(b.data(), &h, sizeof h);
    FILE *f = fopen((cat + "/" + key + ".idx").c_str(), "wb"); fwrite(b.data(), 1, bytes, f); fclose(f);
    f = fopen((cat + "/" + key + ".art").c_str(), "wb"); fwrite(b.data(), 1, 300, f); fclose(f); f = fopen((cat + "/" + key + ".pr").c_str(), "wb"); fwrite(b.data(), 1, 70, f); fclose(f); return b; }
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)
int main(int, char **a) {
    cat = std::string(a[1]) + "/cat"; mkdir(cat.c_str(), 0700); const std::string one = std::string(a[1]) + "/Mario & Kirby", two = std::string(a[1]) + "/RPGs"; mkdir(one.c_str(), 0700); mkdir(two.c_str(), 0700);
    char here[64], way[64]; assert(!chdir(one.c_str())); buildFolderKey(here, sizeof here); char cwd[PATH_MAX]; assert(getcwd(cwd, sizeof cwd)); const std::string dev = "sd:" + std::string(cwd);
    CHECK(keyOf(dev) == here && keyOf(dev + "/") == here && here[0]);
    const std::string k1 = keyOf(one), k2 = keyOf(two); const auto b1 = make(k1, 26001), b2 = make(k2, 9000);
    auto run = [&](const std::string &p, int most) { int n = 0; while (n < most && navIndexAhead(p.c_str(), rests)) ++n; return n; };
    for (int k = 0; k < 100 && navIndexAhead(one.c_str(), nullptr); ++k) {} CHECK(judged.size() == 1); judged.clear(); indexAhead.rests();   // without a question: the first game, and no call of address 0
    int n = run(one, 100); CHECK(n > 4 && n < 20); const u8 *g = indexAhead.take(k1.c_str()); CHECK(g && indexAhead.size == b1.size() && !memcmp(g, b1.data(), b1.size())); CHECK(!navIndexAhead(one.c_str(), rests)); CHECK(askedFor == one);
    CHECK(judged.size() == 1 && judged[0] == k1.substr(0, 2) + "GE7");
    for (const auto &[row, who] : {std::pair<std::string, std::string>{"Two.nds", "SECO9"}, {"One.nds", k1.substr(0, 2) + "GE7"}, {"", k1.substr(0, 2) + "GE7"}, {"Dir", ""}, {"Gone.nds", ""}}) {
        indexAhead.drop(); judged.clear(); onRow = row; run(one, 100); CHECK(who.empty() ? judged.empty() : judged.size() == 1 && judged[0] == who); CHECK(indexAhead.take(k1.c_str())); } onRow.clear();
    CHECK(openMemoFind(k1.c_str()) && openMemoFind(k1.c_str())->state == OpenMemoPools && openMemoFind(k1.c_str())->pool[0] == 300 && openMemoFind(k1.c_str())->pool[1] == 0 && openMemoFind(k1.c_str())->pool[2] == 70);
    CHECK(!indexAhead.take(k2.c_str()));
    // Which games it has, for the tiles read ahead: by name and size, no folder, no entry that is not sound, no other folder's, nothing before it is whole.
    { const char *const in = one.c_str(); CHECK(navIndexAheadHas(in, "One.nds", 200) && navIndexAheadHas(in, "Two.nds", 300) && !navIndexAheadHas(in, "Two.nds", 200) && !navIndexAheadHas(in, "New.nds", 200));
      CHECK(!navIndexAheadHas(in, "Dir", 0) && !navIndexAheadHas(in, "Bad.nds", 100) && !navIndexAheadHas(two.c_str(), "One.nds", 200));
      indexAhead.drop(); CHECK(!navIndexAheadHas(in, "One.nds", 200)); run(one, 2); CHECK(!navIndexAheadHas(in, "One.nds", 200)); run(one, 100); CHECK(navIndexAheadHas(in, "One.nds", 200)); }
    for (int cutAt = 1; cutAt < 9; ++cutAt) { indexAhead.drop(); run(one, cutAt); if ((g = indexAhead.take(k1.c_str()))) CHECK(indexAhead.got == b1.size() && !memcmp(g, b1.data(), b1.size())); else CHECK(cutAt <= 6);
        judged.clear(); run(two, 100); CHECK(judged.empty()); CHECK(!indexAhead.take(k1.c_str())); g = indexAhead.take(k2.c_str()); CHECK(g && indexAhead.size == b2.size() && !memcmp(g, b2.data(), b2.size())); }
    indexAhead.drop(); run(one, 2); CHECK(!indexAhead.take(k1.c_str()));
    run(one, 100); indexAhead.drop(); CHECK(!indexAhead.take(k1.c_str())); auto b3 = make(k1, 12345); run(one, 100); CHECK((g = indexAhead.take(k1.c_str())) && indexAhead.size == 12345 && !memcmp(g, b3.data(), 12345));
    CHECK(indexAhead.room == 65536); const u8 *const held = indexAhead.bytes.get(); run(two, 100); CHECK(indexAhead.bytes.get() == held && indexAhead.room == 65536);
    navIndexAheadRests(); CHECK(!indexAhead.bytes && !indexAhead.room && !indexAhead.take(k2.c_str()) && indexAhead.file < 0); run(two, 1); navIndexAheadRests(); CHECK(indexAhead.file < 0);
    idxBufBytes = 10000; run(two, 100); CHECK(indexAhead.take(k2.c_str()) && indexAhead.room == 10000); idxBufBytes = 200000; run(one, 100); CHECK((g = indexAhead.take(k1.c_str())) && indexAhead.room == 65536 && !memcmp(g, b3.data(), 12345));
    const std::string no = std::string(a[1]) + "/None"; CHECK(run(no, 100) == 1 && !indexAhead.take(keyOf(no).c_str()) && openMemoFind(keyOf(no).c_str())->state == OpenMemoMiss); run(one, 100); CHECK(run(no, 100) == 0);
    const std::string big = std::string(a[1]) + "/Big"; make(keyOf(big), 70000); CHECK(run(big, 100) == 1 && !indexAhead.take(keyOf(big).c_str()));
    const std::string bad = std::string(a[1]) + "/Bad"; make(keyOf(bad), 5000, 7); CHECK(run(bad, 100) < 6 && !indexAhead.take(keyOf(bad).c_str()));
    const std::string torn = std::string(a[1]) + "/Torn"; make(keyOf(torn), 5000, 0x31544143, 1); run(torn, 100); CHECK(!indexAhead.take(keyOf(torn).c_str()));   // one byte is not as it was written: the press reads it itself, and says so
    // Given into the place of the catalogue in use: changed over at one size, copied at another; and the next one is read into what came back.
    for (const u32 inUse : {65536u, 200000u, 10000u}) {
        indexAhead.rests(); idxBufBytes = inUse; u8 *mine = new u8[inUse]; memset(mine, 0xEE, inUse); u8 *const first = mine; run(two, 100);
        CHECK(!indexAhead.into(k1.c_str(), mine, inUse) && mine == first); CHECK(indexAhead.into(k2.c_str(), mine, inUse) && indexAhead.size == b2.size() && !memcmp(mine, b2.data(), b2.size())); CHECK((mine != first) == (inUse <= 65536)); if (mine != first) CHECK(!indexAhead.take(k2.c_str()));
        if (inUse > 10000) { run(one, 100); CHECK(!memcmp(mine, b2.data(), b2.size())); CHECK(indexAhead.into(k1.c_str(), mine, inUse) && indexAhead.size == 12345 && !memcmp(mine, b3.data(), 12345)); }
        delete[] mine; indexAhead.rests(); } idxBufBytes = 200000;
    const int fd = open("/dev/null", O_RDONLY); CHECK(fd < 8); puts("ok"); }
'''
def build(d, name, k, use=use):
    p = d / (name + ".cpp"); p.write_text(MAIN.replace("@MEMO@", memo).replace("@KEYS@", k).replace("@USE@", use))
    subprocess.run(["c++", "-std=c++20", "-g", "-fsanitize=address,undefined", "-Wall", "-Wno-unused-function", "-Wno-unused-variable", "-o", d / name, p], check=True); r = d / (name + "-run"); r.mkdir()
    q = subprocess.run([d / name, r], capture_output=True, text=True); return q.returncode == 0 and q.stdout.strip() == "ok", (q.stdout + q.stderr)[-1500:]
# rests() asks the kept lists with signatureKept, and a list asked for under another signature is thrown away: it has to be this folder's in every way out of begin().
begin = (S / "fileBrowse.cpp").read_text(); begin = begin[begin.index("	bool begin(const std::string &which"):]; begin = begin[:begin.index("\n	}\n")]
assert "signatureKept = navListingSignature(which" in begin and begin.index("signatureKept = navListingSignature(which") < begin.index("return"), "begin(): a way out before signatureKept is this folder's"
# The macro takes the menu first and Home second. The other way round the menu called address 0: red screen as soon as the row stood on a folder.
assert "navIndexAhead(child.c_str(), HG_GUEST_VALUE(rests, nullptr))" in (S / "fileBrowse.cpp").read_text(), "the menu has to give its question, Home none"
with tempfile.TemporaryDirectory() as td:
    d = Path(td); good, said = build(d, "real", keys); a = "state >= Pools && state <= Whole && "; assert keys.count(a) == 1
    if not good: print(said)
    caught = not build(d, "early", keys.replace(a, "state <= Whole && "))[0]
    b = "name.empty() || "; assert keys.count(b) == 1; always = not build(d, "always", keys.replace(b, "true || "))[0]
    print("control: always the first game ->", "caught" if always else "NOT CAUGHT"); caught = caught and always
    c = "!= h->crc32) return gives();"; assert keys.count(c) == 1; torn = not build(d, "torn", keys.replace(c, "== 1) return gives();"))[0]; print("control: a torn one is given ->", "caught" if torn else "NOT CAUGHT")
    e = "bytes.reset(was); drop();"; assert keys.count(e) == 1; twice = not build(d, "twice", keys.replace(e, "bytes.reset(was);"))[0]; print("control: what came back is given as the new one ->", "caught" if twice else "NOT CAUGHT"); caught = caught and torn and twice
    for name, old, new in (("another file of that name", " && e[i].sizeLo == size", ""), ("a folder for a game", " && !(e[i].flags & NAVCAT_E_ISDIR)) return", ") return"), ("an entry that is not sound", "return NavCatalogueFormat::entrySane(read, &e[i], h);", "return true;")):
        assert use.count(old) == 1, name; seen = not build(d, "has" + str(len(name)), keys, use.replace(old, new))[0]; print("control: " + name + " ->", "caught" if seen else "NOT CAUGHT"); caught = caught and seen
    print("control: given before it is whole ->", "caught" if caught else "NOT CAUGHT"); print("folder_index_ahead_test:", "PASS" if good and caught else "FAIL"); sys.exit(0 if good and caught else 1)
