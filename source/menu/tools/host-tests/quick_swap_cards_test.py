"""Rows of cards painted by a plan against the same cards painted whole, one over the other."""
import desk_gate
import subprocess as sp,tempfile
from pathlib import Path
here=Path(__file__).resolve(); src=here.parents[2]/'romsel_dsimenutheme/arm9/source'
with tempfile.TemporaryDirectory() as tmp:
 out=Path(tmp)/'proof'
 sp.run(['c++','-std=c++17','-Wall','-O1','-fsanitize=address,undefined','-fno-sanitize-recover=all','-I',str(src),str(here.with_suffix('.cpp')),'-o',str(out)],check=True)
 sp.run([str(out)],check=True)
