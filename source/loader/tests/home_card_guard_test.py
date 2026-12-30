#!/usr/bin/env python3
"""While a game waits its files on the card are nobody's (home_card_guard.h). With controls that must fail."""
import subprocess, tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[1]; I = R / "retail/common/include"; H = (I / "home_card_guard.h").read_text()
CONTROLS = [("c < stop && c < end", "c < stop && c + 1u < end"),
            ("r->first > first ? r->first : first", "first"),
            ("copies && sector >= p->fatSectors", "0"),
            ("c + 1u < stop ? c + 1u : r->next", "c + 1u"),
            ("p->fsInfo && sector == p->fsInfo", "1"),
            ("& 0xFFFu", "& 0xFFFFu"),
            ("first >= p->clusters", "0"),
            ("is + 8u", "is + 9u"),
            ("first += 2u", "first += 1u")]


def run(text, *flags):
    with tempfile.TemporaryDirectory() as t:
        (Path(t) / "home_card_guard.h").write_text(text)
        subprocess.run(["cc", "-std=c11", "-O1", "-w", *flags, "-I" + t, "-I" + str(I), str(R / "tests/home_card_guard_test.c"), "-o", t + "/x"], check=True)
        return subprocess.run([t + "/x"], capture_output=True, text=True)


r = run(H, "-fsanitize=address,undefined"); assert r.returncode == 0, r.stdout + r.stderr[-1500:]; print(r.stdout.strip())
for a, b in CONTROLS:
    assert H.count(a) == 1, (a, H.count(a)); assert run(H.replace(a, b)).returncode, "goes through: " + b
print("home_card_guard_test: ok, %d controls fail" % len(CONTROLS))
