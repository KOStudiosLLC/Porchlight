#!/usr/bin/env python3
"""hb_watch_frame_test.py
The handler of the write watch (homehud/source/sv_watch_abort.s) and the four words that the console's exception code leaves for it. That code stores
them before it turns the protection unit off, so where a program has the place cached (BlocksDS from January 2027 on: all of main memory) they are in the
data cache and nowhere else. Dropped from there, the handler went back to wherever an older exception had come from: RoBrew, and apvp on its menu, stood
still at a tap on POWER. No emulator without a data cache shows that, so the text is looked at: between the entry and its last way out nothing drops a line."""
from pathlib import Path
import re
source = (Path(__file__).resolve().parents[1] / 'retail/homehud/source/sv_watch_abort.s').read_text()
code = re.sub(r'/\*.*?\*/', '', source, flags=re.S)
code = '\n'.join(line.split('@')[0] for line in code.splitlines())
handler = re.search(r'^hsvWatchAbort:\n(.*?)^\s*\.pool', code, re.S | re.M).group(1)
assert 'bx    lr' in handler and 'hsvWatchNote' in handler, 'the handler was not found whole'
drops = re.findall(r'mcr\s+p15,\s*0,\s*\w+,\s*c7,\s*c6,\s*\d', handler)         # data cache: all of it, a line by address, a line by place
assert not drops, f'the handler drops data cache lines: {drops}'
print('PASS the watch keeps the words of the exception it is called for')
