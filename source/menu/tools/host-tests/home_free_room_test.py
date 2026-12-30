#!/usr/bin/env python3
"""Where the menu lets FatFs look for free room (homePlacesMake.h, placeRoom): a long stretch, and found in a few calls. home_free_room_test.cpp says the rest."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, subprocess, sys, tempfile
H = pathlib.Path(__file__).resolve().parent; R = H.parents[1]
with tempfile.TemporaryDirectory(prefix="home-free-room.") as d:
    subprocess.run(["clang++", "-std=c++17", "-O2", "-w", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-I", str(R / "universal/include"), str(H / "home_free_room_test.cpp"), "-o", d + "/t"], check=True)
    sys.exit(subprocess.run([d + "/t"]).returncode)
