#!/usr/bin/env python3
"""make-menu-ld.py CALICO_DS9_LD OUT: Calico's linker script with one section more, .cold.gate behind .main.

The gates of the cold pages (source/coldPages.h) must be there in DS mode too. A section that a script does not name goes
behind the last code section, and in a menu with updates that is .twl, which only DSi mode loads. Nothing else is changed.
Stops when Calico's .main is not written as it was: look at it then."""
import re
import sys

text = open(sys.argv[1]).read()
main = re.findall(r'^\t\.main : \{\n.*?^\t\} >main AT>lma9 :main = 0xff\n', text, re.M | re.S)
if len(main) != 1 or '.cold.gate' in text:
    sys.exit("make-menu-ld: Calico's ds9.ld has another .main now: look at it")
gate = '\n\t.cold.gate : ALIGN_WITH_INPUT {\n\t\t*(.cold.gate)\n\t\t. = ALIGN(4);\n\t} >main AT>lma9 :main = 0xff\n'
open(sys.argv[2], 'w').write(text.replace(main[0], main[0] + gate))
