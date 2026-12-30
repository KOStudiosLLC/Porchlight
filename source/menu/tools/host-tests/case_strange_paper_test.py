#!/usr/bin/env python3
"""No case stands in another one's plain paper, and none is overrun by a cover that belonged to the game before it.

A game whose cover is not read yet comes in in plain paper with its icon, and its cover runs over that (gameCase.cpp, THE
ROW'S CASES). Stepped away from before that is done, onto a program that has no ID and so a box drawn from its icon and
title, two things were left behind: the paper, in which the program's box then came in, and the run, which went on over the
program's box with nothing in it and left it black for good.

The REAL gameCase.cpp on the host (case_power_tap), with a row of games (3 to 5), a program without an ID (6) and a game with
an ID and no art (7), both with a drawn box that takes 30 steps of work. The row is walked with a step away, and back, at
every moment of a cover's way:
  paper    a case that stands in plain paper has the icon of the selected entry
  end      at rest the case is the selected entry's own, whole, and no longer paper
  runs     the game without art still has its drawn box run over its own paper
  first    a program without an ID stands in plain paper too (gameCaseBare): its case is there as soon after the step as a game's,
           stays, and its drawn box runs over it. Asked with that and without, as when the row is entered another way
  given    its box is given up half drawn (no memory): the program stays in its paper, nothing else takes the stage
  again    its box is drawn and still in memory: it comes in finished, with no paper before it
And two other ways to leave a run behind, found by a second reader (black dots over the new case at rest are the fault):
  clip     from a game whose cover runs onto one with a clip, and Details opened over that clip (gameCaseBehindClip)
  late     a program's own cover comes while its drawn box is still being made, and the box is ready while that cover runs
  folder   from a game whose cover runs, on to a folder, which is opened: its first game's box is taken behind the folder, and the run went on over it
And the quick steps (gameCaseRides): the case that stays through a run becomes each game's in turn, with passes between the steps
or with none at all, and a tile that has no case takes it away:
  ride     six ticks after a step that it rode, and at every pass that is given at a step's end, the case is the selected game's;
           and it stands still
  bare     from the fourth quick step on a case is there, though a further press waits at every step, and on games with clips too:
           there the clip then comes over it, and nothing of it is left
And for as long as the row moves nobody asks whose label a game has: that is a question to the card, and it took longer than the
rest of the step. At rest it is asked. Nor whether a game is the original it says it is: a changed copy (tile 5) comes in as the
original, and has its own name and its own artwork at the end.
And a step with UP or DOWN right after it: the case stays standing across the two rows only when both have the same game selected,
and until the row rests what is known of its own row is the tile before the step.
Control: the source without the line that ends a run whose case is gone, without the question whose paper it is, without the
label's wait, with a guess that is never put right, and
with the rows' names taken for the tile's own, must each fail; so
must a case that keeps the first game's name, one that gets no pass at the step's end, one that
a waiting press keeps out, none for a clip, and one that a clip leaves standing.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import collections
import importlib.util
import multiprocessing
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("pts", HERE / "power_tap_states_test.py")
pts = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pts)
SOURCE = (pts.SRC / "gameCase.cpp").read_text()
ENDS = "    if (next.id[0] && (coverRuns >= 0 || frontWaits)) { coverGone(); attemptedId[0] = 0; }\n"
TAKEN = "    coverGone();   // of the case before it: behind a folder no tick has seen `next`\n"
CLIP = "    coverGone();   // left behind by the case before the clip: no tick has seen `next`\n"
WHOSE = "if (wanted && !strange && casePlain()"
LABEL = "if (navTransitionActive() || navRowMoves())"
GUESS = "guessedAt = guess ? CURPOS : -1;"
MOVES = "navRowMoves() || !viewKey[0][0]"
OWN = " || strcmp(viewKey[0], keyInView(CURPOS))"
# The host's drawn boxes: rows 6 and 7, orange, whole after 30 steps.
DRAWN = {
    'const char *keyFor(int) { return ""; }': 'static int left[40]; static bool hostDrawn(int s) { return s == 6 || s == 7; }\n'
        'const char *keyFor(int s) { static char key[KeySize]; key[0] = 0; if (hostDrawn(s)) snprintf(key, sizeof key, "~%08X", s); return key; }',
    'bool ready(int) { return false; }': 'bool ready(int s) { return hostDrawn(s) && left[s] >= 30; }',
    'const u16 *inHand(const char *) { return nullptr; }': 'const u16 *inHand(const char *key) { static u16 px[TexturePixels]; if (!is(key) || left[key[8] - \'0\'] < 30) return nullptr;\n'
        '    for (size_t i = 0; i < TexturePixels; ++i) px[i] = u16(0x8000 | 31 | 18 << 5 | (key[8] - \'0\') << 10); return px; }',
    'Draw draw(int, int) { return Draw::No; }': 'Draw draw(int s, int) { if (!hostDrawn(s) || (left[s] >= 10 && std::getenv("GIVEN_UP"))) return Draw::No; return ++left[s] >= 30 ? Draw::There : Draw::On; }',
}
MAIN = r'''
static bool ownPaper() {
    const auto &b = bnriconTile[CURPOS];
    for (int i = 0; i < 1024; ++i) { const int x = i & 31, y = i >> 5, d = b.icon[((y >> 3) * 4 + (x >> 3)) * 32 + (y & 7) * 4 + ((x & 7) >> 1)] >> (x & 1 ? 4 : 0) & 15;
        if (paper.icon[i] != (d ? 0x8000 | b.palette[d] : 0)) return false; }
    return true;
}
// strange SD NITRO BARE COVER tick:side... ; BARE: fileBrowse asks for paper for a program without art; COVER: the flat cover so many ticks after the rest, -1: only the artwork file is asked for
int main(int argc, char **argv) {
    hostSlots = 9; sdRoot = argv[1]; nitroRoot = argv[2]; const bool bare = argv[3][0] == '1'; const int cover_ = std::atoi(argv[4]);
    static const char *const ids[] = {"ABCE", "ABCE", "ABCE", "ABCE", "CRDE", "ABCE", "####", "ZZZE", "ABCE"};
    for (int i = 0; i < 9; ++i) { std::memcpy(gameTid[i], ids[i], 5); isValid[i] = true; for (int k = 0; k < 16; ++k) bnriconTile[i].palette[k] = u16(k * (i + 3) * 71 & 0x7fff); for (int k = 0; k < 512; ++k) bnriconTile[i].icon[k] = u8(k * (i + 1) + 17); }
    for (int i = 0; i < 128 * 128; ++i) cover[i] = u16(0x8000 | (i & 31) | 12 << 10);
    hostCopy = 5; std::strcpy(hostCopyIs, "ABCE-2222");
    int press[8], side[8], n = 0, last = 0, rest = -1, front = -1;
    for (int a = 5; a < argc && n < 8; ++a, ++n) { std::sscanf(argv[a], "%d:%d", &press[n], &side[n]); last = press[n]; }
    const auto art = [&] { gameCaseFront(cover, nullptr, 128, 128) || gameCaseDrawn(); boxArtLoaded = true; };
    ms().cursorPosition[0] = 4; gameCaseFromFile(); boxArtLoaded = true;
    for (int t = 0; t < last + 160; ++t) {
        ++vblankCount;
        for (int i = 0; i < n; ++i) if (press[i] == t) { ms().cursorPosition[0] += side[i]; if (!gameCaseRides(side[i])) { gameCaseLeaveNow(); gameCaseLeave(true, side[i]); } boxArtLoaded = false; rest = t + 9; front = -1; }
        if (t == rest) { if (cover_ < 0) { gameCaseFromFile() || gameCaseDrawn(); boxArtLoaded = true; } else if (!gameCaseFromFile()) front = t + cover_; else boxArtLoaded = true; }
        if (t == front) art();
        hostRowMoves = rest >= 0 && t < rest; const int asked = hostAskedInside;
        if (bare && !boxArtLoaded && !gameCaseTakesCover()) gameCaseBare();
        gameCaseTick();
        if (hostRowMoves && hostAskedInside != asked) std::printf("label %d asked while the row moves\n", t);
        if (n && t >= last) std::printf("stage %d %d %s\n", t - last, int(wanted && (scale > 0 || comes != Comes::No)), current.id[0] ? current.id : "-");
        if (wanted && !rides && casePlain() && current.id[0] && !next.id[0]) std::printf("paper %d %s %s\n", t, ownPaper() ? "own" : "STRANGE", current.id);
        if (coverRuns >= 0) std::printf("runs %d %s\n", t, current.id[0] ? current.id : "-");
    }
    if (!hostAskedInside) std::printf("label never asked\n");
    if (!(current.flags & 2)) std::memset(current.pixels + FacePixels, 0, FacePixels * 2);          // a side the case does not have is never drawn (caseArt): what lies there does not count
    if (!(current.flags & 4)) std::memset(current.pixels + FacePixels * 2, 0, sizeof current.pixels - FacePixels * 4);
    std::printf("end %d %s %u %08x scale=%d\n", CURPOS, current.id[0] ? current.id : "-", unsigned(current.flags), fnv(current.pixels, sizeof current.pixels), scale);
}
'''

MAIN3 = r'''
// Kind 0, every game with its own cover on the card: at the end of the run that cover is read at once, and runs over the paper as everywhere.
// ride SD NITRO apart steps starved way kind: from tile 20, so many steps, so far apart; starved: no pass between them (tiles read from the card).
// kind 1: not one pass from the first step on, and a further press waits at every one. 2: the games have clips; one plays before the first step and
// one comes 25 refreshes after the last; it has gone again 45 later, and no case may come for that. 3: as 2, by a held key; the clip has the screen until
// just after the second step, and the case is there before the third. The steps come as measured on a held key, 20 12 6 6 12 refreshes apart and so on, from
// another place of that row for every `apart`; a pass comes every third refresh. It comes in on the layer (nine refreshes, five once a key has
// come), and what stands there has another game's paper for one pass at most.
int main(int, char **argv) {
    sdRoot = argv[1]; nitroRoot = argv[2]; const int apart = std::atoi(argv[3]), steps = std::atoi(argv[4]), starved = std::atoi(argv[5]), way = std::atoi(argv[6]), kind = std::atoi(argv[7]);
    for (int i = 0; i < 40; ++i) { char id[5]; std::snprintf(id, sizeof id, "Q%03d", i); std::memcpy(gameTid[i], id, 5); isValid[i] = true; for (int k = 0; k < 16; ++k) bnriconTile[i].palette[k] = u16(k * (i + 3) * 71 & 0x7fff); for (int k = 0; k < 512; ++k) bnriconTile[i].icon[k] = u8(k * (i + 1) + 17); }
    ms().cursorPosition[0] = 20; ms().gamePreview = kind >= 2; hostPreviewOwns = kind >= 2; if (kind < 2) { gameCaseFromFile(); boxArtLoaded = true; }
    hostLayerAt = 0; int off = 0, rode_ = 0, since = -1000, strange = 0, bare = 0, was = 0, ran = 0; const int first = 180; int last = first + steps * apart, at[16] = {};
    static const int beat[] = {12, 6, 6, 12, 6}; if (kind == 3) { last = first; for (int i = 0; i < steps; ++i) { at[i] = last; last += i ? beat[(i + apart) % 5] : 20; } }
    for (int t = 0; t < last + 160; ++t) {
        ++vblankCount;
        const bool step = kind == 3 ? t < last && std::find(at, at + steps, t) != at + steps : t >= first && t < last && (t - first) % apart == 0;
        if (kind && kind < 3) hostPending = t >= first && t < last - apart;
        if (kind >= 2 && (t == first + (kind == 3 ? at[1] - first + 1 : 0) || t == last + 25 || t == last + 70)) hostPreviewOwns = t == last + 25;
        if (kind == 3) { hostRuns = t > first && t < last; hostRowMoves = t >= first && t < last + 9; }
        if (step) {
            const bool quick = gameCaseStepIsQuick(); ms().cursorPosition[0] += way;
            if (gameCaseRides(way)) { ++rode_; since = t; } else { gameCaseLeaveNow(); gameCaseLeave(true, way); since = -1000; }
            boxArtLoaded = false; const bool wasStarved = rideStarves; gameCaseStepped(quick);
            if (wasStarved && comes != Comes::Flies && strcmp(current.id, gameTid[CURPOS])) ++strange;
        }
        if (kind == 3 ? t == last + 3 : t >= last && t == last - apart + 9) { gameCaseFromFile(); boxArtLoaded = true; }
        const bool pass = kind != 3 || t < first || t % 3 == 0;
        if (pass && (!starved || t < first || t >= last || (kind != 1 && t < first + 3 * apart))) gameCaseTick();
        if (kind == 3 && comes == Comes::Grows && !hostLayerAt) { comes = Comes::Flies; hostLayerAt = vblankCount; hostHurry = false; }
        if (kind < 3 && since > 0 && t - since >= 6 && !starved && (comes == Comes::No || comes == Comes::Clears) && current.id[0] && strcmp(current.id, gameTid[CURPOS])) ++strange;
        if (kind == 3 && pass) {
            off = t > first && t < last && (comes == Comes::No || comes == Comes::Clears) && current.id[0] && strcmp(current.id, gameTid[CURPOS]) ? off + 1 : 0; strange += off == 2;
        }
        bare += kind == 3 && at[2] - at[1] > 6 && t == at[2] - 1 && !current.id[0];
        if (t > first + 4 * apart && t < last && rode && yaw != was) ++strange;   // it sways: drawn anew at every pass
        was = yaw;
        if (t >= last - apart) ran += coverRuns > 0 && coverRuns < CasePlain::Runs;
        if (!kind && t == std::max(last - apart + 16, last + 5) + CasePlain::Runs + 2 && (ran < CasePlain::Runs - 1 || casePlain() || strcmp(current.id, gameTid[CURPOS]))) ++strange;
        if (t > (kind == 3 ? at[2] + 6 : first + (kind ? 4 : 3) * apart) && t < last + (kind >= 2 ? 25 : 0) && !current.id[0]) ++bare;
    }
    std::printf("%d %d %d %s %s %d\n", rode_, strange, bare, current.id[0] ? current.id : "-", gameTid[CURPOS], scale);
}
'''

MAIN2 = r'''
// left SD NITRO clip|late K. clip: 3 -> 4 (its cover runs over plain paper) -> at K to 5, whose clip plays -> Details over that. late: 6 -> 7 (its drawn box is being made), and at K its own cover comes.
int main(int, char **argv) {
    hostSlots = 9; sdRoot = argv[1]; nitroRoot = argv[2]; const bool clip = argv[3][0] == 'c'; const int k = std::atoi(argv[4]), from = clip ? 3 : 6, open = clip ? k + 60 : -1;
    static const char *const ids[] = {"ABCE", "ABCE", "ABCE", "ABCE", "CRDE", "ABCE", "ABCE", "ZZZE", "ABCE"};
    for (int i = 0; i < 9; ++i) { std::memcpy(gameTid[i], ids[i], 5); isValid[i] = true; for (int c = 0; c < 16; ++c) bnriconTile[i].palette[c] = u16(c * (i + 3) * 71 & 0x7fff); for (int c = 0; c < 512; ++c) bnriconTile[i].icon[c] = u8(c * (i + 1) + 17); }
    for (int i = 0; i < 128 * 128; ++i) cover[i] = u16(0x8000 | (i & 31) | 12 << 10);
    ms().gamePreview = clip; ms().cursorPosition[0] = from; gameCaseFromFile(); boxArtLoaded = true;
    const auto step = [&](int to) { ms().cursorPosition[0] = to; gameCaseLeaveNow(); gameCaseLeave(true, 1); boxArtLoaded = false; };
    for (int t = 0; t < (clip ? open + 200 : 400); ++t) {
        ++vblankCount;
        if (t == 20) step(from + 1);
        if (t == 29 && (!clip || t < k)) { gameCaseFromFile() || gameCaseDrawn(); boxArtLoaded = true; }
        if (t == k && !clip) gameCaseFront(cover, nullptr, 128, 128);
        if (t == k && clip) { hostClip = true; step(5); }
        if (t == k + 9 && clip) hostPreviewOwns = true;
        if (t == open) {
            hostPreviewOwns = false; hostLeaves = true;
            const bool comes = gameCaseStandsHere(); gameCaseSetDetails(true);
            // Leave half the walks untouched. The others open while the previous
            // cover is still in flight. No later tick may hide a stale handoff.
            if (!comes && (k & 1)) coverBegins();
            if (!comes && !gameCaseBehindClip()) gameCasePausePaint(true);
            else if (!comes && (coverRuns >= 0 || frontWaits)) { std::puts("stale 0 0"); return 0; }
        }
        if (t == open + 12) { hostLeaves = false; gameCasePausePaint(false); }
        gameCaseTick();
    }
    int black = 0; for (int i = 0; i < 128 * 128; ++i) black += !(current.pixels[i] & 0x7fff);
    std::printf("%s %d %d\n", current.id[0] ? current.id : "-", black, scale);
}
'''
MAIN4 = r'''
// across SD NITRO FROM TO: both rows have FROM selected, and its case stands. A step to TO, whose name is not taken in for 40 ticks: would UP leave the case standing?
int main(int, char **argv) {
    sdRoot = argv[1]; nitroRoot = argv[2]; const int from = std::atoi(argv[3]), to = std::atoi(argv[4]);
    static const char *const ids[] = {"ABCE", "ABCE", "ABCE", "ABCE", "CRDE", "ABCE", "####", "ZZZE", "ABCE"};
    for (int i = 0; i < 9; ++i) { std::memcpy(gameTid[i], ids[i], 5); isValid[i] = true; for (int c = 0; c < 16; ++c) bnriconTile[i].palette[c] = u16(c * (i + 3) * 71 & 0x7fff); for (int c = 0; c < 512; ++c) bnriconTile[i].icon[c] = u8(c * (i + 1) + 17); }
    hostCopy = 5; std::strcpy(hostCopyIs, "ABCE-2222");
    ms().cursorPosition[0] = 8; gameCaseFromFile(); boxArtLoaded = true;
    const auto step = [&](int slot, int side) { ms().cursorPosition[0] = slot; gameCaseLeaveNow(); gameCaseLeave(true, side); boxArtLoaded = false; };
    int before = 0, wrong = 0, after = 0;
    for (int t = 0; t < 300; ++t) {
        ++vblankCount;
        if (t == 20) step(from, -1);
        if (t == 100) step(to, to > from ? 1 : -1);
        if (t == 60) { gameCaseViewRests(0, from); gameCaseViewRests(1, from); }
        if (t == 29 || t == 109) { gameCaseFromFile() || gameCaseDrawn(); boxArtLoaded = true; }
        if (t == 140) { gameCaseViewRests(0, to); gameCaseViewRests(1, to); }
        hostRowMoves = (t >= 20 && t < 29) || (t >= 100 && t < 109); gameCaseTick();
        const bool stays = gameCaseStaysAcross(); if (t < 100) before = stays; else if (t < 140) wrong += stays; else after = stays;
    }
    std::printf("%d %d %d\n", before, wrong, after);
}
'''
# The layer the case comes in on, for the held key.
LAYER = {'#include "../caseSwitch.h"': '#include "caseSwitch.h"\nextern volatile u32 vblankCount;\nstatic u32 hostLayerAt = 0; static bool hostHurry = false;',
         'static inline void topBoxHurry() {}': 'static inline void topBoxHurry() { hostHurry = true; }',
         'static inline bool topBoxComes() { return false; }': 'static inline bool topBoxComes() { return hostLayerAt; }',
         'static inline bool topBoxLanded() { return false; }': 'static inline bool topBoxLanded() { return hostLayerAt && vblankCount - hostLayerAt >= (hostHurry ? 5u : 9u); }'}
# The host's clip, and its card for stat().
MAIN5 = r'''
// SD NITRO WAY K: 3 -> 4 at 20 (its cover runs over its paper), at K on to a folder, which is opened 60 later; its first game is tile 8. WAY file: its artwork file first, cover: a cover first
int main(int, char **argv) {
    hostSlots = 9; sdRoot = argv[1]; nitroRoot = argv[2]; const int k = std::atoi(argv[4]); const bool file = argv[3][0] == 'f';
    static const char *const ids[] = {"ABCE", "ABCE", "ABCE", "ABCE", "CRDE", "ABCE", "ABCE", "ZZZE", "ABCE"};
    for (int i = 0; i < 9; ++i) { std::memcpy(gameTid[i], ids[i], 5); isValid[i] = true; for (int c = 0; c < 16; ++c) bnriconTile[i].palette[c] = u16(c * (i + 3) * 71 & 0x7fff); for (int c = 0; c < 512; ++c) bnriconTile[i].icon[c] = u8(c * (i + 1) + 17); }
    for (int i = 0; i < 128 * 128; ++i) cover[i] = u16(0x8000 | (i & 31) | 12 << 10);
    ms().cursorPosition[0] = 3; gameCaseFromFile(); boxArtLoaded = true; isDirectory[5] = true; int stale = -9, stands = -1, spoilt = -1;
    static u16 whole[TexturePixels];
    for (int t = 0; t < k + 400; ++t) {
        ++vblankCount;
        if (t == 20) { ms().cursorPosition[0] = 4; gameCaseLeaveNow(); gameCaseLeave(true, 1); boxArtLoaded = false; }
        if (t == 29 && t < k) { gameCaseFromFile() || gameCaseDrawn(); boxArtLoaded = true; }
        if (t == k) { ms().cursorPosition[0] = 5; gameCaseLeaveNow(); gameCaseLeave(true, 1); boxArtLoaded = false; }
        if (t == k + 25) hostStage = true;
        if (t == k + 60) { gameCaseLeave(); hostOpens = true; stale = coverRuns; }
        if (t == k + 75) { ms().cursorPosition[0] = 8; hostBrings = true; }
        if (t == k + 85) hostStage = false;
        if (t == k + 92) hostOpens = hostBrings = false;
        if (t >= k + 75 && !boxArtLoaded) { if (file) gameCaseFirstFromFile(); else { gameCaseFront(cover, nullptr, 128, 128); boxArtLoaded = true; } }
        gameCaseTick();
        if (t > k + 85 && stands < 0 && scale == 4096 && comes == Comes::No) { stands = t - k - 85; std::memcpy(whole, current.pixels, sizeof whole); }
        if (stands >= 0 && spoilt < 0 && std::memcmp(whole, current.pixels, sizeof whole)) spoilt = t - k - 85;
    }
    int black = 0; for (int i = 0; i < 128 * 128; ++i) black += !(current.pixels[i] & 0x7fff);
    std::printf("%s %d %d %d %d %d\n", current.id[0] ? current.id : "-", stale, stands, spoilt, black, scale);
}
'''
HOST = {'#define fopen hostFopen': '#include <sys/stat.h>\nstatic int hostStat(const char *path, struct stat *to) { std::string p(path); if (p.rfind("sd:/", 0) == 0) p = sdRoot + p.substr(3); return ::stat(p.c_str(), to); }\n#define fopen hostFopen\n#define stat(a, b) hostStat(a, b)',
        'bool gamePreviewCaseFallback() { return false; }': 'static bool hostClip = false, hostLeaves = false;\nbool gamePreviewCaseFallback() { return !hostClip; }',
        'bool gamePreviewLeaving() { return false; }': 'bool gamePreviewLeaving() { return hostLeaves; }'}
FOLDER = {'bool navObjectTick(int, u16 *, u8 *) { return false; }': 'static bool hostStage = false, hostOpens = false, hostBrings = false;\nbool navObjectTick(int, u16 *, u8 *) { return hostStage; }',
          'bool navObjectOnStage() { return false; }': 'bool navObjectOnStage() { return hostStage; }',
          'bool navObjectFolderOpens() { return false; }': 'bool navObjectFolderOpens() { return hostOpens; }',
          'bool navObjectFolderBrings() { return false; }': 'bool navObjectFolderBrings() { return hostBrings; }'}


def build(work, name, text, main=MAIN):
    d = work / name
    shutil.copytree(pts.KIT / "stubs", d)
    host = (d / "gameCaseHost.h").read_text()
    for old, new in DRAWN.items():
        if host.count(old) != 1:
            raise SystemExit(f"case_strange_paper_test: FAIL (the host stub has changed: {old})")
        host = host.replace(old, new)
    (d / "gameCaseHost.h").write_text(host)
    harness = (pts.KIT / "harness.cpp").read_text()
    if main is MAIN2 or main is MAIN5:
        for old, new in {**HOST, **(FOLDER if main is MAIN5 else {})}.items():
            if harness.count(old) != 1:
                raise SystemExit(f"case_strange_paper_test: FAIL (the harness has changed: {old})")
            harness = harness.replace(old, new)
    if main is not MAIN and main is not MAIN2 and main is not MAIN5:
        layer = (pts.SRC / "graphics/topBox.h").read_text().replace('"../navBurstSwitch.h"', '"navBurstSwitch.h"')
        for old, new in LAYER.items():
            if layer.count(old) != 1:
                raise SystemExit(f"case_strange_paper_test: FAIL (topBox.h has changed: {old})")
            layer = layer.replace(old, new)
        (d / "graphics/topBox.h").write_text("#define HOME_GUEST 1\n" + layer + "\nstatic inline bool topBoxShape(TopBoxShape &) { return true; }\n#undef HOME_GUEST\n")
    (d / "strange.cpp").write_text(harness[:harness.index("int main(int argc")] + main)
    (d / "gameCase.cpp").write_text(text)
    r = subprocess.run(["c++", "-std=c++17", "-O1", "-g", "-w", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-DMENU_POWER_TAP_REPLY=1",
                        "-I", str(d), "-I", str(pts.SRC), "-I", str(pts.INC), "-I", str(pts.UNI), "-o", str(d / "strange"), str(d / "strange.cpp")], capture_output=True, text=True)
    if r.returncode:
        raise SystemExit(f"case_strange_paper_test: FAIL ({name} does not build)\n{r.stderr[:3000]}")
    return d / "strange"


def walk(job):
    exe, sd, bare, cover, steps = job
    r = subprocess.run([str(exe), str(sd), str(pts.NITRO), str(bare), str(cover), *steps], capture_output=True, text=True)
    if r.returncode:
        raise SystemExit(f"case_strange_paper_test: FAIL (walk {steps}: exit {r.returncode})\n{r.stderr[:2000]}")
    lines = [l.split() for l in r.stdout.splitlines()]
    stage = [int(l[1]) for l in lines if l[0] == "stage" and l[2] == "1"]
    waits = stage[0] if stage and len(stage) == stage[-1] - stage[0] + 1 else 999      # there after so many ticks, and never gone again
    return cover, steps, [l for l in lines if l[0] == "paper" and l[2] != "own"], lines[-1][1:], {l[2] for l in lines if l[0] == "runs"} | {"label" for l in lines if l[0] == "label"}, waits


def left(job):
    exe, sd, way, k = job
    r = subprocess.run([str(exe), str(sd), str(pts.NITRO), way, str(k)], capture_output=True, text=True)
    if r.returncode:
        raise SystemExit(f"case_strange_paper_test: FAIL ({way} at {k}: exit {r.returncode})\n{r.stderr[:2000]}")
    ident, black, scale = r.stdout.split()
    return way, k, ident in {"clip": ("ABCE",), "late": ("ZZZE", "~00000007")}[way] and int(black) < 1000 and scale == "4096", r.stdout.strip()


def behind(exe, sd, pool, say):
    done = pool.map(left, [(exe, sd, "clip", k) for k in range(24, 76)] + [(exe, sd, "late", k) for k in range(30, 110)])
    bad = [d for d in done if not d[2]]
    for way, k, _, said in bad if say else ():
        print(f"  FAIL: {way} at {k}: {said}")
    return len(done), {way: sum(d[0] == way for d in bad) for way in ("clip", "late")}


def opened(job):
    exe, sd, way, k = job
    r = subprocess.run([str(exe), str(sd), str(pts.NITRO), way, str(k)], capture_output=True, text=True)
    if r.returncode:
        raise SystemExit(f"case_strange_paper_test: FAIL (folder, {way} at {k}: exit {r.returncode})\n{r.stderr[:2000]}")
    ident, stale, stands, spoilt, black, scale = r.stdout.split()
    return way, k, ident == "ABCE" and int(stands) > 0 and spoilt == "-1" and int(black) < 1000 and scale == "4096", int(stale) >= 0, r.stdout.strip()


def behindFolder(exe, sd, pool, say):
    done = pool.map(opened, [(exe, sd, way, k) for way in ("file", "cover") for k in range(24, 100)])
    bad = [d for d in done if not d[2]]
    for way, k, _, _, said in bad if say else ():
        print(f"  FAIL: folder, {way} at {k}: {said}")
    return len(done), len(bad), sum(d[3] for d in done)


def across(exe, sd, say):
    wrong = lost = 0
    for a in range(3, 8):
        for b in range(3, 8):
            if a == b or {a, b} == {3, 6}:      # (3 and 6 are never beside each other here)
                continue
            r = subprocess.run([str(exe), str(sd), str(pts.NITRO), str(a), str(b)], capture_output=True, text=True)
            if r.returncode:
                raise SystemExit(f"case_strange_paper_test: FAIL (across {a} {b}: exit {r.returncode})\n{r.stderr[:2000]}")
            before, stays, after = map(int, r.stdout.split())
            wrong += bool(stays); lost += not before or not after
            if say and (stays or not before or not after):
                print(f"  FAIL: from {a} to {b}: stays before {before}, {stays} ticks under another name, after {after}")
    return wrong, lost


def ride(job):
    exe, sd, a = job
    r = subprocess.run([str(exe), str(sd), str(pts.NITRO), *map(str, a)], capture_output=True, text=True)
    if r.returncode:
        raise SystemExit(f"case_strange_paper_test: FAIL (ride {a}: exit {r.returncode})\n{r.stderr[:2000]}")
    rode, strange, bare, stands, chosen, scale = r.stdout.split()
    ends = stands == "-" and scale == "0" if a[4] >= 2 else stands == chosen and scale == "4096"
    return a, int(rode), int(strange) or not ends, r.stdout.strip(), a[4] and int(bare)


def rides(exe, sd, pool, say):
    kinds = [(starved, 0) for starved in (0, 1)] + [(1, 1), (0, 2), (1, 2), (0, 3)]
    done = pool.map(ride, [(exe, sd, (apart, 12, starved, way, kind)) for apart in (5, 6, 7, 8, 10, 12, 16, 20) for starved, kind in kinds for way in (1, -1)])
    few = [not a[4] and a[0] <= 12 and rode < 8 for a, rode, *_ in done]
    for (a, _, bad, said, bare), hardly in zip(done, few) if say else ():
        if bad or bare or hardly:
            print(f"  FAIL: ride {a}: {said}")
    return len(done), sum(bool(d[2]) for d in done), sum(few), sum(bool(d[4]) for d in done)


def check(exe, sd, pool, say, bare=0):
    walks = [["20:1", f"{k}:1"] for k in range(22, 80, 2)] + [["20:1", "30:1", f"{k}:1"] for k in range(34, 130, 8)] \
        + [["20:1", f"{k}:1", f"{k + d}:-1"] for k in range(24, 72, 6) for d in (2, 5, 14)]
    done = pool.map(walk, [(exe, sd, bare, cover, w) for cover in (-1, 4) for w in walks])
    ends = collections.defaultdict(collections.Counter)
    for cover, _, _, end, _, _ in done:
        ends[cover, end[0]][tuple(end)] += 1
    wrong = strange = 0
    for cover, steps, papers, end, _, _ in done:
        own = ends[cover, end[0]].most_common(1)[0][0]
        fault = tuple(end) != own or end[1] == "-" or int(end[2]) & 8 or (end[0] == "5") != (end[1] == "ABCE-2222")
        strange += bool(papers)
        wrong += bool(fault)
        if (papers or fault) and say:
            print(f"  FAIL: steps {' '.join(steps)}, cover {cover}: " + (f"stands in another one's paper from tick {papers[0][1]}" if papers else f"at the end {' '.join(end)}, not {' '.join(own)}"))
    ran = any("~00000007" in runs for *_, runs, _ in done)
    asked = sum("label" in runs for *_, runs, _ in done)
    if asked and say:
        print(f"  FAIL: {asked} walks asked whose label a game has while the row moved")
    if not ran and say:
        print("  FAIL: the drawn box of the game without art never ran over its paper")
    away = {row: max(d[5] for d in done if d[3][0] == row) for row in ("5", "6")}      # the longest wait for a game's case and for the program's
    return len(done), strange, wrong, ran, asked, away


def again(exe, sd):
    """The program's case is paper at the first visit and never at the second."""
    r = subprocess.run([str(exe), str(sd), str(pts.NITRO), "1", "-1", "20:1", "24:1", "150:-1", "270:1"], capture_output=True, text=True)
    lines = [l.split() for l in r.stdout.splitlines()]
    seen = [int(l[1]) for l in lines if l[0] == "paper" and l[3] == "~00000006"]
    good = not r.returncode and any(t < 150 for t in seen) and not any(t >= 270 for t in seen) and lines[-1][2:4] == ["~00000006", "7"]
    print(f"  the program again, its box drawn: {'finished at once' if good else 'FAIL: ' + str((r.returncode, seen[-1:], lines[-1:]))}")
    return good


def given(exe, sd):
    r = subprocess.run([str(exe), str(sd), str(pts.NITRO), "1", "-1", "20:1", "24:1"], capture_output=True, text=True, env={**os.environ, "GIVEN_UP": "1"})
    lines = [l.split() for l in r.stdout.splitlines()]
    stage = [int(l[1]) for l in lines if l[0] == "stage" and l[2] == "1" and l[3] == "~00000006"]
    good = not r.returncode and len(stage) > 100 and stage[-1] - stage[0] + 1 == len(stage) and lines[-1][2] == "~00000006" and int(lines[-1][3]) & 8 \
        and not any(l[0] == "runs" and l[2] == "~00000006" for l in lines)
    print(f"  the program's box given up: {'it stays in its paper' if good else 'FAIL: ' + str((r.returncode, stage[:1], stage[-1:], lines[-1:]))}")
    return good


def main():
    with tempfile.TemporaryDirectory(prefix="case-strange-paper.") as d:
        return everything(pathlib.Path(d))


def everything(work):
    sd = work / "sd"
    pts.write_assets(sd)
    art = sd / "_nds/TWiLightMenu/caseart"; own = (art / "ABCE.bin").read_bytes()
    (art / "ABCE-2222.bin").write_bytes(own[:32] + bytes(b ^ 0x15 if i % 2 == 0 else b for i, b in enumerate(own[32:])))   # tile 5: a changed copy with its own
    for i in range(40):                                              # the row of the runs, each with its own cover
        (art / f"Q{i:03d}.bin").write_bytes(own[:8] + b"Q%03d" % i + own[12:32] + bytes(b ^ (i & 7) if k % 2 == 0 else b for k, b in enumerate(own[32:])))
    for what in (ENDS, TAKEN, WHOSE, CLIP, LABEL, GUESS, MOVES, OWN):
        if SOURCE.count(what) != 1:
            raise SystemExit(f"case_strange_paper_test: FAIL (gameCase.cpp no longer has: {what.strip()})")
    with multiprocessing.Pool() as pool:
        real, good = build(work, "real", SOURCE), True
        for bare in (0, 1):
            n, strange, wrong, ran, asked, away = check(real, sd, pool, True, bare)
            print(f"  {n} walks{', paper first' if bare else ''}: {strange} with a case in another one's paper, {wrong} not right at the end; "
                  f"a game's case is there after {away['5']} ticks at most, the program's after {away['6']}")
            good = good and not strange and not wrong and ran and not asked and (not bare or away["6"] <= away["5"] + 1 < 999)      # (a box that stood for the step before learns in its own turn that this tile has none)
        good = given(real, sd) and again(real, sd) and good
        n, bad = behind(build(work, "left", SOURCE, MAIN2), sd, pool, True)
        print(f"  {n} walks with a run left behind: black at the end over a clip {bad['clip']}, after a late cover {bad['late']}")
        good = good and not any(bad.values())
        n, bad, stale = behindFolder(build(work, "folder", SOURCE, MAIN5), sd, pool, True)
        print(f"  {n} walks over a folder into its first game, {stale} with a run left behind: {bad} where that game's box did not stay as it came")
        good = good and not bad and stale
        _, bad, _ = behindFolder(build(work, "control-folder", SOURCE.replace(TAKEN, ""), MAIN5), sd, pool, False)
        print(f"control: the box behind a folder does not end the run -> {'caught' if bad else 'NOT CAUGHT'} ({bad} walks)")
        good = good and bad
        wrong, lost = across(build(work, "across", SOURCE, MAIN4), sd, True)
        print(f"  a step, then up or down: {wrong} times a case would stay over another game, {lost} times one would not stay over its own")
        good = good and not wrong and not lost
        for name, text in (("the row moves and it stays", SOURCE.replace(MOVES, "!viewKey[0][0]")), ("the rows' names are the tile's", SOURCE.replace(OWN, ""))):
            wrong, _ = across(build(work, "control-" + name.replace(" ", "-").replace("'", ""), text, MAIN4), sd, False)
            print(f"control: {name} -> {'caught' if wrong else 'NOT CAUGHT'} ({wrong} steps)")
            good = good and bool(wrong)
        n, bad, few, bare = rides(build(work, "ride", SOURCE, MAIN3), sd, pool, True)
        print(f"  {n} runs of quick steps: {bad} with another game's case, {few} that hardly rode, {bare} with a bare stage after the fourth step")
        good = good and not bad and not few and not bare
        for name, old, new, sees in (("keeps the first name", "    caseBecomes(key, guess, true); rode = true; leaf = casePlain();\n}", "}", 1), ("no pass at the step's end", "stepTurn = true; gameCaseTick(); stepTurn = false;", "", 1),
                                     ("a waiting press keeps it out", "(navInputPending() && !stepTurn)", "navInputPending()", 3), ("no case for a clip", "    return ms().gamePreview && gameCaseAvailable()", "    return false && gameCaseAvailable()", 3),
                                     ("the first after it came in is left out", "rode && !stepTurn && navInputRuns()", "!stepTurn && navInputRuns()", 1),
                                     ("the cover is put on whole", "if (coverRuns < CasePlain::Runs) ++coverRuns;\n        coverCatchesUp(); if (coverRuns < CasePlain::Runs) return;", "", 1),
                                     ("the cover waits till the row has long been at rest", "vblankCount - selectedVb < (leaf ? 6 : 9)))))", "vblankCount - selectedVb < (leaf ? 22 : 9)))))", 1),
                                     ("it waits for the third step", "rowLate = gamePreviewOwnsTopScreen(); }", "}", 3),
                                     ("the clip leaves it there", "    if (rowCase && (gamePreviewOwnsTopScreen() ||", "    if (rowCase && (false ||", 1)):
            if SOURCE.count(old) != 1:
                raise SystemExit(f"case_strange_paper_test: FAIL (gameCase.cpp no longer has: {old.strip()})")
            found = rides(build(work, "ride-" + name.replace(" ", "-").replace("'", ""), SOURCE.replace(old, new), MAIN3), sd, pool, False)[sees]
            print(f"control: {name} -> {'caught' if found else 'NOT CAUGHT'} ({found} runs)")
            good = good and found
        for way, text in (("clip", SOURCE.replace(CLIP, "")), ("late", SOURCE.replace(TAKEN, "").replace(ENDS, ENDS.replace("next.id[0]", "strange")))):
            _, bad = behind(build(work, "left" + way, text, MAIN2), sd, pool, False)
            print(f"control: {way}, as it was -> {'caught' if bad[way] else 'NOT CAUGHT'} ({bad[way]} walks)")
            good = good and bool(bad[way])
        for name, text, sees in (("the run is not ended", SOURCE.replace(TAKEN, "").replace(ENDS, ""), 2), ("nobody asks whose paper it is", SOURCE.replace(WHOSE, "if (wanted && casePlain()"), 1),
                                 ("the label does not wait", SOURCE.replace(LABEL, "if (navTransitionActive())"), 4), ("a guess is never put right", SOURCE.replace(GUESS, "guessedAt = -1;"), 2)):
            r = check(build(work, "control-" + name.replace(" ", "-"), text), sd, pool, False)
            print(f"control: {name} -> {'caught' if r[sees] else 'NOT CAUGHT'} ({r[sees]} walks)")
            good = good and bool(r[sees])
    print(f"case_strange_paper_test: {'PASS' if good else 'FAIL'}")
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
