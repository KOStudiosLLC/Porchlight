#!/usr/bin/env python3
"""The four buttons (L+R+START+SELECT) end a game after two seconds, but not when the game has started itself again with them and they are
still down. Takes endsGame() and what reset() sets out of ce7's own source, so that a change of one without the other is found:
once "never" was 60 * 2 + 1 for a test of == 120, and the test became > 120 (the console restarted one picture after the game had).
Runs on the host: python3 tests/home_held_buttons_test.py; for the other engine with arm7_dsiware behind it."""
import re, subprocess, sys, tempfile
from pathlib import Path

which = sys.argv[1] if len(sys.argv) > 1 else "arm7"      # arm7: DS games and DSi games; arm7_dsiware: titles for the DSi only
src = (Path(__file__).resolve().parents[1] / "retail/cardenginei" / which / "source/cardengine.c").read_text()
ends = re.search(r"static bool (?:__attribute__\(\(noinline\)\) )?endsGame\(.*?\n}\n", src, re.S)
held = re.search(r"#define HELD_ALREADY .*", src)
reset = re.search(r"\n(?:COLD )?void reset\((?:const bool downloadedSrl|void)\) \{\n(.*?)\n}\n", src, re.S)
if not (ends and held and reset): sys.exit("home_held_buttons_test: endsGame, HELD_ALREADY or reset() not found")
sets = re.findall(r"^\tsoftResetTimer = (.*?);", reset[1], re.M)
if len(sets) != 1: sys.exit("home_held_buttons_test: reset() sets softResetTimer %d times, not once" % len(sets))
if "endsGame(KEY_L | KEY_R | KEY_START | KEY_SELECT, &softResetTimer)" not in src: sys.exit("home_held_buttons_test: the four buttons no longer go through endsGame")

PROGRAM = r"""
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
typedef uint32_t u32; typedef uint16_t u16; typedef volatile uint16_t vu16;
static u32 REG_KEYINPUT, valueBits; static int saveMutex, saveTimer, softResetTimer; enum { cardInSlot = 1 , saveOnSlot = 1 << 27};
static void slot1SaveSeen(void) {}
static bool saveUnderWay(int pictures) { return saveTimer && saveTimer <= pictures; }
%s
%s
static int after(int pictures, bool down) {          /* the picture at which the console would restart, 0: none */
    REG_KEYINPUT = down ? 0 : 0x30C;
    for (int i = 1; i <= pictures; ++i) if (endsGame(0x30C, &softResetTimer)) return i;
    return 0;
}
#define SAY(what, is, right) do { const int v = (is); printf("%%-78s %%d%%s\n", what, v, v == (right) ? "" : "  WRONG"); bad |= v != (right); } while (0)
int main(void) {
    int bad = 0;
    SAY("held, a game that does not know them: the console restarts at picture", after(1000, true), 121);
    softResetTimer = 0; after(3, true); softResetTimer = %s;
    SAY("the game has started itself again, still held for an hour: no restart", after(60 * 3600, true), 0);
    after(1, false);
    SAY("let go for one picture and held again: restarts at picture", after(1000, true), 121);
    softResetTimer = 0; saveTimer = 30;
    SAY("held while the save is being written on and on: left after 20 seconds", after(5000, true), 1201);
    saveTimer = 0; softResetTimer = 0; after(119, true); after(1, false);
    SAY("let go just before the two seconds are over, held again: at picture", after(1000, true), 121);
    return bad;
}
"""
with tempfile.TemporaryDirectory() as d:
    c = Path(d) / "held.c"
    def run(value):
        c.write_text(PROGRAM % (held[0], ends[0], value)); subprocess.run(["cc", "-fwrapv", "-O1", "-w", "-o", d + "/held", str(c)], check=True)
        return subprocess.run([d + "/held"], capture_output=True, text=True)
    r = run(sets[0]); print(r.stdout, end="")
    if r.returncode: sys.exit("home_held_buttons_test: WRONG")
    if not run("60 * 2 + 1").returncode: sys.exit("home_held_buttons_test: the old value is not found wrong: the test itself is broken")
print("home_held_buttons_test: %s right; and 60 * 2 + 1 is found wrong" % which)
