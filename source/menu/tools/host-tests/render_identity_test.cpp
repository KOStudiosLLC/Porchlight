// Does every picture the top screen's 3D objects put on screen stay the SAME,
// byte for byte, as the renderer is made faster?
//
// The owner's bar (2026-09-22): everything performant, no frame drops, and the
// visuals exactly as approved. So a speed-up is allowed to change how a
// picture is made and never what it is. This test pins what it is.
//
// It drives the product's own code tick by tick over the drives the other
// proofs use (stage_ground_test, case_putback_test, case_handling_test, the
// Back arrow's pre-render): the game case browsing, leaving, turned and zoomed
// in Details, opened from 32 turntable positions, each piece taken out, turned,
// zoomed and put back, both quick launches; the folder at rest, arriving,
// entering, crouching and hopping on Back, leaving; the plaque and the Back
// arrow likewise; the POWER-tap look (navObjectLook.h) on every object, the
// case and the piece in hand, repeated and taken over mid-look by a turn, a
// zoom, Take, Back, Enter or a quick launch; the folder's face following its
// animated tile (navFolderFace.h). For every frame it keeps three pictures and
// hashes each:
//   arena    what the raster left in the 192 x 152 arena: its coverage
//            everywhere, and its colour wherever the coverage is not zero
//            (the only colours any composite ever reads);
//   stage    the whole top screen as composed (both de-band fields), after the
//            frame's composite, from what the product composes and where it
//            composes it - so a dirty rectangle that misses a pixel, or a cache
//            that restores a stale one, shows here even when the arena is right;
//   rows     whether every stage row that changed was sent to the screen
//            (published) that frame: a picture composed but never published
//            is a frame nobody sees.
// gameCase.cpp and navObjectScene.cpp need libnds, so their per-frame bodies
// are transcribed here function by function, citing them; everything they
// call is the product's. ThemeTextures.cpp's composite likewise (stageCompose.h
// once it exists: then the product's own).
//
// The expected hashes (render_identity.golden) are made from the base the
// renderer work sits on, and are checked in beside this file: the test needs
// no git history and no files outside the tree. First made at
// integration/v59e31 @ c7c8053b0; re-made at cand/v59e41 @ c8ff51a9d (the
// per-kind cameras of lane/camera-kind change every picture), by this test
// built against that commit's own sources with -DRENDER_MODEL_WHOLE_CLEAR
// (the arena cleared whole, as that base does) and --write. The same test
// built against d47179930, the candidate just before the cameras, writes the
// v59e31 file again byte for byte. Re-made on lane/carry-polish-5 (2026-09-26)
// the same way: the closed case keeps its outline bevels at least a pixel and a
// quarter across (gameCaseInteriorRaster.h casePanel, case_outline_test.py), so
// the closed case's frames where a bevel was under that change - and only
// those: every object drive and every opened-case frame hash as before; the
// pixels that change are outline pixels (drawn where there were none, or a
// bevel over the side wall behind it). And again for the folder's beat springs:
// their integer tails are settled once under a fifth of a pixel
// (navObjectMotion.h settleTail, nav_quiet_pixels_test) - only folder drives
// change, at the ends of their nods, dips, squashes and landings, and of their
// papers' rock, slide and settling lift.
// Re-made for X16 on lane/pixel-scaling using -DRENDER_MODEL_WHOLE_CLEAR
// and --write, after the same build against cand/v59e42 reproduced the old
// file byte for byte. Only folder/plaque icon UVs change: 5,938 of 15,047
// frames, all in the 16 folder/plaque drives. All case, Details and Back
// frames stay identical; every published-row check stays zero. Complete
// per-frame ledger: ds/lanes-20260926/pixel-scaling/identity/changed-frames.tsv.
// --frames writes the ungrouped hashes used for that comparison.
//
//   render_identity_test --check <golden>     exit 0 = every block identical
//   render_identity_test --write <golden>     (re)make the expected hashes
//   render_identity_test --list               the drives and their frame counts
//   render_identity_test --frames <tsv>       every frame hash, for an intentional visual change audit
// Hashes are FNV-1a 64 over each block of 32 frames of a drive, so a failure
// names the drive, the layer and the first block that differs.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "render_model.h"

// ------------------------------------------------------------------ hashing
// The arena as a composite reads it: every coverage byte, and the colour
// wherever the coverage is not zero.
static uint64_t arenaHash(const u16 *px, const u8 *al) {
    Hasher h; h.bytes(al, W * H);
    for (int i = 0; i < W * H; ++i) if (al[i]) h.word(px[i]);
    return h.h;
}
struct Layer { std::vector<uint64_t> blocks, frames; Hasher cur; int n = 0; void add(uint64_t v) { frames.push_back(v); cur.word(v); if (++n % 32 == 0) { blocks.push_back(cur.h); cur = Hasher{}; } } void end() { if (n % 32) blocks.push_back(cur.h); } };
struct DriveResult { std::string name; int frames = 0; Layer arena, stage, rows; long unpublished = 0; long opaque = 0, soft = 0; int moved = 0; uint64_t last = 0;
    int looks = 0, refused = 0, faces = 0;   // POWER taps the object took and refused; face pictures its tile gave it
    // what the frame showed: covered pixels, and whether the screen changed
    void note(const u8 *al, uint64_t stageHash) { for (int i = 0; i < GameCaseRaster::Pixels; ++i) { opaque += al[i] == 31; soft += al[i] && al[i] != 31; } moved += stageHash != last; last = stageHash; } };
static std::vector<DriveResult> results;

// A POWER tap in a case drive (navPowerReply.cpp: gameCaseLook), counted.
static DriveResult *tapping = nullptr;
static void tap(CaseSim &c, int holdTicks) {
#if RENDER_MODEL_LOOK
    if (c.press(holdTicks)) ++tapping->looks; else ++tapping->refused;
#else
    (void)c; (void)holdTicks; ++tapping->refused;
#endif
}
static void runCase(const char *name, CaseSim c, int end, const std::function<void(CaseSim &, int)> &drive) {
    resetCase();
    DriveResult r; r.name = std::string("case: ") + name; tapping = &r;
    for (int t = 0; t <= end; ++t) {
        drive(c, t); c.tick();
        screen.begin();
        caseFrame(c);
        const uint64_t sh = screen.hash();
        r.arena.add(arenaHash(frame, alpha)); r.stage.add(sh); r.note(alpha, sh);
        const long un = screen.unpublished(); r.unpublished += un; r.rows.add(uint64_t(un));
        ++r.frames;
    }
    r.arena.end(); r.stage.end(); r.rows.end();
    results.push_back(r);
}

struct Event { int tick; const char *cmd; };
static void runObject(const char *name, Kind kind, std::vector<Event> script, int end) {
    resetCase();
    ObjScene sc;
    DriveResult r; r.name = std::string("object: ") + name;
    for (int t = 0; t <= end; ++t) {
#if RENDER_MODEL_FACE
        sc.tile = tileFrame(t);
#endif
        for (const Event &e : script) if (e.tick == t) {
            if (!strcmp(e.cmd, "select")) sc.st->select(kind, 1, sourceFor(kind), false);
#if RENDER_MODEL_FACE
            else if (!strcmp(e.cmd, "select face")) {                          // navObjectSelect: a folder with its own art
                Source src = sourceFor(kind);
                src.icon = sc.tile.bytes; src.iconPalette = sc.tile.palette; src.iconFlipX = sc.tile.flipX; src.iconFlipY = sc.tile.flipY;
                sc.face.bind(1, 0, sc.tile.epoch);
                sc.st->select(kind, 1, src, false);
            }
#endif
#if RENDER_MODEL_LOOK
            else if (!strcmp(e.cmd, "look") || !strcmp(e.cmd, "look again")) { // navObjectLook: the first tap holds longer
                if (sc.st->look.press(sc.st->lookCanAct(), e.cmd[4] ? Look::HoldTicks : Look::FirstHoldTicks)) ++r.looks; else ++r.refused;
            }
#endif
            else if (!strcmp(e.cmd, "attach3")) attach3(*sc.st);
            else if (!strcmp(e.cmd, "release")) sc.st->release();
            else if (!strcmp(e.cmd, "enter")) sc.st->commit(Action::Enter, sc.st->current().id);
            else if (!strcmp(e.cmd, "back")) sc.st->commit(Action::Back, 0);
        }
        screen.begin();
#if RENDER_MODEL_FACE
        const NavFolderFace::Binding faceBefore = sc.face;
#endif
        sc.tick();
#if RENDER_MODEL_FACE
        r.faces += sc.face.bitmap != faceBefore.bitmap || sc.face.paletteLine != faceBefore.paletteLine || sc.face.flipX != faceBefore.flipX || sc.face.flipY != faceBefore.flipY;
#endif
        const uint64_t sh = screen.hash();
        r.arena.add(arenaHash(frame, alpha)); r.stage.add(sh); r.note(alpha, sh);
        const long un = screen.unpublished(); r.unpublished += un; r.rows.add(uint64_t(un));
        ++r.frames;
    }
    r.arena.end(); r.stage.end(); r.rows.end();
    results.push_back(r);
}

// ------------------------------------------------------------------ the drives
static void runAll() {
    // [objects] the folder, the plaque and the Back arrow (stage_ground_test's drives, and longer idles)
    runObject("folder idle", Kind::Folder, {{0, "select"}, {1, "attach3"}}, 900);
    runObject("folder enter", Kind::Folder, {{0, "select"}, {1, "attach3"}, {240, "enter"}}, 420);
    runObject("folder back", Kind::Folder, {{0, "select"}, {1, "attach3"}, {240, "back"}, {262, "release"}}, 330);
    runObject("folder leave", Kind::Folder, {{0, "select"}, {1, "attach3"}, {240, "release"}}, 300);
    runObject("folder enter then back", Kind::Folder, {{0, "select"}, {1, "attach3"}, {120, "enter"}, {150, "back"}, {175, "release"}}, 260);
    runObject("folder, no children", Kind::Folder, {{0, "select"}, {200, "enter"}}, 300);
    runObject("arrow idle", Kind::Back, {{0, "select"}}, 600);
    runObject("arrow commit", Kind::Back, {{0, "select"}, {200, "back"}}, 300);
    runObject("arrow leave", Kind::Back, {{0, "select"}, {200, "release"}}, 260);
    runObject("plaque idle", Kind::App, {{0, "select"}}, 600);
    runObject("plaque back", Kind::App, {{0, "select"}, {200, "back"}, {222, "release"}}, 290);
    runObject("plaque leave", Kind::App, {{0, "select"}, {200, "release"}}, 260);
#if RENDER_MODEL_LOOK
    // [the POWER-tap look] navObjectLook.h on every object: taps, repeats, and a
    // transition taking the object mid-look
    runObject("folder look: three taps", Kind::Folder, {{0, "select"}, {1, "attach3"}, {240, "look"}, {262, "look again"}, {300, "look again"}}, 420);
    runObject("folder look, Enter mid-look", Kind::Folder, {{0, "select"}, {1, "attach3"}, {240, "look"}, {252, "enter"}}, 420);
    runObject("folder look, Back mid-look", Kind::Folder, {{0, "select"}, {1, "attach3"}, {240, "look"}, {256, "back"}, {278, "release"}}, 360);
    runObject("arrow look: a lean by placement", Kind::Back, {{0, "select"}, {200, "look"}, {215, "look again"}, {240, "look again"}}, 330);
    runObject("arrow look, Back mid-lean", Kind::Back, {{0, "select"}, {200, "look"}, {210, "back"}}, 300);
    runObject("plaque look", Kind::App, {{0, "select"}, {200, "look"}, {215, "look again"}}, 330);
#endif
#if RENDER_MODEL_FACE
    // [the folder's face] navFolderFace.h: the face follows its tile's frames,
    // palettes and flips, the same picture under another index, the still icon
    runObject("folder face follows its tile", Kind::Folder, {{0, "select face"}, {1, "attach3"}}, 600);
    runObject("folder face through Enter and Back", Kind::Folder, {{0, "select face"}, {1, "attach3"}, {120, "enter"}, {150, "back"}, {175, "release"}}, 260);
#if RENDER_MODEL_LOOK
    runObject("folder face, a look while it animates", Kind::Folder, {{0, "select face"}, {1, "attach3"}, {200, "look"}, {230, "look again"}}, 330);
#endif
#endif
    // [case] browsing, leaving, Details (stage_ground_test's and case_putback_test's drives)
    CaseSim fresh;
    runCase("browsing (automatic presentation, 700 frames)", fresh, 700, [](CaseSim &, int) {});
    { CaseSim c = fresh; c.scale = 4096; runCase("leaving", c, 60, [](CaseSim &s, int t) { if (t == 5) s.wanted = false; }); }
    { CaseSim c = fresh; c.scale = 4096; c.details = true;
      runCase("turned and zoomed", c, 360, [](CaseSim &s, int t) {
          if (t < 90) s.input(t < 88 ? 1 : 0, t == 0, 0); else if (t < 130) s.input(0, false, -1);
          else if (t < 240) s.input(0, false, 1); else if (t < 330) s.input(t < 328 ? -1 : 0, t == 240, 0); else s.input(0, false, 0);
      }); }
    { CaseSim c = fresh; c.scale = 4096; c.details = true;
      runCase("opened and closed from 32 yaws", c, 32 * 70 - 1, [](CaseSim &s, int t) {
          const int k = t / 70, u = t % 70;
          if (u == 0) { s.interior.reset(); s.origin.clear(); s.settle = {}; s.hands = {}; s.automatic = false; s.yaw = (-2000 + k * 1024) & 32767; }
          if (u == 2) s.take(); if (u == 40) s.back();
      }); }
    for (int item = 0; item < 2; ++item) {
        CaseSim c = fresh; c.scale = 4096; c.details = true;
        runCase(item ? "card in hand: out, turned, zoomed, back" : "manual in hand: out, turned, zoomed, back", c, 360, [item](CaseSim &s, int t) {
            if (t == 5) s.take(); if (t == 45) { s.choose(item); s.take(); }
            if (t >= 90 && t < 150) s.input(1, t == 90, 0); else if (t >= 150 && t < 200) s.input(0, false, 1); else if (t >= 200) s.input(0, false, 0);
            if (t == 230) s.back(); if (t == 300) s.back();
        });
    }
    { CaseSim c = fresh; c.scale = 4096; c.details = true; c.contentsFlags = 2; c.fallbackReady = false;
      runCase("open tray, no manual, the card's own label, held a while", c, 200, [](CaseSim &s, int t) { if (t == 3) s.take(); if (t == 120) { s.choose(1); s.take(); } }); }
    { CaseSim c = fresh; c.scale = 4096; c.details = true; c.contentsFlags = 1; c.fallbackReady = true;
      runCase("card with the built-in label, zoomed out", c, 200, [](CaseSim &s, int t) {
          if (t == 3) s.take(); if (t == 50) { s.choose(1); s.take(); } if (t >= 100 && t < 160) s.input(0, false, -1); else if (t >= 160) s.input(0, false, 0);
      }); }
    { CaseSim c = fresh; c.scale = 4096; c.details = true; c.zoom = 6144;
      runCase("opened at 1.5x, manual out and back", c, 220, [](CaseSim &s, int t) { if (t == 2) s.take(); if (t == 50) { s.choose(0); s.take(); } if (t == 150) s.back(); }); }
    for (const bool withCase : {false, true}) {
        CaseSim c = fresh; c.scale = withCase ? 4096 : 0; c.wanted = withCase;
        runCase(withCase ? "quick launch with the case" : "card on its own, launched", c, 150, [prepared = -1](CaseSim &s, int t) mutable {
            if (t == 0) s.beginQuick(s.scale > 0);
            if (prepared < 0 && t > 0 && s.quickSettled()) { s.prepareLaunch(); prepared = t; }
            if (prepared >= 0 && t == prepared + 20) s.launchReady();
        });
    }
#if RENDER_MODEL_LOOK
    // [the POWER-tap look] on the closed case and on the piece in hand, and the
    // player taking it mid-look (handOverLook: turned, zoomed, opened, put back, launched)
    runCase("closed case looks while browsing", fresh, 420, [](CaseSim &s, int t) { if (t == 150) tap(s, Look::FirstHoldTicks); if (t == 175 || t == 300) tap(s, Look::HoldTicks); });
    { CaseSim c = fresh; c.scale = 4096; c.details = true;
      runCase("closed case looks in Details, turned and zoomed mid-look", c, 200, [](CaseSim &s, int t) {
          if (t == 10) tap(s, Look::FirstHoldTicks); if (t == 80) tap(s, Look::HoldTicks);
          if (t >= 30 && t < 60) s.input(1, t == 30, 0); else if (t >= 90 && t < 110) s.input(0, false, 1); else if (t >= 60) s.input(0, false, 0);
      }); }
    { CaseSim c = fresh; c.scale = 4096; c.details = true;
      runCase("closed case looks, opened mid-look, card out and back", c, 260, [](CaseSim &s, int t) {
          if (t == 10) tap(s, Look::FirstHoldTicks); if (t == 25) s.take(); if (t == 70) { s.choose(1); s.take(); } if (t == 150 || t == 200) s.back();
      }); }
    for (int item = 0; item < 2; ++item) {
        CaseSim c = fresh; c.scale = 4096; c.details = true;
        runCase(item ? "card in hand looks, put back mid-look" : "manual in hand looks, turned mid-look", c, 320, [item](CaseSim &s, int t) {
            if (t == 5) s.take(); if (t == 45) { s.choose(item); s.take(); }
            if (t == 120) tap(s, Look::FirstHoldTicks); if (t == 140) tap(s, Look::HoldTicks);
            if (!item && t >= 150 && t < 175) s.input(1, t == 150, 0); else if (!item && t >= 175) s.input(0, false, 0);
            if (t == (item ? 160 : 230)) s.back(); if (t == 280) s.back();
        });
    }
    runCase("closed case looks, quick launch mid-look", fresh, 320, [prepared = -1](CaseSim &s, int t) mutable {
        if (t == 150) tap(s, Look::FirstHoldTicks);
        if (t == 160) s.beginQuick(true);
        if (prepared < 0 && t > 160 && s.quickSettled()) { s.prepareLaunch(); prepared = t; }
        if (prepared >= 0 && t == prepared + 20) s.launchReady();
    });
#endif
}

// ------------------------------------------------------------------ golden file
static void writeGolden(const char *path) {
    FILE *f = fopen(path, "w"); if (!f) { perror(path); exit(2); }
    fprintf(f, "# render_identity golden: per drive, FNV-1a 64 of each block of 32 frames, per layer\n");
    for (const auto &r : results) {
        fprintf(f, "drive %s\nframes %d\n", r.name.c_str(), r.frames);
        const Layer *layers[3] = {&r.arena, &r.stage, &r.rows}; const char *names[3] = {"arena", "stage", "rows"};
        for (int l = 0; l < 3; ++l) { fprintf(f, "%s", names[l]); for (uint64_t b : layers[l]->blocks) fprintf(f, " %016llx", (unsigned long long)b); fprintf(f, "\n"); }
    }
    fclose(f);
}
struct Golden { std::string name; int frames = 0; std::vector<uint64_t> layer[3]; };
static std::vector<Golden> readGolden(const char *path) {
    std::vector<Golden> g; FILE *f = fopen(path, "r"); if (!f) { perror(path); exit(2); }
    char line[1 << 16];
    while (fgets(line, sizeof line, f)) {
        std::string s(line); while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
        if (s.rfind("drive ", 0) == 0) { g.push_back({}); g.back().name = s.substr(6); }
        else if (s.rfind("frames ", 0) == 0 && !g.empty()) g.back().frames = atoi(s.c_str() + 7);
        else if (!g.empty()) {
            const char *names[3] = {"arena", "stage", "rows"};
            for (int l = 0; l < 3; ++l) if (s.rfind(names[l], 0) == 0) {
                const char *p = s.c_str() + strlen(names[l]);
                while (*p) { while (*p == ' ') ++p; if (!*p) break; g.back().layer[l].push_back(strtoull(p, (char **)&p, 16)); }
            }
        }
    }
    fclose(f); return g;
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s --check|--write <golden> | --list\n", argv[0]); return 2; }
    makeArt();
    runAll();
    if (!strcmp(argv[1], "--list")) {
        for (const auto &r : results) printf("%5d frames (%4d changed the screen)  opaque %6ld soft %5ld px a frame  looks %d refused %d faces %3d  %s\n", r.frames, r.moved, r.opaque / r.frames, r.soft / r.frames, r.looks, r.refused, r.faces, r.name.c_str());
        return 0;
    }
    if (argc < 3) return 2;
    if (!strcmp(argv[1], "--frames")) {
        FILE *f = fopen(argv[2], "w");
        if (!f) { perror(argv[2]); return 2; }
        fprintf(f, "drive\tframe\tarena\tstage\tunpublished\n");
        for (const auto &r : results) for (int t = 0; t < r.frames; ++t)
            fprintf(f, "%s\t%d\t%016llx\t%016llx\t%llu\n", r.name.c_str(), t,
                    (unsigned long long)r.arena.frames[t], (unsigned long long)r.stage.frames[t],
                    (unsigned long long)r.rows.frames[t]);
        const bool failed = ferror(f); const int closed = fclose(f);
        return failed || closed ? 1 : 0;
    }
    if (!strcmp(argv[1], "--write")) {
        for (const auto &r : results) if (r.refused) { printf("FAIL %s: %d POWER taps refused; not writing\n", r.name.c_str(), r.refused); return 1; }
        writeGolden(argv[2]); printf("wrote %zu drives to %s\n", results.size(), argv[2]); return 0;
    }
    const auto golden = readGolden(argv[2]);
    int failures = 0; long frames = 0;
    for (const auto &r : results) {
        frames += r.frames;
        const Golden *g = nullptr; for (const auto &x : golden) if (x.name == r.name) g = &x;
        if (!g) { printf("FAIL %s: not in the golden file\n", r.name.c_str()); ++failures; continue; }
        if (g->frames != r.frames) { printf("FAIL %s: %d frames, golden has %d\n", r.name.c_str(), r.frames, g->frames); ++failures; continue; }
        const Layer *layers[3] = {&r.arena, &r.stage, &r.rows}; const char *names[3] = {"arena", "stage", "published rows"};
        for (int l = 0; l < 3; ++l) {
            const auto &mine = layers[l]->blocks, &want = g->layer[l];
            size_t k = 0; while (k < mine.size() && k < want.size() && mine[k] == want[k]) ++k;
            if (k == mine.size() && k == want.size()) continue;
            printf("FAIL %s: %s differs from the base first in frames %zu-%zu\n", r.name.c_str(), names[l], k * 32, std::min<size_t>(k * 32 + 31, size_t(r.frames - 1)));
            ++failures;
        }
        if (r.unpublished) { printf("FAIL %s: %ld stage rows changed without being published\n", r.name.c_str(), r.unpublished); ++failures; }
        // A drive that taps POWER is only a proof of the look if the object took every tap.
        if (r.refused) { printf("FAIL %s: %d POWER taps refused (the object was busy): the drive does not show the look\n", r.name.c_str(), r.refused); ++failures; }
        if (r.name.find("face") != std::string::npos && r.faces < 10) { printf("FAIL %s: the face took only %d pictures from its tile\n", r.name.c_str(), r.faces); ++failures; }
    }
    if (golden.size() != results.size()) { printf("FAIL the golden file has %zu drives, this test %zu\n", golden.size(), results.size()); ++failures; }
    printf("%s render_identity_test: %zu drives, %ld frames, arena + stage + published rows against the base (compose: %s)\n",
           failures ? "FAIL" : "PASS", results.size(), frames, PRODUCT_COMPOSE ? "the product's stageCompose.h" : "transcribed from ThemeTextures.cpp");
    return failures ? 1 : 0;
}
