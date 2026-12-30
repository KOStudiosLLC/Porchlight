#!/usr/bin/env python3
"""Folder and file operations: power cuts at every card write, and the refusals.

The owner's decisions of 2026-09-22 for folders and files (7-13) and the move
rules from reordering are proved here against the menu's own headers -
navFileOps.h, navFileOpsIo.h, navFileOpsNames.h and navFileOpsNotes.h,
included, not modelled - over REAL files in a scratch directory, with the real
universal/source/common/inifile.cpp and the real order store
(navFolderOrderStore.h) reading back every order file the operations write.

The card is a FAT simulator over that directory (nav_file_ops_test.cpp,
FatSim): names compared without case, a rename that never replaces, the hidden
bit in the entry, and - where the host cannot show it - which entries a power
cut left pointing at freed clusters. Every operation is run once whole, then
again with the power cut before each of its card writes and half way through
each file write, then booted: the card must be exactly as it was or exactly as
asked, every save beside its game, the order file consistent (the real store
reads it), no journal left open, and a second boot must find nothing to do.
Recovery itself is cut at each of its own writes and booted again. Then the
cuts FatFs cannot promise against (SAFETY.md, "Inside one card call"): a rename
that lands under neither name or both, a removal that frees the chain but keeps
the entry, a folder made before its cluster, a file whose entry lands before
its data. Recovery must never make one worse, and must say so when only a
computer's disk check can fix it.

Then the negative controls: the test is rebuilt against copies of the headers
with one safety rule broken at a time, and each broken copy must FAIL the check
that names that rule. A proof that cannot fail is not a proof.

  python3 tools/host-tests/nav_file_ops_test.py

Writes only into a temporary directory. Exits non-zero on any failed check,
any negative control that passes, or any build problem. The controls take most
of the time: the desk's runner names the commit on which they were all caught
(CONTROLS_GREEN) while nothing this test is built from has changed since. The main run is built
with -Wall -Wextra -Werror under ASan and UBSan.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os, pathlib, re, subprocess, sys, tempfile, time

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
UNI = ROOT / "universal"
ARM9 = ROOT / "romsel_dsimenutheme" / "arm9"
HEADERS = ["navFileOps.h", "navFileOpsIo.h", "navFileOpsNames.h", "navFileOpsNotes.h", "navGenreKey.h"]

# (the broken rule, [(header, text, replacement), ...], --only filter, the
#  substrings a FAIL line must hold[, "full": also cut recovery at its own writes])
MUTANTS = [
    ("a folder's own picture stays behind",
     [("navFileOps.h", "\t\tout.plan.steps.insert(out.plan.steps.end(), go.begin(), go.end());\n", "")],
     "with its own picture", ["its own picture goes along"]),
    ("the picture goes although the new name has one",
     [("navFileOps.h", "\t\t\tif (i.exists) go.clear();\n", "")],
     "to a name that has a picture", ["rename a folder to a name that has a picture: runs to"]),
    ("a game's shared picture goes with a folder of its name",
     [("navFileOps.h", " || isGame(ctx_, oldName) || isGame(ctx_, newName)) return true;", ") return true;")],
     "like a game", ["stays with the games"]),
    ("the folder has its new name before its picture",
     [("navFileOps.h", "\t\tout.plan.steps.insert(out.plan.steps.end(), go.begin(), go.end());\n", "\t\tout.plan.steps.insert(out.plan.steps.end(), go.begin(), go.end());\n\t\tlate_ = go.size();\n"),
      ("navFileOps.h", "\t\t\tout.plan.steps.push_back(first);\n\t\t\tNote n;\n\t\t\tn.kind = NoteKind::OrderRename;", "\t\t\tout.plan.steps.insert(out.plan.steps.end() - (long)late_, first);\n\t\t\tNote n;\n\t\t\tn.kind = NoteKind::OrderRename;"),
      ("navFileOps.h", "\tstd::vector<std::string> need_;\n};", "\tstd::vector<std::string> need_;\n\tsize_t late_ = 0;\n};")],
     "rename a folder with its own picture", ["rename a folder with its own picture", "cuts inside a card call"]),
    ("a renamed folder leaves the homes of its deleted games behind",
     [("navFileOpsNotes.h", "if (e != Err::Ok || !rekeyed(g.home, n.a, n.b, false, g.home)) continue;", "continue;")],
     "Deleted: ", ["folder renamed: the list knows"]),
    ("a line dropped from the list lets an older one of its name count again",
     [("navFileOpsNotes.h", "\t\t\tall_.erase(all_.begin() + (long)i);\n\t\t}\n\t\treturn Err::Ok;", "\t\t\tall_.erase(all_.begin() + (long)i);\n\t\t\tbreak;\n\t\t}\n\t\treturn Err::Ok;"),
      ("navFileOpsNotes.h", "[](const DeletedGame &a, const DeletedGame &b) { return a.seq < b.seq; }", "[](const DeletedGame &a, const DeletedGame &b) { return a.seq > b.seq; }")],
     "Deleted: ", ["no older line comes to light"]),
    ("a file in Deleted that a computer changed is removed to make room",
     [("navFileOps.h", "if (!i.exists || i.dir || i.size != g.size) return", "if (!i.exists || i.dir) return")],
     "Deleted: ", ["nor is one that changed"]),
    ("a start that finds two names for one file does not write it down",
     [("navFileOps.h", "if (st == State::CrossLinked && !notesSettled(notes.twoNames(s.a, s.id))) {", "if (false) {")],
     "Deleted: ", ["never removed, wherever the other is"]),
    ("games are removed although all of them would not be room enough",
     [("navFileOps.h", "\tif (could < need) return e;\n", "")],
     "Deleted: ", ["none goes"]),
    ("the new game of a deleted one's name loses its place when that goes for good",
     [("navFileOps.h", "bool wanted = home.exists;", "bool wanted = false;")],
     "Deleted: ", ["the new game of its name keeps its place"]),
    ("the intent is not on the card before the first change",
     [("navFileOps.h", "\t\tif (e == Err::Ok) e = journal_->write(recordBytes(Phase::Forward, plan_));", "\t\t(void)0;")],
     "move a game into a folder", ["move a game into a folder:", "power cuts"]),
    ("the journal is closed before the notes are on the card",
     [("navFileOps.h",
       "\t\t\tconst Err e = notes_.apply(plan_.notes);\n"
       "\t\t\tif (!notesSettled(e)) {\n"
       "\t\t\t\t// The move itself is complete; its notes are retried at the next\n"
       "\t\t\t\t// boot from the journal, which stays open for that.\n"
       "\t\t\t\treturn finish(Result::Unfinished, whyOf(e));\n"
       "\t\t\t}\n"
       "\t\t\tif (journal_->write(recordBytes(plan_.more ? Phase::Continue : Phase::Done, plan_)) != Err::Ok)\n"
       "\t\t\t\treturn finish(Result::Unfinished, Why::CardError);",
       "\t\t\tif (journal_->write(recordBytes(plan_.more ? Phase::Continue : Phase::Done, plan_)) != Err::Ok)\n"
       "\t\t\t\treturn finish(Result::Unfinished, Why::CardError);\n"
       "\t\t\tconst Err e = notes_.apply(plan_.notes);\n"
       "\t\t\tif (e != Err::Ok) return finish(Result::Unfinished, whyOf(e));")],
     "move a game into a folder", ["move a game into a folder:", "power cuts"]),
    ("a game's saves stay behind when it moves",
     [("navFileOps.h", "\t\tsteps.insert(steps.end(), moves.begin(), moves.end());", "")],
     "move a game into a folder", ["move in: the game, both save slots"]),
    ("a name clash is left for the card to find (decision 11)",
     [("navFileOps.h", "\t\tif (there.find(e->name)) return fail(out, Why::NameTaken, f, e->name, placeName(t));", ""),
      ("navFileOps.h", "if (there.find(g.name) || (io_.info(dst, di) && di.exists)) {", "if (false) {"),
      ("navFileOps.h", "\t\t\tif (there.findIn(subIndex(x.sub), x.name)) {", "\t\t\tif (false) {"),
      ("navFileOps.h", "\t\t\t\tif (ti.exists) {", "\t\t\t\tif (false) {")],
     "a name clash (decision 11)", ["refused while planning, nothing written: a name clash (decision 11)"]),
    ("names are compared with their case",
     [("navFileOpsNames.h", "inline std::string foldName(const std::string &name) {",
       "inline std::string foldName(const std::string &name) {\n\tif (!name.empty()) return name;")],
     "no scenario", ["names: compared without case"]),
    ("a half-written .tmp is taken for the file",
     [("navFileOpsIo.h", "const Err e = trailerHolds(bytes) ? io.rename(tmpOf(path), path) : io.remove(tmpOf(path));",
       "const Err e = io.rename(tmpOf(path), path);")],
     "no order file yet", ["make a folder on a card with no order file yet:", "cuts inside a card call"]),
    ("a name that shares its clusters with another is removed",
     [("navFileOpsIo.h", "\tif (sharesData(cur, tmp) || sharesData(cur, bak) || sharesData(tmp, bak)) return Err::Damaged;", "")],
     "move a game into a folder", ["move a game into a folder:", "cuts inside a card call"]),
    ("a folder made without its cluster is trusted",
     [("navFileOps.h", "if (s.kind == StepKind::MakeDir && stateOf(io, s) == State::Done) {", "if (false && s.kind == StepKind::MakeDir) {")],
     "drop a game onto another game", ["drop a game onto another game:", "cuts inside a card call"]),
    ("deleting a game takes its saves (decision 9)",
     [("navFileOps.h", "\t\tout.plan.notes.push_back(recentDrop(path));\n",
       "\t\tout.plan.notes.push_back(recentDrop(path));\n"
       "\t\t{\n"
       "\t\t\tstd::vector<Part> parts;\n"
       "\t\t\tconst Claims claims(ctx_, here);\n"
       "\t\t\tif (gameParts(out, here, claims, e->name, shown, parts))\n"
       "\t\t\t\tfor (const Part &x : parts) {\n"
       "\t\t\t\t\tStep r;\n"
       "\t\t\t\t\tr.kind = StepKind::Remove;\n"
       "\t\t\t\t\tr.a = join(x.sub.empty() ? f : join(f, subName(here, x.sub)), x.name);\n"
       "\t\t\t\t\tr.id = x.id;\n"
       "\t\t\t\t\tr.size = x.size;\n"
       "\t\t\t\t\tout.plan.steps.push_back(r);\n"
       "\t\t\t\t}\n"
       "\t\t}\n")],
     "delete a game", ["delete game (decision 9)"]),
    ("a folder with things in it is deleted in one go (decision 10)",
     [("navFileOps.h", "\t\tif (!c.empty()) {", "\t\tif (false) {")],
     "not empty", ["refused while planning, nothing written: a folder that is not empty"]),
    ("hidden games stay in Recent (decision 12)",
     [("navFileOpsNotes.h", "return info.exists && !info.dir && (showHidden || !info.hidden);", "return info.exists && !info.dir;")],
     "hide a game", ["hide (decision 12)"]),
    ("a save two games share is split between them",
     [("navFileOps.h",
       "\t\t\t\tfor (size_t i : who)\n"
       "\t\t\t\t\tif (!sameName(claims.game(i), game)) {\n"
       "\t\t\t\t\t\tfail(out, Why::SharedSave, in.path, shown, std::string(), claims.game(i));\n"
       "\t\t\t\t\t\treturn false;\n"
       "\t\t\t\t\t}\n", "")],
     "sharing one save", ["refused while planning, nothing written: two games sharing one save file"]),
    ("the menu's path limit is not checked",
     [("navFileOps.h", "if (src.size() > MaxPathBytes || dst.size() > MaxPathBytes) {", "if (false) {"),
      ("navFileOps.h", "if (to.size() > MaxPathBytes) {", "if (false) {")],
     "too long for the menu", ["refused while planning, nothing written: a path too long for the menu"]),
    ("recovery removes a file that changed while the power was off",
     [("navFileOps.h", "return (!a.dir && a.size == s.size && sameData(a, s.id, s.size)) ? State::NotDone : State::Replaced;", "return State::NotDone;")],
     "recovery never removes a file that changed", ["recovery never removes a file that changed"]),
    ("recovery knows a file only by where its data begins",
     [("navFileOps.h", "a.size == s.size && sameData(a, s.id, s.size)", "sameData(a, s.id, s.size)")],
     "recovery never removes a file that changed", ["on the old one's place"]),
    ("a new folder with somebody's file in it must go again",
     [("navFileOps.h", "&& io.list(s.a, theirs) && !theirs.empty()) continue;", "&& false) continue;")],
     "a clash in the new folder while the power is off", ["a clash in the new folder while the power is off"]),
    ("a journal counts only when a whole slot can be read",
     [("navFileOpsIo.h", "slot * JournalSlotBytes + 4 &&", "(slot + 1) * JournalSlotBytes &&")],
     "none of the operations", ["journal: one that breaks off inside its first slot"]),
    ("an undo is not written down before it starts",
     [("navFileOps.h", "\t\tif (journal_->write(recordBytes(Phase::Undo, plan_)) != Err::Ok) return finish(Result::Unfinished, failure_);", "")],
     "fails half way", ["a move that fails half way puts everything back:"]),
    ("a new file is made before cut-off removals are finished",
     [("navFileOps.h", "\tconst bool settled = out.settleError == Err::Ok;", "\tconst bool settled = true;"),
      ("navFileOps.h", "\tout.settleError = notes.settle();", ""),
      ("navFileOpsNotes.h", "\t\tErr e = settle();\n\t\tif (e != Err::Ok) return e;", "\t\tErr e = Err::Ok;")],
     "move a game into a folder", ["move a game into a folder:", "cuts inside a card call"]),
    ("a finished part of a big batch is closed as Done, not Continue",
     [("navFileOps.h", "if (journal.write(recordBytes(plan.more ? Phase::Continue : Phase::Done, plan)) != Err::Ok) {",
       "if (journal.write(recordBytes(Phase::Done, plan)) != Err::Ok) {")],
     "in parts", ["move everything out of a big folder, in parts:", "power cuts"], "full"),
    ("a batch is given up when the card has trouble reading",
     [("navFileOps.h", "\t\tif (o.refusal && cardTrouble(o.refusal.why)) {", "\t\tif (false) {")],
     "a batch that meets a card error", ["a batch that meets a card error"]),
    ("an undo stops at a step that was never done",
     [("navFileOps.h", "\t\t\tif (st == State::NotDone || st == State::Blocked) continue;", "\t\t\tif (st == State::NotDone) continue;")],
     "a clash that appears while the power is off", ["a clash that appears while the power is off"]),
    ("the old file goes before the new one is complete",
     [("navFileOpsIo.h", "\te = io.create(tmpOf(path), bytes);", "\tio.remove(path);\n\te = io.create(tmpOf(path), bytes);")],
     "move a game into a folder", ["move a game into a folder:"]),
    ("Done loses settings before their deferred save",
     [("navFileOpsNotes.h", "e = rememberSettings(notes);", "e = Err::Ok;")],
     "rename a folder", ["folder rename: settings follow even after Done before deferred save"]),
    ("a recovered settings record replaces an operator's different value",
     [("navFileOpsNotes.h", " || value!=before || value==after", " || value==after")],
     "rename a folder settings acknowledgement", ["snapshot preserves an operator's different value"]),
]


def run(cmd, **kw):
    r = subprocess.run(cmd, capture_output=True, text=True, **kw)
    if r.returncode:
        sys.stdout.write(r.stdout)
        sys.stderr.write(r.stderr)
        print("FAIL: command failed: " + " ".join(str(c) for c in cmd))
        sys.exit(1)
    return r


def main():
    for h in HEADERS:
        if not (ARM9 / "include" / h).is_file():
            print("FAIL: missing romsel_dsimenutheme/arm9/include/" + h)
            sys.exit(1)
    started = time.time()
    with tempfile.TemporaryDirectory() as td:
        td = pathlib.Path(td)
        (td / "shim").mkdir()
        (td / "shim" / "malloc.h").write_text("#include <stdlib.h>\n")   # stringtool.cpp's newlib header
        inc = ["-I", str(UNI / "include"), "-I", str(ARM9 / "include"), "-I", str(ARM9 / "source"), "-isystem", str(td / "shim")]
        san = ["-g", "-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-fno-omit-frame-pointer"]
        # inifile.cpp is the real one; stringtool.cpp only needs newlib's
        # integer-only vasiprintf mapped onto the host's vasprintf.
        objs = {"san": [], "plain": []}
        for kind, flags in (("san", san), ("plain", ["-O1"])):
            for src in ["source/common/inifile.cpp", "source/common/stringtool.cpp"]:
                o = td / (kind + "-" + pathlib.Path(src).stem + ".o")
                extra = ["-Dvasiprintf=vasprintf"] if "stringtool" in src else []
                run(["clang++", "-std=c++17", "-w", *flags, "-c", *extra, *inc, str(UNI / src), "-o", str(o)])
                objs[kind].append(str(o))
        exe = td / "nav_file_ops_test"
        # The menu's headers are held to -Wall -Wextra -Werror here.
        run(["clang++", "-std=c++17", "-Wall", "-Wextra", "-Werror", *san, *inc, str(HERE / "nav_file_ops_test.cpp"), *objs["san"], "-o", str(exe)])
        if "--controls-only" not in sys.argv:   # (for work on the controls themselves)
            (td / "card").mkdir()
            r = subprocess.run([str(exe), str(td / "card")], capture_output=True, text=True)
            sys.stdout.write(r.stdout)
            sys.stderr.write(r.stderr)
            if r.returncode:
                sys.exit(r.returncode)

        green = os.environ.get("CONTROLS_GREEN", "")
        if re.fullmatch("[0-9a-f]{9,40}", green) and "--controls-only" not in sys.argv:
            print("planted faults not run: all caught on %s, and nothing this test is built from has changed since" % green)
            return

        print("\n== negative controls: each broken rule must be caught ==")
        caught = 0
        for name, edits, only, expect, *mode in MUTANTS:
            mdir = td / ("mutant-" + str(caught))
            (mdir / "inc").mkdir(parents=True)
            texts = {h: (ARM9 / "include" / h).read_text() for h in HEADERS}
            for header, old, new in edits:
                if texts[header].count(old) != 1:
                    print("FAIL: negative control '%s' no longer applies to %s (%d matches)" % (name, header, texts[header].count(old)))
                    sys.exit(1)
                texts[header] = texts[header].replace(old, new)
            for h, t in texts.items():
                (mdir / "inc" / h).write_text(t)
            # The order store includes navFileOpsNotes.h from its own folder:
            # beside the broken copies, so it takes them, not the originals.
            (mdir / "inc" / "navFolderOrderStore.h").write_text((ARM9 / "include" / "navFolderOrderStore.h").read_text())
            mexe = mdir / "t"
            run(["clang++", "-std=c++17", "-w", "-O1", "-I", str(UNI / "include"), "-I", str(mdir / "inc"), "-I", str(ARM9 / "include"),
                 "-I", str(ARM9 / "source"), "-isystem", str(td / "shim"), str(HERE / "nav_file_ops_test.cpp"), *objs["plain"], "-o", str(mexe)])
            (mdir / "card").mkdir()
            quick = [] if mode == ["full"] else ["--quick"]
            m = subprocess.run([str(mexe), str(mdir / "card"), *quick, "--only", only], capture_output=True, text=True)
            hit = any(line.startswith("FAIL: ") and all(e in line for e in expect) for line in m.stdout.splitlines())
            if m.returncode == 0 or not hit:
                print("FAIL: negative control '%s' was NOT caught (expected a failing check holding %s)" % (name, expect))
                sys.stdout.write(m.stdout[-3000:])
                sys.exit(1)
            caught += 1
            print("PASS: caught - %s" % name)
        print("PASS: all %d negative controls caught (%.0f s in all)" % (caught, time.time() - started))


if __name__ == "__main__":
    main()
