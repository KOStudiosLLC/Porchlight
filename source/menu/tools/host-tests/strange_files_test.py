#!/usr/bin/env python3
"""A stranger's SD card: every reader of the card's files on good, cut, wrong and random files (tools/card-fuzz/run.py says how), one
second each: about two minutes and a half. As 32-bit programs where a compiler for them is there (CARD32, or its usual place)."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os, subprocess, sys
from pathlib import Path
run = Path(__file__).resolve().parents[1] / 'card-fuzz/run.py'
usual = Path.home() / 'dsi-rig/files/m32/cxx32'
env = dict(os.environ)
if 'CARD32' not in env and usual.exists(): env['CARD32'] = str(usual)
sys.exit(subprocess.run([sys.executable, '-B', str(run), '--seconds', '1', '--jobs', '6'], env=env).returncode)
