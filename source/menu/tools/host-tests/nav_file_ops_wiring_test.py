#!/usr/bin/env python3
"""Tripwires for production menu wiring; the card/session probe tests behaviour."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ARM = ROOT / "romsel_dsimenutheme/arm9"
sources = {
    "browse": (ARM / "source/fileBrowse.cpp").read_text(),
    "boot": (ROOT / "universal/arm9/source/mainAll.cpp").read_text(),
    "owner": (ARM / "source/navFileOpsMenu.cpp").read_text(),
    "session": (ARM / "include/navFileOpsSession.h").read_text(),
    "card": (ARM / "source/navFileOpsCard.cpp").read_text(),
    "footer": (ARM / "source/graphics/navFooter.cpp").read_text(),
    "undo": (ARM / "source/navUndo.cpp").read_text(),
}

def starts(browse):
    """Every launch...() of the row and the SELECT sheet that starts another program from the card: its text up to that start."""
    code = re.sub(r"/\*.*?\*/|//[^\n]*", "", browse.replace("\r", ""), flags=re.S)
    whole = re.findall(r"^void (launch\w+)\([^;{]*\) \{(.*?)^\}", code, flags=re.S | re.M)
    return {name: body.split("runNdsFile(")[0] for name, body in whole if "runNdsFile(" in body}


def errors(s):
    b, boot, owner, session, card, footer, undo = (s[x] for x in ("browse", "boot", "owner", "session", "card", "footer", "undo"))
    quiet = b[b.index("static bool navFileOpsQuietStep"):b.index("static void navGamesRenewed(")]
    checks = {
        "recovery before settings and hooks": "navFileOpsRecover()" in boot and boot.index("navFileOpsRecover()") < boot.index("navHookStart();") < boot.index("\n\tms();"),
        "quiet start and next": "if (!busy_ || !writeQuiet) return false;" in session and "runner_.next() : runner_.start(plan_)" in session,
        "one card-budget owner": "if (fileOpsBusy && writeQuiet && !navInputPending() && !navCardBudgetTaken())" in b and "navFileOpsService(writeQuiet, navFileOpsRowsCommitted)" in b,
        "reload owners": 'navOrderStore.setPath(""); navOrderStore.setPath(gameOrderIniPath);' in b and "navLibraryReload();" in b,
        "rescan restores title and controls": "bannerTextShown = false;" in quiet and "navKeyCatcherViewChanging();" in quiet,
        "completion stays in Browse": 'if (navFileOpsQuietStep(writeQuiet)) return "null"' not in b and "navFileOpsPublish(scrn, dirContents);" in b,
        "no old reload selection after cancel": "navFileOpsRelist" not in b,
        "committed parts feed RAM rows": "if (committed) committed(plan_);" in session and "navFileOpsRowsFollow(navFileOpsRows, plan, navFileOpsReadEntry)" in b and "rows.committed(*plan, read)" in owner,
        "cache republished with fresh signature": "NavListingCache::store(kept.folder.c_str(), navListingSignature(kept.folder.c_str(), navActiveExtensionList)" in b,
        "no rescan in publication": "getDirectoryContents(" not in quiet and "navFileOpsDidFinish(p.op, p.to.c_str())" in quiet,
        "committed recovery part follows settings": "result.plan.notes.begin(), result.plan.notes.end()" in owner,
        "settings stay with owner": all("&ms()." + x in owner for x in ("romPath[0]", "romPath[1]", "romfolder[0]", "romfolder[1]", "defaultRomfolder[0]", "defaultRomfolder[1]")) and "FileNotes::followSavedSetting(notes->savedSettings,keys[i],*values[i])" in owner,
        "settings acknowledgement follows RAM application": "settingsFollowApplied=true;" in owner and "!settingsFollowApplied" in owner and "return notes->settingsSaved()==NavFileOps::Err::Ok;" in owner and "if(!page || !acknowledged())return false;" in owner and "session && session->busy()" in owner and "settingsFollowApplied=false;" in owner,
        "durable settings consumed once after boot": owner.count("settingsRecoveryPending=true;")==2 and "const bool recorded=settingsRecoveryPending &&" in owner and "settingsRecoveryPending=false;" in owner,
        "fresh install settles before allocation": session.index("Err ready = files_.settle();") < session.index("ready = ensureFolder(parentOf(*path));"),
        "UP is read only": "fileOpsLiftParent" in b and "fileOpsOriginFolder, fileOpsCarried.name" in b,
        "cancel restores origin": "listing = fileOpsOriginListing;" in b,
        "all menu actions wired": all(x in b for x in (".dropCreate(", ".createFolder(", ".moveAllOut(", "NavUndo::remove(", "NavUndo::back(", "NavUndo::restore(", ".removeForGood(", ".deleteFolder(", "NavFileMenu::hide(")) and "setHiddenChecked(" in owner
            and all(x in undo for x in (".putAway(", ".putBack(", ".deleteGame(")),
        "new-folder hint inside menu header": "canCreateFolder ? STR_FO_NEW_SHORTCUT : STR_SELECT_MENU" in b and "176, STR_FO_NEW_SHORTCUT" not in b,
        "new prompt uses registry ownership and shown gate": "NavDialogInput dialogInput(NavArb::CtxDialog);" in b and "int selected = 0;" in b and "intent == NavArb::ActDialogOk" in b and "dialogInput.shown();" in b,
        "no key offered while none answers": "const bool fileOpsBusy = navBrowseWorks();" in b and "bool navBrowseWorks() { return navFileOpsSession().busy() || !navFileOpsHiddenPath.empty(); }" in b
            and -1 < footer.find("if (navBrowseWorks()) return false;") < footer.find("NavFooter::barStrip("),
        "no truncating card opens": '"wb"' not in card and 'O_TRUNC' not in card and 'O_WRONLY | O_CREAT | O_EXCL' in card,
        "checked durability": all(x in card for x in ("fsync(fd)", "close(fd)", "fflush(f)", "fsync(fileno(f))", "fclose(f)")),
    }
    # on a card that needs a check nothing starts that writes to it, or that reads what could not be written (nds-bootstrap.ini)
    asked = starts(s["browse"])
    checks["a card that needs a check starts nothing"] = len(asked) >= 6 and all("if (navCardLooksOnly()) return;" in b for b in asked.values())
    return [name for name, ok in checks.items() if not ok]

bad = errors(sources)
assert not bad, "FAIL: " + ", ".join(bad)
print("PASS file-operation wiring: recovery order, quiet writes, owners, actions, cancel and checked I/O")
for source, old, new in [
    ("boot", "navFileOpsRecover()", "missingRecovery()"),
    ("session", "!busy_ || !writeQuiet", "!busy_"),
    ("browse", "navFileOpsService(writeQuiet, navFileOpsRowsCommitted)", "navFileOpsService(true, navFileOpsRowsCommitted)"),
    ("browse", "navLibraryReload();", ""),
    ("owner", "&ms().romfolder[0]", "&ms().wrongFolder[0]"),
    ("browse", "listing = fileOpsOriginListing;", ""),
    ("card", "O_WRONLY | O_CREAT | O_EXCL", "O_WRONLY | O_CREAT | O_TRUNC"),
    ("browse", "navFileOpsPublish(scrn, dirContents);", 'return "null";'),
    ("session", "if (committed) committed(plan_);", ""),
    ("owner", "settingsRecoveryPending=false;", ""),
    ("footer", "if (navBrowseWorks()) return false;", ""),
]+[("browse", name, None) for name in starts(sources["browse"])]:
    mutated = dict(sources)
    assert old in mutated[source]
    if new is None:   # this one start forgets to ask
        at = mutated[source].index("void " + old + "(")
        rest = mutated[source][at:].replace("if (navCardLooksOnly()) return;", "", 1)
        mutated[source] = mutated[source][:at] + rest
        assert errors(mutated), "FAIL undetected negative control: " + old + "() does not ask"
        continue
    mutated[source] = mutated[source].replace(old, new)
    assert errors(mutated), "FAIL undetected negative control: " + old
print("PASS file-operation wiring: all %d broken-wiring controls detected" % (11 + len(starts(sources["browse"]))))
