#!/usr/bin/env python3
"""The row's own covers (rowCovers.cpp): what is given out under a name is that game's cover, whole, or nothing.

Compiles the REAL module with a card of plain files and runs it as a session a time:
  same      a file made by tools/row-covers/make.py: each cover comes back as it was written, dot for dot, and names it lacks do not
  spoiled   a record with one wrong dot, with another game's name, a file cut short: nothing is given out for it, the others are
  made      what the file lacks the menu makes: from nothing, and beside what is there; near its artwork (NEAR of 31 a dot and colour)
  cut       the power goes in the middle of every single write of that: afterwards the game has no cover or its whole one, the
            others are untouched, and the next session finishes it in no more room
  changed   other artwork under the same name: its cover is made again, in its own place
  locked    a card that may only be read is not written to
  rest      over a row that lies still the card falls silent: a file whose end is lost (its covers are made again), a whole page of
            games without artwork, a card that takes nothing more
  home      the same module as Home has it: it makes nothing, and reads by reads nobody waits for (hgSdPost), beside the music's. A file with seams,
            a row that runs to and fro, the memory given back in the middle of a read (nothing may be written there afterwards)
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os
import pathlib
import re
import shutil
import struct
import subprocess
import sys
import tempfile

import numpy as np

HERE = pathlib.Path(__file__).resolve().parent
SOURCE = HERE.parent.parent / "romsel_dsimenutheme" / "arm9" / "source"
sys.path.insert(0, str(HERE.parent / "row-covers"))
import make  # noqa: E402

NEAR = 1.0
STUBS = {
    "nds/ndstypes.h": "#pragma once\n#include <stdint.h>\ntypedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int32_t s32; typedef int8_t s8;\n",
    "cardRun.h": """#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <nds/ndstypes.h>
#define CARDRUN_DONE 0
#define CARDRUN_PENDING 1
#define CARDRUN_ERR_CANCELLED (-5)
struct CardRunSpan { u32 lba, sectors; };
struct CardRun { bool armed; u32 size; int runCount; CardRunSpan *lent = nullptr; int lentRoom = 0; CardRunSpan *spans() { return lent; } }; typedef s32 cardRunHandle;   // a card where every sector is a piece of its own, and room for 100 of them
inline int waits = 0; inline int fails = 0; inline bool failing = false;   // BAD: the sector of the file the card cannot read; `fails`: how often it was asked for
inline u32 badAt() { static const char *const e = getenv("BAD"); return e ? u32(atoi(e)) : ~0u; }
#ifdef HOME_GUEST
inline bool cardRunAvailable() { return false; }                // (Home switches the menu's own way to the card off)
#else
inline bool cardRunAvailable() { return true; }
#endif
 inline bool cardRunBusy() { return false; } inline int live = 0; inline cardRunHandle last = 0, freed = 0;   // four places for requests, and only what is given back is free again
inline void cardRunCancel(cardRunHandle h) { if (h > 0 && h == last && freed != h) { freed = h; --live; } }
inline u32 cardRunDelivered(cardRunHandle h); inline void cardRunClose(CardRun *c) { c->armed = false; }
#ifdef HOME_GUEST
inline bool homeRuns(CardRun *c);
inline bool cardRunOpenAsSectors(CardRun *c, const char *, FILE *f) { fseek(f, 0, SEEK_END); c->size = u32(ftell(f)); return c->armed = c->lent && homeRuns(c); }
#else
inline bool cardRunOpenAsSectors(CardRun *c, const char *, FILE *f) { fseek(f, 0, SEEK_END); c->size = u32(ftell(f)); c->runCount = int(c->size / 512 + (c->size % 512 != 0)); c->armed = c->runCount <= (c->lent ? c->lentRoom : 100); for (int i = 0; c->armed && c->lent && i < c->runCount; ++i) c->lent[i] = {u32(i), 1}; return c->armed; }
#endif
#ifdef HOME_GUEST
inline u32 pieceEnds[8192] = {};                              // past it lies something else
inline bool homeRuns(CardRun *c) {                              // pieces of 1 to 60 sectors, each somewhere else: sector n of the file is asked for as 100000 * piece + n
    int i = 0; for (u32 at = 0, all = (c->size + 511) / 512; at < all; ++i) { const u32 n = 1 + u32(rand()) % 60, m = n < all - at ? n : all - at; c->lent[i] = {100000u * u32(i + 1) + at, m}; at += m; pieceEnds[(i + 1) & 8191] = at; }
    c->runCount = i; return c->armed = true;
}
#endif
inline u32 cardRunMostRuns(u32 bytes) { return bytes / 512 + 1; } inline const char *cardRunLastError() { return "too many runs"; }
extern const char *card; inline u32 lastGot = 0;
inline cardRunHandle cardRunSubmit(CardRun *c, void *to, u32 at, u32 n) {
    for (int i = 0; c->lent && i < c->runCount; ++i) if (c->lent[i].lba != u32(i)) return -1;
    if (live == 4) return -1;
    if (!c->armed || at >= c->size || (uintptr_t(to) & 31) || (at & 511)) return -1;
    FILE *f = fopen(card, "rb"); fseek(f, at, SEEK_SET); lastGot = u32(fread(to, 1, n, f)); fclose(f); waits = 2; ++live; fails += failing = at / 512 <= badAt() && badAt() < (at + n) / 512; return ++last;
}
inline u32 cardRunDelivered(cardRunHandle h) { cardRunCancel(h); return lastGot; }
inline int cardRunPoll(cardRunHandle) { return waits-- > 0 ? CARDRUN_PENDING : failing ? -1 : CARDRUN_DONE; }
""",
    "common/systemdetails.h": "#pragma once\ninline bool locked = false; struct Sys { bool isRunFromSD() { return true; } bool cardsAreReadOnly() { return locked; } }; inline Sys sys() { return {}; }\n",
    "common/firmFile.h": "#pragma once\n#include <stdio.h>\ninline void firmFile(FILE *f, const char *) { fflush(f); }\n",   # new_file_power_cut_test asks what it is for
    "navGameIdentity.h": "#pragma once\n#include <string.h>\nnamespace NavGameIdentity { constexpr int KeySize = 13; inline const char *keptId(const char *key) { return strncmp(key, \"en/\", 3) ? key : key + 3; } }\n",
    "navTrace.h": "#pragma once\n#include <nds/ndstypes.h>\ninline u32 now = 0; inline u32 navTicks() { return now += 400; } inline u32 navTicksToUs(u32 t) { return t; }\n",
    "navCatalogue.h": '#pragma once\n#include <stdio.h>\ninline void navLogNote(const char *t) { fprintf(stderr, "%s\\n", t); }\n',
    "homeGuestRuntime.h": r"""#pragma once
#include <algorithm>
#include <assert.h>
#include <string.h>
#include "cardRun.h"
inline u32 number = 0, openIs = 0, where = 0, much = 0; inline int turns = 0; inline u8 *into = nullptr; inline int endOf[4096] = {};
inline void turn() {                                            // the other processor: rubbish first, the sectors when it answers
    if (!openIs || --turns > 0) return;
    int is = 1;
    if (into) { FILE *f = fopen(card, "rb"); fseek(f, long(where % 100000) * 512, SEEK_SET); memset(into, 0, much * 512); is = fread(into, 512, much, f) == much ? 1 : -1; fclose(f); if (const u32 from = where % 100000, end = pieceEnds[where / 100000 & 8191]; from + much > end) memset(into + (end > from ? end - from : 0) * 512, 0x5A, (from + much - std::max(end, from)) * 512); }
    if (into && where % 100000 <= badAt() && badAt() < where % 100000 + much) { is = -1; ++fails; }
    endOf[openIs & 4095] = is; openIs = 0;
}
inline bool hgSdPostOpen() { turn(); return openIs != 0; }
inline u32 asksFor(u32 lba, u32 n, u8 *to) { assert(!openIs && "waited for another's read"); openIs = ++number; endOf[number & 4095] = 0; where = lba; much = n; into = to; turns = 1 + rand() % 6; return number; }
inline u32 hgSdPost(u32 lba, u32 n, void *to) { assert(!(uintptr_t(to) & 31) && n && n <= 128); memset(to, 0xA5, n * 512); return asksFor(lba, n, (u8 *)to); }
inline int hgSdPosted(u32 which, bool wait) { do turn(); while (wait && openIs == which); return openIs == which ? 0 : endOf[which & 4095]; }
""",
    "myDSiMode.h": "#pragma once\ninline bool isDSiMode() { return true; }\n",
}
MAIN = r"""
#include <cstdlib>
#include <cstring>
#include <string>
#include "rowCovers.h"
#include "common/systemdetails.h"
#include "cardRun.h"
#ifdef HOME_GUEST
#include "homeGuestRuntime.h"
#endif
extern int cutAt;
// t FILE CUT LOCKED ART make KEY.. | read KEY.. | swap KEY (its artwork as it is now was just read)
const char *card;
int main(int n, char **a) {
    card = a[1]; cutAt = atoi(a[2]); locked = atoi(a[3]); const std::string art = a[4], what = a[5];
    for (int i = 0; i < 400 && !RowCovers::on() && !RowCovers::absent(); ++i) RowCovers::opens();
    static u16 front[RowCovers::Front], spine[RowCovers::Spine];
    const auto get = [&](const char *key) -> const RowCovers::Cover * {
        RowCovers::Name keys[RowCovers::Slots]; keys[3] = key;
        for (int i = 0; i < 60; ++i) { while (!RowCovers::on() && !RowCovers::absent()) if (!RowCovers::opens()) break; RowCovers::step(keys, RowCovers::Slots, true, 1 << 20); RowCovers::opens(); if (auto *c = RowCovers::have(key)) return c; }
        return nullptr;
    };
#ifdef HOME_GUEST
    {   // a row that runs to and fro over the games of the file, for 40000 passes; then it stands
        static u8 file[1 << 21]; FILE *f = fopen(card, "rb"); const size_t size = fread(file, 1, sizeof file, f); fclose(f); const u32 first = *(const u16 *)(file + 10) * 512;
        const int tiles = n - 6; int at = 0, given = 0, wrong = 0, drops = 0, missing = 0;
        for (int pass = 0; pass < 40600; ++pass) {
            const bool stands = pass >= 40000;
            if (!stands && rand() % 6 == 0) at = (at + (rand() % 3 ? 1 : tiles - 1)) % tiles;
            RowCovers::Name keys[RowCovers::Slots]; for (int i = 0; i < RowCovers::Slots && i < tiles; ++i) keys[i] = a[6 + (at + i) % tiles];
            if (!hgSdPostOpen() && !stands && rand() % 4 == 0) asksFor(1, 1, nullptr);      // the music
            RowCovers::polls(); if (!RowCovers::on() && !RowCovers::absent()) RowCovers::opens(); RowCovers::step(keys, RowCovers::Slots, stands || rand() % 5, 1 << 20);
            if (!stands && rand() % 40 == 0) { RowCovers::drop(); ++drops; for (int i = rand() % 9; i--;) hgSdPostOpen(); }
            missing = 0;
            for (int i = 0; i < RowCovers::Slots && i < tiles; ++i) {
                const RowCovers::Cover *const c = RowCovers::have(keys[i]); if (!c) { ++missing; continue; }
                ++given; bool same = false;
                for (size_t r = first; r + sizeof *c <= size; r += sizeof *c) same |= !strncmp((const char *)file + r + 492, keys[i].is, RowCovers::KeySize) && !memcmp(file + r, c, sizeof *c);
                wrong += !same;
            }
        }
        printf("given %d\nwrong %d\ndrops %d\nmissing %d\nfails %d\n", given, wrong, drops, missing, fails); return 0;
    }
#else
    if (what == "rest") {   // as the menu does it at rest: what is ahead, the file's own look-up, then the making; how often the second half of it still goes to the card
        int next = 0, used = 0, begun = 0; const int tiles = n - 6, passes = 60000;
        for (int pass = 0; pass < passes; ++pass) {
            RowCovers::Name keys[RowCovers::Slots]; for (int i = 0; i < RowCovers::Slots && i < tiles; ++i) keys[i] = a[6 + i];
            RowCovers::polls(); if (RowCovers::on()) RowCovers::step(keys, RowCovers::Slots, true, 1 << 20); bool card = RowCovers::opens();
            if (!RowCovers::making() && (next >= tiles || !RowCovers::lacks(a[6 + next]))) next = (next + 1) % 40;
            else { const bool was = RowCovers::making(); card |= RowCovers::makes(a[6 + next], (art + "/" + a[6 + next] + ".bin").c_str(), 1 << 20); begun += !was && RowCovers::making(); }
            used += card && pass >= passes / 2;
        }
        printf("used %d\nbegun %d\nfails %d\n", used, begun, fails); return 0;
    }
    if (what == "flat") {   // games without an artwork file, whose flat cover is the front of ART/<key>.flat; then the same cover seen again, dithered, and another one
        for (int i = 6; i < n; ++i) {
            static u16 px[RowCovers::Front], other[RowCovers::Front]; FILE *f = fopen((art + "/" + a[i] + ".flat").c_str(), "rb"); if (fread(px, 2, RowCovers::Front, f) != RowCovers::Front) return 3; fclose(f);
            const bool early = RowCovers::wantsFlat(a[i]);
            for (int k = 0; k < 9 && RowCovers::makes(a[i], (art + "/" + a[i] + ".bin").c_str(), 1 << 20); ++k) {}
            const bool wants = RowCovers::wantsFlat(a[i]) && !RowCovers::inFile(a[i]), begun = RowCovers::makesFlat(a[i], px, 1 << 20);
            for (int k = 0; k < 4000 && RowCovers::making(); ++k) RowCovers::makes("", "", 1 << 20);
            const auto *c = get(a[i]); const bool there = c && c->form == (1 | RowCovers::Flat) && RowCovers::inFile(a[i]) && !RowCovers::wantsFlat(a[i]);
            for (int k = 0; k < RowCovers::Front; ++k) { other[k] = px[k] ^ 0x3DEF; if ((k + k / 128) & 1) for (int s = 0; s < 15; s += 5) if ((px[k] >> s & 31) < 31) px[k] += 1 << s; }
            const bool still = !RowCovers::flatSeen(a[i], px) && !RowCovers::wantsFlat(a[i]), changed = there && RowCovers::flatSeen(a[i], other) && RowCovers::wantsFlat(a[i]);
            printf("%s %s\n", a[i], !early && wants && begun && there && still && changed ? "right" : "wrong");
        }
        return 0;
    }
    for (int i = 6; i < n; ++i) {
        const std::string path = art + "/" + a[i] + ".bin";
        if (what == "swap") {
            get(a[i]); static u16 px[34816]; FILE *f = fopen(path.c_str(), "rb"); fseek(f, 32, SEEK_SET); if (fread(px, 2, 34816, f) != 34816) return 3; fclose(f);
            RowCovers::changed(a[i], px, px + 32768);
        }
        if (what != "read") {
            bool begun = false;
            for (int k = 0; k < 4000; ++k) { while (!RowCovers::on() && !RowCovers::absent()) if (!RowCovers::opens()) break; if (!RowCovers::makes(a[i], path.c_str(), 1 << 20)) break; begun = true; }
            if (what == "fresh") { printf("%s %s\n", a[i], begun && get(a[i]) ? "given" : "none"); continue; }   // seen at once, without a new start
            printf("%s %s\n", a[i], begun ? "made" : "left");
        } else if (auto *c = get(a[i])) {
            memset(spine, 0, sizeof spine); RowCovers::paint(*c, front, spine); printf("%s given\n", a[i]);
            FILE *f = fopen((std::string(a[1]) + "." + a[i]).c_str(), "wb"); fwrite(front, 1, sizeof front, f); fwrite(spine, 1, sizeof spine, f); fclose(f);
        } else printf("%s none\n", a[i]);
    }
#endif
}
"""
CUT = r"""
#include <cstdio>
#include <cstdlib>
int cutAt = 0; static int writes = 0;
static size_t cutWrite(const void *p, size_t s, size_t n, FILE *f) {
    if (cutAt < 0 && ++writes > -cutAt) return 0;   // the card is full
    if (++writes == cutAt) { fwrite(p, 1, s * n / 2, f); fflush(f); _Exit(9); }
    return fwrite(p, s, n, f);
}
#define fwrite cutWrite
"""


def build(folder, change=None, home=False):
    w = pathlib.Path(folder)
    for name, text in STUBS.items():
        (w / name).parent.mkdir(parents=True, exist_ok=True)
        (w / name).write_text(text)
    for name in ("rowCovers.h", "rowCoverMake.h"):
        shutil.copy(SOURCE / name, w / name)
    text = (SOURCE / "rowCovers.cpp").read_text()
    if change:
        assert text.count(change[0]) == 1, change
        text = text.replace(*change)
    text, n = re.subn(r'constexpr char Path\[\] = "[^"]*";', "extern \"C++\" const char *card; } } extern const char *card; namespace RowCovers { namespace {\n#define Path card", text)
    assert n == 1
    text = text.replace('__attribute__((target("arm"), optimize("O2"))) ', "")
    (w / "rowCovers.cpp").write_text(text.replace("#include <algorithm>", CUT + "#include <algorithm>", 1).replace('extern "C++" const char *card; } } ', "} } "))
    (w / "main.cpp").write_text(MAIN)
    subprocess.run(["c++", "-std=c++20", "-O1", "-w", *(["-DHOME_GUEST", "-fsanitize=address"] if home else []), "-I", str(w), "-o", str(w / "t"), str(w / "rowCovers.cpp"), str(w / "main.cpp")], check=True)
    return w / "t"


def artwork(seed, spine=True):
    r = np.random.default_rng(seed)
    y, x = np.mgrid[0:128, 0:272]
    c = [np.clip(16 + 15 * np.sin(x / r.uniform(9, 40) + r.uniform(0, 6)) * np.cos(y / r.uniform(9, 40)) + r.normal(0, 1, x.shape), 0, 31).astype(np.uint16) for _ in range(3)]
    for _ in range(6):
        i, j = r.integers(0, 100, 2)
        for k in range(3):
            c[k][i:i + 20, j:j + 30] = r.integers(0, 32)
    a = 0x8000 | c[0] | c[1] << 5 | c[2] << 10
    px = np.concatenate([a[:, :128].ravel(), a[:, 128:256].ravel(), a[:, 256:].ravel()]).astype("<u2")
    return b"TWCB" + bytes([1, 7 if spine else 3, 0, 0]) + b"AAAA" + bytes((128, 128, 16)) + bytes(17) + px.tobytes()


def five(raw):
    a = np.frombuffer(raw, "<u2")
    return np.stack([a >> s & 31 for s in (0, 5, 10)], -1).astype(int)


def off(got, raw):
    """how far a painted cover is from its artwork, per dot and colour"""
    a = five(raw[32:])
    return np.abs(five(got) - np.concatenate([a[:16384], a[32768:]])).mean()


def home(change=None):
    with tempfile.TemporaryDirectory() as d:
        w = pathlib.Path(d)
        t = build(w, change, True)
        keys = [f"H{i:02d}E" for i in range(14)]
        f = w / "home.bin"
        card = f.parent / "names"; card.mkdir()
        for n in ("A2DE.BIN", "abce.bin", "A2DE-1F2E.bin", "._ABCE.bin", "A2DE.json"): (card / n).write_bytes(b"x")
        assert [k for k, _ in make.artwork(card)] == ["A2DE-1F2E", "A2DE", "ABCE"], "a card that says its names in capitals, or small"
        (f.parent / "en/names").mkdir(parents=True)
        for n in ("a2de.bin", "A2DE-1F2E.BIN"): (f.parent / "en/names" / n).write_bytes(b"x")
        assert [k for k, _ in make.artwork(card)][3:] == ["A2DE+1F2E", "A2DE+"], "those in English"
        make.make([(k, artwork(i)) for i, k in enumerate(keys)], f)
        for cut, bad in ((0, 0), (0, struct.unpack_from("<4s7H", f.read_bytes())[4] + 5 * 37 + 9), (30000, 0)):   # whole, with a bad place on the card, and with its end lost
            if cut:
                f.write_bytes(f.read_bytes()[:-cut])
            p = subprocess.run([str(t), str(f), "0", "0", str(w), "home", *keys], capture_output=True, text=True, timeout=120, env={**os.environ, **({"BAD": str(bad)} if bad else {})})
            assert not p.returncode, ("home", p.returncode, p.stderr[-600:])
            said = {k: int(v) for k, v in (x.split() for x in p.stdout.splitlines())}
            assert said["wrong"] == 0 and said["given"] > 20000 and said["drops"] > 500 and said["missing"] <= (2 if cut else 1 if bad else 0) and (3 <= said["fails"] < 20 if bad else said["fails"] == 0), ("home", cut, bad, said)


def run(change=None):
    with tempfile.TemporaryDirectory() as d:
        w = pathlib.Path(d)
        t = build(w, change)
        art = w / "art"
        art.mkdir()
        keys = ["AAAE", "ABCP", "AMCE-1f2e", "YZZJ", "A5FE"]
        for i, k in enumerate(keys):
            (art / f"{k}.bin").write_bytes(artwork(i, k != "YZZJ"))
        raw = {k: (art / f"{k}.bin").read_bytes() for k in keys}

        def go(file, what, *names, cut=0, lock=0, bad=None):
            p = subprocess.run([str(t), str(file), str(cut), str(lock), str(art), what, *names], capture_output=True, text=True, timeout=120, env={**os.environ, **({"BAD": str(bad)} if bad else {})})
            assert p.returncode in ((0, 9) if cut else (0,)), (p.returncode, p.stderr[-400:])
            return dict(x.split() for x in p.stdout.splitlines()), p.returncode == 9

        def painted(file, k):
            return pathlib.Path(f"{file}.{k}").read_bytes()

        have = keys[:3]
        f = w / "same.bin"
        make.make([(k, raw[k]) for k in have], f)
        said, _ = go(f, "read", *keys)
        assert said == {k: "given" if k in have else "none" for k in keys}, ("same", said)
        body = f.read_bytes()
        first = struct.unpack_from("<4s7H", body)[4] * 512
        for i, k in enumerate(have):
            r = body[first + i * 18944:first + (i + 1) * 18944]
            colour = np.frombuffer(r[:492], "<u2")
            assert painted(f, k) == colour[np.frombuffer(r[512:], np.uint8)].astype("<u2").tobytes(), ("same", k)
            assert off(painted(f, k), raw[k]) < NEAR

        # The same games in English: other pictures, another name each. Neither is ever given for the other one.
        g = w / "english.bin"
        (art / "en").mkdir()
        english = {"en/AAAE": artwork(31), "en/AMCE-1f2e": artwork(32)}
        for k, v in english.items(): (art / f"{k}.bin").write_bytes(v)
        make.make([(k, raw[k]) for k in have] + [("AAAE+", english["en/AAAE"])], g)
        (w / "english.bin.en").mkdir()
        said, _ = go(g, "read", "AAAE", "en/AAAE", "en/ABCP", "en/AMCE-1f2e", "AMCE-1f2e")
        assert said == {"AAAE": "given", "en/AAAE": "given", "en/ABCP": "none", "en/AMCE-1f2e": "none", "AMCE-1f2e": "given"}, ("english", said)
        assert off(painted(g, "en/AAAE"), english["en/AAAE"]) < NEAR and off(painted(g, "AAAE"), raw["AAAE"]) < NEAR, "english: its own picture"
        assert go(g, "make", "en/AMCE-1f2e")[0] == {"en/AMCE-1f2e": "made"} and go(g, "read", "en/AMCE-1f2e", "AMCE-1f2e")[0] == {"en/AMCE-1f2e": "given", "AMCE-1f2e": "given"}, "english, made by the menu"
        assert off(painted(g, "en/AMCE-1f2e"), english["en/AMCE-1f2e"]) < NEAR and off(painted(g, "AMCE-1f2e"), raw["AMCE-1f2e"]) < NEAR, "english, made: its own picture"

        said = go(f, "rest", *have, bad=first // 512 + 37 + 9)[0]
        assert said["fails"] == "3" and said["used"] == "0" and said["begun"] == "0" and f.read_bytes() == body, ("a bad place on the card: three times, then left alone and never written", said)

        g = w / "five.bin"                                     # more than the reader has places for
        make.make([(k, raw[k]) for k in keys], g)
        assert go(g, "read", *keys)[0] == {k: "given" for k in keys}, "five"

        for what, spoil in (("dot", lambda b: b.__setitem__(first + 18944 + 5000, b[first + 18944 + 5000] ^ 1)),
                            ("name", lambda b: b.__setitem__(slice(first + 18944 + 492, first + 18944 + 496), b"AAAJ")),
                            ("short", lambda b: b.__delitem__(slice(first + 18944 + 9000, None)))):
            b = bytearray(body)
            spoil(b)
            g = w / f"{what}.bin"
            g.write_bytes(b)
            said, _ = go(g, "read", *have)
            assert said["ABCP"] == "none" and said["AAAE"] == "given" and (what == "short" or said["AMCE-1f2e"] == "given"), (what, said)

        # from nothing, then one more, each write of it cut once
        for start in (None, f):
            new = keys[3:] if start else ["AAAE"]
            there = have if start else []
            k = new[0]
            done = 0
            for cut in range(1, 200):
                g = w / "cut.bin"
                g.unlink(missing_ok=True)
                if start:
                    shutil.copy(start, g)
                _, went = go(g, "make", k, cut=cut)
                said, _ = go(g, "read", k, *there)
                for q in [k, *there]:
                    assert said[q] == "given" or q == k, ("cut", cut, said)
                    if said[q] == "given":
                        far = off(painted(g, q), raw[q] if q != "YZZJ" else raw[q][:32 + 65536] + bytes(4096))
                        assert far < NEAR, ("cut", cut, q, far)
                if not went:
                    assert said[k] == "given" and cut > 6, ("made", cut, said)
                    whole = g.stat().st_size
                    break
                go(g, "make", k)
                said, _ = go(g, "read", k, *there)
                assert set(said.values()) == {"given"}, ("after the cut", cut, said)
                done = max(done, g.stat().st_size)
            assert done == whole, ("room", done, whole)

        for start in (None, f):
            g = w / "fresh.bin"
            g.unlink(missing_ok=True)
            if start:
                shutil.copy(start, g)
            assert go(g, "fresh", "YZZJ", "A5FE")[0] == {"YZZJ": "given", "A5FE": "given"}, ("fresh", start)

        g = w / "swap.bin"
        shutil.copy(f, g)
        (art / "ABCP.bin").write_bytes(artwork(77))
        other = (art / "ABCP.bin").read_bytes()
        assert go(g, "swap", "ABCP")[0] == {"ABCP": "made"} and go(g, "swap", "AAAE")[0] == {"AAAE": "left"}
        assert go(g, "read", "ABCP", "AAAE")[0] == {"ABCP": "given", "AAAE": "given"} and off(painted(g, "ABCP"), other) < NEAR and g.stat().st_size == f.stat().st_size, "changed"

        for start in (None, f):                                # a game with only a flat cover, in a new file and in one that is there
            g = w / "flat.bin"
            g.unlink(missing_ok=True)
            if start:
                shutil.copy(start, g)
            (art / "FLAT.flat").write_bytes(artwork(5)[32:32 + 32768])
            assert go(g, "flat", "FLAT")[0] == {"FLAT": "right"}, ("flat", start)
            assert go(g, "read", "FLAT")[0] == {"FLAT": "given"} and off(painted(g, "FLAT"), artwork(5)[:32 + 65536] + bytes(4096)) < NEAR, ("flat, read", start)

        g = w / "end.bin"
        g.write_bytes(body[:first + 18944 + 9000])
        assert go(g, "rest", *have)[0]["used"] == "0" and go(g, "read", *have)[0] == {k: "given" for k in have}, "a lost end"
        g = w / "none.bin"
        assert go(g, "rest", *[f"N{i:03d}" for i in range(40)])[0]["used"] == "0" and not g.exists(), "no artwork"
        for i in range(12):
            (art / f"F{i:03d}.bin").write_bytes(raw["AAAE"])
        g = w / "full.bin"
        full = [f"F{i:03d}" for i in range(12)]
        said, made = go(g, "rest", *full, cut=-40)[0], list(go(g, "read", *full)[0].values()).count("given")
        assert said["used"] == "0" and 0 < made < 11 and int(said["begun"]) == made + 1, ("a full card: the first one refused is the last one tried", said, made)

        g = w / "locked.bin"
        assert go(g, "make", "AAAE", lock=1)[0] == {"AAAE": "left"} and not g.exists(), "locked"


CONTROLS = {
    "the name first, the cover after": ("j.done = 0; j.at = state == State::None ? Job::At::Room : Job::At::Lay;", "j.done = 0; j.at = state == State::None ? Job::At::Room : Job::At::Name;"),
    "a cover is not asked whether it is whole": ("&& sound(*s.cover)", ""),
    "nor whose it is": ("!strncmp(s.cover->key, asked, KeySize)", "(strcpy(s.cover->key, asked), true)"),
    "the reader's places are kept": ("here = is == CARDRUN_DONE && cardRunDelivered(request) == sizeof(Cover);\n\tcardRunCancel(request);", "here = is == CARDRUN_DONE;"),
    "a card in many pieces": ("places.lent = all.get(); places.lentRoom = all ? int(most) : 0;", ""),
    "a new cover past the pieces known": ("if (state == State::On && grown && !coming) {", "if (false) {"),
    "a lost end is looked up for ever": ("{ if (longer) grown = true; else stale.add(key); continue; }", "{ grown = true; continue; }"),
    "fewer names than a page has tiles": ("char name[48][KeySize];", "char name[24][KeySize];"),
    "a full card is tried again": ("return *key && !noRoom && kept && !kept->hopeless", "return *key && kept && !kept->hopeless"),
    "a locked card is written to": ("if (!lacks(key) || room < sizeof(Job) || sys().cardsAreReadOnly())", "if (!lacks(key) || room < sizeof(Job))"),
    "a flat cover is taken for artwork": ("j.cover.form = 1 | Flat;", "j.cover.form = 1;"),
    "a changed flat cover goes unseen": ("	kept->stale.add(key); return true;\n", "	return false;\n"),
    "the dither is another cover": ("if (apart < dots * 3 * 3) return false;", ""),
    "a bad place is asked for ever": ("if (++kept->fails >= 3)", "if (false)"),
    "a bad place is written again": ("kept->absentees.add(asked); kept->failed", "kept->stale.add(asked); kept->failed"),
    "a game in English goes by the plain name": ("strcpy(job->key, key);", "strcpy(job->key, key); if (char *const at = strchr(job->key, '+')) *at = at[1] ? '-' : 0;"),
    "other artwork goes unseen": ("if (c && c->source != sourceOf(front, spine)) kept->stale.add(key);", ""),
}

HOME = {
    "memory given back under a read": ("{ if (readNumber) hgSdPosted(readNumber, true); readNumber = 0; }", "{ readNumber = 0; }"),
    "the menu's own way to the card asked for": ("		if (!kept) kept.reset(new (std::nothrow) Kept());\n", "		if (!cardRunAvailable()) return off(\"\");\n		if (!kept) kept.reset(new (std::nothrow) Kept());\n"),
    "over a seam in one piece": ("std::min<u32>(s.sectors - at, Sectors - readDone)", "u32(Sectors)"),
    "another's read is waited for": ("	if (hgSdPostOpen()) return;\n", ""),
    "a bad place is taken for one called off": ("if (is < 0) return -2;", "if (is < 0) return -1;"),
    "the second piece over the first": ("+ readDone * 512", ""),
}

if __name__ == "__main__":
    home()
    for name, change in HOME.items():
        try:
            home(change)
        except (AssertionError, subprocess.TimeoutExpired):
            continue
        sys.exit(f"FAIL: not caught in Home: {name}")
    run()
    for name, change in CONTROLS.items():
        try:
            run(change)
        except (AssertionError, subprocess.TimeoutExpired):
            continue
        sys.exit(f"FAIL: not caught: {name}")
    print(f"PASS row covers: same, spoiled, made, cut, changed, locked, at rest, in many pieces, in Home; {len(CONTROLS) + len(HOME)} breaks caught")
