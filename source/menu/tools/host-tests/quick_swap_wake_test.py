"""Drive the production upper-screen controller with recorded-style transfer counts."""
import desk_gate
import subprocess as sp,tempfile
from pathlib import Path
src=Path(__file__).resolve().parents[2]/'romsel_dsimenutheme/arm9/source'
page=(src/'quickSwapPage.cpp').read_text()
ctrl=page[page.index('void enters(u32 now) {'):page.index("__attribute__((noinline)) void refresh")]
with tempfile.TemporaryDirectory() as tmp:
 f=Path(tmp)/'proof.cpp'
 f.write_text(Path(__file__).with_suffix('.cpp').read_text().replace('// INSERT_CONTROLLER',ctrl))
 sp.run(['c++','-std=c++17','-Werror','-Wall','-O1','-fsanitize=address,undefined','-fno-sanitize-recover=all','-I',str(src),str(f),'-o',str(f.with_suffix(''))],check=True)
 sp.run([str(f.with_suffix(''))],check=True)
