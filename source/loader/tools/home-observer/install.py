#!/usr/bin/env python3
"""Install observer into an explicitly supplied private melonDS source snapshot."""
from pathlib import Path
import argparse, shutil
p=argparse.ArgumentParser();p.add_argument('source',type=Path);a=p.parse_args();root=a.source.resolve();here=Path(__file__).resolve().parent
assert not (root/'.git').exists(),'Use an exported private snapshot, never a shared checkout'
assert not (root/'src/HomeObserver.cpp').exists(),'Observer already installed'
def edit(name,old,new,count):
 f=root/name;s=f.read_text();assert s.count(old)==count,(name,s.count(old),count);f.write_text(s.replace(old,new))
edit('src/ARM.cpp','#include "ARM.h"','#include "ARM.h"\n#include "HomeObserver.h"',1)
edit('src/ARM.cpp','                // actually execute','                if (HomeObserverEnabled) HomeObserveInstruction(*this);\n                // actually execute',4)
edit('src/NDS.cpp','#include "NDS.h"','#include "NDS.h"\n#include "HomeObserver.h"',1)
edit('src/NDS.cpp','    NumFrames++;','    if (HomeObserverEnabled) HomeObserveFrame(*this, SysTimestamp);\n    NumFrames++;',1)
edit('src/CMakeLists.txt','    ARM.cpp','    ARM.cpp\n    HomeObserver.cpp',1)
for name in ('HomeObserver.h','HomeObserver.cpp'):shutil.copyfile(here/name,root/'src'/name)
print('Observer installed; compile separately with JIT OFF and software renderer')
