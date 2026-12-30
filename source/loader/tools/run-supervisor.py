#!/usr/bin/env python3
from pathlib import Path
import subprocess,sys
r=Path(__file__).resolve().parents[1];h=r.parent/'ds/suspend-home-20260915/home-themed-20260916';out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True);src=r/'retail/homeresident/source'
cmd=['clang','-std=gnu11','-g','-O1','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-sanitize-recover=all','-fno-omit-frame-pointer','-DHOME_DISPLAY_HOST_TEST','-DHOME_DISPLAY_PROOF','-DHOME_RESIDENT_PROOF','-DHOME_THEMED','-DHOME_THEMED_HOST_TEST','-DHDP_TREE_DEFERS_ENTRY_CHECKS','-DHDP_TEST_INLINE_ENTRY_CHECKS_BUILD=0','-I',str(r/'retail/common/include'),'-I',str(src),str(r/'tools/themed_supervisor_test.c'),str(r/'retail/cardenginei/arm9_igm/source/homeDisplayProbe.c')]+[str(src/f) for f in ['home_themed.c','theme_pack.c','home_render.c','suspend_catalogue.c','home_flow.c','home_crc32.c']]+['-o',str(out/'supervisor')]
with (out/'build.log').open('w') as f:subprocess.run(cmd,stdout=f,stderr=subprocess.STDOUT,check=True)
with (out/'supervisor.log').open('w') as f:subprocess.run([str(out/'supervisor'),str(h/'packs/cinnamoroll.hpk'),str(out/'arena.bin')],stdout=f,stderr=subprocess.STDOUT,check=True)
print('\n'.join((out/'supervisor.log').read_text().splitlines()[-5:]))
with (out/'validation.json').open('w') as f:subprocess.run([sys.executable,str(r/'tools/validate_themed_state.py'),'--raw-arena',str(out/'arena.bin'),'--entry-layout','o'],stdout=f,check=True)
