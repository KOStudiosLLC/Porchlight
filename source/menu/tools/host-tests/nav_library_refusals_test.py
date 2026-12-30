#!/usr/bin/env python3
"""Tripwires for the library actions' refusals and guards in Browse.

What they hold: an unfinished file change shows its line and restarts instead
of hanging; the lid or a Power tap puts a lifted entry back before the stylus
can be read as let go; only the owner's own X opens a prompt; every refusal
line fits the notice pill. The emulator scenes show the behaviour; these stop
the wiring from being taken out unnoticed.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SOURCE = (ROOT / "romsel_dsimenutheme/arm9/source/fileBrowse.cpp").read_text()
PILL_ROW = 24  # navHudNotice.cpp: char text[2][25]


def before(text, first, second):
    """`first` is there and comes before `second`."""
    return first in text and second in text and text.index(first) < text.index(second)


def errors(b):
    quiet = b[b.index("static bool navFileOpsQuietStep"):b.index("static void navFileOpsPublish")]
    restart = b[b.index("[[noreturn]] static void navRestartConsole"):b.index("static bool navFileOpsReadEntry")]
    carry = b[b.index("bool carryLidShut = navInputLidClosed();"):b.index("navCarryButtonsEnd();")]
    refuse = b[b.index("static void navRefuse(NavRefusal::Line line)"):b.index("static int navFileOpsQuestion(")]
    rows = re.findall(r'(?:first|second) = "([^"]*)"', refuse)
    checks = {
        "unfinished change never hangs": "for (;;) swiWaitForVBlank();" not in quiet and quiet.count("navFileOpsRestartToFinish();") == 2,
        "restart shows its line first and saves nothing": before(restart, "fifoSendValue32(FIFO_USER_02, 1);", "navFileOpsQuestion(") and restart.count("navRestartConsole();") == 2
            and "navFlushSaveSettings" not in restart and "navDeferSaveSettings" not in restart and 'u"\\uE000 Restart"' in restart,
        "lid read before the frame that sleeps on it": before(carry, "bool carryLidShut = navInputLidClosed();", "bgOperations(false);")
            and before(carry, "navStreamPageSlot(listing,", "carryLidShut = navInputLidClosed();   // before the next pass") ,
        "Power tap is the reply's rising edge": "const bool carryPowerTapped = carryPowerNow && !carryPowerWas;" in carry
            and "carryPutBack = carryPutBack || carryPowerTapped;" in carry,
        "put back wins over the let-go stylus": before(carry, "if (carryPutBack) {", "asked = CarryEnd::Dropped;   // let go to drop"),
        "put back wins over the keys": before(carry, "if (carryPutBack) {", "else if (pressed & (KEY_A | KEY_X)) asked = CarryEnd::Dropped;"),
        "only the owner's X opens a prompt": "const unsigned ownX = HG_WRITE_VALUE(pressed & ~navHookOtherKeys() & KEY_X, navLibraryRecent() ? pressed & KEY_X : 0u);" in b and b.count("const unsigned ownX = ") == 1
            and "if (HG_WRITE_VALUE(true, false) && (((ownX & pressed) && !carryByX) || carryHidePrompt || folderWants)" in b
            and "if (ownX && (pressed & KEY_X) && navLibraryRecent()" in b and "(((ownX & pressed) && !carryByX) || carryHidePrompt || folderWants)" in b
            and "(pressed & KEY_X) && navLibraryRecent()" not in b.replace("ownX && (pressed & KEY_X) && navLibraryRecent()", ""),
        "the lift still masks a hook's keys": "(pressed & ~navHookOtherKeys() & KEY_X) && carryByX" in b,
        "every refusal has a sound": before(refuse, "snd().playWrong();", "if (!navLibraryEnabled()) return;"),
        "refusal lines fit the pill": len(rows) >= 7 and all(0 < len(r) <= PILL_ROW for r in rows),
        "Y with deleting off says why": "else navRefuse(NavRefusal::HideOff);" in carry,
        "the Back tile says why": "navRefuse(NavRefusal::Back);\n\t\t\t\tnavBackTileShake();" in b,
        "no start failure halts": "STR_START_FAILED_ERROR.c_str(), err);\n\tfadeType = true;\n\tprintLarge(false, 4, 4, text);\n\tstop();" not in b
            and sorted(re.findall(r'navStartFailed\("([^"]+)", err\);', b)) ==
                sorted(["the classic menu", "Settings", "the updates", "The menu", "The menu", "the manual", "the game card"]),
        "launch warnings say what B and A do": b.count("STR_B_A_OK_X_DONT_SHOW") == 1 and b.count("navLaunchWarningHint()") == 4
            and 'return STR_B_BACK + "  " + STR_A_OK + "  " + stock.substr(x);' in b,
        "a refused hold is not a tap": "navRefuse(holdRefusal);" in b and "while (keysHeld() & KEY_TOUCH);" in b[b.find("navRefuse(holdRefusal);"):b.find("navRefuse(holdRefusal);") + 260],
    }
    return [name for name, ok in checks.items() if not ok]


bad = errors(SOURCE)
assert not bad, "FAIL: " + ", ".join(bad)
print("PASS library refusals: no hang, lid and Power put back, owner-only prompts, lines fit the pill")
for old, new in [
    ("\t\t\t\tnavFileOpsRestartToFinish(); // never activate an unverified row", "\t\t\t\tfor (;;) swiWaitForVBlank();"),
    ("\tlaunchWaitForKeysUp();   // nothing held reaches the next start\n\tfifoSendValue32(FIFO_USER_02, 1);", "\tnavFlushSaveSettings();\n\tfifoSendValue32(FIFO_USER_02, 1);"),
    ("const bool carryPowerTapped = carryPowerNow && !carryPowerWas;", "const bool carryPowerTapped = carryPowerNow;"),
    ("\t\t\t\t\tcarryLidShut = navInputLidClosed();   // before the next pass's bgOperations()\n", ""),
    ("\t\t\t\t\tif (carryPutBack) {\n", "\t\t\t\t\tif (false) {\n"),
    ("const unsigned ownX = HG_WRITE_VALUE(pressed & ~navHookOtherKeys() & KEY_X, navLibraryRecent() ? pressed & KEY_X : 0u);", "const unsigned ownX = HG_WRITE_VALUE(pressed & KEY_X, navLibraryRecent() ? pressed & KEY_X : 0u);"),
    ("const unsigned ownX = HG_WRITE_VALUE(pressed & ~navHookOtherKeys() & KEY_X, navLibraryRecent() ? pressed & KEY_X : 0u);", "const unsigned ownX = HG_WRITE_VALUE(pressed & ~navHookOtherKeys() & KEY_X, pressed & KEY_X);"),
    ("if (ownX && (pressed & KEY_X) && navLibraryRecent()", "if ((pressed & KEY_X) && navLibraryRecent()"),
    ('second = "turned off in Settings"', 'second = "are turned off in the Settings now"'),
    ("else navRefuse(NavRefusal::HideOff);", "else snd().playWrong();"),
    ("\tnavStartFailed(\"Settings\", err);", "\tstop();"),
]:
    assert old in SOURCE, "control anchor missing: " + old[:50]
    assert errors(SOURCE.replace(old, new)), "FAIL undetected negative control: " + old[:50]
print("PASS library refusals: all 11 broken-wiring controls detected")
