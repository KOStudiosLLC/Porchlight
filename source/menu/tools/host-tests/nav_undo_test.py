#!/usr/bin/env python3
"""Undo and "Deleted": where the row's loop hands over to navUndo.cpp. What the changes do on the card is in nav_file_ops_card_test, nav_file_ops_test and
nav_deleted_power_cut_test, the way back of a move in nav_undo_back_test; what the bar says in footer_strip_test. Here: that B is asked before it leads out, that nothing starts from "Deleted", that only
what comes back goes without a question, and that Home has it only where it writes itself."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ARM = ROOT / "romsel_dsimenutheme/arm9"
FILES = {
    "browse": ARM / "source/fileBrowse.cpp", "undo": ARM / "source/navUndo.cpp", "head": ARM / "source/navUndo.h", "library": ARM / "source/navLibrary.cpp",
    "menu": ARM / "source/navFileOpsMenu.cpp", "header": ARM / "source/navHistory.cpp", "bar": ARM / "source/graphics/navFooter.cpp", "drawn": ARM / "source/graphics/graphics.cpp",
    "settings": ROOT / "universal/source/common/twlmenusettings.cpp", "listing": ARM / "source/navListing.h", "found": ARM / "include/navGamesFound.h", "games": ARM / "source/navGames.cpp",
}
sources = {k: p.read_text(encoding="utf-8") for k, p in FILES.items()}


def errors(s):
    b, u, h = s["browse"], s["undo"], s["head"]
    publish = b[b.index("static int navRowInPlace("):b.index("static void navGamesRenewed(")]
    queue = b[b.index("static bool navFileOpsQueue("):b.index("static bool navCardLooksOnly() {")]
    asks = u[u.index("bool removes(const std::string &title) {"):]
    checks = {
        "B takes the change back before it leads anywhere": -1 < b.find("if (NavUndo::pressed(pressed)) {") < b.find("if (navLibraryRecent() && NavGames::on() && ((pressed | held) & KEY_B))"),
        "B is not begun early while it takes something back": "here.size() > here.find('/') + 1 && !NavUndo::offered()) aside |= KEY_B;" in b,
        "any other key ends the offer": re.search(r"if \(offered\(\) && \(keys & KEY_B\)\) return true;\s*over\(\);\s*return false;", u) is not None,
        "the row before the change is remembered, and put back": "NavUndo::queued(out.plan, navFileOpsRows, navOrderStore);" in queue and u.count("rows.was = before;") == 2,
        "the offer comes with the row that shows the change": "NavUndo::published(navFileOpsSucceeded ? &navFileOpsSession().plan() : nullptr);" in publish
            and "navFileOpsSucceeded = false;" in publish[publish.index("navFileOpsDidFinish("):],
        "every list knows whether it is the folder's": b.count("NavUndo::listed(") == 3 and b.count("NavUndo::stands(") == 2,
        "nothing starts from in there": -1 < b.find("if (NavUndo::here()) {   // it is put back, not started") < b.find("bool proceedToLaunch=cartridgePlay;")
            and "gameCaseAvailable() && !NavUndo::here() &&" in b and "if (NavUndo::here() && (pressed & KEY_Y))" in b,
        "and its tiles say so": "if (NavUndo::here()) return !NavUndo::asks() ? NavUndo::sinks() ? NavSelectionAction::Remove : NavSelectionAction::Restore" in s["library"],
        "nor from Home or in another look: nobody stands in it there": "if (!navLibraryEnabled()) leaveDeleted();" in s["library"]
            and re.search(r"now = folder;\n#ifdef HOME_GUEST\n    leaveDeleted\(\);\n#endif", s["library"]) is not None
            and "NavFileOps::within(now, NavFileOps::deletedFolder(device))) return;" in s["library"],
        "nor in the other start programs": s["settings"].count("ROM_FOLDER\", keptFolder(romfolder[") == 2,
        "nor from Recent": "|| NavFileOps::within(p, NavFileOps::deletedFolder(NavFileOps::deviceOf(p)));" in s["library"],
        "the bar goes by what is offered now": "(NavUndo::offered() ? NavArb::FUndo : 0)" in s["bar"],
        "the word on the key changes with the question": "(NavUndo::asks() << 8) + (NavUndo::counts() << 9);" in s["drawn"] and "stands != tileWas" in s["drawn"],
        "what came back or went for good is named by its title": s["menu"].count("if (!out.refusal) out.plan.title=title;") == 2,
        "with 60 in it the oldest goes only when the deletion can no longer be undone": "if (!tooMany || offered() || inside || navLibraryRecent()) return false;" in u and u.count("tooMany = true;") == 1
            and "writeQuiet && movingApp == -1 && !navInputPending() && !navCardBudgetTaken()) navDeletedMakesRoom(dirContents[scrn]);" in b,
        "and is named, by itself, or first of two when it had to go before": "} else if (madeRoom) offerLine = named(STR_FO_OLDEST_GONE, title);" in u and "if (!gone.empty()) { over(); offerLine = gone; }" in u
            and "return !wentLine.empty() && vblankCount - saidAt < FirstLine ? wentLine : offerLine;" in u and s["menu"].count(".title=gameTitle(") == 2 and "if (headerSays && headerPath != NavUndo::line()) {" in s["header"],
        "the last one out closes the folder, and the line about it stays": "if (navDeletedCloses()) { pressed = held = KEY_B; continue; }\n\t\t\t\t\t\tnavFileOpsPublish(scrn, dirContents);" in b
            and "if (!navFileOpsSucceeded || !NavUndo::leaves()) return false;" in b and "if (leaving) return leaving = false;" in u and "deleted()) && !something();" in u,
        "a card is full until something went for good": "Op::RemoveDeleted) tooFull = false;" in u,
        "nothing is lifted there": "!ms().kioskMode && !NavUndo::here();" in b,
        "for good only after the question": b.count(".removeForGood(") == 1 and "if (yes && !navFileOpsQueue(NavFileMenu::Planner().removeForGood(" in b
            and "const bool yes = NavUndo::removes(title);" in b,
        "yes is a held A, counted from the refresh the word for it is there": "if (!counting && vblankCount - shown >= StandsFor) { input.shown(); counting = true; }" in asks
            and "hold.step(raw & KEY_A, raw & OtherKeys, frames, counting)" in asks and asks.count("yes = true;") == 1,
        "the folder is no game folder and no folder of the card's list": "NavFileOps::DeletedFolder})" in s["found"] and "strcasecmp(name, NavFileOps::DeletedFolder) == 0) return true;" in s["listing"],
        "B leads out of it to its own tile": "if (NavUndo::at(folder)) return NavFileOps::deletedFolder(device());" in s["games"],
        "a way back has none of its own": "if (takingBack) { takingBack = false; return; }" in u and "takingBack = !out.refusal;" in u,
        "an order is offered back only once the new one lies on the card": -1 < b.find("NavUndo::ordering(folder, navOrderStore);") < b.find("if (result == NavFolderOrder::Drop::Saved) {") < b.find("if (overAside.empty()) NavUndo::ordered();"),
        "SELECT ends the offer too": -1 < b.find("if (navSelectMenuRequested || navDefaultFolderRequested) NavUndo::pressed(KEY_SELECT);") < b.find("if (NavUndo::pressed(pressed)) {"),
        "only what went comes back": "else if (offer.op == Op::Move || offer.op == Op::DropCreate || offer.op == Op::Rename) NavFileOps::onlyWhatWent(out.plan, offer, offer.op == Op::Move ? offer.name : select, was);" in u and "was.toHadNone = NavFileOps::givesFirstOrder(plan, orders);" in u,
        "Home has it only where it writes to the card itself": "inline bool pressed(unsigned) { return false; }" in h and "inline constexpr bool here() { return false; }" in h and u.count("#if !defined(HOME_GUEST) || HOME_WRITES") == 1 and h.count("#if !defined(HOME_GUEST) || HOME_WRITES") == 1,
    }
    return [k for k, ok in checks.items() if not ok]


bad = errors(sources)
assert not bad, "FAIL: " + "; ".join(bad)
CONTROLS = [
    ("browse", "&& !NavUndo::offered()) aside |= KEY_B;", ") aside |= KEY_B;"),
    ("browse", "if (NavUndo::pressed(pressed)) {", "if (false) {"),
    ("browse", "navFileOpsSucceeded = false;   // said once", "// said once"),
    ("browse", "gameCaseAvailable() && !NavUndo::here() &&", "gameCaseAvailable() &&"),
    ("browse", "const bool yes = NavUndo::removes(title);", "const bool yes = true;"),
    ("undo", "frames, counting);", "frames, true);"),
    ("undo", "if (!offerWord.empty() && NavFileOps::samePath(from, plan.to)) rows.was = before;", "if (false) ;"),
    ("undo", "if (takingBack) { takingBack = false; return; }", ""),
    ("browse", "if (overAside.empty()) NavUndo::ordered();", ""),
    ("browse", "if (navSelectMenuRequested || navDefaultFolderRequested) NavUndo::pressed(KEY_SELECT);", ""),
    ("undo", "offer.op == Op::Move || offer.op == Op::DropCreate || offer.op == Op::Rename) NavFileOps::", "offer.op == Op::Move || offer.op == Op::DropCreate) NavFileOps::"),
    ("library", "if (NavUndo::here()) return", "if (false) return"),
    ("found", ", NavFileOps::DeletedFolder})", "})"),
    ("library", "#ifdef HOME_GUEST\n    leaveDeleted();\n#endif\n", ""),
    ("library", " || NavFileOps::within(p, NavFileOps::deletedFolder(NavFileOps::deviceOf(p)))", ""),
    ("settings", "\"SECONDARY_ROM_FOLDER\", keptFolder(romfolder[1])", "\"SECONDARY_ROM_FOLDER\", romfolder[1]"),
    ("undo", "	if (leaving) return leaving = false;\n", ""),
    ("undo", "if (!tooMany || offered() ||", "if (!tooMany ||"),
    ("undo", "} else if (madeRoom) offerLine = named(STR_FO_OLDEST_GONE, title);", "}"),
    ("header", "headerPath != NavUndo::line()", "NavUndo::line().empty()"),
    ("bar", "(NavUndo::offered() ? NavArb::FUndo : 0)", "0"),
    ("drawn", " + (NavUndo::counts() << 9)", ""),
]
for where, old, new in CONTROLS:
    assert sources[where].count(old) == 1, "FAIL: control no longer matches: " + old
    assert errors({**sources, where: sources[where].replace(old, new)}), "FAIL: broken rule not detected: " + old
print("PASS undo and Deleted: 28 rules of the row's loop; all %d broken ones detected" % len(CONTROLS))
