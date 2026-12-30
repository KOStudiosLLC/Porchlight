// CIniFile's lookup index and bulk load against the previous implementation.
// Built by inifile_index_test.py: the new universal/source/common/inifile.cpp
// as CIniFile, the previous one (git HEAD~ of the change, renamed) as
// CIniFileOld, both with -funsigned-char (the DS's char). Every check compares
// what the two return for the same calls on the same text, and the bytes each
// saves. Exit 0 = identical everywhere.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <random>
#include <set>
#include <unistd.h>
#include "common/inifile.h"
#include "inifile_old.h"

static int failures = 0;
static long checks = 0;
static std::string context;

#define EXPECT(cond, ...) do { ++checks; if (!(cond)) { if (failures < 25) { fprintf(stderr, "FAIL %s: ", context.c_str()); fprintf(stderr, __VA_ARGS__); fprintf(stderr, "\n"); } ++failures; } } while (0)

// Exposes the protected container so a subclass-style direct edit can be tested.
struct NewIni : public CIniFile {
    std::vector<std::string> &lines() { return m_FileContainer; }
    void changed() { IndexChanged(); }
    void replace(size_t at, const std::string &l) { ReplaceLine(at, l); }
    void insert(size_t at, const std::string &l) { InsertLine(at, l); }
    // The index as kept (when it is valid) equals the index built from scratch.
    bool indexExact(std::string &why) {
        if (!m_IndexValid || m_IndexLines != m_FileContainer.size()) return true;
        const SectionCache kept = m_Index, keptEnds = m_IndexEnds;
        IndexBuild();
        if (keptEnds != m_IndexEnds) { why = "section ends differ"; return false; }
        if (kept == m_Index) return true;
        for (const auto &e : m_Index) {
            auto it = kept.find(e.first);
            if (it == kept.end()) { why = "missing " + e.first + " -> " + std::to_string(e.second); return false; }
            if (it->second != e.second) { why = "moved " + e.first + ": kept " + std::to_string(it->second) + " built " + std::to_string(e.second); return false; }
        }
        for (const auto &e : kept) if (!m_Index.count(e.first)) { why = "extra " + e.first; return false; }
        return false;
    }
};
struct OldIni : public CIniFileOld {
    std::vector<std::string> &lines() { return m_FileContainer; }
    void replace(size_t at, const std::string &l) { ReplaceLine(at, l); }
    void insert(size_t at, const std::string &l) { InsertLine(at, l); }
};
static const char *const kLines[] = {"[a]", "[b]", "[]", "[a", "[x]=1", "k=1", "k =2", "j = a = b", "=v", "k", "K=5",
                                     "[a]b=2", "c = 3", "k  = 9", "[new0]"};

static std::string slurp(const std::string &p) {
    std::string s; FILE *f = fopen(p.c_str(), "rb"); if (!f) return s;
    char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n); fclose(f); return s;
}
static void spit(const std::string &p, const std::string &s) {
    FILE *f = fopen(p.c_str(), "wb"); fwrite(s.data(), 1, s.size(), f); fclose(f);
}

// Every section and item name the text holds, as a naive reader sees them,
// plus near misses: case, blanks, prefixes, and names that exist elsewhere.
static void names(const std::string &text, std::set<std::string> &sections, std::set<std::string> &items) {
    size_t at = 0;
    while (at <= text.size()) {
        size_t stop = text.find_first_of("\r\n", at);
        if (stop == std::string::npos) stop = text.size();
        std::string l = text.substr(at, stop - at);
        at = stop + 1;
        size_t a = l.find_first_not_of(" \t"), b = l.find_last_not_of(" \t");
        if (a == std::string::npos) continue;
        l = l.substr(a, b - a + 1);
        if (!l.empty() && l[0] == '[') {
            size_t r = l.find(']');
            if (r != std::string::npos && r > 0) sections.insert(l.substr(1, r - 1));
        }
        size_t eq = l.find('=');
        if (eq != std::string::npos) {
            size_t last = eq ? l.find_last_not_of(" \t", eq - 1) : std::string::npos;
            std::string it = last == std::string::npos ? std::string() : l.substr(0, last + 1);
            items.insert(it);
            if (!it.empty()) { items.insert(it + " "); items.insert(it.substr(1)); std::string u = it; u[0] ^= 0x20; items.insert(u); }
        }
    }
    sections.insert(""); sections.insert("NOPE"); items.insert(""); items.insert("NOPE");
}

static void compareAll(NewIni &n, OldIni &o, const std::set<std::string> &sections, const std::set<std::string> &items) {
    for (const auto &s : sections) for (const auto &i : items) {
        const bool hn = n.HasItem(s, i), ho = o.HasItem(s, i);
        EXPECT(hn == ho, "HasItem([%s], %s): new %d old %d", s.c_str(), i.c_str(), hn, ho);
        std::vector<std::string> vn, vo;
        n.GetStringVector(s, i, vn); o.GetStringVector(s, i, vo);
        EXPECT(vn == vo, "GetStringVector([%s], %s) differs", s.c_str(), i.c_str());
    }
}

static void compareSaved(NewIni &n, OldIni &o, const char *tag) {
    const std::string pn = std::string("idx_new_") + tag + ".ini", po = std::string("idx_old_") + tag + ".ini";
    unlink(pn.c_str()); unlink(po.c_str());
    const bool rn = n.SaveIniFile(pn), ro = o.SaveIniFile(po);
    EXPECT(rn == ro, "SaveIniFile result");
    EXPECT(slurp(pn) == slurp(po), "saved bytes differ (%zu vs %zu)", slurp(pn).size(), slurp(po).size());
}

// One text through both: load, every lookup, then a random sequence of the
// calls the menu makes (gets with defaults insert, sets on old and new names,
// new sections), comparing every lookup and the saved bytes along the way.
static void run(const std::string &text, const std::string &name, unsigned seed, int ops) {
    context = name;
    spit("idx_in.ini", text);
    NewIni n; OldIni o;
    const bool ln = n.LoadIniFile("idx_in.ini"), lo = o.LoadIniFile("idx_in.ini");
    EXPECT(ln == lo, "LoadIniFile result");
    EXPECT(n.lines() == o.lines(), "loaded lines differ (%zu vs %zu)", n.lines().size(), o.lines().size());
    if (n.lines() != o.lines()) return;   // the calls below index both containers alike
    std::set<std::string> sections, items;
    names(text, sections, items);
    compareAll(n, o, sections, items);
    compareSaved(n, o, "a");
    std::mt19937 rng(seed);
    std::vector<std::string> sv(sections.begin(), sections.end()), iv(items.begin(), items.end());
    for (int k = 0; k < 8; ++k) { sv.push_back("new" + std::to_string(k)); iv.push_back("key" + std::to_string(k)); }
    for (int op = 0; op < ops; ++op) {
        context = name + " op " + std::to_string(op);
        const std::string &s = sv[rng() % sv.size()], &i = iv[rng() % iv.size()];
        const std::string v = "v" + std::to_string(rng() % 7) + ((rng() & 3) == 0 ? " = x" : "");
        switch (rng() % 9) {
        case 0: n.SetString(s, i, v); o.SetString(s, i, v); break;
        case 1: { const int x = (int)(rng() % 100); n.SetInt(s, i, x); o.SetInt(s, i, x); break; }
        case 2: EXPECT(n.GetString(s, i, v) == o.GetString(s, i, v), "GetString default ([%s], %s)", s.c_str(), i.c_str()); break;
        case 3: EXPECT(n.GetInt(s, i, 5) == o.GetInt(s, i, 5), "GetInt default ([%s], %s)", s.c_str(), i.c_str()); break;
        case 4: { std::vector<std::string> a = {"x", "", "y z"}; n.SetStringVector(s, i, a); o.SetStringVector(s, i, a); break; }
        case 5: EXPECT(n.HasItem(s, i) == o.HasItem(s, i), "HasItem ([%s], %s)", s.c_str(), i.c_str()); break;
        case 6: {   // a subclass edit straight into the lines (OrderIni::erase / parse)
            auto &ln_ = n.lines(); auto &lo_ = o.lines();
            if (!ln_.empty()) { const size_t at = rng() % ln_.size(); ln_.erase(ln_.begin() + at); lo_.erase(lo_.begin() + at); n.changed(); }
            break;
        }
        case 7: {   // a subclass replacing a line through ReplaceLine()
            if (!n.lines().empty()) {
                const size_t at = rng() % n.lines().size();
                const char *l = kLines[rng() % (sizeof kLines / sizeof kLines[0])];
                n.replace(at, l); o.replace(at, l);
            }
            break;
        }
        case 8: {   // a subclass inserting a line through InsertLine()
            const size_t at = n.lines().empty() ? 0 : rng() % (n.lines().size() + 1);
            const char *l = kLines[rng() % (sizeof kLines / sizeof kLines[0])];
            n.insert(at, l); o.insert(at, l);
            break;
        }
        }
        EXPECT(n.lines() == o.lines(), "lines differ after op %d", op);
        if (n.lines() != o.lines()) return;
        { std::string why; EXPECT(n.indexExact(why), "the kept index is not the built one after op %d: %s", op, why.c_str()); }
        if (getenv("IDX_TRACE") && name == getenv("IDX_TRACE")) {
            fprintf(stderr, "op %d: [%s] %s\n", op, s.c_str(), i.c_str());
            for (const auto &l : o.lines()) fprintf(stderr, "   | %s\n", l.c_str());
        }
        if (op % 16 == 15) compareAll(n, o, sections, items);
    }
    compareAll(n, o, sections, items);
    compareSaved(n, o, "b");
}

static std::string randomText(std::mt19937 &rng) {
    static const char *const parts[] = {"[a]", "[b]", "[a]", "[]", "[a", "a]", "[x]=1", "k=1", "k =2", " k=3", "k\t= 4",
        "j=", "=v", "k", "j = a = b", ";c=1", "/c=2", "!c=3", "  ", "\t", "[b ]", "[ b]", "K=5", "k =  ", "[a]b=2"};
    static const char *const seps[] = {"\n", "\r\n", "\r", "\n\n", "\r\r\n"};
    std::string t;
    if ((rng() & 7) == 0) t += "\xef\xbb\xbf";
    const int lines = (int)(rng() % 30);
    for (int i = 0; i < lines; ++i) {
        t += parts[rng() % (sizeof parts / sizeof parts[0])];
        t += seps[rng() % (sizeof seps / sizeof seps[0])];
    }
    if (rng() & 1) t += "tail=1";
    if ((rng() & 15) == 0) t += std::string("nul=\0x", 6);
    return t;
}

int main(int argc, char **argv) {
    // 1. the repository's own ini files (argv[2..]), each with random calls
    for (int i = 2; i < argc; ++i) run(slurp(argv[i]), argv[i], 1000u + (unsigned)i, 120);
    const int real = argc - 2;
    // 2. random texts built from the corner cases
    std::mt19937 rng(20260925);
    const int fuzz = atoi(argv[1]);
    for (int k = 0; k < fuzz; ++k) run(randomText(rng), "fuzz " + std::to_string(k), (unsigned)k, 200);
    // 3. the settings pattern: a fresh file and a burst of defaults, then a save
    {
        context = "defaults burst";
        spit("idx_in.ini", "");
        NewIni n; OldIni o; n.LoadIniFile("idx_in.ini"); o.LoadIniFile("idx_in.ini");
        for (int k = 0; k < 300; ++k) {
            const std::string s = k % 3 ? "SRLOADER" : "NDS-BOOTSTRAP", i = "KEY_" + std::to_string(k);
            EXPECT(n.GetInt(s, i, k) == o.GetInt(s, i, k), "GetInt %s", i.c_str());
            EXPECT(n.GetString(s, i + "_S", "x") == o.GetString(s, i + "_S", "x"), "GetString %s", i.c_str());
        }
        EXPECT(n.lines() == o.lines(), "lines differ after the burst");
        compareSaved(n, o, "c");
    }
    for (const char *p : {"idx_in.ini", "idx_new_a.ini", "idx_old_a.ini", "idx_new_b.ini", "idx_old_b.ini", "idx_new_c.ini", "idx_old_c.ini"}) unlink(p);
    printf("inifile index: %d repository files and %d random texts, %ld comparisons, %d differences\n", real, fuzz, checks, failures);
    return failures ? 1 : 0;
}
